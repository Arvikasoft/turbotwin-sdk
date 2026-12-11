/**
 * switch_org moves EVERY org-scoped database to the new org: agent
 * memory (`{org}-agents`) included, so memory reads/writes never land in the
 * previous org's database. switch_project, and a connect that selects a
 * project, open only the project databases the org lists as deployed.
 * Fake WorkOS for the token refresh, a stubbed platform get_org_info, and a
 * recording connection manager.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { tempHome } from './temp-home.mjs';
import { fakeWorkOS, jwt } from './fake-workos.mjs';

tempHome('tt-switch-org-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI']) delete process.env[k];
const auth = await import('../src/auth.ts');
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
const { findOrg } = await import('../src/tools/operator-tools.ts');
const { resolveModuleNames } = await import('../src/org-resolver.ts');
const { createSession } = await import('../src/session.ts');
const { projectModuleNames } = await import('@turbotwin/sdk');

const fake = await fakeWorkOS();
fake.state.latencyMs = 0;
afterAll(() => {
  auth.stopProactiveTokenRefresh();
  return fake.close();
});

const PLATFORM = 'house-platform';
// org id -> its platform get_org_info row; the platform-admin org's db name is the platform db itself.
// org_c is a restored/grandfathered org: its registered db name deviates from `${org_name}-org`, and
// its org_name is not what the MCP's display-name slugger would produce.
const ORG_INFO = {
  org_a: { stdb_database_name: 'a-org' },
  org_b: { stdb_database_name: 'b-org' },
  org_admin: { stdb_database_name: PLATFORM },
  org_c: { org_name: 'acme_co', stdb_database_name: 'acme-legacy-org' },
};
const realFetch = globalThis.fetch;
globalThis.fetch = async (url, init) => {
  if (String(url).endsWith(`/v1/database/${PLATFORM}/call/get_org_info`)) {
    const [orgId] = JSON.parse(init.body);
    return ORG_INFO[orgId] ? new Response(JSON.stringify(ORG_INFO[orgId]), { status: 200 }) : new Response('no such org', { status: 404 });
  }
  return realFetch(url, init);
};
afterAll(() => {
  globalThis.fetch = realFetch;
});

const now = () => Math.floor(Date.now() / 1000);
await auth.updateStore((s) => {
  s.profiles.a = {
    access_token: jwt({ iat: now(), exp: now() + 900, sub: 'user_1', org_id: 'org_a' }),
    refresh_token: fake.issue('rt-0', 'org_a'),
    expires_at: now() + 900,
    token_type: 'Bearer',
    api_base: fake.origin,
    client_id: 'client_x',
    created_at: now(),
    server_url: 'https://cluster.example',
    platform_db: PLATFORM,
  };
  s.active = 'a';
});

// Org A with a project selected: what startup / switch_project leave connected.
const names = {
  core: 'a-p-core',
  telemetry: 'a-p-telemetry',
  simulator: 'a-p-simulator',
  connector: 'a-p-connector',
  memory: 'a-agents',
  multiplayer: 'a-mp',
  org: 'a-org',
  asset: 'a-assets',
  bugReport: 'house-bug-report',
};
const mc = { stdbToken: '' };
const cm = {
  getConfig: () => mc,
  getModuleNames: () => ({ ...names }),
  getStatus: () => Object.fromEntries(Object.entries(names).map(([m, db]) => [m, { isConnected: !!db }])),
  async switchModules(map) {
    Object.assign(names, map);
  },
};
const ctx = {
  connectionManager: cm,
  config: { stdbToken: '' },
  connections: {},
  profile: 'a',
  serverUri: 'https://cluster.example',
  platformDb: PLATFORM,
  orgInfo: { orgId: 'org_a', orgName: 'a', projectName: 'p' },
  serialize: (fn) => fn(),
};
const tools = createConnectionTools(ctx);
const switchOrg = tools.find((t) => t.name === 'switch_org');
const switchProject = tools.find((t) => t.name === 'switch_project');

/** An org `module_deployment` row, as the generated bindings give it: module `telemetry` is moduleType `Telemetry`. */
const deployment = (projectId, module, status, databaseName) => ({
  projectId,
  moduleType: { tag: module[0].toUpperCase() + module.slice(1) },
  status: { tag: status },
  databaseName,
});
/** An org connection whose `module_deployment` holds these rows. */
const orgListing = (rows) => ({ db: { module_deployment: { iter: () => rows } } });

