/**
 * One login profile per Claude session: the binding each MCP server writes
 * (auth.ts writeSessionBinding) under its CLAUDE_CODE_SESSION_ID, the lookup a
 * script of that session makes (sessionProfile, profileName), the profile a
 * restarted or resumed server starts on, and the tt-token helper
 * (src/token.ts). Throwaway HOME, fake tokens, no network: every token here is
 * unexpired, so nothing refreshes.
 *
 * This test process stands in for one of the session's MCP servers.
 *
 * Run: npm test
 */
import { test, afterAll, beforeEach } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, utimesSync, writeFileSync } from 'node:fs';
import { join, dirname } from 'node:path';
import { execFile, spawn, spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { tempHome } from './temp-home.mjs';
import { jwt } from './fake-workos.mjs';

tempHome('tt-binding-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'CLAUDE_CODE_SESSION_ID', 'WORKOS_CLIENT_ID', 'STDB_PLATFORM_MODULE', 'STDB_URI']) delete process.env[k];
const auth = await import('../src/auth.ts');
const { createSession } = await import('../src/session.ts');

const MCP = join(dirname(fileURLToPath(import.meta.url)), '..');
const SESSIONS = join(process.env.HOME, '.turbotwin', 'sessions');
const SID = 'a1b2c3d4-0000-4000-8000-000000000001';
const MINE = join(SESSIONS, SID, `${process.pid}.json`);
const now = () => Math.floor(Date.now() / 1000);
const login = (account, rt) => ({
  access_token: jwt({ iat: now(), exp: now() + 900, sub: `user_${account}`, org_id: `org_${account}` }),
  refresh_token: rt,
  expires_at: now() + 900,
  token_type: 'Bearer',
  api_base: 'https://workos.invalid',
  client_id: `client_${account}`,
  created_at: now(),
  server_url: 'https://cluster.example',
  platform_db: `${account}-platform`,
});
await auth.updateStore((s) => {
  s.profiles.alpha = login('alpha', 'rt-alpha-secret');
  s.profiles.beta = login('beta', 'rt-beta-secret');
  s.active = 'alpha';
});

const children = [];
afterAll(() => children.forEach((c) => c.kill()));
beforeEach(() => {
  rmSync(SESSIONS, { recursive: true, force: true });
  process.env.CLAUDE_CODE_SESSION_ID = SID;
  delete process.env.TT_PROFILE;
});

/** A binding as another MCP server writes it. */
const foreign = (pid, profile, session = SID) => {
  mkdirSync(join(SESSIONS, session), { recursive: true });
  const file = join(SESSIONS, session, `${pid}.json`);
  writeFileSync(file, JSON.stringify({ profile }));
  return file;
};
const deadPid = () => spawnSync(process.execPath, ['-e', '']).pid;
const livePid = () => {
  const c = spawn(process.execPath, ['-e', 'setTimeout(() => {}, 60_000)'], { stdio: 'ignore' });
  children.push(c);
  return c.pid;
};

/** Run tt-token from source; env overrides this process's. */
const ttToken = (args, env = {}) =>
  new Promise((resolve) => {
    execFile(process.execPath, ['--import', 'tsx', 'src/token.ts', ...args], { cwd: MCP, env: { ...process.env, ...env } }, (err, stdout, stderr) =>
      resolve({ code: err?.code ?? 0, out: stdout, err: stderr }),
    );
  });

test('(b1) the binding holds the profile name only, never a token, at 0600 in 0700 dirs; outside Claude nothing is written', () => {
  auth.writeSessionBinding('beta');
  assert.deepEqual(JSON.parse(readFileSync(MINE, 'utf8')), { profile: 'beta' });
  assert.doesNotMatch(readFileSync(MINE, 'utf8'), /secret|access_token|eyJ|h\./);
  if (process.platform !== 'win32') {
    assert.equal(statSync(MINE).mode & 0o777, 0o600);
    assert.equal(statSync(SESSIONS).mode & 0o777, 0o700);
    assert.equal(statSync(dirname(MINE)).mode & 0o777, 0o700);
  }
  rmSync(SESSIONS, { recursive: true });
  delete process.env.CLAUDE_CODE_SESSION_ID;
  auth.writeSessionBinding('beta');
  assert.ok(!existsSync(SESSIONS));
  process.env.CLAUDE_CODE_SESSION_ID = '../escape'; // not a file name: no session
  auth.writeSessionBinding('beta');
  assert.ok(!existsSync(SESSIONS));
  assert.equal(auth.sessionProfile(), undefined);
});

test("(b2) a script of the session gets the session's profile over the active one; TT_PROFILE still wins; another session or none, the active one", () => {
  auth.writeSessionBinding('beta');
  assert.equal(auth.sessionProfile(), 'beta');
  assert.equal(auth.profileName(), 'beta');
  process.env.TT_PROFILE = 'alpha';
  assert.equal(auth.profileName(), 'alpha');
  delete process.env.TT_PROFILE;
  process.env.CLAUDE_CODE_SESSION_ID = 'another-session';
  assert.equal(auth.sessionProfile(), undefined);
  assert.equal(auth.profileName(), 'alpha');
  delete process.env.CLAUDE_CODE_SESSION_ID;
  assert.equal(auth.profileName(), 'alpha', 'outside Claude: the active profile, as before');
});

test('(b3) a restarted or resumed server starts on its session profile: the binding outlives its server, not the active one', async () => {
  const AUTH = new URL('../src/auth.ts', import.meta.url).href;
  const code = `const a = await import(${JSON.stringify(AUTH)}); a.writeSessionBinding('beta'); console.log(process.pid);`;
  const pid = await new Promise((resolve, reject) =>
    execFile(process.execPath, ['--import', 'tsx', '--input-type=module', '-e', code], { cwd: MCP }, (err, out) => (err ? reject(err) : resolve(out.trim()))),
  );
  assert.ok(readdirSync(join(SESSIONS, SID)).includes(`${pid}.json`), 'kept after exit');
  assert.equal(auth.readStore().active, 'alpha');
  assert.equal(auth.profileName(), 'beta', 'what index.ts startProfile() starts the next server on');
  const older = foreign(deadPid(), 'alpha');
  utimesSync(older, new Date(Date.now() - 60_000), new Date(Date.now() - 60_000));
  assert.equal(auth.sessionProfile(), 'beta', 'no live server: the profile recorded last');
});

test('(b4) a live server wins over gone ones, whose files the next write removes; idle sessions are pruned', () => {
  foreign(deadPid(), 'alpha');
  auth.writeSessionBinding('beta');
  assert.deepEqual(readdirSync(join(SESSIONS, SID)), [`${process.pid}.json`], 'the gone server file is removed');
  const old = foreign(deadPid(), 'alpha', 'old-session');
  const month = new Date(Date.now() - 31 * 86_400_000);
  utimesSync(old, month, month);
  foreign(deadPid(), 'alpha', 'recent-session');
  foreign(livePid(), 'alpha', 'live-session');
  const liveOld = foreign(livePid(), 'alpha', 'live-old-session');
  utimesSync(liveOld, month, month);
  auth.writeSessionBinding('beta');
  assert.deepEqual(readdirSync(SESSIONS).sort(), [SID, 'live-old-session', 'live-session', 'recent-session'].sort());
  const gone = foreign(deadPid(), 'alpha');
  utimesSync(gone, new Date(Date.now() + 60_000), new Date(Date.now() + 60_000)); // newer, but its server is gone
  assert.equal(auth.sessionProfile(), 'beta');
});

test('(b5) two live servers of one session on different profiles fail closed; agreeing ones resolve', () => {
  auth.writeSessionBinding('beta');
  const other = livePid();
  foreign(other, 'alpha');
  assert.throws(() => auth.sessionProfile(), /different login profiles \((alpha, beta|beta, alpha)\).*switch_login_profile/);
  assert.throws(() => auth.profileName(), /different login profiles/);
  foreign(other, 'beta');
  assert.equal(auth.sessionProfile(), 'beta');
  foreign(livePid(), 'alpha', 'another-session');
  assert.equal(auth.sessionProfile(), 'beta');
});

test('(b6) a session starts on its own profile and never adopts a profile another session activates', async () => {
  const dialed = [];
  const mc = { stdbUri: 'wss://placeholder', stdbToken: '' };
  const ctx = {
    connectionManager: {
      getConfig: () => mc,
      getModuleNames: () => ({}),
      getConnections: () => ({}),
      async switchModules(map) {
        dialed.push(...Object.values(map).filter(Boolean));
      },
      async updateToken() {},
    },
    config: { stdbToken: '' },
    tableRegistry: { setConnections() {} },
    connections: {},
    orgInfo: null,
    platformDb: '',
    serverUri: '',
    presenceId: null,
    profile: 'beta', // index.ts startProfile(): TT_PROFILE, the session's, else the active profile
  };
  const resolveSdkConfig = async (tok, stdbUri, platformDb) => ({
    config: { stdbUri, stdbToken: tok, stdbCoreModule: '', stdbTelemetryModule: '', stdbMemoryModule: '', stdbMultiplayerModule: `${platformDb}-mp` },
    orgInfo: null,
  });
  const quiet = { info() {}, warn() {}, error() {} };
  const session = createSession(ctx, { envToken: false, resolveSdkConfig, onConnected() {}, logger: quiet });
  assert.equal(JSON.parse(readFileSync(MINE, 'utf8')).profile, 'beta', 'bound before the first connect');
  await auth.updateStore((s) => {
    s.active = 'alpha'; // another session's /tt-login alpha
  });
  assert.equal(await session.resync(), undefined);
  assert.equal(ctx.profile, 'beta');
  assert.deepEqual(dialed, ['beta-platform-mp']);
  assert.equal(await session.resync('alpha'), undefined, 'switch_login_profile moves it');
  assert.equal(JSON.parse(readFileSync(MINE, 'utf8')).profile, 'alpha');
  auth.stopProactiveTokenRefresh();
  await auth.updateStore((s) => {
    s.active = 'alpha';
  });
});

test("(b7) tt-token prints the session's token, --profile overrides, --json names its server, never a refresh token", async () => {
  auth.writeSessionBinding('beta');
  const s = auth.readStore();
  let r = await ttToken([]);
  assert.equal(r.code, 0, r.err);
  assert.equal(r.err, '');
  assert.equal(r.out, s.profiles.beta.access_token);
  r = await ttToken(['--profile', 'alpha']);
  assert.equal(r.out, s.profiles.alpha.access_token);
  r = await ttToken([], { CLAUDE_CODE_SESSION_ID: '' }); // outside Claude: the active profile, no warning
  assert.equal(r.out, s.profiles.alpha.access_token);
  assert.equal(r.err, '');
  r = await ttToken(['--json']);
  const j = JSON.parse(r.out);
  assert.deepEqual(
    { ...j, access_token: undefined },
    {
      profile: 'beta',
      access_token: undefined,
      server_url: 'https://cluster.example',
      platform_db: 'beta-platform',
      org_id: 'org_beta',
      expires_at: s.profiles.beta.expires_at,
    },
  );
  assert.equal(j.access_token, s.profiles.beta.access_token);
  r = await ttToken(['--json'], { STDB_TOKEN: 'env-token' });
  assert.equal(JSON.parse(r.out).access_token, s.profiles.beta.access_token, 'a login profile token, not STDB_TOKEN');
  assert.doesNotMatch(r.out, /secret/);
});

test('(b8) tt-token: no binding in a session warns and gives the active one (old plugin servers); no login and ambiguity fail', async () => {
  const s = auth.readStore();
  let r = await ttToken([]);
  assert.equal(r.code, 0, r.err);
  assert.equal(r.out, s.profiles.alpha.access_token);
  assert.match(r.err, /^warning: .*no TurboTwin login profile bound.*ACTIVE profile.*TT_PROFILE=<profile> claude.*--profile/);
  r = await ttToken([], { TT_PROFILE: 'beta' });
  assert.equal(r.code, 0, 'TT_PROFILE needs no binding');
  assert.equal(r.err, '');
  assert.equal(r.out, s.profiles.beta.access_token);
  auth.writeSessionBinding('gone');
  r = await ttToken([]);
  assert.equal(r.code, 1);
  assert.match(r.err, /needs a login for profile 'gone'.*\/tt-login gone --url/);
  auth.writeSessionBinding('beta');
  foreign(livePid(), 'alpha');
  r = await ttToken([]);
  assert.equal(r.code, 1);
  assert.equal(r.out, '');
  assert.match(r.err, /different login profiles/);
  r = await ttToken(['--bogus']);
  assert.equal(r.code, 1);
  assert.match(r.err, /Usage: tt-token/);
});

// --- the org a session connected to is part of its binding ---

/** A fresh MCP server of this session (a restart: the earlier servers' files are `foreign` bindings of dead pids). */
function newSession(profile) {
  const dialed = [];
  const mc = { stdbUri: 'wss://placeholder', stdbToken: '' };
  const ctx = {
    connectionManager: {
      getConfig: () => mc,
      getModuleNames: () => ({}),
      getConnections: () => ({}),
      async switchModules(map) {
        dialed.push(...Object.values(map).filter(Boolean));
      },
      async updateToken() {},
    },
    config: { stdbToken: '' },
    tableRegistry: { setConnections() {} },
    connections: {},
    orgInfo: null,
    platformDb: '',
    serverUri: '',
    presenceId: null,
    profile,
  };
  const resolveSdkConfig = async (tok, stdbUri, platformDb) => {
    const orgId = auth.decodeJwtOrgId(tok);
    return {
      config: { stdbUri, stdbToken: tok, stdbCoreModule: '', stdbTelemetryModule: '', stdbMemoryModule: '', stdbMultiplayerModule: `${platformDb}-mp` },
      orgInfo: { orgId, orgName: `name-of-${orgId}` },
    };
  };
  const quiet = { info() {}, warn() {}, error() {} };
  const session = createSession(ctx, { envToken: false, resolveSdkConfig, onConnected() {}, logger: quiet });
  return { ctx, dialed, session };
}
const bindingOf = () => JSON.parse(readFileSync(MINE, 'utf8'));
/** The org binding an earlier server of this session left: org_old, while the profile now holds org_alpha. */
const leftByEarlierServer = (org = 'org_old') => {
  mkdirSync(join(SESSIONS, SID), { recursive: true });
  writeFileSync(join(SESSIONS, SID, `${deadPid()}.json`), JSON.stringify(org ? { profile: 'alpha', org } : { profile: 'alpha' }));
};

test('(o1) a restarted session whose binding names org A refuses a profile that now holds org B, naming both, and does not connect', async () => {
  leftByEarlierServer('org_old');
  const { ctx, dialed, session } = newSession('alpha');
  assert.equal(bindingOf().org, 'org_old', 'the restart keeps the session org until it connects');
  const failed = await session.resync();
  assert.match(failed, /org_alpha/);
  assert.match(failed, /org_old/);
  // switch_org is gated on a live connection, so a refused session is pointed at what it can still run.
  assert.doesNotMatch(failed, /switch_org/);
  assert.match(failed, /\/tt-login alpha --org org_old/);
  assert.match(failed, /switch_login_profile with 'alpha'/);
  assert.match(failed, /--org <org_id>/);
  assert.equal(ctx.authError, failed);
  assert.deepEqual(dialed, []);
  assert.equal(ctx.config.stdbToken, '');
  assert.equal(bindingOf().org, 'org_old', 'a refusal leaves the binding');
});

test('(o2) the same restart with an explicit switch_login_profile connects to org B and rewrites the binding', async () => {
  leftByEarlierServer('org_old');
  const { ctx, dialed, session } = newSession('alpha');
  assert.equal(await session.resync('alpha'), undefined);
  assert.deepEqual(dialed, ['alpha-platform-mp']);
  assert.equal(ctx.orgInfo.orgId, 'org_alpha');
  assert.deepEqual(bindingOf(), { profile: 'alpha', org: 'org_alpha' });
  auth.stopProactiveTokenRefresh();
});

test('(o3) a session with no binding, or a binding with no org, connects as before and records its org', async () => {
  let { session, dialed } = newSession('alpha');
  assert.equal(await session.resync(), undefined);
  assert.deepEqual(dialed, ['alpha-platform-mp']);
  assert.deepEqual(bindingOf(), { profile: 'alpha', org: 'org_alpha' });
  rmSync(SESSIONS, { recursive: true, force: true });
  leftByEarlierServer(null);
  ({ session, dialed } = newSession('alpha'));
  assert.equal(await session.resync(), undefined);
  assert.deepEqual(dialed, ['alpha-platform-mp']);
  assert.deepEqual(bindingOf(), { profile: 'alpha', org: 'org_alpha' });
  auth.stopProactiveTokenRefresh();
});

test('(o4) a binding that names the same org connects; a binding of another profile does not apply', async () => {
  leftByEarlierServer('org_alpha');
  let { session } = newSession('alpha');
  assert.equal(await session.resync(), undefined);
  rmSync(SESSIONS, { recursive: true, force: true });
  leftByEarlierServer('org_old'); // written for profile alpha
  ({ session } = newSession('beta'));
  assert.equal(await session.resync(), undefined, "alpha's org says nothing about beta");
  assert.deepEqual(bindingOf(), { profile: 'beta', org: 'org_beta' });
  auth.stopProactiveTokenRefresh();
});

test('(o5) writeSessionBinding: org undefined keeps the recorded org of that profile, null clears it, a string sets it', () => {
  auth.writeSessionBinding('alpha', 'org_one');
  assert.deepEqual(bindingOf(), { profile: 'alpha', org: 'org_one' });
  auth.writeSessionBinding('alpha');
  assert.deepEqual(bindingOf(), { profile: 'alpha', org: 'org_one' });
  auth.writeSessionBinding('beta');
  assert.deepEqual(bindingOf(), { profile: 'beta' }, "another profile does not inherit alpha's org");
  auth.writeSessionBinding('beta', 'org_two');
  auth.writeSessionBinding('beta', null);
  assert.deepEqual(bindingOf(), { profile: 'beta' });
  assert.equal(auth.sessionOrg('beta'), undefined);
});

test('(o6) tt-token reads the profile from a binding with an org and from an old one without', async () => {
  const s = auth.readStore();
  auth.writeSessionBinding('beta', 'org_beta');
  let r = await ttToken([]);
  assert.equal(r.code, 0, r.err);
  assert.equal(r.err, '');
  assert.equal(r.out, s.profiles.beta.access_token);
  assert.equal(auth.sessionProfile(), 'beta');
  rmSync(SESSIONS, { recursive: true, force: true });
  foreign(livePid(), 'beta'); // an older server: no org field
  r = await ttToken([]);
  assert.equal(r.code, 0, r.err);
  assert.equal(r.out, s.profiles.beta.access_token);
  assert.equal(auth.sessionProfile(), 'beta');
});
