import { describe, test, expect } from 'vite-plus/test';
import { AgentRunner } from '../agent-runner.js';

/**
 * Regression: the duplicate-instance watcher could not fire, for two independent
 * reasons, either of which alone disables it — and a
 * disabled watcher is what lets a rolling deploy run two agents against one
 * `thread_id` — which corrupts the LangGraph checkpoint store.
 *
 *   1. Presence is registered under `displayName ?? serviceName`, but the watcher
 *      compared against `serviceName` — so any consumer setting a `displayName`
 *      silently lost detection.
 *   2. A replacement container reusing the service identity reuses the presence ROW,
 *      so both instances report the same `presenceId` and the self-check swallows it.
 *      The replacement shows instead as a new `presence_client` socket on that row.
 *      (An earlier fix watched for `joined_at` to grow, which register_presence
 *      never does on an existing row: only the fake here did.)
 */

type FakeRow = {
  presenceId: bigint;
  isConnected: boolean;
  displayName: string;
  actorType: { tag: string };
};

/** A `presence_client` row: one per open socket of a presence. */
type FakeClient = { presenceId: bigint; connectionId: FakeConn };
type FakeConn = { hex: string; isEqual(o: FakeConn): boolean; toHexString(): string };
const conn = (hex: string): FakeConn => ({ hex, isEqual: (o) => o?.hex === hex, toHexString: () => hex });

const row = (o: Partial<FakeRow> & { presenceId: bigint }): FakeRow => ({
  isConnected: true,
  displayName: 'Acme Orientation Guide',
  actorType: { tag: 'Agent' },
  ...o,
});

/** Arm the watcher against a fake presence table; returns the captured handlers. */
function armWatcher(myPresenceId: bigint, existing: FakeRow[]) {
  const runner = new AgentRunner({
    stdbUri: 'ws://localhost:3000',
    stdbToken: 'test',
    serviceName: 'Expert Agent',
    displayName: 'Acme Orientation Guide',
    modules: { core: 'c', telemetry: 't', org: 'o', multiplayer: 'm' },
  } as never);

  let onInsert!: (ctx: unknown, r: FakeRow) => void;
  let onUpdate!: (ctx: unknown, o: FakeRow, n: FakeRow) => void;
  let onClientInsert!: (ctx: unknown, c: FakeClient) => void;

  const internals = runner as unknown as {
    connections: unknown;
    startDuplicateWatcher(id: bigint | null): void;
    stopAndExit(reason: string): void;
  };

  internals.connections = {
    multiplayer: {
      connectionId: conn('mine'),
      db: {
        presence_client: {
          iter: () => [],
          onInsert: (h: typeof onClientInsert) => {
            onClientInsert = h;
          },
          removeOnInsert: () => {},
        },
        presence_state: {
          iter: () => existing,
          onInsert: (h: typeof onInsert) => {
            onInsert = h;
          },
          onUpdate: (h: typeof onUpdate) => {
            onUpdate = h;
          },
          removeOnInsert: () => {},
          removeOnUpdate: () => {},
        },
      },
    },
  };

  const yielded: string[] = [];
  internals.stopAndExit = (reason: string) => {
    yielded.push(reason);
  };

  internals.startDuplicateWatcher(myPresenceId);
  return {
    yielded,
    insert: (r: FakeRow) => onInsert(null, r),
    update: (r: FakeRow) => onUpdate(null, r, r),
    insertClient: (c: FakeClient) => onClientInsert(null, c),
  };
}

describe('duplicate-instance watcher', () => {
  test('detects a peer registered under displayName, not serviceName', () => {
    const w = armWatcher(16388n, [row({ presenceId: 16388n })]);
    w.insert(row({ presenceId: 16389n }));
    expect(w.yielded).toHaveLength(1);
  });

  test('ignores a peer whose display name is not ours', () => {
    const w = armWatcher(16388n, [row({ presenceId: 16388n })]);
    w.insert(row({ presenceId: 16389n, displayName: 'Some Human' }));
    w.insert(row({ presenceId: 16390n, actorType: { tag: 'Player' } }));
    expect(w.yielded).toHaveLength(0);
  });

  test('yields when another socket opens on our own presence row', () => {
    const w = armWatcher(16388n, [row({ presenceId: 16388n })]);
    w.insertClient({ presenceId: 16388n, connectionId: conn('replacement') });
    expect(w.yielded).toHaveLength(1);
  });

  test('ignores our own socket, and sockets of other presences', () => {
    const w = armWatcher(16388n, [row({ presenceId: 16388n })]);
    w.insertClient({ presenceId: 16388n, connectionId: conn('mine') });
    w.insertClient({ presenceId: 16390n, connectionId: conn('someone-else') });
    expect(w.yielded).toHaveLength(0);
  });

  test('does not yield on an update of our own row', () => {
    const w = armWatcher(16388n, [row({ presenceId: 16388n })]);
    w.update(row({ presenceId: 16388n }));
    expect(w.yielded).toHaveLength(0);
  });
});