test('(o1) switch_org A -> B moves agent memory to B-agents with the other org-scoped modules', async () => {
  const out = JSON.parse((await switchOrg.handler({ orgId: 'org_b' })).content[0].text);
  assert.equal(out.success, true);
  assert.equal(names.memory, 'b-agents', 'memory still points at the previous org');
  assert.equal(ctx.config.stdbMemoryModule, 'b-agents', 'config-reading tools still aim at the previous org');
  assert.deepEqual([names.org, names.multiplayer, names.asset], ['b-org', 'b-mp', 'b-assets']);
  assert.deepEqual([names.core, names.telemetry, names.simulator, names.connector], ['', '', '', '']);
  for (const db of Object.values(names)) assert.ok(!db.startsWith('a-'), `${db} is still org A's`);
});

test('(o2) switch_org to the platform-admin org tears memory down with every per-org module', async () => {
  const out = JSON.parse((await switchOrg.handler({ orgId: 'org_admin' })).content[0].text);
  assert.equal(out.success, true);
  assert.equal(names.memory, '');
  assert.equal(ctx.config.stdbMemoryModule, '');
  assert.deepEqual([names.org, names.multiplayer, names.asset], ['', '', '']);
  assert.ok(!out.connectedModules.includes('memory'));
});

test('(o3) switch_project leaves agent memory to switch_org (no re-dial after the platform-admin teardown)', async () => {
  await switchProject.handler({ projectName: 'q' });
  assert.equal(names.memory, '', 'switch_project rebuilt a memory db for the platform-admin org');
});

test('(o4) switch_org and switch_project name from the platform org_name, the same names startup builds', async () => {
  // Startup and switch_project open a project through openProject, which names from
  // resolveModuleNames(orgName, project). A name from stdb_database_name ('acme-legacy-agents')
  // or from a re-slugged orgName ('acme-co-site-a-core') would put one org on three different prefixes.
  const out = JSON.parse((await switchOrg.handler({ orgId: 'org_c' })).content[0].text);
  assert.equal(out.success, true);
  assert.equal(ctx.orgInfo.orgName, 'acme_co');
  // The org lists every module of Site A as deployed, so switch_project opens all four.
  ctx.connections.org = orgListing(Object.entries(projectModuleNames('acme_co', 'site-a')).map(([m, db]) => deployment(3, m, 'Active', db)));
  await switchProject.handler({ projectName: 'Site A' });
  const { bugReport, ...got } = names;
  assert.deepEqual(got, resolveModuleNames(ctx.orgInfo.orgName, 'Site A'));
  assert.equal(names.memory, 'acme_co-agents');
  assert.equal(names.core, 'acme_co-site-a-core');
});

// switch_org's orgName lookup is findOrg over the operator registry (a live WS view, not faked here).
test('(o5) orgName resolves by the org slug only, never by a display name', () => {
  // Org a is displayed as "b"; org b is the slug asked for. Display names are not unique.
  const orgs = [
    { orgName: 'a', displayName: 'b', workosOrgId: 'org_a' },
    { orgName: 'b', displayName: 'Acme', workosOrgId: 'org_b' },
  ];
  assert.equal(findOrg(orgs, 'b')?.workosOrgId, 'org_b');
  assert.equal(findOrg(orgs, 'Acme'), undefined);
  assert.equal(findOrg(orgs, 'B'), undefined);
});

test('(o6) switch_org to a WorkOS org TurboTwin does not know puts the login profile back', async () => {
  // list_my_orgs lists every WorkOS membership, so picking an unprovisioned one is a normal path.
  assert.equal(JSON.parse((await switchOrg.handler({ orgId: 'org_a' })).content[0].text).success, true);
  const before = { ...names };
  const out = (await switchOrg.handler({ orgId: 'org_z' })).content[0].text;
  assert.match(out, /org_z is not a provisioned TurboTwin org/);
  assert.match(out, /back on org_a/);
  assert.equal(auth.decodeJwtOrgId(auth.loadCredentials('a').access_token), 'org_a', 'the login profile stayed on org_z');
  assert.equal(auth.readStore().profiles.a.org_name, 'a');
  assert.equal(ctx.orgInfo.orgId, 'org_a');
  assert.deepEqual(names, before, 'a failed switch moved the connections');
});

