import { describe, test, expect, vi, afterEach } from 'vite-plus/test';

/**
 * A new project has only its Core database, and its
 * telemetry database exists only once an org admin deploys it. A per-project
 * agent's config names `{org}-{project}-telemetry` anyway, and a connect that
 * names a database that does not exist fails as a whole, so the agent must
 * leave telemetry out to start on a Core-only project.
 */

// start() builds its own ConnectionManager. This one behaves like the real one
// where it matters here: connect() opens every named database and fails when one
// does not exist, an empty name opens nothing, switchModules opens one more on
// the same connections object, and the org's module_deployment rows are in the
// cache once connect() resolved.
const cm = vi.hoisted(() => ({
  existing: new Set<string>(),
  deployments: [] as unknown[],
  deploymentsCached: true,
  opened: [] as string[],
}));
vi.mock('@turbotwin/sdk', async (importOriginal) => ({
  ...(await importOriginal<typeof import('@turbotwin/sdk')>()),
  ConnectionManager: class {
    connections: Record<string, unknown> = {};
    constructor(private config: Record<string, string | undefined>) {}
    onReconnect() {}
    registerExternalModule() {}
    disconnect() {}
    open(key: string, db: string | undefined) {
      if (!db) return void (this.connections[key] = null);
      cm.opened.push(db);
      if (!cm.existing.has(db)) throw new Error(`database ${db} does not exist`);
      this.connections[key] = key === 'org' ? { db: { module_deployment: { iter: () => cm.deployments } } } : { db: {} };
    }
    async connect() {
      const named = { core: 'stdbCoreModule', telemetry: 'stdbTelemetryModule', org: 'stdbOrgModule' };
      const failures: unknown[] = [];
      for (const [key, field] of Object.entries(named)) {
        try {
          this.open(key, this.config[field]);
        } catch (e) {
          failures.push(e);
        }
      }
      if (failures.length) throw failures[0];
      return this.connections;
    }
    isTableCached(module: string, table: string) {
      return module === 'org' && table === 'module_deployment' && cm.deploymentsCached;
    }
    async switchModules(map: Record<string, string>) {
      for (const [key, db] of Object.entries(map)) {
        try {
          this.open(key, db);
        } catch {
          // The real one logs a failed switch and keeps retrying.
        }
      }
    }
  },
}));
vi.mock('../health-server.js', () => ({
  HealthServer: class {
    start() {}
    async stop() {}
  },
}));

import { AgentRunner } from '../agent-runner.js';

const CORE = 'acme-plant-core';
const TELEMETRY = 'acme-plant-telemetry';
const ORG = 'acme-org';

/** An org module `module_deployment` row of project 5. */
const row = (moduleType: string, databaseName: string, status = 'Active') => ({
  projectId: 5n,
  moduleType: { tag: moduleType },
  status: { tag: status },
  databaseName,
});

/** Start a per-project runner; resolves with the module names its agents were built with. */
async function startRunner() {
  const runner = new AgentRunner({
    stdbUri: 'ws://localhost:3000',
    stdbToken: 'test',
    serviceName: 'plant-agent',
    modules: { core: CORE, telemetry: TELEMETRY, org: ORG },
  } as never);
  const noop = () => {};
  (runner as unknown as { runtime: unknown }).runtime = {
    captureLogs: noop,
    startLogReporting: noop,
    startHeartbeat: noop,
    installCrashHandlers: noop,
  };
  let agentModules: Record<string, string | undefined> | undefined;
  let agentConnections: Record<string, unknown> | undefined;
  runner.register((connections, config) => {
    agentModules = { ...config.modules };
    agentConnections = connections as unknown as Record<string, unknown>;
    return {
      startEarly: async () => {},
      start: async () => {},
      stop: async () => {},
      getStatus: () => ({ name: 'plant-agent' }),
      useTelemetryValuesOnDemand: noop,
    } as never;
  });
  await runner.start();
  return { agentModules: agentModules!, agentConnections: agentConnections! };
}

describe('a per-project agent opens telemetry only when the project has it', () => {
  afterEach(() => {
    cm.opened = [];
    cm.deploymentsCached = true;
    process.removeAllListeners('SIGTERM');
    process.removeAllListeners('SIGINT');
  });

  test('a Core-only project: the agent starts, never names the telemetry database, and its agents get none', async () => {
    cm.existing = new Set([CORE, ORG]);
    cm.deployments = [row('Core', CORE)];

    const { agentModules, agentConnections } = await startRunner();

    expect(cm.opened).not.toContain(TELEMETRY);
    expect(agentModules.telemetry).toBe('');
    expect(agentConnections.telemetry).toBeFalsy();
  });

  test('a project whose telemetry is deployed: the agent opens it', async () => {
    cm.existing = new Set([CORE, TELEMETRY, ORG]);
    cm.deployments = [row('Core', CORE), row('Telemetry', TELEMETRY)];

    const { agentModules, agentConnections } = await startRunner();

    expect(cm.opened).toContain(TELEMETRY);
    expect(agentModules.telemetry).toBe(TELEMETRY);
    expect(agentConnections.telemetry).toBeTruthy();
  });

  test("another project's telemetry does not count", async () => {
    cm.existing = new Set([CORE, ORG, 'acme-mine-telemetry']);
    cm.deployments = [row('Core', CORE), { ...row('Telemetry', 'acme-mine-telemetry'), projectId: 6n }];

    const { agentModules } = await startRunner();

    expect(cm.opened).not.toContain(TELEMETRY);
    expect(agentModules.telemetry).toBe('');
  });

  test("when the org's deployment list is not known, the agent opens the configured telemetry", async () => {
    cm.existing = new Set([CORE, TELEMETRY, ORG]);
    cm.deployments = [];
    cm.deploymentsCached = false;

    const { agentModules, agentConnections } = await startRunner();

    expect(cm.opened).toContain(TELEMETRY);
    expect(agentModules.telemetry).toBe(TELEMETRY);
    expect(agentConnections.telemetry).toBeTruthy();
  });
});
