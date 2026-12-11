/**
 * Caller-scoped reads on the Turbot UI tools: with a caller resolver the
 * static connections (the agent's own token on the per-project shape) are
 * never a fallback; find_twins_in offers `asOf` only with a per-call SQL-lane
 * resolver and mints only for an `asOf` call; and no always-bound string
 * sends the model to get_player_context (not always bound = planner trap).
 */
import { describe, it, expect, vi, afterEach } from 'vite-plus/test';
import type { StructuredToolInterface } from '@langchain/core/tools';
import type { SdkConfig } from '@turbotwin/sdk';

vi.mock('../multiplayer.js', () => ({
  getAgentPresenceId: () => 1n,
  getDefaultSessionId: () => null,
}));

import { createTurbotUiTools, TURBOT_UI_TOOL_DESCRIPTIONS } from './turbot-ui-tools.js';
import { RENDER_TOOL_DESCRIPTIONS, createRenderTools } from './render-tools.js';
import { runInAgentContext } from '../base-agent.js';
import { cacheConnections, oneOffConnections, type Fixture } from '../__tests__/fixtures/one-off-project.js';

const mp = { db: {}, reducers: { agentHighlightElement: vi.fn(async () => {}) } };

/** Static set whose `core` getter counts reads. */
function staticConnections() {
  const reads = { core: 0 };
  const conn = {
    multiplayer: mp,
    get core() {
      reads.core++;
      return { db: { digital_twin: { iter: () => [{ twinId: 'agent-only', dtmi: 'x' }] } } };
    },
  };
  return { conn: conn as never, reads };
}

// The caller's connection subscribes no rows: the tools read with one-off queries.
const callerConnections = oneOffConnections({ core: { twin_position: [], turbotwin_metadata: [], digital_twin: [] } })
  .conns as never;

/** Three twins, one placed by telemetry, a configured display name. */
const PROJECT: Fixture = {
  core: {
    digital_twin: [
      { twinId: 'pump-1', dtmi: 'dtmi:x:Pump;1' },
      { twinId: 'pump-2', dtmi: 'dtmi:x:Pump;1' },
      { twinId: 'truck-1', dtmi: 'dtmi:x:Truck;1' },
    ],
    twin_property: [
      { propertyId: 1n, twinId: 'pump-1', name: 'title' },
      { propertyId: 2n, twinId: 'pump-2', name: 'name' },
      { propertyId: 3n, twinId: 'pump-2', name: 'notes' },
    ],
    primitive_property_string: [
      { propertyId: 1n, twinId: 'pump-1', value: 'Cooling Unit' },
      { propertyId: 2n, twinId: 'pump-2', value: 'Booster' },
      { propertyId: 3n, twinId: 'pump-2', value: 'Cooling notes' },
    ],
    system_config: [{ configKey: 'display_name_property', configValue: 'title' }],
    twin_position: [
      { twinId: 'pump-1', latitude: 0.5, longitude: 0.5, elevation: 0 },
      { twinId: 'pump-2', latitude: 5, longitude: 5, elevation: 0 },
    ],
    turbotwin_metadata: [
      { twinId: 'pump-1', locationMode: { tag: 'Static' } },
      { twinId: 'pump-2', locationMode: { tag: 'Static' } },
      { twinId: 'truck-1', locationMode: { tag: 'Dynamic' }, streamName: 'truck-1-pose' },
    ],
  },
  telemetry: {
    twin_transform: [{ streamId: 1n, streamName: 'truck-1-pose', latitude: 0.25, longitude: 0.75, elevation: 0 }],
  },
};

const cfg = {
  stdbUri: 'wss://h',
  stdbCoreModule: 'o-p-core',
  stdbTelemetryModule: 'o-p-telemetry',
  stdbMemoryModule: 'm',
  stdbMultiplayerModule: 'mp',
  stdbToken: 'minted',
} as SdkConfig;

