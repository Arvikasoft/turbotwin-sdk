/**
 * Login-profile store + single locked refresher (auth.ts), against a fake
 * WorkOS that enforces single-use rotation with the 30 s replay grace, in a
 * throwaway HOME. Never touches the real ~/.turbotwin or api.workos.com.
 * Tests run in order and share one store.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { mkdtempSync, mkdirSync, readFileSync, readdirSync, writeFileSync, statSync, existsSync, unlinkSync, utimesSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join, dirname } from 'node:path';
import { spawnSync, execFile } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { homeEnv, tempHome } from './temp-home.mjs';
import { fakeWorkOS, jwt, serveConfig } from './fake-workos.mjs';

// HOME must point at a temp dir BEFORE auth.ts is imported (its paths are resolved at import).
tempHome('tt-profiles-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI']) delete process.env[k];
const auth = await import('../src/auth.ts');

const CLIENT = 'client_test';
const SERVER = 'https://cluster.example';
const DIR = join(process.env.HOME, '.turbotwin');
const PROFILES = join(DIR, 'profiles.json');
const MIRROR = join(DIR, 'credentials.json');
const LOCK = join(DIR, 'profiles.lock');
const MCP = join(dirname(fileURLToPath(import.meta.url)), '..');
const AUTH_URL = new URL('../src/auth.ts', import.meta.url).href;
const read = (p) => JSON.parse(readFileSync(p, 'utf8'));
const now = () => Math.floor(Date.now() / 1000);
const stored = (name) => read(PROFILES).profiles[name];

const fake = await fakeWorkOS();
afterAll(() => fake.close());

/** Run `code` (ESM, `a` = auth.ts) in a separate node process with this HOME unless overridden. */
const child = (code, env = {}) =>
  new Promise((resolve, reject) => {
    execFile(
      process.execPath,
      ['--import', 'tsx', '--input-type=module', '-e', `const a = await import(${JSON.stringify(AUTH_URL)}); ${code}`],
      { cwd: MCP, env: { ...process.env, ...env } },
      (err, stdout, stderr) => (err ? reject(new Error(stderr || err.message)) : resolve(stdout.trim().split('\n').pop())),
    );
  });
const expire = (name = 'turbotwin') =>
  auth.updateStore((s) => {
    s.profiles[name].expires_at = 0;
  });
const addProfile = (name, rt) =>
  auth.updateStore((s) => {
    s.profiles[name] = { ...s.profiles.turbotwin, refresh_token: fake.issue(rt), expires_at: 0, org_name: undefined };
  });

/** Run tt-login (src/login.ts) in a child process; env overrides this process's. */
const login = (args, env = {}) =>
  new Promise((resolve) => {
    execFile(process.execPath, ['--import', 'tsx', 'src/login.ts', ...args], { cwd: MCP, env: { ...process.env, ...env } }, (err, stdout) =>
      resolve({ code: err?.code ?? 0, out: stdout }),
    );
  });
/** A fresh HOME holding an empty v2 store; returns [home, profiles.json path]. */
const emptyHome = () => {
  const home = mkdtempSync(join(tmpdir(), 'tt-empty-'));
  mkdirSync(join(home, '.turbotwin'), { mode: 0o700 });
  const p = join(home, '.turbotwin', 'profiles.json');
  writeFileSync(p, JSON.stringify({ version: 2, profiles: {} }), { mode: 0o600 });
  return [home, p];
};

test('(1) migration moves the v1 refresh token into profiles.json and keeps its recorded instance, whatever the env says', async () => {
  mkdirSync(DIR, { recursive: true, mode: 0o700 });
  writeFileSync(
    MIRROR,
    JSON.stringify({
      access_token: jwt({ iat: now() - 1000, exp: now() - 100 }),
      refresh_token: fake.issue('rt-0'),
      expires_at: now() - 100,
      api_base: fake.origin,
      client_id: CLIENT,
      token_type: 'Bearer',
      created_at: now() - 1000,
      server_url: SERVER,
      platform_db: 'turbotwin-platform',
      python: { access_token: 'p' },
    }),
    { mode: 0o600 },
  );
  // the migrating process has another default instance in its env: it must not rename or re-aim the login
  await child('await a.ensureMigrated(); console.log("ok")', {
    STDB_PLATFORM_MODULE: 'other-platform',
    STDB_URI: 'wss://other.example',
    WORKOS_CLIENT_ID: 'client_env',
  });
  const store = read(PROFILES);
  assert.equal(store.active, 'turbotwin');
  assert.equal(store.profiles.turbotwin.refresh_token, 'rt-0');
  assert.equal(store.profiles.turbotwin.platform_db, 'turbotwin-platform');
  assert.equal(store.profiles.turbotwin.server_url, SERVER);
  const mirror = read(MIRROR);
  assert.equal(mirror.refresh_token, undefined);
  assert.equal(mirror.python, undefined);
  assert.equal(mirror.profile, 'turbotwin');
  assert.equal(mirror.platform_db, 'turbotwin-platform');
  assert.equal(statSync(PROFILES).mode & 0o777, 0o600);
  assert.equal(statSync(MIRROR).mode & 0o777, 0o600);
});

