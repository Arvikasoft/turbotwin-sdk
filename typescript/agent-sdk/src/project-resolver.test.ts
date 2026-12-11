/**
 * createProjectResolverWithReason: each miss names its cause, a navigation
 * still landing gets ROUTE_SETTLE_MS, the relay is asked twice, and the
 * null-returning createProjectResolver keeps its old shape.
 */
import { describe, it, expect, vi, afterEach, beforeEach } from 'vite-plus/test';
import { projectModuleNames, type SdkConfig, type SpacetimeConnections } from '@turbotwin/sdk';

const getCallerToken = vi.fn<(aud: string) => Promise<string | null>>();
vi.mock('./user-tokens.js', () => ({ getCallerToken: (aud: string) => getCallerToken(aud) }));

import { createProjectResolver, createProjectResolverWithReason } from './project-resolver.js';
import { runInAgentContext } from './base-agent.js';
import { ProjectConnectionPool, type ManagerLike, type ProjectPoolOptions } from './project-pool.js';

const USER = 'cd'.repeat(32);
const ident = { toHexString: () => USER };
const callerConns = { core: { db: {} } } as unknown as SpacetimeConnections;

function setup(start: { route?: string; acquire?: () => Promise<SpacetimeConnections>; pool?: ProjectConnectionPool }) {
  const state = { route: start.route };
  const orgConnections = {
    multiplayer: {
      db: {
        presence_state: { iter: () => [{ presenceId: 7n, userIdentity: ident }] },
        my_player_focuses: {
          iter: () =>
            state.route === undefined
              ? []
              : [{ presenceId: 7n, currentRoute: state.route, lastUpdate: { microsSinceUnixEpoch: 1n } }],
        },
      },
    },
  } as unknown as SpacetimeConnections;
  const acquire = vi.fn(start.acquire ?? (async () => callerConns));
  const deps = {
    pool: start.pool ?? ({ acquire } as unknown as ProjectConnectionPool),
    orgConnections,
    org: 'acme',
    resolveProjectName: (id: string) => (id === '1' ? 'iss-demo' : null),
  };
  return { state, deps, acquire };
}

const asAsker = <T>(fn: () => Promise<T>) => runInAgentContext({ sessionId: 3n, presenceId: 1n, senderIdentity: ident }, fn);

/** An org `module_deployment` row, as the generated bindings give it. */
const deployment = (projectId: number, type: string, status: string, databaseName: string) => ({
  projectId,
  moduleType: { tag: type },
  status: { tag: status },
  databaseName,
});
/** Give the org connection these `module_deployment` rows. */
const deploy = (deps: { orgConnections: SpacetimeConnections }, rows: ReturnType<typeof deployment>[]) => {
  (deps.orgConnections as unknown as { org: unknown }).org = { db: { module_deployment: { iter: () => rows } } };
};

beforeEach(() => {
  getCallerToken.mockReset();
  getCallerToken.mockResolvedValue('tok');
});
afterEach(() => vi.useRealTimers());