test('(o7) a refused switch and a dead login of a saved profile offer a login the model may start itself; a first login never', async () => {
  await auth.updateStore((s) => {
    const { refresh_token: _gone, ...rest } = s.profiles.a;
    s.profiles.n = rest; // saved, but its login is gone
  });
  const sw = createConnectionTools({ ...ctx, profile: 'n' }).find((t) => t.name === 'switch_org');
  const out = (await sw.handler({ orgId: 'org_b' })).content[0].text;
  // Not a Claude Code session (setup-home.mjs): the CLI alone, and the two flags that only the tt-auth skill named.
  assert.match(
    out,
    /^Failed to switch org \(no refresh token\)\. .*: npx tsx src\/login\.ts n --org org_b\. You may start it yourself \(Claude Code plugin: the tt-auth skill\): run the command with --device --no-activate /,
  );
  assert.doesNotMatch(out, /\/tt-login/);
  // An unsaved name needs an instance URL: only the user may name one.
  assert.equal(
    auth.loginHint('new'),
    "TurboTwin needs a login for profile 'new'. Ask the user to run: in mcp-server/ of a TurboTwin checkout: npx tsx src/login.ts new --url <your instance URL>",
  );
  // In a Claude Code session the plugin's command comes first, then the CLI for a session with no plugin.
  process.env.CLAUDE_CODE_SESSION_ID = 'login-hint-test';
  try {
    assert.match(
      auth.loginHint('n'),
      /^TurboTwin needs a login for profile 'n'\. Run: \/tt-login n \(without the Claude Code plugin: .*login\.ts n\)\. You may start it yourself .*Once, never in a loop\.$/,
    );
    assert.equal(
      auth.loginHint('new'),
      "TurboTwin needs a login for profile 'new'. Ask the user to run: /tt-login new --url <your instance URL> (without the Claude Code plugin: in mcp-server/ of a TurboTwin checkout: npx tsx src/login.ts new --url <your instance URL>)",
    );
  } finally {
    delete process.env.CLAUDE_CODE_SESSION_ID;
  }
});

test('(o8) a refused org or an unreachable WorkOS never offers a login; a malformed org id is refused before any refresh', async () => {
  await auth.updateStore((s) => {
    s.profiles.r = { ...s.profiles.n, refresh_token: 'rt-unknown-to-workos' }; // WorkOS answers 400 invalid_grant
  });
  const sw = createConnectionTools({ ...ctx, profile: 'r' }).find((t) => t.name === 'switch_org');
  const refused = (await sw.handler({ orgId: 'org_b' })).content[0].text;
  assert.match(refused, /^Failed to switch org \(HTTP 400 invalid_grant\)\. WorkOS refused org_b: .*Check list_my_orgs, or ask the user; do not start a login/);
  assert.doesNotMatch(refused, /tt-login/);
  assert.equal(auth.readStore().profiles.r.refresh_token, 'rt-unknown-to-workos', 'a refused org switch dropped the login');

  const calls = fake.state.calls;
  const bad = (await sw.handler({ orgId: 'org_1; touch /tmp/x' })).content[0].text;
  assert.equal(bad, 'switch_org needs a WorkOS org id (org_ and letters or digits). Use list_my_orgs.');
  assert.equal(fake.state.calls, calls, 'a malformed org id reached WorkOS');

  fake.state.mode = 'down';
  try {
    const down = (await sw.handler({ orgId: 'org_b' })).content[0].text;
    assert.match(down, /^Failed to switch org \(HTTP 503\)\. WorkOS could not be reached; retry switch_org in a minute\.$/);
  } finally {
    fake.state.mode = 'ok';
  }
}, 20_000);

