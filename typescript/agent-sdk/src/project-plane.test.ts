/**
 * Project-plane unit tests: ProjectConnectionPool lifecycle (reuse, switch on
 * project change, token staged-not-reconnected on rotation, LRU + idle
 * eviction) and the resolver's pure route/presence helpers. Fake manager, and
 * the real ConnectionManager on fake sockets — no real SpacetimeDB server.
 */
import { describe, it, expect, vi, afterEach } from 'vite-plus/test';
import { ProjectConnectionPool, type ManagerLike, type ProjectModules } from './project-pool.js';
import { currentRouteForUser } from './project-resolver.js';
import { projectIdFromRoute } from './project-names.js';
import { ConnectionManager, type SdkConfig, type SpacetimeConnections } from '@turbotwin/sdk';

interface Log {
  created: string[]; // core db at construction
  connects: string[];
  switches: Record<string, string>[];
  disconnects: string[];
  /** The config each manager was built with (the pool stages a rotated token on it). */
  configs?: Array<{ stdbToken: string; stdbCoreModule: string }>;
}

function fakeFactory(log: Log) {
  return (config: { stdbToken: string; stdbCoreModule: string }): ManagerLike => {
    log.created.push(config.stdbCoreModule);
    log.configs?.push(config);
    const connections = { __core: config.stdbCoreModule } as unknown as SpacetimeConnections;
    const mgr: ManagerLike = {
      async connect() {
        log.connects.push(config.stdbCoreModule);
        return connections;
      },
      getConnections: () => connections,
      async updateToken(token) {
        config.stdbToken = token;
      },
      async switchModules(map) {
        log.switches.push(map);
        if (map.core !== undefined) config.stdbCoreModule = map.core;
      },
      disconnect() {
        log.disconnects.push(config.stdbCoreModule);
      },
    };
    return mgr;
  };
}

const mk = (log: Log, opts?: { maxUsers?: number; idleTtlMs?: number }) =>
  new ProjectConnectionPool({
    stdbUri: 'wss://test',
    coreTables: 'all',
    maxUsers: opts?.maxUsers,
    idleTtlMs: opts?.idleTtlMs,
    managerFactory: fakeFactory(log),
  });

const proj = (core: string): ProjectModules => ({ core, telemetry: `${core}-t` });