test('(1a) a v1 login without a recorded instance (any client) migrates unpinned, and fails closed with the --url hint', async () => {
  const home = mkdtempSync(join(tmpdir(), 'tt-v1-'));
  mkdirSync(join(home, '.turbotwin'), { mode: 0o700 });
  writeFileSync(
    join(home, '.turbotwin', 'credentials.json'),
    JSON.stringify({
      access_token: jwt({ exp: now() + 900 }),
      refresh_token: 'rt-v1',
      api_base: fake.origin,
      client_id: 'client_formerly_default',
      token_type: 'Bearer',
      created_at: now(), // what a plain v1 login recorded
    }),
    { mode: 0o600 },
  );
  const out = await child(
    `await a.ensureMigrated(); const s = a.readStore();
    let err = ''; try { a.resolveEndpoint(s.profiles.default); } catch (e) { err = e.message; }
    console.log(JSON.stringify({ active: s.active, p: s.profiles.default, err }));`,
    { ...homeEnv(home), STDB_URI: 'wss://env.example', WORKOS_CLIENT_ID: 'client_env' },
  );
  const { active, p, err } = JSON.parse(out);
  assert.equal(active, 'default');
  assert.equal(p.refresh_token, 'rt-v1');
  assert.equal(p.server_url, undefined, 'no instance pinned from a literal or the env');
  assert.equal(p.platform_db, undefined);
  assert.match(err, /does not record its platform account.*login\.ts <profile> --url <your instance URL>/);
});

test("(1b) a profile that records no instance fails closed instead of taking this process's env", () => {
  assert.throws(
    () => auth.resolveEndpoint({ access_token: 't', token_type: 'Bearer', api_base: 'x', client_id: 'client_other', created_at: 0 }),
    /does not record its platform account/,
  );
  assert.deepEqual(auth.resolveEndpoint(stored('turbotwin')), { serverUri: 'wss://cluster.example', platformDb: 'turbotwin-platform' });
});

test('(1c) tt-login fails closed: no unknown profile without --url, no re-pointing a profile (client or server)', async () => {
  const before = readFileSync(PROFILES, 'utf8');
  const unknown = await login(['another-account']);
  assert.equal(unknown.code, 1);
  assert.match(unknown.out, /Unknown login profile 'another-account'.*--url.*Nothing was changed/s);
  const repoint = await login(['turbotwin', '--client-id', 'client_other']);
  assert.equal(repoint.code, 1);
  assert.match(repoint.out, /is a login for turbotwin-platform.*Nothing was changed/s);
  // same client and platform db, another server: refused too
  const cfg = await serveConfig({ serverUrl: 'https://elsewhere.example', stamp: 'turbotwin', workos: { clientId: CLIENT } });
  try {
    const moved = await login(['turbotwin', '--url', cfg.origin]);
    assert.equal(moved.code, 1);
    assert.match(moved.out, /is a login for turbotwin-platform on https:\/\/cluster\.example.*Nothing was changed/s);
  } finally {
    await cfg.close();
  }
  assert.equal(readFileSync(PROFILES, 'utf8'), before);
});