describe('createProjectResolverWithReason', () => {
  it('a project route that appears 100 ms after the call still resolves', async () => {
    vi.useFakeTimers();
    const { state, deps, acquire } = setup({ route: '/org' });
    const out = asAsker(() => createProjectResolverWithReason(deps)());
    await vi.advanceTimersByTimeAsync(100);
    state.route = '/project/1/twins';
    await vi.advanceTimersByTimeAsync(300);
    expect(await out).toEqual({ connections: callerConns, project: 'iss-demo', projectId: '1' });
    // No module_deployment rows: no telemetry, simulator or connector to open.
    expect(acquire).toHaveBeenCalledWith(USER, { core: 'acme-iss-demo-core' }, 'tok');
  });

  it('a project with only Core deployed is opened without telemetry; an Active Telemetry row names it', async () => {
    // A new project has a Core database only. Naming a telemetry database that
    // does not exist fails the whole connect, so no tool could read the project.
    const coreOnly = setup({ route: '/project/1/twins' });
    deploy(coreOnly.deps, [
      deployment(1, 'Core', 'Active', 'acme-iss-demo-core'),
      deployment(1, 'Telemetry', 'Deploying', 'acme-iss-demo-telemetry'),
      deployment(2, 'Telemetry', 'Active', 'acme-other-telemetry'),
    ]);
    await asAsker(() => createProjectResolverWithReason(coreOnly.deps)());
    expect(coreOnly.acquire).toHaveBeenCalledWith(USER, { core: 'acme-iss-demo-core' }, 'tok');

    const withTelemetry = setup({ route: '/project/1/twins' });
    deploy(withTelemetry.deps, [
      deployment(1, 'Core', 'Active', 'acme-iss-demo-core'),
      deployment(1, 'Telemetry', 'Active', 'acme-iss-demo-telemetry'),
    ]);
    await asAsker(() => createProjectResolverWithReason(withTelemetry.deps)());
    expect(withTelemetry.acquire).toHaveBeenCalledWith(
      USER,
      { core: 'acme-iss-demo-core', telemetry: 'acme-iss-demo-telemetry' },
      'tok',
    );
  });

  it("opens the project's Active simulator and connector from module_deployment, never another project's", async () => {
    const { deps, acquire } = setup({ route: '/project/1/simulator' });
    deploy(deps, [
      deployment(1, 'Simulator', 'Active', 'acme-iss-demo-simulator'),
      deployment(1, 'Connector', 'Failed', 'acme-iss-demo-connector'),
      deployment(2, 'Connector', 'Active', 'acme-other-connector'),
    ]);
    await asAsker(() => createProjectResolverWithReason(deps)());
    expect(acquire).toHaveBeenCalledWith(USER, { core: 'acme-iss-demo-core', simulator: 'acme-iss-demo-simulator' }, 'tok');
  });

  it('on an org page: says which page, and to navigate in this turn', async () => {
    vi.useFakeTimers();
    const { deps } = setup({ route: '/org/services' });
    const out = asAsker(() => createProjectResolverWithReason(deps)());
    await vi.advanceTimersByTimeAsync(3_500);
    const reason = await out;
    expect(reason).toContain('not on a project page (your page is /org/services)');
    expect(reason).toContain('same turn');
  });

  it('no shared session (no focus row visible): a clear reason after the short wait, no hang', async () => {
    vi.useFakeTimers();
    const { deps } = setup({});
    const out = asAsker(() => createProjectResolverWithReason(deps)());
    await vi.advanceTimersByTimeAsync(3_500);
    expect(await out).toContain('cannot see which page you have open');
  });

  it('a project it cannot name', async () => {
    const { deps } = setup({ route: '/project/9/twins' });
    expect(await asAsker(() => createProjectResolverWithReason(deps)())).toContain('project 9 from your page');
  });

  it('asks the relay twice: a late first answer still resolves', async () => {
    getCallerToken.mockResolvedValueOnce(null);
    const { deps } = setup({ route: '/project/1/twins' });
    const out = await asAsker(() => createProjectResolverWithReason(deps)());
    expect(typeof out).not.toBe('string');
    expect(getCallerToken).toHaveBeenCalledTimes(2);
  });

  it('no relay answer twice: says the browser did not answer, distinct from a connection failure', async () => {
    getCallerToken.mockResolvedValue(null);
    const { deps } = setup({ route: '/project/1/twins' });
    expect(await asAsker(() => createProjectResolverWithReason(deps)())).toContain('browser did not answer');

    getCallerToken.mockResolvedValue('tok');
    const failing = setup({
      route: '/project/1/twins',
      acquire: async () => {
        throw new Error('connect refused');
      },
    });
    expect(await asAsker(() => createProjectResolverWithReason(failing.deps)())).toContain(
      'connecting to project iss-demo as you failed (connect refused)',
    );
  });

  it('a step that throws (a missing org view behind the name lookup) is a reason, never a throw', async () => {
    const { deps } = setup({ route: '/project/1/twins' });
    deps.resolveProjectName = () => {
      throw new Error('service_projects is not subscribed');
    };
    expect(await asAsker(() => createProjectResolverWithReason(deps)())).toContain(
      'reading your project failed (service_projects is not subscribed)',
    );
  });

  it('no asking user', async () => {
    const { deps } = setup({ route: '/project/1/twins' });
    expect(await createProjectResolverWithReason(deps)()).toContain('no asking user');
  });
});

describe('createProjectResolver (null API)', () => {
  it('null on a miss, the CallerProject on a hit', async () => {
    const miss = setup({ route: '/project/9/twins' });
    expect(await asAsker(() => createProjectResolver(miss.deps)())).toBeNull();
    const hit = setup({ route: '/project/1/twins' });
    expect(await asAsker(() => createProjectResolver(hit.deps)())).toEqual({
      connections: callerConns,
      project: 'iss-demo',
      projectId: '1',
    });
  });
});