describe('ProjectConnectionPool', () => {
  it('reuses one manager for the same user+project', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = mk(log);
    const a = await pool.acquire('u1', proj('org-p1-core'), 'tok1');
    const b = await pool.acquire('u1', proj('org-p1-core'), 'tok1');
    expect(a).toBe(b);
    expect(log.connects).toEqual(['org-p1-core']); // connected once
    expect(log.switches).toHaveLength(0);
    pool.stop();
  });

  it('switchModules when the same user changes project', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = mk(log);
    await pool.acquire('u1', proj('org-p1-core'), 'tok1');
    await pool.acquire('u1', proj('org-p2-core'), 'tok1');
    expect(log.connects).toEqual(['org-p1-core']); // not reconnected
    expect(log.switches).toEqual([{ core: 'org-p2-core', telemetry: 'org-p2-core-t' }]);
    pool.stop();
  });

  it('stages a rotated token without reconnecting (WS survives expiry)', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [], configs: [] };
    const pool = mk(log);
    await pool.acquire('u1', proj('org-p1-core'), 'tok1');
    await pool.acquire('u1', proj('org-p1-core'), 'tok2'); // new token, same project
    expect(log.connects).toHaveLength(1); // no reconnect
    expect(log.switches).toHaveLength(0);
    // Staged for the next (re)connect: without it a reconnect would use the dead tok1.
    expect(log.configs![0].stdbToken).toBe('tok2');
    pool.stop();
  });

  it('LRU-evicts the oldest user at capacity', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = mk(log, { maxUsers: 2 });
    let t = 1000;
    pool.setClock(() => t);
    await pool.acquire('u1', proj('org-p1-core'), 'tok');
    t += 10;
    await pool.acquire('u2', proj('org-p2-core'), 'tok');
    t += 10;
    await pool.acquire('u3', proj('org-p3-core'), 'tok'); // over cap → evict u1 (oldest)
    expect(pool.size).toBe(2);
    expect(log.disconnects).toEqual(['org-p1-core']);
    pool.stop();
  });

  it('tears down the manager when connect() fails — no orphaned reconnect loops', async () => {
    // A failed connect must not leave a half-started manager auto-reconnecting
    // forever with a dying relayed token: no entry is inserted, so nothing
    // could evict it, and its retries would hit the gateway's rate limit.
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    let fail = true;
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: 'all',
      managerFactory: (config) => {
        const mgr = factory(config as { stdbToken: string; stdbCoreModule: string });
        if (fail) {
          mgr.connect = async () => {
            throw new Error('handshake 503');
          };
        }
        return mgr;
      },
    });
    await expect(pool.acquire('u1', proj('org-p1-core'), 'tok')).rejects.toThrow('handshake 503');
    expect(log.disconnects).toEqual(['org-p1-core']); // torn down, not orphaned
    expect(pool.size).toBe(0);
    // A later attempt starts clean and succeeds.
    fail = false;
    await pool.acquire('u1', proj('org-p1-core'), 'tok');
    expect(pool.size).toBe(1);
    pool.stop();
  });

  it('idle-evicts past the TTL on sweep', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = mk(log, { idleTtlMs: 5000 });
    let t = 1000;
    pool.setClock(() => t);
    await pool.acquire('u1', proj('org-p1-core'), 'tok');
    t += 6000; // past TTL
    pool.sweepNow();
    expect(pool.size).toBe(0);
    expect(log.disconnects).toEqual(['org-p1-core']);
    pool.stop();
  });

  it("opens a memory-only manager with no table batch: the asker's own user notes", async () => {
    const configs: SdkConfig[] = [];
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: 'all',
      managerFactory: (config) => (configs.push(config), factory(config)),
    });
    await pool.acquire('u1', { core: '', memory: 'org-agents' }, 'tok');
    await pool.acquire('u1', { core: '', memory: 'org-agents' }, 'tok');
    expect(configs).toHaveLength(1);
    expect(configs[0]).toMatchObject({
      stdbToken: 'tok',
      stdbCoreModule: '',
      stdbMemoryModule: 'org-agents',
      stdbMemoryTables: [],
      stdbMultiplayerModule: '',
    });
    expect(log.switches).toHaveLength(0);
    // A project manager still leaves the memory module to the agent's own connection.
    await pool.acquire('u2', proj('org-p1-core'), 'tok');
    expect(configs[1]).toMatchObject({ stdbMemoryModule: '', stdbMemoryTables: undefined });
    pool.stop();
  });

  it('a narrow pool subscribes only its core tables and opens no other project module, also after a switch', async () => {
    // A pool entry holds its tables in the agent's heap: one full core of a big
    // project ran a 0.5 GiB agent out of memory.
    const configs: SdkConfig[] = [];
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['module_user'],
      managerFactory: (config) => (configs.push(config), factory(config)),
    });
    const modules = { ...proj('org-p1-core'), simulator: 'org-p1-sim', connector: 'org-p1-conn' };
    await pool.acquire('u1', modules, 'tok');
    expect(configs).toHaveLength(1);
    expect(configs[0]).toMatchObject({
      stdbCoreModule: 'org-p1-core',
      stdbCoreTables: ['module_user'],
      stdbTelemetryModule: '',
    });
    expect(configs[0].stdbSimulatorModule).toBeUndefined();
    expect(configs[0].stdbConnectorModule).toBeUndefined();
    await pool.acquire('u1', proj('org-p2-core'), 'tok');
    expect(log.switches).toEqual([{ core: 'org-p2-core' }]);
    pool.stop();
  });

  it('a narrow pool with telemetryTables opens telemetry with only those tables, also after a switch', async () => {
    // The caller-write pool: call_reducer runs telemetry reducers as the asker too.
    const configs: SdkConfig[] = [];
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['edit_journal'],
      telemetryTables: [],
      managerFactory: (config) => (configs.push(config), factory(config)),
    });
    await pool.acquire('u1', { ...proj('org-p1-core'), simulator: 'org-p1-sim' }, 'tok');
    expect(configs[0]).toMatchObject({
      stdbCoreTables: ['edit_journal'],
      stdbTelemetryModule: 'org-p1-core-t',
      stdbTelemetryTables: [],
    });
    expect(configs[0].stdbSimulatorModule).toBeUndefined();
    await pool.acquire('u1', proj('org-p2-core'), 'tok');
    expect(log.switches).toEqual([{ core: 'org-p2-core', telemetry: 'org-p2-core-t' }]);
    pool.stop();
  });

  it('a narrow pool with simulatorTables and connectorTables opens both with only those tables, also after a switch', async () => {
    // Turbot's caller-write pool: simulator and connector reducers run as the asker.
    const configs: SdkConfig[] = [];
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['edit_journal'],
      simulatorTables: ['edit_journal'],
      connectorTables: ['edit_journal'],
      managerFactory: (config) => (configs.push(config), factory(config)),
    });
    await pool.acquire('u1', { ...proj('org-p1-core'), simulator: 'org-p1-sim', connector: 'org-p1-conn' }, 'tok');
    expect(configs[0]).toMatchObject({
      stdbTelemetryModule: '',
      stdbSimulatorModule: 'org-p1-sim',
      stdbSimulatorTables: ['edit_journal'],
      stdbConnectorModule: 'org-p1-conn',
      stdbConnectorTables: ['edit_journal'],
    });
    await pool.acquire('u1', { ...proj('org-p2-core'), simulator: 'org-p2-sim', connector: 'org-p2-conn' }, 'tok');
    expect(log.switches).toEqual([{ core: 'org-p2-core', simulator: 'org-p2-sim', connector: 'org-p2-conn' }]);
    pool.stop();
  });

  it('a module deployed after the entry was made is opened by the next acquire, once', async () => {
    // The entry of a user in a Core-only project: telemetry is deployed later.
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['edit_journal'],
      telemetryTables: ['edit_journal'],
      managerFactory: fakeFactory(log),
    });
    await pool.acquire('u1', { core: 'org-p1-core' }, 'tok');
    await pool.acquire('u1', { core: 'org-p1-core' }, 'tok');
    expect(log.switches).toHaveLength(0);
    await pool.acquire('u1', { core: 'org-p1-core', telemetry: 'org-p1-telemetry' }, 'tok');
    await pool.acquire('u1', { core: 'org-p1-core', telemetry: 'org-p1-telemetry' }, 'tok');
    expect(log.switches).toEqual([{ telemetry: 'org-p1-telemetry' }]); // the core is not redialed
    expect(log.connects).toEqual(['org-p1-core']); // the same manager
    pool.stop();
  });

  it('a move to a project without a module hands switchModules an empty name for it, once', async () => {
    // switchModules leaves a module it is not given connected, so the last
    // project's telemetry would answer as this project's. An empty name closes
    // it (shown on the real ConnectionManager below).
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['edit_journal'],
      telemetryTables: ['edit_journal'],
      simulatorTables: ['edit_journal'],
      connectorTables: ['edit_journal'],
      managerFactory: fakeFactory(log),
    });
    await pool.acquire('u1', { core: 'org-p1-core', telemetry: 'org-p1-telemetry', simulator: 'org-p1-sim' }, 'tok');
    await pool.acquire('u1', { core: 'org-p2-core' }, 'tok'); // Core only
    expect(log.switches).toEqual([{ core: 'org-p2-core', telemetry: '', simulator: '' }]);
    await pool.acquire('u1', { core: 'org-p2-core' }, 'tok');
    await pool.acquire('u1', { core: 'org-p3-core' }, 'tok'); // nothing left to close
    expect(log.switches.slice(1)).toEqual([{ core: 'org-p3-core' }]);
    pool.stop();
  });

  it('a module the same project no longer names is closed, and the core is not redialed', async () => {
    // Two callers of one pool that name different modules for one core, or a
    // module that left Active: what the acquire does not name is not served.
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: ['edit_journal'],
      telemetryTables: ['edit_journal'],
      simulatorTables: ['edit_journal'],
      managerFactory: fakeFactory(log),
    });
    const withTelemetry = { core: 'org-p1-core', telemetry: 'org-p1-telemetry' };
    await pool.acquire('u1', { ...withTelemetry, simulator: 'org-p1-sim' }, 'tok');
    await pool.acquire('u1', withTelemetry, 'tok');
    expect(log.switches).toEqual([{ simulator: '' }]);
    pool.stop();
  });

  it('a pool without coreTables keeps the SDK default: every core and telemetry table', async () => {
    const configs: SdkConfig[] = [];
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      managerFactory: (config) => (configs.push(config), factory(config)),
    });
    await pool.acquire('u1', proj('org-p1-core'), 'tok');
    expect(configs[0].stdbCoreTables).toBeUndefined();
    expect(configs[0].stdbTelemetryModule).toBe('org-p1-core-t');
    pool.stop();
  });

  it('tears down a manager whose connect() finishes after stop(): no orphan on a stopped pool', async () => {
    const log: Log = { created: [], connects: [], switches: [], disconnects: [] };
    let finish!: () => void;
    const factory = fakeFactory(log);
    const pool = new ProjectConnectionPool({
      stdbUri: 'wss://test',
      coreTables: 'all',
      managerFactory: (config) => {
        const mgr = factory(config);
        const connect = mgr.connect;
        mgr.connect = () => new Promise((r) => (finish = () => r(connect())));
        return mgr;
      },
    });
    const pending = pool.acquire('u1', { core: '', memory: 'org-agents' }, 'tok');
    await new Promise((r) => setTimeout(r, 0));
    pool.stop(); // the agent restarted while the asker's connect was in flight
    finish();
    await expect(pending).rejects.toThrow('stopped');
    expect(log.disconnects).toEqual(['']);
    expect(pool.size).toBe(0);
    await expect(pool.acquire('u2', proj('org-p1-core'), 'tok')).rejects.toThrow('stopped');
  });
});

