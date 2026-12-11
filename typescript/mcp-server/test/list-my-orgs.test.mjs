/**
 * list_my_orgs lists the user's own WorkOS orgs on this session's login profile: one GET
 * to that profile's WorkOS API base, bearing that profile's own user token, and it hands
 * back ids and one-line names only (never the token, never a favicon URL). Every failure
 * is a visible reason, and an STDB_TOKEN never reaches WorkOS as a user token.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { tempHome } from './temp-home.mjs';
import { jwt } from './fake-workos.mjs';

tempHome('tt-list-my-orgs-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI']) delete process.env[k];
const auth = await import('../src/auth.ts');
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
afterAll(() => auth.stopProactiveTokenRefresh());

const now = () => Math.floor(Date.now() / 1000);
const login = (org, apiBase, exp = now() + 900) => ({
  access_token: jwt({ iat: now(), exp, sub: 'user_1', org_id: org }),
  expires_at: exp,
  token_type: 'Bearer',
  api_base: apiBase,
  client_id: 'client_x',
  created_at: now(),
  server_url: 'https://cluster.example',
  platform_db: 'house-platform',
});
await auth.updateStore((s) => {
  s.profiles.house = login('org_1', 'https://api.workos.com');
  s.profiles.moved = login('org_1', 'https://api.example'); // a stale or hand-edited api_base
  s.profiles.other = login('org_9', 'https://other-api.example'); // the ACTIVE profile: never the one asked
  s.profiles.dead = login('org_1', 'https://api.workos.com', now() - 60); // expired, no refresh token
  s.active = 'other';
});
const houseToken = auth.loadCredentials('house').access_token;

let reply = () => new Response('{}', { status: 200 });
const calls = [];
const realFetch = globalThis.fetch;
globalThis.fetch = async (url, init) => {
  calls.push({ url: String(url), init });
  return reply();
};
afterAll(() => {
  globalThis.fetch = realFetch;
});
const json = (status, body) => () => new Response(JSON.stringify(body), { status });

const ctx = { profile: 'house', config: { stdbToken: 'session-token' }, connections: {} };
const tool = createConnectionTools(ctx).find((t) => t.name === 'list_my_orgs');
const run = async () => (await tool.handler({})).content[0].text;

test("(l1) asks WorkOS with the profile's own token and returns ids + one-line names only", async () => {
  calls.length = 0;
  reply = json(200, {
    data: [
      { id: 'org_1', name: 'Acme\n\u001b[31mInc', current: true, favicon: 'https://cdn.example/f.png', domains: ['acme.example'] },
      { id: 'org_2', name: 'Beta', current: false },
      { id: 'user_1', name: 'not an org' },
      { id: 'org_x/../y', name: 'bad id' },
      null,
    ],
  });
  const text = await run();
  assert.deepEqual(JSON.parse(text), {
    profile: 'house',
    orgs: [
      { id: 'org_1', name: 'Acme  [31mInc', current: true },
      { id: 'org_2', name: 'Beta', current: false },
    ],
  });
  assert.equal(calls.length, 1);
  const { url, init } = calls[0];
  assert.equal(url, 'https://api.workos.com/_widgets/UserManagement/organizations');
  assert.equal(init.method, 'GET');
  assert.equal(init.headers.Authorization, `Bearer ${houseToken}`);
  assert.equal(init.headers['WorkOS-Widgets-Version'], '1');
  assert.equal(init.headers['WorkOS-Widgets-Type'], 'organization-switcher');
  for (const leak of [houseToken, 'session-token', 'Bearer', 'favicon', 'cdn.example', 'domains']) {
    assert.ok(!text.includes(leak), `reply leaks ${leak}`);
  }
});

test("(l2) a reply without `current` flags still marks the token's own org", async () => {
  reply = json(200, {
    data: [
      { id: 'org_2', name: 'Beta' },
      { id: 'org_1', name: 'Acme' },
    ],
  });
  assert.deepEqual(JSON.parse(await run()).orgs, [
    { id: 'org_2', name: 'Beta', current: false },
    { id: 'org_1', name: 'Acme', current: true },
  ]);
});

test('(l3) fails soft with a visible reason', async () => {
  reply = json(403, { message: 'not\nallowed' });
  assert.deepEqual(JSON.parse(await run()), { profile: 'house', error: 'HTTP 403: not allowed' });
  reply = () => new Response('<html>', { status: 502 });
  assert.deepEqual(JSON.parse(await run()), { profile: 'house', error: 'HTTP 502' });
  reply = json(200, { orgs: [] });
  assert.deepEqual(JSON.parse(await run()), { profile: 'house', error: 'Unexpected reply from WorkOS (no data list).' });
  reply = () => {
    throw new TypeError('fetch failed');
  };
  assert.deepEqual(JSON.parse(await run()), { profile: 'house', error: 'fetch failed' });

  // A dead login reports why and asks WorkOS nothing.
  calls.length = 0;
  ctx.profile = 'dead';
  try {
    const res = JSON.parse(await run());
    assert.equal(res.profile, 'dead');
    assert.match(res.error, /no refresh token/);
    assert.equal(calls.length, 0);
  } finally {
    ctx.profile = 'house';
  }
});

test('(l5) a profile whose api_base is not the WorkOS API host never sends its token', async () => {
  calls.length = 0;
  ctx.profile = 'moved';
  try {
    const res = JSON.parse(await run());
    assert.equal(res.profile, 'moved');
    assert.match(res.error, /not https:\/\/api\.workos\.com; the token was not sent/);
    assert.equal(calls.length, 0, 'the token went to a host other than WorkOS');
  } finally {
    ctx.profile = 'house';
  }
});

test('(l4) an STDB_TOKEN never goes to WorkOS as a user token; no profile, no call', async () => {
  calls.length = 0;
  process.env.STDB_TOKEN = 'svc';
  try {
    assert.match(await run(), /runs on STDB_TOKEN/);
  } finally {
    delete process.env.STDB_TOKEN;
  }
  ctx.profile = undefined;
  try {
    assert.match(await run(), /No login profile is bound/);
  } finally {
    ctx.profile = 'house';
  }
  assert.equal(calls.length, 0);
});

test("list_my_orgs and find_my_viewers answer while this session's login is broken: index.ts UNGATED", () => {
  const src = readFileSync(new URL('../src/index.ts', import.meta.url), 'utf8');
  for (const name of ['list_my_orgs', 'find_my_viewers']) {
    assert.match(src, new RegExp(`const UNGATED = new Set\\(\\[[^\\]]*'${name}'`));
  }
});