test('(1d) with no profiles, no --url and no env default, tt-login refuses and changes nothing', async () => {
  const [home, store] = emptyHome();
  const before = readFileSync(store, 'utf8');
  const r = await login([], { ...homeEnv(home), STDB_URI: '', WORKOS_CLIENT_ID: '' });
  assert.equal(r.code, 1);
  assert.match(r.out, /No TurboTwin instance configured - run \/tt-login --url <your instance URL>\. Nothing was changed\./);
  assert.equal(readFileSync(store, 'utf8'), before);
  assert.deepEqual(readdirSync(join(home, '.turbotwin')).sort(), ['profiles.json'], 'no lock or mirror left behind');
});

test('(1e) tt-login refuses a plain-http instance or server (loopback excepted)', async () => {
  const [home, store] = emptyHome();
  const before = readFileSync(store, 'utf8');
  const plain = await login(['--url', 'http://your-instance.example.com'], { ...homeEnv(home) });
  assert.equal(plain.code, 1);
  assert.match(plain.out, /only over https.*Nothing was changed/s);
  const cfg = await serveConfig({ serverUrl: 'http://cluster.example', stamp: 'x', workos: { clientId: 'client_x' } });
  try {
    const r = await login(['--url', cfg.origin], { ...homeEnv(home) }); // a loopback origin is fine; its http server is not
    assert.equal(r.code, 1);
    assert.match(r.out, /not https.*Nothing was changed/s);
  } finally {
    await cfg.close();
  }
  const envDefault = await login([], { ...homeEnv(home), STDB_URI: 'ws://cluster.example', WORKOS_CLIENT_ID: 'client_x' });
  assert.equal(envDefault.code, 1);
  assert.match(envDefault.out, /Refusing server http:\/\/cluster\.example.*Nothing was changed/s);
  assert.equal(readFileSync(store, 'utf8'), before);
});

test('(2) concurrent refreshes in one process: one WorkOS call, one shared token', async () => {
  fake.state.calls = 0;
  const [a, b] = await Promise.all([auth.refreshProfile('turbotwin'), auth.refreshProfile('turbotwin')]);
  assert.equal(fake.state.calls, 1);
  assert.ok(a.ok && b.ok);
  assert.equal(a.creds.access_token, b.creds.access_token);
  assert.equal([a, b].filter((r) => r.refreshed === false).length, 1);
  assert.equal(read(MIRROR).access_token, a.creds.access_token);
  assert.ok(fake.isLive(stored('turbotwin').refresh_token));
});

test('(2b) two processes racing: one WorkOS call, both get the same token', async () => {
  await expire();
  fake.state.calls = 0;
  const run = () =>
    child("const r = await a.refreshProfile('turbotwin'); console.log(JSON.stringify({ ok: r.ok, at: r.creds?.access_token }));").then(JSON.parse);
  const [a, b] = await Promise.all([run(), run()]);
  assert.equal(fake.state.calls, 1);
  assert.ok(a.ok && b.ok);
  assert.equal(a.at, b.at);
  assert.equal(stored('turbotwin').access_token, a.at);
  assert.ok(fake.isLive(stored('turbotwin').refresh_token));
});

test('(3) clock skew: expires_at = local receipt time + (exp - iat)', async () => {
  await expire();
  fake.state.mode = 'skew';
  const r = await auth.refreshProfile('turbotwin');
  fake.state.mode = 'ok';
  assert.ok(r.ok && r.refreshed);
  assert.ok(Math.abs(stored('turbotwin').expires_at - (now() + 900)) <= 5);
});

test('(4) transient errors keep the token; invalid_grant removes it', async () => {
  await expire();
  fake.state.mode = 'down';
  fake.state.calls = 0;
  const r1 = await auth.refreshProfile('turbotwin');
  fake.state.mode = 'ok';
  assert.equal(r1.ok, false);
  assert.equal(r1.terminal, false);
  assert.equal(fake.state.calls, 3);
  assert.ok(fake.isLive(stored('turbotwin').refresh_token), 'kept, and still redeemable');

  fake.kill(stored('turbotwin').refresh_token); // the chain died server-side
  const r2 = await auth.refreshProfile('turbotwin');
  assert.equal(r2.ok, false);
  assert.equal(r2.terminal, true);
  assert.equal(stored('turbotwin').refresh_token, undefined);
  assert.equal(read(MIRROR).refresh_token, undefined);
});