const byName = (tools: ReturnType<typeof createTurbotUiTools>, name: string) =>
  tools.find((t) => t.name === name) as StructuredToolInterface;

const box = { box: { south: 0, west: 0, north: 1, east: 1 } };

afterEach(() => vi.unstubAllGlobals());

describe('resolveProjectConnections', () => {
  it('resolver returns null: refusal, static connections never read', async () => {
    const { conn, reads } = staticConnections();
    const tools = createTurbotUiTools(conn, { resolveCallerConnections: async () => null });
    expect(await byName(tools, 'search_twins').invoke({ query: '' })).toMatch(/No project connection/);
    expect(await byName(tools, 'find_twins_in').invoke(box)).toMatch(/No project connection/);
    expect(reads.core).toBe(0);
  });

  it('resolver throws: refusal, static connections never read', async () => {
    const { conn, reads } = staticConnections();
    const tools = createTurbotUiTools(conn, {
      resolveCallerConnections: async () => {
        throw new Error('x');
      },
    });
    expect(await byName(tools, 'search_twins').invoke({ query: '' })).toMatch(/No project connection/);
    expect(reads.core).toBe(0);
  });
});

// Same rows, two lanes: a static set's full cache and the caller's one-off reads.
describe('caller reads answer as the full cache did', () => {
  it.each([
    ['search_twins', { query: 'cooling' }],
    ['search_twins', { query: 'pump', limit: 1 }],
    ['search_twins', { query: 'chiller' }],
    ['find_twins_in', box],
    ['find_twins_in', { radius: { center: { lat: 0.5, lon: 0.5 }, meters: 1_000_000 } }],
  ])('%s %j', async (name, args) => {
    const before = await byName(
      createTurbotUiTools({ multiplayer: mp, ...cacheConnections(PROJECT) } as never),
      name,
    ).invoke(args);
    const caller = oneOffConnections(PROJECT);
    const tools = createTurbotUiTools(staticConnections().conn, { resolveCallerConnections: async () => caller.conns });
    const after = await byName(tools, name).invoke(args);
    expect(before).not.toMatch(/^Failed|^No project|Cannot mix/);
    expect(after).toBe(before);
    expect(caller.queries.length).toBeGreaterThan(0);
  });
});