describe('every set of deployed modules opens through a real pool', () => {
  // The resolver names `core` and the optional modules of projectModuleNames()
  // that have an Active module_deployment row. A database it names that does
  // not exist fails the whole connect, so a project with any set of modules
  // must name exactly that set. The optional modules come from the naming
  // helper, so a new module joins these cases with no edit here.
  const NAMES = projectModuleNames('acme', 'iss-demo');
  const OPTIONAL = Object.keys(NAMES).filter((m) => m !== 'core') as (keyof typeof NAMES)[];
  const SUBSETS = OPTIONAL.reduce<string[][]>((all, m) => all.flatMap((s) => [s, [...s, m]]), [[]]);
  // The module_deployment tag of a module: `telemetry` → `Telemetry`.
  const tag = (m: string) => m[0].toUpperCase() + m.slice(1);
  /** Absent: no row, or a row in each status that is not Active. */
  const UNDEPLOYED = ['no row', 'Pending', 'Deploying', 'Failed', 'Suspended'];
  const POOLS: Record<string, Omit<ProjectPoolOptions, 'stdbUri'>> = {
    'the default pool': {},
    // A copy of Turbot's write pool (agents knowledge-agent.ts startImportMapping):
    // agent-sdk cannot import agents.
    "Turbot's write pool": {
      coreTables: ['edit_journal'],
      telemetryTables: ['edit_journal'],
      simulatorTables: ['edit_journal'],
      connectorTables: ['edit_journal'],
    },
  };

  /**
   * A manager that, like the server, fails the connect when any database its
   * config names does not exist. It finds the names by key (`stdb*Module`), so
   * a module the pool learns to open is seen with no edit here.
   */
  const strictManager =
    (existing: string[], dialled: string[]) =>
    (config: SdkConfig): ManagerLike => {
      const named = Object.entries(config)
        .filter(([k, v]) => /^stdb\w+Module$/.test(k) && typeof v === 'string' && v !== '')
        .map(([, v]) => v as string);
      const connections = { core: { db: {} } } as unknown as SpacetimeConnections;
      return {
        async connect() {
          dialled.push(...named);
          const absent = named.find((n) => !existing.includes(n));
          if (absent) throw new Error(`database ${absent} does not exist`);
          return connections;
        },
        getConnections: () => connections,
        updateToken: async () => {},
        switchModules: async () => {
          throw new Error('one acquire per pool: no switch expected');
        },
        disconnect: () => {},
      };
    };

  const cases = Object.keys(POOLS).flatMap((pool) =>
    UNDEPLOYED.flatMap((undeployed) => SUBSETS.map((deployed) => ({ pool, undeployed, deployed }))),
  );

  it.each(cases)('$pool, deployed $deployed, the rest $undeployed', async ({ pool, undeployed, deployed }) => {
    const existing = [NAMES.core, ...deployed.map((m) => NAMES[m as keyof typeof NAMES])];
    // A pool with a `coreTables` list opens only the modules it names a `*Tables` list for.
    const opts = POOLS[pool] as Record<string, unknown>;
    const opens = (m: string) => (opts.coreTables ?? 'all') === 'all' || opts[`${m}Tables`] !== undefined;
    const expected = [NAMES.core, ...deployed.filter(opens).map((m) => NAMES[m as keyof typeof NAMES])];
    const dialled: string[] = [];
    const realPool = new ProjectConnectionPool({
      stdbUri: 'wss://t',
      ...POOLS[pool],
      managerFactory: strictManager(existing, dialled),
    });
    const { deps } = setup({ route: '/project/1/twins', pool: realPool });
    deploy(deps, [
      deployment(1, 'Core', 'Active', NAMES.core),
      ...OPTIONAL.flatMap((m) =>
        deployed.includes(m)
          ? [deployment(1, tag(m), 'Active', NAMES[m])]
          : undeployed === 'no row'
            ? []
            : [deployment(1, tag(m), undeployed, NAMES[m])],
      ),
      // Another project has every module: none of them is this project's.
      ...OPTIONAL.map((m) => deployment(2, tag(m), 'Active', `acme-other-${m}`)),
    ]);

    const out = await asAsker(() => createProjectResolverWithReason(deps)());
    realPool.stop();
    expect(typeof out === 'string' ? out : 'connections').toBe('connections');
    expect([...dialled].sort()).toEqual([...expected].sort());
  });
});
