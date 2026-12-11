import { describe, it, expect, vi } from 'vite-plus/test';
import type { StructuredToolInterface } from '@langchain/core/tools';

vi.mock('../multiplayer.js', () => ({
  getAgentPresenceId: () => 1n,
  getDefaultSessionId: () => null,
}));

import {
  altitudesOf,
  changedKeys,
  createSnapTools,
  geoFingerprints,
  SNAP_TOOL_DESCRIPTIONS,
  snapResultText,
} from './snap-tools.js';
import { runInAgentContext } from '../base-agent.js';

const ident = { toHexString: () => 'ab' };
const pos = (altitude?: number) => ({ latitude: 65.5, longitude: 23.1, altitude: altitude ?? null });
const line = (...alts: (number | undefined)[]) => ({
  tag: 'Geospatial',
  value: { tag: 'LineString', value: { coordinates: alts.map(pos) } },
});

/** A project whose geo rows the test edits, and a multiplayer set whose
 *  asker sits on `route`. */
function project(route: string | undefined) {
  const rows = [
    { twinId: 'tram-1', name: 'route', value: line(undefined, undefined) },
    { twinId: 'tram-2', name: 'route', value: line(undefined, undefined) },
    { twinId: 'tram-2', name: 'spec', value: { tag: 'Object', value: {} } },
  ];
  const highlight = vi.fn(async (_args: Record<string, unknown>) => {});
  const conn = {
    core: { db: { complex_property: { iter: () => rows } } },
    multiplayer: {
      db: {
        presence_state: { iter: () => [{ presenceId: 7n, userIdentity: ident }] },
        my_player_focuses: {
          iter: () =>
            route === undefined ? [] : [{ presenceId: 7n, currentRoute: route, lastUpdate: { microsSinceUnixEpoch: 1n } }],
        },
        my_session_camera_poses: { iter: () => [] },
      },
      reducers: { agentHighlightElement: highlight },
    },
  };
  return { rows, highlight, conn: conn as never };
}

const inTurn = (fn: () => Promise<unknown>) =>
  runInAgentContext({ sessionId: 3n, presenceId: 1n, senderIdentity: ident as never }, async () => String(await fn()));

const snapTool = (conn: never, sleep: (ms: number) => Promise<void>) =>
  createSnapTools(conn, { sleep }).find((t) => t.name === 'snap_to_ground') as StructuredToolInterface;

describe('snap_to_ground read-back helpers', () => {
  it('altitudesOf walks any shape', () => {
    expect(altitudesOf(line(1, undefined).value)).toEqual([1, null]);
    expect(altitudesOf({ lineStrings: [{ positions: [pos(2)] }, { positions: [pos(3)] }] })).toEqual([2, 3]);
  });

  it('fingerprints only the geo properties asked for, and sees changed heights', () => {
    const rows = [
      { twinId: 'a', name: 'route', value: line(undefined) },
      { twinId: 'a', name: 'spec', value: { tag: 'Object', value: {} } },
      { twinId: 'b', name: 'route', value: line(undefined) },
    ];
    const before = geoFingerprints(rows, ['a']);
    expect([...before.keys()]).toEqual(['a\u0000route']);
    rows[0].value = line(5);
    expect(changedKeys(before, geoFingerprints(rows, ['a']))).toEqual(['a\u0000route']);
    expect(geoFingerprints(rows, ['a', 'b'], 'spec').size).toBe(0);
  });

  it('the result never claims a snap it did not read back', () => {
    const before = new Map([
      ['a\u0000route', '[null]'],
      ['b\u0000route', '[null]'],
    ]);
    expect(snapResultText(before, [])).toContain('Do NOT say the shapes were snapped');
    const some = snapResultText(before, ['a\u0000route']);
    expect(some).toContain('1 of 2');
    expect(some).toContain('Not changed: b route');
  });
});

describe('snap_to_ground', () => {
  it('sends the directive and reports what the viewer wrote', async () => {
    const { rows, highlight, conn } = project('/project/1/viewer3d');
    const sleep = vi.fn(async () => {
      rows[0].value = line(10, 11);
      rows[1].value = line(12, 13);
    });
    const out = await inTurn(() => snapTool(conn, sleep).invoke({ twinIds: ['tram-1', 'tram-2'], misses: 'fill' }));
    expect(out).toContain('2 of 2');
    const elementId = String(highlight.mock.calls[0][0].elementId);
    expect(elementId.startsWith('snap:')).toBe(true);
    expect(JSON.parse(elementId.slice(5))).toEqual({ twinIds: ['tram-1', 'tram-2'], misses: 'fill' });
    expect(sleep).toHaveBeenCalledTimes(1);
  });

  it('nothing changes: waits out the minute and says not to claim it', async () => {
    const { conn } = project('/project/1/viewer3d');
    const sleep = vi.fn(async () => {});
    const out = await inTurn(() => snapTool(conn, sleep).invoke({ twinIds: ['tram-1'] }));
    expect(out).toContain('Do NOT say the shapes were snapped');
    expect(sleep).toHaveBeenCalledTimes(30);
  });

  it('refuses off the 3D viewer, and sends nothing', async () => {
    vi.useFakeTimers();
    try {
      const { highlight, conn } = project('/project/1/twins');
      const out = inTurn(() => snapTool(conn, async () => {}).invoke({ twinIds: ['tram-1'] }));
      await vi.advanceTimersByTimeAsync(3_500);
      expect(await out).toContain('call snap_to_ground again in this same turn');
      expect(highlight).not.toHaveBeenCalled();
    } finally {
      vi.useRealTimers();
    }
  });

  it('refuses twins with no geo value before sending anything', async () => {
    const { highlight, conn } = project('/project/1/viewer3d');
    const out = await inTurn(() => snapTool(conn, async () => {}).invoke({ twinIds: ['tram-2'], propertyName: 'spec' }));
    expect(out).toBe('None of these twins has a geospatial value in "spec" to snap.');
    expect(highlight).not.toHaveBeenCalled();
  });

  it('refuses without an ambient chat session', async () => {
    const { highlight, conn } = project('/project/1/viewer3d');
    const out = String(await snapTool(conn, async () => {}).invoke({ twinIds: ['tram-1'] }));
    expect(out).toContain('no active chat session');
    expect(highlight).not.toHaveBeenCalled();
  });
});

describe('snap_to_ground leaves the miss question to the user', () => {
  it('the description and the misses field say to pass it only when the user chose', () => {
    expect(SNAP_TOOL_DESCRIPTIONS.snap_to_ground).toContain('Leave misses out unless the user said');
    const tool = createSnapTools({} as never)[0] as unknown as { schema: { shape: { misses: { description: string } } } };
    expect(tool.schema.shape.misses.description).toMatch(/^Only when the user said/);
  });
});
