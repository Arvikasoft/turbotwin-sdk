/**
 * What the MCP subscribes: the SDK's real ConnectionManager on the MCP's config, over a fake DbConnection that
 * records every subscribe. After connect only the standing set exists (the org's
 * module_deployment and the user's own presence row); opening a project adds none.
 * (The plugin UI's polls: table-tools-on-demand.test.mjs.)
 *
 * Run: npm test
 */
import { afterAll, beforeAll, test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { tempHome } from './temp-home.mjs';
import { hexId } from './fake-conn.mjs';

tempHome('tt-standing-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN']) delete process.env[k];
const { ConnectionManager, onDemandTables } = await import('@turbotwin/sdk');
const { mcpSdkConfig, createConnectionTools, openProject } = await import('../src/tools/connection-tools.ts');

// checkSchemaDrift fetches /schema in the background: no network here.
let fetchSpy;
beforeAll(() => {
  fetchSpy = vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('no network in this test'));
});
afterAll(() => fetchSpy.mockRestore());

const quiet = { info() {}, warn() {}, error() {} };
const PROJECT_ID = 3n;
const MODULE_DEPLOYMENT = [
  { projectId: PROJECT_ID, moduleType: { tag: 'Core' }, status: { tag: 'Active' }, databaseName: 'acme-plant-core' },
  { projectId: PROJECT_ID, moduleType: { tag: 'Telemetry' }, status: { tag: 'Active' }, databaseName: 'acme-plant-telemetry' },
  { projectId: PROJECT_ID, moduleType: { tag: 'Simulator' }, status: { tag: 'Active' }, databaseName: 'acme-plant-simulator' },
];
const REDUCER_ONLY = ['core', 'telemetry', 'simulator', 'memory', 'asset', 'bugReport'];

/** A manager on the MCP's config whose every module dials the fake: `subscribes` records each query by database. */
function manager() {
  const subscribes = [];
  class FakeDbConnection {
    static builder() {
      let db = '';
      let onConnect = () => {};
      const b = {
        withUri: () => b,
        withDatabaseName: (name) => ((db = name), b),
        withToken: () => b,
        withTokenProvider: () => b,
        onConnect: (cb) => ((onConnect = cb), b),
        onConnectError: () => b,
        onDisconnect: () => b,
        build() {
          const conn = {
            db: { module_deployment: { iter: () => (db.endsWith('-org') ? MODULE_DEPLOYMENT : [])[Symbol.iterator]() } },
            subscriptionBuilder() {
              let applied = () => {};
              const s = {
                onApplied: (cb) => ((applied = cb), s),
                onError: () => s,
                subscribe(qs) {
                  for (const q of qs) subscribes.push(`${db}: ${q}`);
                  queueMicrotask(applied);
                },
              };
              return s;
            },
            disconnect() {},
            isDisconnectRequested: false,
          };
          queueMicrotask(() => onConnect(conn, hexId('0xme'), 't'));
          return conn;
        },
      };
      return b;
    }
  }
  // index.ts's own config, so a list it stops passing fails here.
  const cm = new ConnectionManager({ ...mcpSdkConfig('wss://fake.test'), stdbToken: 't' }, quiet);
  // The generated classes dial a real server: every module, builtin or registered later, gets the fake instead.
  for (const c of cm.moduleConfigs) c.DbConnectionClass = FakeDbConnection;
  const load = cm.loadOptionalModuleBindings.bind(cm);
  cm.loadOptionalModuleBindings = async (...a) => {
    const cfg = await load(...a);
    return cfg && { ...cfg, DbConnectionClass: FakeDbConnection };
  };
  return { cm, subscribes };
}

test('after connect only the standing set is subscribed, opening a project adds none, and get_connection_status shows it', async () => {
  const { cm, subscribes } = manager();
  const connections = await cm.connect();
  // The org's databases, as session.ts sync() switches them in.
  await cm.switchModules({ org: 'acme-org', multiplayer: 'acme-mp', memory: 'acme-agents', asset: 'acme-assets', bugReport: 'house-bug-report' });
  assert.deepEqual(subscribes.sort(), ['acme-mp: SELECT * FROM presence_state WHERE user_identity = :sender', 'acme-org: SELECT * FROM module_deployment']);

  const ctx = { connections, connectionManager: cm, config: { stdbToken: 't' }, orgInfo: { orgId: 'org_1', orgName: 'acme' } };
  const opened = await openProject(ctx, 'plant');
  assert.deepEqual(opened, { core: 'acme-plant-core', telemetry: 'acme-plant-telemetry', simulator: 'acme-plant-simulator' });
  assert.equal(subscribes.length, 2, `a project open subscribed: ${subscribes.slice(2).join(', ')}`);
  // A reducer-only module is connected at once, with no subscription error: the UI's gate holds.
  const status = cm.getStatus();
  for (const m of REDUCER_ONLY) {
    assert.equal(status[m].isConnected, true, m);
    assert.equal(status[m].subscriptionError, undefined, m);
  }

  ctx.onDemand = onDemandTables((m) => ctx.connections[m]);
  const tool = createConnectionTools(ctx).find((t) => t.name === 'get_connection_status');
  const shown = JSON.parse((await tool.handler({})).content[0].text);
  assert.deepEqual(shown.modules.org.standing, ['SELECT * FROM module_deployment']);
  assert.deepEqual(shown.modules.multiplayer.standing, ['SELECT * FROM presence_state WHERE user_identity = :sender']);
  for (const m of REDUCER_ONLY) assert.deepEqual(shown.modules[m].standing, [], m);
  assert.equal(shown.onDemand, undefined);
});

test('an org switch and a reconnect subscribe the standing set again, and nothing more', async () => {
  const { cm, subscribes } = manager();
  await cm.connect();
  await cm.switchModules({ org: 'acme-org', multiplayer: 'acme-mp' });
  subscribes.length = 0;
  await cm.switchModules({ org: 'beta-org', multiplayer: 'beta-mp' });
  assert.equal(await cm.manualReconnect('multiplayer'), true);
  assert.deepEqual(subscribes.sort(), [
    'beta-mp: SELECT * FROM presence_state WHERE user_identity = :sender',
    'beta-mp: SELECT * FROM presence_state WHERE user_identity = :sender',
    'beta-org: SELECT * FROM module_deployment',
  ]);
});
