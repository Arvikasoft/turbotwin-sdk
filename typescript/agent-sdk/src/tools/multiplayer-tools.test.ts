/**
 * Fail-open placement guard on twin-targeting camera tools.
 * The contract under test: refuse ONLY on positively confirmed
 * absence (a non-empty turbotwin_metadata cache with no row for the twin);
 * any inability to check — no core connection, missing accessor, or an
 * EMPTY cache (indistinguishable from a blinded subscription) — fires the
 * reducer exactly as before (a false refusal ships downstream unreviewed).
 * Mock metadata rows use the real generated field name `twinId`
 * (packages/turbotwin-sdk/src/generated/core/turbotwin_metadata_table.ts).
 */
import { describe, it, expect, vi, afterEach } from 'vite-plus/test';
import { runInAgentContext } from '../base-agent.js';
import { createMultiplayerTools } from './multiplayer-tools.js';
import { toCommandTarget } from '@turbotwin/sdk';
import { oneOffConnections } from '../__tests__/fixtures/one-off-project.js';

function fakeConnections({
  metaRows = undefined as Array<{ twinId?: string }> | undefined,
  hasCore = true,
  reducers = {} as Record<string, (args: unknown) => Promise<void>>,
} = {}) {
  return {
    core: hasCore ? { db: { turbotwin_metadata: { iter: () => metaRows ?? [] } } } : undefined,
    multiplayer: {
      db: {
        discoverable_sessions: { iter: () => [{ sessionId: 1n, sessionType: { tag: 'Default' } }] },
        presence_state: { iter: () => [] },
        my_session_participants: { iter: () => [] },
        my_player_focuses: { iter: () => [] },
      },
      reducers,
    },
  } as any;
}

const lookAtTool = (connections: any) => createMultiplayerTools(connections).find((t) => t.name === 'look_at_twin')!;

describe('placement guard on twin-targeting camera tools', () => {
  it('placed (metadata row) => reducer fired', async () => {
    // Every creation path (Dynamic twins too) inserts a metadata row; twin_transform
    // carries no twinId, so metadata-row presence is the only decidable predicate.
    const cmdLookAtTwin = vi.fn(async () => {});
    const conn = fakeConnections({ metaRows: [{ twinId: 't1' }], reducers: { cmdLookAtTwin } });
    const result = await lookAtTool(conn).invoke({ twinId: 't1' });
    expect(cmdLookAtTwin).toHaveBeenCalledOnce();
    expect(result).toContain('Camera rotating');
  });

  it('absent from a NON-EMPTY metadata cache => refused, reducer NOT fired', async () => {
    const cmdLookAtTwin = vi.fn(async () => {});
    const conn = fakeConnections({ metaRows: [{ twinId: 'other' }], reducers: { cmdLookAtTwin } });
    const result = await lookAtTool(conn).invoke({ twinId: 'ghost' });
    expect(cmdLookAtTwin).not.toHaveBeenCalled();
    expect(result).toContain('"ok":false');
    expect(result).toContain("twin 'ghost' does not exist");
  });

  it('EMPTY metadata cache (blind or empty project) => fail-open, reducer fired', async () => {
    const cmdLookAtTwin = vi.fn(async () => {});
    const conn = fakeConnections({ metaRows: [], reducers: { cmdLookAtTwin } });
    const result = await lookAtTool(conn).invoke({ twinId: 'ghost' });
    expect(cmdLookAtTwin).toHaveBeenCalledOnce();
    expect(result).toContain('Camera rotating');
  });

  it('unknown (no core connection) => fail-open, reducer fired', async () => {
    const cmdLookAtTwin = vi.fn(async () => {});
    const conn = fakeConnections({ hasCore: false, reducers: { cmdLookAtTwin } });
    const result = await lookAtTool(conn).invoke({ twinId: 't1' });
    expect(cmdLookAtTwin).toHaveBeenCalledOnce();
    expect(result).toContain('Camera rotating');
  });

  it('metadata iter throws => fail-open, reducer fired', async () => {
    const cmdLookAtTwin = vi.fn(async () => {});
    const conn = fakeConnections({ reducers: { cmdLookAtTwin } });
    conn.core.db.turbotwin_metadata.iter = () => {
      throw new Error('boom');
    };
    const result = await lookAtTool(conn).invoke({ twinId: 'ghost' });
    expect(cmdLookAtTwin).toHaveBeenCalledOnce();
    expect(result).toContain('Camera rotating');
  });
});