test('(5) a lock held by a dead pid is broken at once', async () => {
  await auth.updateStore((s) => {
    s.profiles.turbotwin.refresh_token = fake.issue('rt-restored');
    s.profiles.turbotwin.expires_at = 0;
  });
  const dead = spawnSync(process.execPath, ['-e', '0']).pid;
  writeFileSync(LOCK, `${dead} x`);
  const t0 = performance.now();
  const r = await auth.refreshProfile('turbotwin');
  assert.ok(r.ok);
  const took = performance.now() - t0;
  assert.ok(took < 2000, `took ${Math.round(took)} ms`);
  assert.equal(existsSync(LOCK), false);
});

test("(6) a live holder is judged by the waiter's own clock, never by the lock file's mtime", async () => {
  writeFileSync(LOCK, `${process.pid} held-by-a-live-process`);
  const past = new Date(Date.now() - 120_000); // what a realtime jump (resume from host sleep) looks like
  utimesSync(LOCK, past, past);
  // withLock counts its stale rule on performance.now(); measure on the same monotonic clock, so a
  // host whose wall clock jumps or runs fast cannot move the measured wait.
  const t0 = performance.now();
  await auth.withLock(async () => {}, { staleMs: 800 });
  const waited = performance.now() - t0;
  assert.ok(waited >= 700, `broke a live holder after ${Math.round(waited)} ms`);
});

test('(7) a holder whose lock was broken under it writes back nothing stale (other profile, same profile)', async () => {
  await addProfile('b', 'rt-b0');
  await expire();
  const rtA = stored('turbotwin').refresh_token;
  // H refreshes the house profile slowly; its lock is broken (a waiter judged it hung) and W refreshes b meanwhile
  fake.state.latencyMs = 1200;
  const h = auth.refreshProfile('turbotwin');
  while (!existsSync(LOCK)) await new Promise((r) => setTimeout(r, 10));
  await new Promise((r) => setTimeout(r, 100)); // H's POST is in flight
  unlinkSync(LOCK);
  fake.state.latencyMs = 50;
  const w = await auth.refreshProfile('b');
  assert.ok(w.ok && w.refreshed);
  const hr = await h;
  assert.ok(hr.ok && hr.refreshed);
  assert.equal(stored('b').refresh_token, w.creds.refresh_token, "H must not restore b's spent refresh token");
  assert.ok(fake.isLive(stored('b').refresh_token));
  assert.notEqual(stored('turbotwin').refresh_token, rtA);
  assert.ok(fake.isLive(stored('turbotwin').refresh_token));

  // same profile: both send the same token, and the stalled holder is answered after WorkOS's grace (invalid_grant).
  // It must see the profile was rotated meanwhile and keep that login, not delete its live refresh token.
  await expire();
  fake.state.latencyMs = 1200;
  fake.state.graceMs = 0;
  const h2 = auth.refreshProfile('turbotwin');
  while (!existsSync(LOCK)) await new Promise((r) => setTimeout(r, 10));
  await new Promise((r) => setTimeout(r, 100));
  unlinkSync(LOCK);
  fake.state.latencyMs = 50;
  const w2 = await auth.refreshProfile('turbotwin');
  const h2r = await h2;
  Object.assign(fake.state, { latencyMs: 150, graceMs: 30_000 });
  assert.ok(w2.ok && w2.refreshed);
  assert.ok(h2r.ok, `the late holder reported ${h2r.reason}`);
  assert.equal(h2r.creds.access_token, w2.creds.access_token);
  assert.equal(stored('turbotwin').refresh_token, w2.creds.refresh_token);
  assert.ok(fake.isLive(stored('turbotwin').refresh_token));
});

test('(8) an unreadable lock never busy-spins: the waiter sleeps and times out', async () => {
  const odd = join(DIR, 'odd.lock');
  mkdirSync(odd); // reading it fails with EISDIR, not ENOENT
  let ticks = 0;
  const tick = setInterval(() => {
    ticks++;
  }, 20);
  await assert.rejects(
    auth.withLock(async () => {}, { file: odd, staleMs: 200, waitMs: 500 }),
    /lock busy/,
  );
  clearInterval(tick);
  assert.ok(ticks >= 10, `event loop starved (${ticks} ticks)`);
});