describe('ProjectConnectionPool on the real ConnectionManager', () => {
  // The pool relies on three switchModules rules the fake manager cannot show:
  // an empty name closes a module and arms no retry, a module left out of the
  // map stays connected, and telemetry registered with no name opens on a later
  // switch. Only the sockets are fake here.
  const EXISTING = ['org-p1-core', 'org-p1-telemetry', 'org-p2-core'];
  type FakeConn = { dbName: string };
  interface Sockets {
    dialed: string[];
    closed: string[];
  }

  function fakeDbConnectionClass(sockets: Sockets) {
    return {
      builder() {
        let dbName = '';
        let onConnect: (conn: unknown, identity: unknown, token: string) => void = () => {};
        let onConnectError: (ctx: unknown, err: Error) => void = () => {};
        const b = {
          withUri: () => b,
          withDatabaseName: (n: string) => ((dbName = n), b),
          withToken: () => b,
          withTokenProvider: () => b,
          onConnect: (cb: typeof onConnect) => ((onConnect = cb), b),
          onConnectError: (cb: typeof onConnectError) => ((onConnectError = cb), b),
          onDisconnect: () => b,
          build() {
            sockets.dialed.push(dbName);
            if (!EXISTING.includes(dbName)) {
              onConnectError({}, new Error('Received network error or non-101 status code.'));
              return undefined;
            }
            const conn = {
              dbName,
              db: {},
              subscriptionBuilder() {
                const sub = {
                  applied: () => {},
                  onApplied: (cb: () => void) => ((sub.applied = cb), sub),
                  onError: () => sub,
                  subscribe: () => sub.applied(),
                };
                return sub;
              },
              disconnect: () => sockets.closed.push(dbName),
            };
            onConnect(conn, { toHexString: () => '0xaa' }, 'tok');
            return conn;
          },
        };
        return b;
      },
    };
  }

  /** The caller-write pool of a chat agent: core and telemetry, each with its edit journal. */
  function realPool(sockets: Sockets) {
    const silent = { info: () => {}, warn: () => {}, error: () => {} };
    return new ProjectConnectionPool({
      stdbUri: 'ws://test',
      coreTables: ['edit_journal'],
      telemetryTables: ['edit_journal'],
      managerFactory: (config) => {
        const manager = new ConnectionManager(config, silent);
        const configs = (manager as unknown as { moduleConfigs: Array<{ DbConnectionClass: unknown }> }).moduleConfigs;
        for (const c of configs) c.DbConnectionClass = fakeDbConnectionClass(sockets);
        return manager as unknown as ManagerLike;
      },
    });
  }
  const dbOf = (conn: unknown) => (conn as FakeConn | null | undefined)?.dbName;

  afterEach(() => {
    vi.useRealTimers();
    vi.unstubAllGlobals();
  });

  function hermetic() {
    vi.useFakeTimers();
    // The manager's schema check after a connect is diagnostics only: keep it off the network.
    vi.stubGlobal('fetch', async () => {
      throw new Error('no network in tests');
    });
  }

  it('a Core-only project opens without telemetry; telemetry deployed later opens; a move to a Core-only project closes it for good', async () => {
    hermetic();
    const sockets: Sockets = { dialed: [], closed: [] };
    const pool = realPool(sockets);

    const coreOnly = await pool.acquire('u1', { core: 'org-p1-core' }, 'tok');
    expect(sockets.dialed).toEqual(['org-p1-core']);
    expect(coreOnly.telemetry).toBeFalsy();

    // Telemetry is deployed while the entry lives: opened once, the core is not redialed.
    const both = await pool.acquire('u1', { core: 'org-p1-core', telemetry: 'org-p1-telemetry' }, 'tok');
    expect(sockets.dialed).toEqual(['org-p1-core', 'org-p1-telemetry']);
    expect([dbOf(both.core), dbOf(both.telemetry)]).toEqual(['org-p1-core', 'org-p1-telemetry']);

    // On to a Core-only project: the last project's telemetry does not answer as this one's.
    const moved = await pool.acquire('u1', { core: 'org-p2-core' }, 'tok');
    expect(dbOf(moved.core)).toBe('org-p2-core');
    expect(moved.telemetry).toBeUndefined();
    expect(sockets.closed).toContain('org-p1-telemetry');
    // No retry against a telemetry database that does not exist.
    const dialed = [...sockets.dialed];
    await vi.advanceTimersByTimeAsync(120_000);
    expect(sockets.dialed).toEqual(dialed);
    expect(dialed).not.toContain('org-p2-telemetry');
    pool.stop();
  });

  it('a first acquire that names a telemetry database that does not exist fails whole, and leaves no retry', async () => {
    // Why the resolver must not name a module the project has not deployed.
    hermetic();
    const sockets: Sockets = { dialed: [], closed: [] };
    const pool = realPool(sockets);
    await expect(pool.acquire('u1', { core: 'org-p2-core', telemetry: 'org-p2-telemetry' }, 'tok')).rejects.toThrow(
      'Connection error for telemetry (db=org-p2-telemetry): Received network error or non-101 status code.',
    );
    expect(pool.size).toBe(0);
    const dialed = [...sockets.dialed];
    await vi.advanceTimersByTimeAsync(120_000);
    expect(sockets.dialed).toEqual(dialed);
    pool.stop();
  });
});