describe('removed tools', () => {
  it('createMultiplayerTools has no query_chat_history', () => {
    const names = createMultiplayerTools(fakeConnections()).map((t) => t.name);
    expect(names).not.toContain('query_chat_history');
  });
});

describe('create_annotation (as the asking user, HTTP /call)', () => {
  const USER_HEX = 'aa'.repeat(32);
  const AGENT_TOKEN = 'agent-own-token';
  const mkConn = (
    presences: any[] = [{ presenceId: 9n, isConnected: true, userIdentity: { toHexString: () => USER_HEX } }],
  ) => {
    const c = fakeConnections();
    c.multiplayer.db.presence_state.iter = () => presences;
    c.stdbToken = AGENT_TOKEN;
    return c;
  };
  // The caller's connection subscribes no rows: the twin check is a one-off query.
  const callerWith = (twins: string[]) =>
    oneOffConnections({ core: { digital_twin: twins.map((twinId) => ({ twinId, dtmi: 'dtmi:x;1' })) } }).conns;
  const opts = (over: Partial<Record<string, unknown>> = {}) => ({
    callerAnnotation: {
      stdbUri: 'wss://stdb.example',
      multiplayerDb: 'acme-mp',
      getCallerToken: async () => 'caller-jwt',
      resolveReadConnections: async () => callerWith(['pump-01']),
      ...over,
    } as any,
  });
  const annotate = (conn: any, o: any) => createMultiplayerTools(conn, o).find((t) => t.name === 'create_annotation')!;
  const asUser = <T>(fn: () => Promise<T>) =>
    runInAgentContext({ sessionId: 1n, presenceId: 2n, senderIdentity: { toHexString: () => USER_HEX } as any }, fn);

  afterEach(() => vi.unstubAllGlobals());

  it('off by default: create_insight bound, create_annotation absent', () => {
    const names = createMultiplayerTools(fakeConnections()).map((t) => t.name);
    expect(names).toContain('create_insight');
    expect(names).not.toContain('create_annotation');
  });

  it('opted in: create_annotation bound, create_insight dropped, count unchanged', () => {
    const before = createMultiplayerTools(fakeConnections()).length;
    const names = createMultiplayerTools(fakeConnections(), opts()).map((t) => t.name);
    expect(names).toContain('create_annotation');
    expect(names).not.toContain('create_insight');
    expect(names.length).toBe(before);
  });

  it.each([
    ['no caller connections', opts({ resolveReadConnections: async () => null }), mkConn(), /read your project/],
    ['twin not in the caller project', opts(), mkConn(), /No twin ghost .*No annotation was made/],
    ['asker has no connected presence', opts(), mkConn([]), /connected session.*No annotation was made/],
    ['no caller token', opts({ getCallerToken: async () => null }), mkConn(), /could not verify your permissions/],
  ])('refuses when %s, never calling fetch', async (_label, o, conn, re) => {
    const fetchSpy = vi.fn();
    vi.stubGlobal('fetch', fetchSpy);
    const twinId = _label === 'twin not in the caller project' ? 'ghost' : 'pump-01';
    const out = await asUser(() => annotate(conn, o).invoke({ twinId, content: 'seal weeping' }));
    expect(out).toMatch(re);
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('happy path: one POST to mp /call as the caller, asker presence in the body', async () => {
    const fetchSpy = vi.fn(async () => new Response('', { status: 200 }));
    vi.stubGlobal('fetch', fetchSpy);
    const out = await asUser(() =>
      annotate(mkConn(), opts()).invoke({ twinId: 'pump-01', content: 'seal weeping', annotationType: 'Issue' }),
    );
    expect(fetchSpy).toHaveBeenCalledOnce();
    const [url, init] = fetchSpy.mock.calls[0] as unknown as [string, RequestInit];
    expect(url).toBe('https://stdb.example/v1/database/acme-mp/call/create_annotation');
    const auth = (init.headers as Record<string, string>).Authorization;
    expect(auth).toBe('Bearer caller-jwt');
    expect(auth).not.toContain(AGENT_TOKEN);
    const body = JSON.parse(init.body as string);
    expect(body[0]).toBe(9);
    expect(body[1]).toEqual({ some: 1 }); // the chat session, not { none: [] } (= org lobby)
    expect(body[3]).toEqual({ some: 'pump-01' });
    expect(body[8]).toEqual({ issue: [] });
    expect(out).toMatch(/as you/);
  });

  it('refuses with no conversation session instead of falling back to the org lobby', async () => {
    const fetchSpy = vi.fn();
    vi.stubGlobal('fetch', fetchSpy);
    const out = await runInAgentContext(
      { presenceId: 2n, senderIdentity: { toHexString: () => USER_HEX } as any } as any,
      () => annotate(mkConn(), opts()).invoke({ twinId: 'pump-01', content: 'x' }),
    );
    expect(out).toMatch(/No annotation was made/);
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('attaches the asker presence that is in the chat session, not the first one', async () => {
    const fetchSpy = vi.fn(async () => new Response('', { status: 200 }));
    vi.stubGlobal('fetch', fetchSpy);
    const me = { toHexString: () => USER_HEX };
    const conn = mkConn([
      { presenceId: 9n, isConnected: true, userIdentity: me },
      { presenceId: 11n, isConnected: true, userIdentity: me },
    ]);
    conn.multiplayer.db.my_session_participants.iter = () => [{ sessionId: 1n, presenceId: 11n }];
    await asUser(() => annotate(conn, opts()).invoke({ twinId: 'pump-01', content: 'x' }));
    const body = JSON.parse((fetchSpy.mock.calls[0] as unknown as [string, RequestInit])[1].body as string);
    expect(body[0]).toBe(11);
  });

  it('a 530 refusal surfaces as Failed to create annotation', async () => {
    vi.stubGlobal(
      'fetch',
      vi.fn(async () => new Response('Cannot create annotation for another user', { status: 530 })),
    );
    const out = await asUser(() => annotate(mkConn(), opts()).invoke({ twinId: 'pump-01', content: 'x' }));
    expect(out).toMatch(/^Failed to create annotation: HTTP 530 Cannot create annotation for another user/);
  });
});

describe('fly_and_look_at: each end is a twin or a point', () => {
  const flyTool = (connections: any) => createMultiplayerTools(connections).find((t) => t.name === 'fly_and_look_at')!;
  const sent = (fn: { mock: { calls: unknown[][] } }) => fn.mock.calls[0][0];

  it('a point above, looking at a twin: Location fly target with metres altitude', async () => {
    const cmdFlyAndLookAt = vi.fn(async (_args: unknown) => {});
    const conn = fakeConnections({ metaRows: [{ twinId: 't1' }], reducers: { cmdFlyAndLookAt } });
    const out = await flyTool(conn).invoke({
      flyLocation: { latitude: 10.5, longitude: 20.5, altitude: 1524 },
      lookAtTwinId: 't1',
    });
    expect(out).toContain('Flying to geo location while looking at twin "t1"');
    expect(sent(cmdFlyAndLookAt)).toMatchObject({
      flyTarget: { tag: 'Location', value: { latitude: 10.5, longitude: 20.5, altitude: 1524 } },
      lookAtTarget: { tag: 'Twin', value: 't1' },
    });
  });

  it('straight down: two points, a null altitude becomes absent', async () => {
    const cmdFlyAndLookAt = vi.fn(async (_args: unknown) => {});
    const conn = fakeConnections({ reducers: { cmdFlyAndLookAt } });
    await flyTool(conn).invoke({
      flyLocation: { latitude: 1, longitude: 2, altitude: 500 },
      lookAtLocation: { latitude: 1, longitude: 2, altitude: null },
    });
    expect(sent(cmdFlyAndLookAt)).toMatchObject({
      flyTarget: { tag: 'Location', value: { latitude: 1, longitude: 2, altitude: 500 } },
      lookAtTarget: { tag: 'Location', value: { latitude: 1, longitude: 2, altitude: undefined } },
    });
  });

  it('twin ids still work as before', async () => {
    const cmdFlyAndLookAt = vi.fn(async (_args: unknown) => {});
    const conn = fakeConnections({ reducers: { cmdFlyAndLookAt } });
    await flyTool(conn).invoke({ flyTwinId: 'a', lookAtTwinId: 'b' });
    expect(sent(cmdFlyAndLookAt)).toMatchObject({
      flyTarget: { tag: 'Twin', value: 'a' },
      lookAtTarget: { tag: 'Twin', value: 'b' },
    });
  });

  it('both or neither of an end: refused, nothing sent', async () => {
    const cmdFlyAndLookAt = vi.fn(async (_args: unknown) => {});
    const conn = fakeConnections({ reducers: { cmdFlyAndLookAt } });
    const pt = { latitude: 1, longitude: 2 };
    expect(await flyTool(conn).invoke({ flyTwinId: 'a', flyLocation: pt, lookAtTwinId: 'b' })).toMatch(/exactly one/);
    expect(await flyTool(conn).invoke({ lookAtTwinId: 'b' })).toMatch(/exactly one/);
    expect(cmdFlyAndLookAt).not.toHaveBeenCalled();
  });

  it('the placement guard still checks a twin end', async () => {
    const cmdFlyAndLookAt = vi.fn(async (_args: unknown) => {});
    const conn = fakeConnections({ metaRows: [{ twinId: 'other' }], reducers: { cmdFlyAndLookAt } });
    const out = await flyTool(conn).invoke({ flyLocation: { latitude: 1, longitude: 2 }, lookAtTwinId: 'ghost' });
    expect(out).toContain("twin 'ghost' does not exist");
    expect(cmdFlyAndLookAt).not.toHaveBeenCalled();
  });
});

describe('toCommandTarget (turbotwin-sdk)', () => {
  it('maps a twin as-is and a point with a null altitude to an absent one', () => {
    expect(toCommandTarget({ tag: 'Twin', value: 't' })).toEqual({ tag: 'Twin', value: 't' });
    expect(toCommandTarget({ tag: 'Location', value: { latitude: 1, longitude: 2, altitude: null } })).toEqual({
      tag: 'Location',
      value: { latitude: 1, longitude: 2, altitude: undefined },
    });
  });
});

describe('askerOnlyCommands', () => {
  const ASKER_HEX = 'bb'.repeat(32);
  const asker = { presenceId: 42n, isConnected: true, userIdentity: { toHexString: () => ASKER_HEX } };
  const mk = (presences: any[]) => {
    const cmdStopCamera = vi.fn(async (_args: any) => {});
    const cmdClearSelection = vi.fn(async (_args: any) => {});
    const c = fakeConnections({ reducers: { cmdStopCamera, cmdClearSelection } });
    c.multiplayer.db.presence_state.iter = () => presences;
    return { c, cmdStopCamera, cmdClearSelection };
  };
  const tool = (c: any, name: string, opts?: Parameters<typeof createMultiplayerTools>[1]): any =>
    createMultiplayerTools(c, opts).find((t) => t.name === name)!;
  const inSession = <T>(sessionId: bigint, fn: () => Promise<T>) =>
    runInAgentContext({ sessionId, presenceId: 2n, senderIdentity: { toHexString: () => ASKER_HEX } as any }, fn);
  const targetShape = (t: any) => Object.keys(t.schema.shape);

  it('off by default: explicit target wins, no asker presence sends untargeted', async () => {
    const { c, cmdStopCamera } = mk([]);
    expect(targetShape(tool(c, 'stop_camera'))).toContain('targetPresenceId');
    await inSession(7n, () => tool(c, 'stop_camera').invoke({ targetPresenceId: '99' }));
    await inSession(7n, () => tool(c, 'stop_camera').invoke({}));
    expect(cmdStopCamera.mock.calls.map((a) => a[0].targetPresenceId)).toEqual([99n, undefined]);
  });

  it('true: field not offered, target is always the asker', async () => {
    const { c, cmdStopCamera } = mk([asker]);
    const t = tool(c, 'stop_camera', { askerOnlyCommands: true });
    expect(targetShape(t)).not.toContain('targetPresenceId');
    await inSession(7n, () => t.invoke({ targetPresenceId: '99' } as any));
    expect(cmdStopCamera.mock.calls[0][0].targetPresenceId).toBe(42n);
  });

  it('true: no connected asker presence is a refusal, nothing sent', async () => {
    const { c, cmdStopCamera, cmdClearSelection } = mk([{ ...asker, isConnected: false }]);
    const opts = { askerOnlyCommands: true };
    expect(await inSession(7n, () => tool(c, 'stop_camera', opts).invoke({}))).toMatch(/^Refused:/);
    expect(await inSession(7n, () => tool(c, 'clear_selection', opts).invoke({}))).toMatch(/^Refused:/);
    expect(cmdStopCamera).not.toHaveBeenCalled();
    expect(cmdClearSelection).not.toHaveBeenCalled();
  });

  it('predicate: applies per call on the resolved session id only', async () => {
    const { c, cmdStopCamera } = mk([]);
    const t = tool(c, 'stop_camera', { askerOnlyCommands: (sessionId) => sessionId === 7n });
    expect(targetShape(t)).toContain('targetPresenceId');
    expect(await inSession(7n, () => t.invoke({ targetPresenceId: '99' }))).toMatch(/^Refused:/);
    await inSession(8n, () => t.invoke({ targetPresenceId: '99' }));
    expect(cmdStopCamera.mock.calls.map((a) => [a[0].sessionId, a[0].targetPresenceId])).toEqual([[8n, 99n]]);
  });
});
