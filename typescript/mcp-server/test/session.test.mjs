/**
 * session.ts — how the MCP session binds to, follows and switches login
 * profiles — against a recording fake connection manager, a fake WorkOS and a
 * throwaway HOME. The invariant under test: no database is ever dialed with a
 * token from another profile's platform account, and a failed switch changes
 * nothing.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { homeEnv, tempHome } from './temp-home.mjs';
import { execFile, spawn } from 'node:child_process';
import { fakeWorkOS, jwt, claims } from './fake-workos.mjs';

tempHome('tt-session-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI', 'STDB_CORE_MODULE', 'STDB_TELEMETRY_MODULE'])
  delete process.env[k];
const auth = await import('../src/auth.ts');
const { createSession } = await import('../src/session.ts');
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
const { executeTemporalSql } = await import('@turbotwin/sdk');

const fake = await fakeWorkOS();
afterAll(() => {
  auth.stopProactiveTokenRefresh();
  return fake.close();
});

const now = () => Math.floor(Date.now() / 1000);
// user -> the platform account whose databases that user's tokens may reach
const ACCOUNT = { user_a: 'one', user_b: 'two', user_c: 'three' };
const token = (sub, org, exp = now() + 900) => jwt({ iat: exp - 900, exp, sub, org_id: org });
const profile = (sub, org, account, rt) => ({
  access_token: token(sub, org),
  refresh_token: fake.issue(rt, org),
  expires_at: now() + 900,
  token_type: 'Bearer',
  api_base: fake.origin,
  client_id: `client_${account}`,
  created_at: now(),
  server_url: 'https://cluster.example',
  platform_db: `${account}-platform`,
});

// Fake ConnectionManager with the SDK's semantics: switchModules keeps a connected module whose db is unchanged,
// and every (re)dial uses the manager's CURRENT token. Records each dial and the token each socket holds.
const dials = [];
const sockets = new Map(); // db -> token its socket was opened with
const names = { core: '', telemetry: '', memory: '', multiplayer: '' };
const mc = { stdbUri: 'wss://placeholder', stdbToken: '' };
const dial = (db) => {
  sockets.set(db, mc.stdbToken);
  dials.push({ db, token: mc.stdbToken });
};
const cm = {
  getConfig: () => mc,
  getModuleNames: () => ({ ...names }),
  getConnections: () => ({}),
  async switchModules(map) {
    for (const [m, db] of Object.entries(map)) {
      if (names[m] === db && sockets.has(db)) continue;
      if (names[m]) sockets.delete(names[m]);
      names[m] = db;
      if (db) dial(db);
    }
  },
  async updateToken(t) {
    mc.stdbToken = t;
    for (const db of sockets.keys()) dial(db);
  },
};
/** A WS drop: every socket re-dials with whatever token the manager holds now. */
const wsDrop = () => {
  for (const db of sockets.keys()) dial(db);
};
const ctx = {
  connectionManager: cm,
  config: { stdbToken: '' },
  tableRegistry: { setConnections() {} },
  connections: {},
  orgInfo: null,
  platformDb: '',
  serverUri: '',
  presenceId: null,
};
// Every token an org lookup was handed, in order.
const lookups = [];
const resolveSdkConfig = async (tok, serverUri, platformDb) => {
  lookups.push(tok);
  const { org_id: org } = claims(tok);
  if (org === 'org_unprovisioned') throw new Error(`Could not resolve org info for org_id: ${org}`);
  const acct = platformDb.replace(/-platform$/, '');
  return {
    config: {
      stdbUri: serverUri,
      stdbToken: tok,
      stdbCoreModule: '',
      stdbTelemetryModule: '',
      stdbMemoryModule: `${acct}-agents`,
      stdbMultiplayerModule: `${acct}-mp`,
      stdbOrgModule: `${acct}-${org}-org`,
      stdbBugReportModule: `${acct}-bug-report`,
      // a database both logins name (an env override does this): it must be re-dialed as the new login too
      stdbLauncherModule: 'shared-launcher',
    },
    orgInfo: { orgId: org, orgName: `${acct}-${org}` },
  };
};
const quiet = { info() {}, warn() {}, error() {} };
const session = createSession(ctx, { envToken: false, resolveSdkConfig, onConnected() {}, logger: quiet });
ctx.serialize = session.serialize;
ctx.resync = session.resync;

/** Every dial so far used a token of the platform account that owns the database, and every open socket holds
 *  the session's own token (one identity per session, even after a WS drop). */