describe('find_twins_in asOf', () => {
  it('with asOf: resolveSdkConfig("core") once, fetch uses its db and token', async () => {
    const fetchSpy = vi.fn(async () => new Response('[]', { status: 200 }));
    vi.stubGlobal('fetch', fetchSpy);
    const kinds: string[] = [];
    const tools = createTurbotUiTools(staticConnections().conn, {
      resolveCallerConnections: async () => callerConnections,
      resolveSdkConfig: async (kind) => {
        kinds.push(kind);
        return cfg;
      },
    });
    await byName(tools, 'find_twins_in').invoke({ ...box, asOf: '2026-09-01T10:00:00Z' });
    expect(kinds).toEqual(['core']);
    expect(fetchSpy).toHaveBeenCalledOnce();
    const [url, init] = fetchSpy.mock.calls[0] as unknown as [string, RequestInit];
    expect(url).toBe('https://h/v1/database/o-p-core/sql');
    expect((init.headers as Record<string, string>).Authorization).toBe('Bearer minted');
  });

  it('a string from resolveSdkConfig is returned as-is, no request', async () => {
    const fetchSpy = vi.fn();
    vi.stubGlobal('fetch', fetchSpy);
    const tools = createTurbotUiTools(staticConnections().conn, {
      resolveCallerConnections: async () => callerConnections,
      resolveSdkConfig: async () => 'nope: no project',
    });
    expect(await byName(tools, 'find_twins_in').invoke({ ...box, asOf: '2026-09-01T10:00:00Z' })).toBe('nope: no project');
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('without asOf: resolveSdkConfig never called', async () => {
    const resolveSdkConfig = vi.fn(async () => cfg);
    const tools = createTurbotUiTools(staticConnections().conn, {
      resolveCallerConnections: async () => callerConnections,
      resolveSdkConfig,
    });
    await byName(tools, 'find_twins_in').invoke(box);
    expect(resolveSdkConfig).not.toHaveBeenCalled();
  });

  it('schema offers asOf only with resolveSdkConfig', () => {
    const shapeOf = (t: StructuredToolInterface) => (t.schema as unknown as { shape: Record<string, unknown> }).shape;
    const without = byName(createTurbotUiTools(staticConnections().conn), 'find_twins_in');
    expect(shapeOf(without).asOf).toBeUndefined();
    expect(without.description).toBe(TURBOT_UI_TOOL_DESCRIPTIONS.find_twins_in);
    const withLane = byName(
      createTurbotUiTools(staticConnections().conn, { resolveSdkConfig: async () => cfg }),
      'find_twins_in',
    );
    expect(shapeOf(withLane).asOf).toBeDefined();
  });
});

describe('no string sends the model to get_player_context', () => {
  it('descriptions and navigate_route results', async () => {
    const tools = createTurbotUiTools(staticConnections().conn);
    const nav = byName(tools, 'navigate_route');
    const strings = [
      ...tools.map((t) => t.description),
      RENDER_TOOL_DESCRIPTIONS.render_view,
      String(await nav.invoke({ path: '/project/abc/graph' })),
      String(await nav.invoke({ path: '/project/1/graph' })),
    ];
    expect(strings[strings.length - 1]).toContain('Navigation directive sent');
    for (const s of strings) expect(s).not.toContain('get_player_context');
  });
});

describe('UI directives on a dropped multiplayer socket', () => {
  it('spotlight_ui answers instead of hanging when the reducer never settles', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    try {
      mp.reducers.agentHighlightElement.mockImplementationOnce(() => new Promise<void>(() => {}));
      const spot = byName(createTurbotUiTools(staticConnections().conn), 'spotlight_ui');
      const result = spot.invoke({ targetId: 'nav-telemetry' });
      await vi.advanceTimersByTimeAsync(15_000);
      await expect(result).resolves.toContain('timed out');
    } finally {
      vi.useRealTimers();
    }
  });
});

describe('navigate_route refuses paths that could leave the app', () => {
  it('control characters, backslashes, a leading "//" and non-paths emit nothing', async () => {
    const nav = byName(createTurbotUiTools(staticConnections().conn), 'navigate_route');
    mp.reducers.agentHighlightElement.mockClear();
    for (const path of [
      '//evil.example',
      '/\t/evil.example',
      '/\n/evil.example',
      '/\\evil.example',
      'https://evil.example',
      'javascript:alert(1)',
    ]) {
      expect(String(await nav.invoke({ path }))).toMatch(/^Invalid path/);
    }
    expect(mp.reducers.agentHighlightElement).not.toHaveBeenCalled();
    expect(String(await nav.invoke({ path: '/org/services' }))).toContain('Navigation directive sent');
    expect(mp.reducers.agentHighlightElement).toHaveBeenCalledOnce();
  });
});

describe('search_twins', () => {
  it('says how many twins match, past its limit', async () => {
    const twins = ['p-1', 'p-2', 'p-3'].map((twinId) => ({ twinId, dtmi: 'dtmi:x:Pump;1' }));
    const conn = { multiplayer: mp, core: { db: { digital_twin: { iter: () => twins } } } } as never;
    const out = JSON.parse(
      String(await byName(createTurbotUiTools(conn), 'search_twins').invoke({ query: 'pump', limit: 1 })),
    );
    expect(out.twins.map((t: { twinId: string }) => t.twinId)).toEqual(['p-1']);
    expect(out.matched).toBe(3);
  });
});

describe('search_twins with no match', () => {
  it("names the project's models, so the user's word can be tried against them", async () => {
    const twins = [
      { twinId: 'cu-1', dtmi: 'dtmi:x:CoolingUnit;1' },
      { twinId: 'cu-2', dtmi: 'dtmi:x:CoolingUnit;1' },
      { twinId: 'p-1', dtmi: 'dtmi:x:Pump;1' },
    ];
    const conn = { multiplayer: mp, core: { db: { digital_twin: { iter: () => twins } } } } as never;
    const out = String(await byName(createTurbotUiTools(conn), 'search_twins').invoke({ query: 'chiller' }));
    expect(out).toContain('No twin\'s name, id or model matches "chiller"');
    expect(out).toContain('3 twins');
    expect(out).toContain('dtmi:x:CoolingUnit;1, dtmi:x:Pump;1');
    expect(out).toMatch(/before telling the user/);
    // A miss on names is not "no twin has that value".
    expect(out).toMatch(/names only, never property values/);
    expect(out).toContain('search_twins_by_property');
  });
});

describe('navigate_route waits for the user to arrive', () => {
  const USER = 'ab'.repeat(32);
  const ident = { toHexString: () => USER };

  /** A mp cache whose asker focus row (route and write time) the test moves.
   *  No camera pose ever: a project without a georeference publishes none. */
  function liveMp(start: { route?: string; focusAt?: bigint }) {
    const state = { focusAt: 1n, ...start };
    const conn = {
      multiplayer: {
        db: {
          presence_state: { iter: () => [{ presenceId: 7n, userIdentity: ident }] },
          my_player_focuses: {
            iter: () =>
              state.route === undefined
                ? []
                : [{ presenceId: 7n, currentRoute: state.route, lastUpdate: { microsSinceUnixEpoch: state.focusAt } }],
          },
          my_session_camera_poses: { iter: () => [] },
        },
        reducers: mp.reducers,
      },
    };
    return { state, conn: conn as never };
  }

  const inTurn = (fn: () => Promise<unknown>) =>
    runInAgentContext({ sessionId: 3n, presenceId: 1n, senderIdentity: ident }, async () => String(await fn()));
  const navigate = (conn: never, path: string) =>
    inTurn(() => byName(createTurbotUiTools(conn), 'navigate_route').invoke({ path }));

  afterEach(() => vi.useRealTimers());

  it('reports arrival once the focus row switches, and says to finish in this turn', async () => {
    vi.useFakeTimers();
    const { state, conn } = liveMp({ route: '/org' });
    const out = navigate(conn, '/project/1/twins');
    await vi.advanceTimersByTimeAsync(500);
    state.route = '/project/1/twins';
    await vi.advanceTimersByTimeAsync(500);
    const text = await out;
    expect(text).toContain('The user is now on /project/1/twins.');
    expect(text).toContain('same turn');
    expect(text).not.toContain('next message');
  });

  it('a viewer3d target waits for the viewer to re-send its route on ready, with no camera pose', async () => {
    vi.useFakeTimers();
    const { state, conn } = liveMp({ route: '/org' });
    const out = navigate(conn, '/project/1/viewer3d');
    await vi.advanceTimersByTimeAsync(100);
    Object.assign(state, { route: '/project/1/viewer3d', focusAt: 2n });
    await vi.advanceTimersByTimeAsync(2_000);
    state.focusAt = 3n;
    await vi.advanceTimersByTimeAsync(500);
    const text = await out;
    expect(text).toContain('3D viewer is ready');
  });

  it('a viewer that never reports ready: arrived, still loading, commands apply later', async () => {
    vi.useFakeTimers();
    const { state, conn } = liveMp({ route: '/org' });
    const out = navigate(conn, '/project/1/viewer3d');
    await vi.advanceTimersByTimeAsync(100);
    state.route = '/project/1/viewer3d';
    await vi.advanceTimersByTimeAsync(25_000);
    const text = await out;
    expect(text).toContain('still loading');
    expect(text).toContain('apply when it finishes');
  });

  it('no shared session (no focus row visible): times out with a clear result, no hang', async () => {
    vi.useFakeTimers();
    const { conn } = liveMp({});
    const out = navigate(conn, '/project/1/viewer3d');
    await vi.advanceTimersByTimeAsync(8_500);
    const text = await out;
    expect(text).toContain('could not see');
    expect(text).toContain('Do NOT claim they have arrived');
  });

  it('render_view right after a navigation waits for the viewer route instead of refusing', async () => {
    vi.useFakeTimers();
    const { state, conn } = liveMp({ route: '/project/1/twins' });
    const render = byName(createRenderTools(conn) as never, 'render_view');
    const out = inTurn(() => render.invoke({ prompt: 'at dusk' }));
    await vi.advanceTimersByTimeAsync(500);
    state.route = '/project/1/viewer3d';
    await vi.advanceTimersByTimeAsync(500);
    expect(await out).toContain('opened the AI Render dialog');
  });

  it('render_view with no viewer route refuses after the short wait', async () => {
    vi.useFakeTimers();
    const { conn } = liveMp({ route: '/project/1/twins' });
    const render = byName(createRenderTools(conn) as never, 'render_view');
    const out = inTurn(() => render.invoke({ prompt: 'at dusk' }));
    await vi.advanceTimersByTimeAsync(3_500);
    expect(await out).toContain('call render_view again in this same turn');
  });
});

describe('spotlight_ui targets', () => {
  it('refuses an id with no spotlight target, and emits nothing', async () => {
    const spot = byName(createTurbotUiTools(staticConnections().conn), 'spotlight_ui');
    mp.reducers.agentHighlightElement.mockClear();
    const out = String(await spot.invoke({ targetId: 'nav-layer-panel' }));
    expect(out).toMatch(/^Unknown targetId "nav-layer-panel"/);
    expect(out).toContain('viewer-layers');
    expect(mp.reducers.agentHighlightElement).not.toHaveBeenCalled();
  });

  it('a sent spotlight does not claim the user saw it: the client never confirms', async () => {
    const spot = byName(createTurbotUiTools(staticConnections().conn), 'spotlight_ui');
    mp.reducers.agentHighlightElement.mockClear();
    const out = String(await spot.invoke({ targetId: 'viewer-layers' }));
    expect(mp.reducers.agentHighlightElement).toHaveBeenCalledOnce();
    expect(out).not.toMatch(/Spotlighted|on the user's screen/);
    expect(out).toContain('cannot see whether it showed');
  });

  it('accepts the sidebar items a user asks for most', async () => {
    const spot = byName(createTurbotUiTools(staticConnections().conn), 'spotlight_ui');
    for (const targetId of ['nav-viewer3d', 'nav-import', 'nav-alerts', 'nav-rest-api', 'nav-renders']) {
      mp.reducers.agentHighlightElement.mockClear();
      expect(String(await spot.invoke({ targetId }))).toContain('Spotlight sent');
      expect(mp.reducers.agentHighlightElement).toHaveBeenCalledOnce();
    }
  });

  it('sends the 3D viewer to its own item, and warns where a folded menu takes the ring', () => {
    const d = TURBOT_UI_TOOL_DESCRIPTIONS.spotlight_ui;
    expect(d).toContain('for the 3D viewer use nav-viewer3d; for the 2D twin graph use nav-graph');
    expect(d).not.toContain('3D/graph');
    expect(d).toContain('is folded the ring lands on that menu, so tell the user to open it');
  });

  it('the description names the page each target is on', () => {
    const d = TURBOT_UI_TOOL_DESCRIPTIONS.spotlight_ui;
    expect(d).toContain('on /project/<id>/viewer3d: viewer-layers');
    expect(d).toMatch(/on \/org\/\*: [^;]*nav-services/);
    expect(d).toMatch(/on \/project\/<id>\/\*: [^;]*nav-connector/);
  });
});