test('(9) a crash between write and rename leaves the store intact', async () => {
  const before = read(PROFILES);
  // what a writer killed mid-writeAtomic leaves behind: a torn tmp file next to the real one
  writeFileSync(`${PROFILES}.424242.deadbeef.tmp`, '{"version": 2, "profi');
  assert.deepEqual(auth.readStore(), before);
  await auth.updateStore((s) => {
    s.profiles.turbotwin.org_name = 'after-crash';
  });
  assert.equal(stored('turbotwin').org_name, 'after-crash');
  assert.equal(read(MIRROR).org_name, 'after-crash');
});

test('(10) keep-warm keeps the active profile (the mirror) fresh, and an idle one only after 12 h', async () => {
  await auth.updateStore((s) => {
    s.active = 'turbotwin';
    s.profiles.turbotwin.expires_at = now() + 60; // due within 150 s
    s.profiles.b.expires_at = now() - 3600; // idle for 1 h: not yet
  });
  const bBefore = stored('b').refresh_token;
  const mirrorBefore = read(MIRROR).access_token;
  await auth.keepWarm();
  assert.notEqual(read(MIRROR).access_token, mirrorBefore);
  assert.ok(read(MIRROR).expires_at > now() + 600);
  assert.equal(stored('b').refresh_token, bBefore);
  await auth.updateStore((s) => {
    s.profiles.b.expires_at = now() - 13 * 3600;
  });
  await auth.keepWarm();
  assert.notEqual(stored('b').refresh_token, bBefore);
  assert.ok(fake.isLive(stored('b').refresh_token));
});

test('(11) a corrupt profiles.json is reported without its contents, and never overwritten', async () => {
  const saved = readFileSync(PROFILES, 'utf8');
  writeFileSync(PROFILES, '{"refresh_token":SECRETSECRETSECRET');
  assert.throws(
    () => auth.readStore(),
    (e) => /fix or delete it/.test(e.message) && !/SECRET/.test(e.message),
  );
  await assert.rejects(
    auth.updateStore(() => {}),
    /fix or delete it/,
  );
  assert.equal(readFileSync(PROFILES, 'utf8'), '{"refresh_token":SECRETSECRETSECRET');
  writeFileSync(PROFILES, saved);
});

test('(12) a torn pre-profiles credentials.json is never read as "not logged in", and never migrated away', async () => {
  const home = mkdtempSync(join(tmpdir(), 'tt-torn-'));
  mkdirSync(join(home, '.turbotwin'), { mode: 0o700 });
  writeFileSync(join(home, '.turbotwin', 'credentials.json'), '{"access_tok');
  await assert.rejects(child('await a.ensureMigrated();', { ...homeEnv(home) }), /not valid JSON/);
  assert.equal(existsSync(join(home, '.turbotwin', 'profiles.json')), false);
  assert.equal(readFileSync(join(home, '.turbotwin', 'credentials.json'), 'utf8'), '{"access_tok');
});

test('(12b) tt-login --no-activate logs in to a profile and leaves the active one as it is', async () => {
  const [home, store] = emptyHome();
  const p = {
    access_token: jwt({ iat: now(), exp: now() + 900 }),
    refresh_token: 'rt',
    expires_at: now() + 900,
    token_type: 'Bearer',
    api_base: fake.origin,
    client_id: CLIENT,
    created_at: now(),
    server_url: SERVER,
    platform_db: 'turbotwin-platform',
  };
  writeFileSync(store, JSON.stringify({ version: 2, active: 'mine', profiles: { mine: p, admin: p } }));
  const quiet = await login(['admin', '--no-activate'], { ...homeEnv(home) });
  assert.equal(quiet.code, 0);
  assert.match(quiet.out, /Profile: admin\n/);
  assert.equal(read(store).active, 'mine');
  const loud = await login(['admin'], { ...homeEnv(home) });
  assert.match(loud.out, /Profile: admin \(active\)/);
  assert.equal(read(store).active, 'admin');
});

test('(13) shutdown drains: new store locks are refused once draining starts', async () => {
  // last test: the drain is permanent for this process
  await expire();
  fake.state.latencyMs = 300;
  const inflight = auth.refreshProfile('turbotwin');
  while (!existsSync(LOCK)) await new Promise((r) => setTimeout(r, 10));
  const drained = auth.drainLocks();
  await assert.rejects(auth.refreshProfile('b'), /shutting down/);
  await drained;
  assert.ok((await inflight).ok, 'the in-flight refresh finished and was written');
  assert.ok(fake.isLive(stored('turbotwin').refresh_token));
});