function assertNoCrossAccountDial() {
  for (const [db, tok] of sockets) assert.equal(tok, ctx.config.stdbToken, `${db} still holds another login's token`);
  wsDrop();
  for (const d of dials) {
    if (d.db.startsWith('shared-')) continue;
    const acct = ACCOUNT[claims(d.token).sub];
    assert.ok(d.db.startsWith(`${acct}-`), `${d.db} was dialed with a token of '${acct}'`);
  }
}
const live = () => new Set(Object.values(names).filter((db) => db && !db.startsWith('shared-')));

await auth.updateStore((s) => {
  s.profiles.a = profile('user_a', 'org_1', 'one', 'rt-a0');
  s.profiles.b = profile('user_b', 'org_unprovisioned', 'two', 'rt-b0');
  s.active = 'a';
});

test('(s1) the first sync binds the active profile and dials only its account', async () => {
  assert.equal(await session.resync(), undefined);
  assert.equal(ctx.profile, 'a');
  assert.equal(ctx.authError, undefined);
  assert.deepEqual([...live()].sort(), ['one-agents', 'one-bug-report', 'one-mp', 'one-org_1-org']);
  assertNoCrossAccountDial();
});

test('(s2) a switch that fails before moving changes nothing (atomic rollback)', async () => {
  const before = { token: ctx.config.stdbToken, manager: mc.stdbToken, dials: dials.length, dbs: [...live()] };
  const failed = await ctx.resync('b');
  assert.match(failed, /Could not resolve org info/);
  assert.equal(ctx.profile, 'a');
  assert.equal(ctx.config.stdbToken, before.token);
  assert.equal(mc.stdbToken, before.manager, "the other profile's token never reached the manager");
  assert.equal(dials.length, before.dials);
  assert.deepEqual([...live()], before.dbs);
  assert.equal(ctx.authError, undefined, 'the session still works on its own profile');
  assertNoCrossAccountDial();
});

test('(s3) a successful switch re-dials every database, the shared ones too, with the new token only', async () => {
  // query_temporal's scoped /sql token, minted as the old login: the SDK caches it per db + scope, not per login
  let mints = 0;
  ctx.config.getScopedToken = async () => {
    mints++;
    return jwt({ exp: now() + 900 });
  };
  const sql = () => executeTemporalSql({ ...ctx.config, stdbUri: fake.origin }, 'shared-launcher', 'SELECT 1');
  await sql();
  await sql();
  assert.equal(mints, 1);
  await auth.updateStore((s) => {
    s.profiles.b.access_token = token('user_b', 'org_2');
  });
  assert.equal(await ctx.resync('b'), undefined);
  assert.equal(ctx.profile, 'b');
  assert.equal(ctx.platformDb, 'two-platform');
  assert.deepEqual([...live()].sort(), ['two-agents', 'two-bug-report', 'two-mp', 'two-org_2-org']);
  await sql();
  assert.equal(mints, 2, "the new login mints its own scoped token instead of reading with the old login's");
  assertNoCrossAccountDial();
});

test('(s4) another session re-logging the bound profile into another account never moves this one', async () => {
  const kept = ctx.config.stdbToken;
  const n = dials.length;
  await auth.updateStore((s) => {
    s.profiles.b = profile('user_c', 'org_3', 'three', 'rt-c0');
  });
  const failed = await session.resync(); // what the profiles.json watcher runs
  assert.match(failed, /logged in again/);
  assert.equal(ctx.authError, failed);
  assert.equal(ctx.config.stdbToken, kept);
  assert.equal(mc.stdbToken, kept);
  assert.equal(dials.length, n, 'nothing was re-dialed');
  // only an explicit re-bind follows it
  assert.equal(await ctx.resync('b'), undefined);
  assert.deepEqual([...live()].sort(), ['three-agents', 'three-bug-report', 'three-mp', 'three-org_3-org']);
  assert.equal(ctx.authError, undefined);
  assertNoCrossAccountDial();
});

test('(s5) an org switch on the bound profile by another session fails closed; a re-bind adopts it', async () => {
  fake.state.sub = 'user_c';
  assert.ok((await auth.refreshProfile('b', 'org_4')).ok); // another session's switch_org / tt-login --org
  assert.match(await session.resync(), /switched to org org_4 by another session/);
  assert.equal(claims(ctx.config.stdbToken).org_id, 'org_3');
  assert.equal(await ctx.resync('b'), undefined); // what /tt-login does after a login
  assert.equal(ctx.orgInfo.orgId, 'org_4');
  assert.ok(live().has('three-org_4-org'));
  assertNoCrossAccountDial();
});