// A project database is named only when the org lists it Active for the project: a new project has core
// only, and the server retries a database that does not exist for the rest of the session. The modules come from
// the SDK's naming, so a fifth project module joins these cases with no edit here.
const PROJECT = projectModuleNames('acme', 'site-a');
const OPTIONAL = Object.keys(PROJECT).filter((m) => m !== 'core');
const SUBSETS = OPTIONAL.reduce((all, m) => all.flatMap((s) => [s, [...s, m]]), [[]]);
/** A module the project does not have: no row, or a row in each status that is not Active. */
const UNDEPLOYED = ['no row', 'Pending', 'Deploying', 'Failed', 'Suspended'];
/** The org's rows: Site A (project 7) with the `deployed` modules Active and the rest `undeployed`, and another project with every module. */
const rowsOf = (deployed, undeployed) => [
  deployment(7, 'core', 'Active', PROJECT.core),
  ...OPTIONAL.flatMap((m) =>
    deployed.includes(m) ? [deployment(7, m, 'Active', PROJECT[m])] : undeployed === 'no row' ? [] : [deployment(7, m, undeployed, PROJECT[m])],
  ),
  ...Object.keys(PROJECT).map((m) => deployment(8, m, 'Active', `acme-other-${m}`)),
];
/** The databases Site A has, by module. */
const has = (deployed) => Object.fromEntries([['core', PROJECT.core], ...deployed.map((m) => [m, PROJECT[m]])]);
/**
 * A connection manager that, like the server, refuses a database that does not exist: each one it is asked to
 * open lands in `refused`. `open` starts with the modules a last project left open.
 */
function strictManager(existing, open = {}) {
  const refused = [];
  return {
    open,
    refused,
    getConfig: () => ({}),
    getModuleNames: () => ({ ...open }),
    getStatus: () => Object.fromEntries(Object.entries(open).map(([m, db]) => [m, { isConnected: !!db }])),
    async switchModules(map) {
      for (const [m, db] of Object.entries(map)) {
        if (db && !existing.includes(db)) refused.push(db);
        open[m] = db;
      }
    },
  };
}

/** switch_project to Site A in an org with these `module_deployment` rows, from a last project that left every module open. */
async function switchToSiteA(rows, existing) {
  const cm = strictManager(existing, projectModuleNames('acme', 'last'));
  const c = { connectionManager: cm, config: {}, connections: { org: orgListing(rows) }, orgInfo: { orgId: 'org_x', orgName: 'acme' } };
  const sw = createConnectionTools(c).find((t) => t.name === 'switch_project');
  const out = JSON.parse((await sw.handler({ projectName: 'Site A' })).content[0].text);
  return { cm, c, out };
}

test('(o9) switch_project opens and reports only the modules the project has deployed: core only, a full project, every set between', async () => {
  for (const undeployed of UNDEPLOYED) {
    for (const deployed of SUBSETS) {
      const label = `deployed [${deployed}], the rest: ${undeployed}`;
      const { cm, c, out } = await switchToSiteA(rowsOf(deployed, undeployed), Object.values(has(deployed)));
      assert.deepEqual(cm.refused, [], `${label}: switch_project named a database the project does not have`);
      assert.deepEqual(out.moduleNames, has(deployed), `${label}: the result lists other databases than the ones the project has`);
      for (const m of OPTIONAL) assert.equal(cm.open[m], has(deployed)[m] ?? '', `${label}: ${m} is not closed, or not the project's own`);
      assert.equal(c.config.stdbTelemetryModule, has(deployed).telemetry ?? '', `${label}: config-reading tools aim at another telemetry database`);
      assert.equal(c.orgInfo.projectName, 'Site A');
    }
  }
  // An org that lists no row of the project (databases published outside the org module, say) does not say which
  // databases the project has: switch_project opens its core alone.
  const otherProjectOnly = rowsOf([], 'no row').filter((r) => r.projectId !== 7);
  const { cm, out } = await switchToSiteA(otherProjectOnly, [PROJECT.core]);
  assert.deepEqual(cm.refused, [], 'a project the org does not list: switch_project named a database other than its core');
  assert.deepEqual(out.moduleNames, { core: PROJECT.core }, 'a project the org does not list: the result lists more than its core');
  for (const m of OPTIONAL) assert.equal(cm.open[m], '', `a project the org does not list: ${m} is not closed`);
});