describe('resolver helpers', () => {
  it('parses the project id from a route', () => {
    expect(projectIdFromRoute('/project/42/graph')).toBe('42');
    expect(projectIdFromRoute('/project/7')).toBe('7');
    expect(projectIdFromRoute('/org/dashboard')).toBeNull();
    expect(projectIdFromRoute(null)).toBeNull();
  });

  it('resolves the caller route via presence → focus', () => {
    const conns = {
      multiplayer: {
        db: {
          presence_state: {
            iter: () => [
              { userIdentity: { toHexString: () => '0xABCD' }, presenceId: 99n },
              { userIdentity: { toHexString: () => '0xbeef' }, presenceId: 7n },
            ],
          },
          my_player_focuses: {
            iter: () => [{ presenceId: 99n, currentRoute: '/project/42/twins' }],
          },
        },
      },
    } as unknown as SpacetimeConnections;
    // case-insensitive + 0x-insensitive identity match
    expect(currentRouteForUser(conns, 'abcd')).toBe('/project/42/twins');
    expect(currentRouteForUser(conns, '0xbeef')).toBeNull(); // presence exists, no focus row
    expect(currentRouteForUser(conns, '0xdead')).toBeNull(); // no presence
  });

  it('with several presences, the most recent focus wins', () => {
    const at = (us: bigint) => ({ microsSinceUnixEpoch: us });
    const conns = {
      multiplayer: {
        db: {
          presence_state: {
            iter: () => [
              { userIdentity: { toHexString: () => 'abcd' }, presenceId: 1n }, // first presence, stale focus
              { userIdentity: { toHexString: () => 'abcd' }, presenceId: 2n },
              { userIdentity: { toHexString: () => 'beef' }, presenceId: 3n }, // someone else, fresher
            ],
          },
          my_player_focuses: {
            iter: () => [
              { presenceId: 1n, currentRoute: '/project/1/graph', lastUpdate: at(100n) },
              { presenceId: 2n, currentRoute: '/project/2/graph', lastUpdate: at(200n) },
              { presenceId: 3n, currentRoute: '/project/3/graph', lastUpdate: at(900n) },
            ],
          },
        },
      },
    } as unknown as SpacetimeConnections;
    expect(currentRouteForUser(conns, 'abcd')).toBe('/project/2/graph');
  });
});