test('(s6) a tool call after a suspend refreshes the expired token before running', async () => {
  // the laptop slept through the refresh timer: the live token and the stored one are both expired
  const expired = token('user_c', 'org_4', now() - 60);
  await auth.updateStore((s) => {
    Object.assign(s.profiles.b, { access_token: expired, expires_at: now() - 60 });
  });
  ctx.config.stdbToken = expired;
  mc.stdbToken = expired;
  fake.state.calls = 0;
  const blocked = await session.beforeTool();
  assert.equal(blocked, undefined);
  assert.equal(fake.state.calls, 1);
  assert.ok(claims(ctx.config.stdbToken).exp > now() + 600, 'fresh token in the session');
  assert.equal(mc.stdbToken, ctx.config.stdbToken);
  assert.ok(fake.isLive(auth.readStore().profiles.b.refresh_token));
  assertNoCrossAccountDial();
});

test('(s6b) a move to a profile whose token is in its last 150 s refreshes it first; a fresh one is not refreshed', async () => {
  // Locally still valid (60 s left, past the 30 s buffer), but this session never refreshes a profile it is
  // not bound to. Without the refresh the org lookup gets this token as it is, the platform can refuse it,
  // and the account switch fails.
  const late = token('user_c', 'org_5', now() + 60);
  await auth.updateStore((s) => {
    s.profiles.late = { ...profile('user_c', 'org_5', 'three', 'rt-late'), access_token: late, expires_at: now() + 60 };
  });
  fake.state.calls = 0;
  assert.equal(await session.resync('late'), undefined);
  assert.equal(fake.state.calls, 1, 'the move refreshed the token');
  assert.notEqual(lookups.at(-1), late, 'the org lookup got the token about to expire');
  assert.ok(claims(lookups.at(-1)).exp > now() + 600);
  assert.equal(ctx.profile, 'late');
  assertNoCrossAccountDial();

  // Back to b, whose token has minutes left: no refresh.
  fake.state.calls = 0;
  assert.equal(await session.resync('b'), undefined);
  assert.equal(fake.state.calls, 0);
  assert.equal(ctx.profile, 'b');
  assertNoCrossAccountDial();
});

test('(s7) with no login the gate answers with the login hint', async () => {
  await auth.updateStore((s) => {
    delete s.profiles.b;
  });
  ctx.config.stdbToken = token('user_c', 'org_4', now() - 60);
  assert.match(await session.beforeTool(), /needs a login for profile 'b'.*login\.ts b --url/);
});

test('(s8) switch_org on an STDB_TOKEN server never touches a login profile', async () => {
  // what index.ts builds on STDB_TOKEN: no bound profile (the active one is 'a')
  const switchOrg = createConnectionTools({ ...ctx, profile: undefined, serverUri: fake.origin }).find((t) => t.name === 'switch_org');
  const before = readFileSync(auth.profilesPath(), 'utf8');
  const realFetch = globalThis.fetch;
  let calls = 0;
  globalThis.fetch = (...a) => {
    calls++;
    return realFetch(...a);
  };
  process.env.STDB_TOKEN = token('user_svc', 'org_1');
  try {
    assert.match((await switchOrg.handler({ orgId: 'org_2' })).content[0].text, /needs a login profile/);
  } finally {
    delete process.env.STDB_TOKEN;
    globalThis.fetch = realFetch;
  }
  assert.equal(calls, 0, 'no HTTP call: neither WorkOS nor the STDB_TOKEN server');
  assert.equal(readFileSync(auth.profilesPath(), 'utf8'), before, 'profiles.json unchanged');
});

test('(s9) an STDB_TOKEN without STDB_URI fails with a clear reason and dials nothing', async () => {
  const n = dials.length;
  const c = { ...ctx, config: { stdbToken: '' }, authError: undefined, profile: undefined };
  const s = createSession(c, { envToken: true, resolveSdkConfig, onConnected() {}, logger: quiet });
  process.env.STDB_TOKEN = token('user_svc', 'org_1');
  try {
    const failed = await s.resync();
    assert.equal(failed, "STDB_TOKEN needs STDB_URI (your instance's server, wss://...)");
    assert.equal(c.authError, failed);
  } finally {
    delete process.env.STDB_TOKEN;
  }
  assert.equal(dials.length, n);
});