test('(o10) a connect that selects a project (STDB_PROJECT, the saved project) opens only the modules the project has deployed, and names it once open', async () => {
  const quiet = { info() {}, warn() {}, error() {} };
  /** A session of profile a on a manager that refuses every database but the org's and `existing`; the org lists `rows`. */
  const connectTo = (existing, rows, logger = quiet) => {
    const cm = strictManager(['acme-org', ...existing]);
    const mc = { stdbUri: 'wss://placeholder', stdbToken: '' };
    const connections = { org: orgListing(rows) };
    Object.assign(cm, { getConfig: () => mc, getConnections: () => connections, async updateToken() {} });
    const c = { connectionManager: cm, config: { stdbToken: '' }, tableRegistry: { setConnections() {} }, connections: {}, orgInfo: null, profile: 'a' };
    // What index.ts resolveSdkConfig answers for a project: the org's databases, an orgInfo that names no project
    // yet, and the project to open once they are up.
    const resolveSdkConfig = async (tok, stdbUri) => ({
      config: {
        stdbUri,
        stdbToken: tok,
        stdbCoreModule: '',
        stdbTelemetryModule: '',
        stdbMemoryModule: '',
        stdbMultiplayerModule: '',
        stdbOrgModule: 'acme-org',
      },
      orgInfo: { orgId: 'org_a', orgName: 'acme' },
      project: 'Site A',
    });
    return { cm, c, session: createSession(c, { envToken: false, resolveSdkConfig, onConnected() {}, logger }) };
  };
  for (const deployed of [[], OPTIONAL]) {
    const label = `deployed [${deployed}]`;
    const { cm, c, session } = connectTo(Object.values(has(deployed)), rowsOf(deployed, 'no row'));
    assert.equal(await session.resync(), undefined, label);
    assert.deepEqual(cm.refused, [], `${label}: the connect named a database the project does not have`);
    assert.equal(cm.open.core, PROJECT.core, `${label}: the project's core is not open`);
    for (const m of OPTIONAL) assert.equal(cm.open[m], has(deployed)[m] ?? '', `${label}: ${m}`);
    assert.equal(c.config.stdbCoreModule, PROJECT.core, `${label}: config-reading tools do not see the project's core`);
    assert.equal(c.orgInfo.projectName, 'Site A', `${label}: the open project is not named`);
  }

  // A project that fails to open is logged and not named: the status tools must not report a project with no database
  // open. A token refresh does not name the profile's saved project in its place either.
  const warnings = [];
  const { cm, c, session } = connectTo([PROJECT.core], rowsOf([], 'no row'), { ...quiet, warn: (m) => warnings.push(m) });
  const switchModules = cm.switchModules;
  cm.switchModules = async (map) => {
    if (map.core) throw new Error('core refused');
    return switchModules(map);
  };
  assert.equal(await session.resync(), undefined, 'a project that failed to open failed the connect to the org');
  assert.match(warnings.join('\n'), /Project Site A not opened: core refused/);
  assert.equal(c.orgInfo.projectName, undefined, 'a project that failed to open is named');
  assert.equal(c.config.stdbCoreModule, '', 'config-reading tools aim at a core that did not open');
  const saved = auth.readStore().profiles.a;
  const { sub } = auth.decodeJwtClaims(saved.access_token);
  await auth.updateStore((s) => {
    const token = jwt({ iat: now(), exp: now() + 900, sub, org_id: 'org_a', n: 'o10' });
    s.profiles.a = { ...saved, access_token: token, expires_at: now() + 900, org_name: 'acme', project_name: 'Site A' };
  });
  try {
    assert.equal(await session.resync(), undefined, 'the token refresh failed');
    assert.equal(c.config.stdbToken, auth.loadCredentials('a').access_token, 'the session did not take the new token');
    assert.equal(c.orgInfo.projectName, undefined, "a token refresh named the profile's saved project, which is not open");
  } finally {
    await auth.updateStore((s) => {
      s.profiles.a = saved;
    });
  }
});
