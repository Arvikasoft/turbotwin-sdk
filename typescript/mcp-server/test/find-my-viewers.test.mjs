/**
 * find_my_viewers finds the user's open clients on EVERY saved login profile: each
 * profile's query goes to that profile's own server and multiplayer database, bears
 * that profile's own token (so `:sender` is that login's identity), and a profile
 * that cannot answer reports why instead of failing the rest.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { homeEnv, tempHome } from './temp-home.mjs';
import { jwt } from './fake-workos.mjs';

tempHome('tt-find-viewers-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI']) delete process.env[k];
const auth = await import('../src/auth.ts');
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
afterAll(() => auth.stopProactiveTokenRefresh());

const now = () => Math.floor(Date.now() / 1000);
const login = (org, server, platformDb) => ({
  access_token: jwt({ iat: now(), exp: now() + 900, sub: `user-${org}`, org_id: org }),
  expires_at: now() + 900,
  token_type: 'Bearer',
  api_base: 'https://api.example',
  client_id: 'client_x',
  created_at: now(),
  server_url: server,
  platform_db: platformDb,
});
const HOUSE = 'https://house.example';
const OTHER = 'https://other.example';
await auth.updateStore((s) => {
  s.profiles.house = login('org_h', HOUSE, 'house-platform');
  s.profiles.other = login('org_s', OTHER, 'other-platform');
  s.profiles.admin = login('org_admin', HOUSE, 'house-platform');
  s.profiles.old = { ...login('org_o', HOUSE, 'house-platform'), server_url: undefined, platform_db: undefined };
  s.active = 'house';
});

const ORGS = {
  'house-platform': { org_h: { org_name: 'houseorg', stdb_database_name: 'houseorg-org' }, org_admin: { stdb_database_name: 'house-platform' } },
  'other-platform': { org_s: { org_name: 'otherorg', stdb_database_name: 'otherorg-org' } },
};
// The user's connected clients, per server + multiplayer db.
const VIEWERS = { [`${OTHER}|otherorg-mp`]: [[4097, { Webclient: [] }]], [`${HOUSE}|houseorg-mp`]: [] };
const sqlCalls = [];
const realFetch = globalThis.fetch;
globalThis.fetch = async (url, init) => {
  const u = new URL(String(url));
  const call = u.pathname.match(/^\/v1\/database\/([^/]+)\/call\/get_org_info$/);
  if (call) {
    const [orgId] = JSON.parse(init.body);
    return new Response(JSON.stringify(ORGS[call[1]]?.[orgId] ?? null), { status: ORGS[call[1]]?.[orgId] ? 200 : 404 });
  }
  const sql = u.pathname.match(/^\/v1\/database\/([^/]+)\/sql$/);
  if (sql) {
    sqlCalls.push({ origin: u.origin, db: sql[1], auth: init.headers.Authorization, body: init.body });
    const rows = VIEWERS[`${u.origin}|${sql[1]}`];
    if (!rows) return new Response('no such database', { status: 404 });
    return new Response(
      JSON.stringify([
        {
          schema: { elements: [{ name: { some: 'presence_id' } }, { name: { some: 'client_type' } }] },
          rows,
        },
      ]),
      { status: 200 },
    );
  }
  return realFetch(url, init);
};
afterAll(() => {
  globalThis.fetch = realFetch;
});

const ctx = { profile: 'house', config: { stdbToken: '' }, connections: {} };
const tool = createConnectionTools(ctx).find((t) => t.name === 'find_my_viewers');

test('finds the viewer on another instance through that login, and reports profiles that cannot answer', async () => {
  const res = JSON.parse((await tool.handler({})).content[0].text);
  assert.equal(res.current, 'house');
  const by = Object.fromEntries(res.profiles.map((p) => [p.profile, p]));

  assert.deepEqual(by.other, {
    profile: 'other',
    platformDb: 'other-platform',
    orgId: 'org_s',
    org: 'otherorg',
    viewers: [{ presenceId: '4097', clientType: 'Webclient' }],
  });
  assert.equal(by.admin.orgId, 'org_admin', "the WorkOS org id keys a dot on list_my_orgs' org");
  assert.deepEqual(by.house.viewers, []);
  assert.deepEqual(by.admin.viewers, [], 'the platform-admin org has no multiplayer db: no query');
  assert.match(by.old.error, /does not record its platform account/);

  // Each query goes to its own server and db with its own login: :sender is that login.
  const otherQ = sqlCalls.find((c) => c.db === 'otherorg-mp');
  assert.equal(otherQ.origin, OTHER);
  assert.equal(otherQ.auth, `Bearer ${auth.loadCredentials('other').access_token}`);
  assert.match(otherQ.body, /user_identity = :sender/);
  assert.match(otherQ.body, /is_connected = true/);
  assert.equal(sqlCalls.find((c) => c.db === 'houseorg-mp').auth, `Bearer ${auth.loadCredentials('house').access_token}`);
  assert.equal(sqlCalls.filter((c) => c.db === 'house-platform-mp' || c.db.startsWith('undefined')).length, 0);
});

test('a server that never answers /sql times out on its own profile; the others still answer', async () => {
  const { findMyViewers } = await import('../src/tools/connection-tools.ts');
  const WEDGED = 'https://wedged.example';
  ORGS['wedged-platform'] = { org_w: { org_name: 'wedgedorg', stdb_database_name: 'wedgedorg-org' } };
  const stub = globalThis.fetch;
  globalThis.fetch = (url, init) => (String(url).startsWith(`${WEDGED}/`) && String(url).endsWith('/sql') ? new Promise(() => {}) : stub(url, init));
  // Stored first: a serial loop would hold every later profile behind it.
  await auth.updateStore((s) => {
    s.profiles = { wedged: login('org_w', WEDGED, 'wedged-platform'), ...s.profiles };
  });
  try {
    const by = Object.fromEntries((await findMyViewers(300)).map((p) => [p.profile, p]));
    assert.match(by.wedged.error, /timed out/);
    assert.deepEqual(by.other.viewers, [{ presenceId: '4097', clientType: 'Webclient' }]);
  } finally {
    globalThis.fetch = stub;
    await auth.updateStore((s) => {
      delete s.profiles.wedged;
    });
  }
});

test('a server on STDB_TOKEN has no profiles to search', async () => {
  process.env.STDB_TOKEN = 'svc';
  try {
    assert.match((await tool.handler({})).content[0].text, /STDB_TOKEN/);
  } finally {
    delete process.env.STDB_TOKEN;
  }
});

// CI ran the wedged test above in a process whose only pending work was the wedged request:
// an unref'd timeout let the event loop end before the timeout answered ("Promise resolution
// is still pending but the event loop has already resolved"). Locally something else kept the
// loop alive, so this runs the same case in a child process with nothing else pending.
test('the timeout answers when a wedged request is the only pending work', () => {
  const src = new URL('../src/', import.meta.url).href;
  const script = `
    const auth = await import(${JSON.stringify(`${src}auth.ts`)});
    const { findMyViewers } = await import(${JSON.stringify(`${src}tools/connection-tools.ts`)});
    const now = Math.floor(Date.now() / 1000);
    const tok = 'h.' + Buffer.from(JSON.stringify({ iat: now, exp: now + 900, sub: 'u', org_id: 'org_w' })).toString('base64url') + '.s';
    await auth.updateStore((s) => { s.profiles.w = { access_token: tok, expires_at: now + 900, token_type: 'Bearer',
      api_base: 'https://api.example', client_id: 'c', created_at: now, server_url: 'https://wedged.example', platform_db: 'w-platform' }; });
    globalThis.fetch = (url) => String(url).endsWith('/call/get_org_info')
      ? Promise.resolve(new Response(JSON.stringify({ org_name: 'w', stdb_database_name: 'w-org' })))
      : new Promise(() => {});
    console.log(JSON.stringify(await findMyViewers(50)));
  `;
  const env = { ...process.env, ...homeEnv(mkdtempSync(join(tmpdir(), 'tt-find-viewers-child-'))) };
  for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'STDB_URI']) delete env[k];
  const r = spawnSync(process.execPath, ['--import', 'tsx', '--input-type=module', '-e', script], {
    cwd: fileURLToPath(new URL('..', import.meta.url)),
    env,
    encoding: 'utf8',
    timeout: 30_000,
  });
  assert.equal(r.status, 0, `child exited ${r.status}: ${r.stderr.slice(-400)}`);
  assert.deepEqual(JSON.parse(r.stdout), [{ profile: 'w', error: 'timed out after 0.05 s' }]);
});