test('(s10) no store and no env: the gate answers with the /tt-login --url hint and makes no HTTP call', async () => {
  const code = `
    let calls = 0;
    globalThis.fetch = () => { calls++; throw new Error('no network expected'); };
    const { createSession } = await import(${JSON.stringify(new URL('../src/session.ts', import.meta.url).href)});
    const cm = { getConfig: () => ({}), getModuleNames: () => ({}), getConnections: () => ({}), async switchModules() {}, async updateToken() {} };
    const ctx = { connectionManager: cm, config: { stdbToken: '' }, tableRegistry: { setConnections() {} } };
    const s = createSession(ctx, { envToken: false, resolveSdkConfig: async () => { throw new Error('dialed'); }, onConnected() {}, logger: { info() {}, warn() {}, error() {} } });
    console.log(JSON.stringify({ gate: await s.beforeTool(), calls }));`;
  const env = { ...process.env, ...homeEnv(mkdtempSync(join(tmpdir(), 'tt-nologin-'))) };
  for (const k of ['STDB_URI', 'WORKOS_CLIENT_ID', 'STDB_TOKEN', 'TT_PROFILE']) delete env[k];
  const out = await new Promise((resolve, reject) =>
    execFile(
      process.execPath,
      ['--import', 'tsx', '--input-type=module', '-e', code],
      { cwd: new URL('..', import.meta.url).pathname, env },
      (err, stdout, stderr) => (err ? reject(new Error(stderr)) : resolve(stdout.trim().split('\n').pop())),
    ),
  );
  const { gate, calls } = JSON.parse(out);
  assert.equal(gate, 'TurboTwin has no login yet. Ask the user to run: in mcp-server/ of a TurboTwin checkout: npx tsx src/login.ts --url <your instance URL>');
  assert.equal(calls, 0);
});

async function serviceStatus(modules) {
  // The real index.ts over stdio. A token with no org_id, and a server where a platform lookup cannot succeed.
  const env = {
    ...process.env,
    STDB_TOKEN: jwt({ sub: 'svc_1', exp: now() + 3600 }),
    STDB_URI: 'ws://127.0.0.1:9',
    ...modules,
  };
  for (const k of ['TT_PROFILE', 'STDB_PLATFORM_MODULE', 'STDB_CORE_MODULE', 'STDB_TELEMETRY_MODULE', 'STDB_ORG', 'STDB_PROJECT']) {
    if (!(k in modules)) delete env[k];
  }
  const srv = spawn(process.execPath, ['--import', 'tsx', new URL('../src/index.ts', import.meta.url).pathname], { env, stdio: ['pipe', 'pipe', 'ignore'] });
  const waiting = new Map();
  let buf = '';
  let id = 0;
  srv.stdout.on('data', (d) => {
    buf += d;
    for (let i; (i = buf.indexOf('\n')) >= 0; buf = buf.slice(i + 1)) {
      const m = JSON.parse(buf.slice(0, i));
      waiting.get(m.id)?.(m);
    }
  });
  const rpc = (method, params) =>
    new Promise((resolve) => {
      waiting.set(++id, resolve);
      srv.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', id, method, params })}\n`);
    });
  const call = async (name) => (await rpc('tools/call', { name, arguments: {} })).result.content[0].text;
  try {
    await rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '0' } });
    srv.stdin.write(`${JSON.stringify({ jsonrpc: '2.0', method: 'notifications/initialized' })}\n`);
    await call('list_projects'); // a gated tool: answers once the connect chain has settled
    const st = JSON.parse(await call('get_connection_status'));
    assert.equal(st.auth, 'ok');
    return st;
  } finally {
    srv.kill();
  }
}

test('(s11) STDB_TOKEN with the Admin > Services .env block: STDB_ORG + STDB_PROJECT name the databases, no platform lookup', { timeout: 60_000 }, async () => {
  const st = await serviceStatus({ STDB_ORG: 'acme', STDB_PROJECT: 'Plant Demo' });
  const db = (m) => st.modules[m]?.database;
  // An optional project module opens only when the org lists it as deployed. This server is unreachable,
  // so the org's module_deployment rows never arrive: the project opens its core, and telemetry stays closed ('').
  assert.deepEqual(['core', 'telemetry', 'org', 'multiplayer', 'memory', 'asset'].map(db), [
    'acme-plant-demo-core',
    '',
    'acme-org',
    'acme-mp',
    'acme-agents',
    'acme-assets',
  ]);
});

test('explicit Core needs no telemetry database or org lookup', { timeout: 60_000 }, async () => {
  const st = await serviceStatus({ STDB_CORE_MODULE: 'custom-core' });
  assert.equal(st.modules.core.database, 'custom-core');
  assert.equal(st.modules.telemetry.database, '');
});
