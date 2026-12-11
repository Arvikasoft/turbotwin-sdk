/**
 * Core auth module for TurboTwin MCP Server.
 *
 * Owns the login-profile store and the ONLY WorkOS refresher:
 *   ~/.turbotwin/profiles.json    {version:2, active?, profiles:{<name>: Credentials}}
 *                                 — the only place refresh tokens live (0600, never read by hand)
 *   ~/.turbotwin/credentials.json mirror of the active profile WITHOUT its refresh token,
 *                                 for scripts (access_token / expires_at)
 *   ~/.turbotwin/profiles.lock    O_EXCL "<pid> <nonce>" lock around every store write
 *   ~/.turbotwin/login.lock       single-flight lock for interactive logins (login.ts)
 *   ~/.turbotwin/sessions/<session>/<pid>.json  the login profile MCP server <pid> of Claude Code session
 *                                 <session> is bound to (no token): how the session's scripts, and its next
 *                                 server after a restart or --resume, find the session's profile
 *
 * WorkOS refresh tokens rotate and are single-use (30 s replay grace), so every
 * refresh re-reads the store under the lock and skips if another process already
 * refreshed. No side effects at import time.
 *
 * Uses only Node.js built-ins (no new dependencies).
 */

import { createHash, randomBytes } from 'node:crypto';
import { readFileSync, writeFileSync, mkdirSync, unlinkSync, chmodSync, existsSync, renameSync, rmSync, statSync, readdirSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { homedir } from 'node:os';
import type { SdkLogger } from '@turbotwin/sdk';

// WorkOS configuration.
// The API base is the WorkOS API, not the AuthKit hosted UI. It is shared
// across every WorkOS project — WorkOS routes by client_id — so it is NOT
// instance-specific.
const WORKOS_API_BASE = 'https://api.workos.com';

// --- Instance config (generic, per-server, configurable) ---
// An instance is one TurboTwin deployment: its own WorkOS project + its own
// control-plane module ({instance}-platform), reached at its own server URL.
// A login profile records its instance (server_url + platform_db) when it is
// written — `tt-login --url` from that domain's config.json — and is never
// re-aimed by a reader's env. The shipped code names NO instance: only the env
// can name a default instance for a new login and the instance of an STDB_TOKEN:
//   STDB_URI              — the server
//   WORKOS_CLIENT_ID      — that instance's WorkOS client
//   STDB_PLATFORM_MODULE  — that instance's control-plane db
// A database name only; it is only ever paired with a server from STDB_URI.
const PLATFORM_DB = process.env.STDB_PLATFORM_MODULE ?? 'turbotwin-platform';
/** What a `tt-login` without --url creates a profile for (pinned into the profile); null unless the env names one. */
export const DEFAULT_INSTANCE: { clientId: string; platformDb: string; serverUrl: string } | null =
  process.env.STDB_URI && process.env.WORKOS_CLIENT_ID
    ? { clientId: process.env.WORKOS_CLIENT_ID, platformDb: PLATFORM_DB, serverUrl: wsToHttpUri(process.env.STDB_URI) }
    : null;

/** https (or wss), or plain http only on loopback: every bearer token of a profile goes to its server. */
export function isSecureUrl(url: string): boolean {
  try {
    const u = new URL(url);
    if (u.protocol === 'https:' || u.protocol === 'wss:') return true;
    return (u.protocol === 'http:' || u.protocol === 'ws:') && ['localhost', '127.0.0.1', '[::1]'].includes(u.hostname);
  } catch {
    return false;
  }
}

// Callback ports tried in order during the browser auth flow. Every port
// listed here MUST be registered as a redirect_uri on the WorkOS client —
// otherwise the authorize step fails with "invalid redirect_uri". The
// fallback exists because port 9876 collides with the Blender MCP server's
// default; if it's bound, we drop to 9877 so login still works.
const REGISTERED_CALLBACK_PORTS = [9876, 9877] as const;

/**
 * Build the redirect_uri matching a specific bound callback port. 127.0.0.1, not
 * localhost: WorkOS production accepts plain http only on 127.0.0.1 (the listener
 * binds 127.0.0.1 too, org-switch.ts).
 */
function redirectUriForPort(port: number): string {
  return `http://127.0.0.1:${port}/callback`;
}

export { WORKOS_API_BASE, PLATFORM_DB, REGISTERED_CALLBACK_PORTS, redirectUriForPort };

export interface Credentials {
  access_token: string;
  refresh_token?: string;
  expires_at?: number;
  token_type: string;
  api_base: string;
  client_id: string;
  redirect_uri?: string;
  created_at: number;
  org_id?: string;
  org_name?: string;
  project_name?: string;
  // Endpoint of the TurboTwin instance this token was minted against, when
  // logged in via `tt-login --url <domain>` (resolved from that domain's
  // /config.json). Absent for a plain default login. Read at MCP startup to
  // aim the WS connection + platform lookups at the right instance.
  server_url?: string;
  platform_db?: string;
}

/** ~/.turbotwin/profiles.json — one WorkOS login session per profile. */
export interface ProfileStore {
  version: 2;
  active?: string;
  profiles: Record<string, Credentials>;
}

const CREDENTIALS_DIR = join(homedir(), '.turbotwin');
const CREDENTIALS_FILE = join(CREDENTIALS_DIR, 'credentials.json'); // mirror of the active profile
const PROFILES_FILE = join(CREDENTIALS_DIR, 'profiles.json');
const LOCK_FILE = join(CREDENTIALS_DIR, 'profiles.lock');
export const LOGIN_LOCK_FILE = join(CREDENTIALS_DIR, 'login.lock');
const SESSIONS_DIR = join(CREDENTIALS_DIR, 'sessions');

const sleep = (ms: number) => new Promise<void>((r) => setTimeout(r, ms));

/** Time buffer (seconds) before considering a token expired. */
const EXPIRY_BUFFER_SECONDS = 30;

// --- PKCE utilities ---

/** Generate a PKCE code_verifier (64 random bytes → base64url). */
export function generateCodeVerifier(): string {
  return randomBytes(64).toString('base64url');
}

/** Generate a PKCE code_challenge (SHA-256 of verifier → base64url). */
export function generateCodeChallenge(verifier: string): string {
  return createHash('sha256').update(verifier).digest('base64url');
}

/** Generate a random state parameter (32 random bytes → base64url). */
export function generateState(): string {
  return randomBytes(32).toString('base64url');
}

// --- JWT decoding ---

/** Decode the `exp` claim from a JWT without verifying the signature. */
export function decodeJwtExp(token: string): number | undefined {
  try {
    const parts = token.split('.');
    if (parts.length !== 3) return undefined;
    const payload = JSON.parse(Buffer.from(parts[1], 'base64url').toString('utf-8'));
    return typeof payload.exp === 'number' ? payload.exp : undefined;
  } catch {
    return undefined;
  }
}

/** Decode identity/lifetime claims from a JWT without verifying. */
export function decodeJwtClaims(token: string): {
  email?: string;
  sub?: string;
  org_id?: string;
  iss?: string;
  client_id?: string;
  iat?: number;
  exp?: number;
} {
  try {
    const parts = token.split('.');
    if (parts.length !== 3) return {};
    const payload = JSON.parse(Buffer.from(parts[1], 'base64url').toString('utf-8'));
    return {
      email: payload.email,
      sub: payload.sub,
      org_id: payload.org_id,
      iss: payload.iss,
      client_id: payload.client_id,
      iat: typeof payload.iat === 'number' ? payload.iat : undefined,
      exp: typeof payload.exp === 'number' ? payload.exp : undefined,
    };
  } catch {
    return {};
  }
}

/** Extract the org_id claim from a JWT without verifying the signature. */
export function decodeJwtOrgId(token: string): string | null {
  const claims = decodeJwtClaims(token);
  return claims?.org_id ?? null;
}

/**
 * Convert a WebSocket URI to an HTTP URI.
 * wss:// -> https://, ws:// -> http://
 */
export function wsToHttpUri(uri: string): string {
  return uri.replace(/^wss:\/\//, 'https://').replace(/^ws:\/\//, 'http://');
}

/**
 * Convert an HTTP URI to a WebSocket URI.
 * https:// -> wss://, http:// -> ws://  (leaves ws/wss unchanged)
 */
export function httpToWsUri(uri: string): string {
  return uri.replace(/^https:\/\//, 'wss://').replace(/^http:\/\//, 'ws://');
}

/** Normalize a bare domain or URL to an origin (no trailing slash). Adds
 *  https:// when no scheme is given; preserves an explicit http/https scheme. */
function normalizeOrigin(domainOrUrl: string): string | null {
  try {
    const raw = domainOrUrl.trim();
    if (!raw) return null;
    const withScheme = /^https?:\/\//i.test(raw) ? raw : `https://${raw}`;
    return new URL(withScheme).origin;
  } catch {
    return null;
  }
}

/**
 * Resolve a whole TurboTwin instance from its webclient domain's config.json.
 *
 * Given a domain like "your-instance.example.com" (or an https URL, trailing slash tolerated),
 * fetches `https://<origin>/config.json` — the webclient RuntimeConfig — and maps
 * it to the endpoint config the MCP needs. `platformDb` is DERIVED from the
 * instance id, never in config.json. Returns null on any failure (bad input,
 * non-200, unparseable, missing required fields, an instance or serverUrl that
 * is not https — plain http only on loopback) so callers can fail closed.
 *
 * Node built-ins only (global fetch on node20).
 */
export async function resolveInstanceConfig(domainOrUrl: string): Promise<{ serverUrl: string; workosClientId: string; platformDb: string } | null> {
  try {
    const origin = normalizeOrigin(domainOrUrl);
    if (!origin || !isSecureUrl(origin)) return null;
    // no-store: config.json must be fresh (a stale CDN copy could pin an old
    // WorkOS client_id). Node's fetch has no local cache, so this header is the
    // meaningful control — it tells any CDN/proxy not to serve a cached copy.
    const res = await fetch(`${origin}/config.json`, { headers: { 'Cache-Control': 'no-store' }, signal: AbortSignal.timeout(10_000) });
    if (!res.ok) return null;
    const j = (await res.json()) as Record<string, unknown>;
    const workos = (j.workos ?? {}) as Record<string, unknown>;
    const serverUrl = typeof j.serverUrl === 'string' ? j.serverUrl : undefined;
    // The RuntimeConfig the webclient serves names its instance id in the field
    // read below; the platform db is named after it.
    // It becomes a database name and a profile name, so nothing but [a-z0-9-].
    const instanceId = typeof j.stamp === 'string' && /^[a-z0-9-]{1,40}$/.test(j.stamp) ? j.stamp : undefined;
    const workosClientId = typeof workos.clientId === 'string' ? workos.clientId : undefined;
    if (!serverUrl || !instanceId || !workosClientId || !isSecureUrl(serverUrl)) return null;
    return { serverUrl, workosClientId, platformDb: `${instanceId}-platform` };
  } catch {
    return null;
  }
}

/**
 * The SpacetimeDB server + platform control-plane db a token belongs to. A login
 * profile's own `server_url`/`platform_db` (pinned when it was written), never
 * this process's env — the same profile must reach the same databases from every
 * MCP and script. `creds === null` is an STDB_TOKEN, whose instance only the env names.
 */
export function resolveEndpoint(creds: Credentials | null): { serverUri: string; platformDb: string } {
  if (!creds) return { serverUri: process.env.STDB_URI ?? '', platformDb: PLATFORM_DB }; // '' = no instance: session.ts refuses to dial
  if (!creds.server_url || !creds.platform_db) {
    throw new Error(`this login profile does not record its platform account — run ${ttLogin('<profile> --url <your instance URL>')}`);
  }
  // Profiles saved before tt-login refused plain http may still name one: never send them a token.
  if (!isSecureUrl(creds.server_url)) {
    throw new Error(`this login profile's server (${creds.server_url}) is not https — run ${ttLogin('<profile> --url <your instance URL>')}`);
  }
  return { serverUri: httpToWsUri(creds.server_url), platformDb: creds.platform_db };
}

/**
 * Resolve org info (name, db name) from the platform via HTTP procedure call.
 * Uses POST /v1/database/{PLATFORM_DB}/call/get_org_info with JSON body.
 * Procedure return values may be double-encoded (JSON string inside JSON).
 */
export async function resolveOrgInfo(
  serverUri: string,
  token: string,
  orgId: string,
  platformDb: string = PLATFORM_DB,
  /** Hears why a lookup that answers null failed: an HTTP status, the platform's error, a network error. */
  onFail?: (reason: string) => void,
): Promise<{ orgName: string; orgDbName: string } | null> {
  // One line, bounded: the reason can be the server's text.
  const fail = (reason: string) => {
    onFail?.(
      reason
        .replace(/[\s\u0000-\u001f\u007f]+/g, ' ')
        .trim()
        .slice(0, 200),
    );
    return null;
  };
  try {
    const httpBase = wsToHttpUri(serverUri);
    const url = `${httpBase}/v1/database/${platformDb}/call/get_org_info`;
    const response = await fetch(url, {
      method: 'POST',
      headers: {
        'Content-Type': 'application/json',
        Authorization: `Bearer ${token}`,
        Accept: 'application/json',
      },
      body: JSON.stringify([orgId]),
      signal: AbortSignal.timeout(10_000),
    });

    const text = await response.text();
    if (!response.ok) return fail(`HTTP ${response.status}${text ? `: ${text}` : ''}`);

    // Procedure return values may be double-encoded (JSON string inside JSON)
    let parsed = JSON.parse(text);
    if (typeof parsed === 'string') parsed = JSON.parse(parsed);

    // Extract org info from procedure response
    const data = parsed?.data ?? parsed;
    const orgDbName = data?.stdb_database_name as string | undefined;
    const orgName = (data?.org_name ?? data?.name) as string | undefined;

    if (!orgDbName && !orgName) return fail(`the platform answered no org${typeof parsed?.error === 'string' ? `: ${parsed.error}` : ''}`);

    if (orgDbName) {
      // Platform returned the actual database name — use it directly
      // Extract org name from db name (e.g., "acme-org" → "acme")
      const derivedName = orgName ?? orgDbName.replace(/-org$/, '');
      return { orgName: derivedName, orgDbName: orgDbName.replace(/-org$/, '') };
    }

    // Fallback: derive from org name
    const { toOrgDbName } = await import('./org-resolver.js');
    return { orgName: orgName!, orgDbName: toOrgDbName(orgName!) };
  } catch (err) {
    console.error('[auth] resolveOrgInfo failed:', err);
    return fail(err instanceof Error ? err.message : String(err));
  }
}

// --- Credential store (profiles.json + credentials.json mirror) ---

/** Ensure ~/.turbotwin/ exists with mode 0o700. */
function ensureCredentialsDir(): void {
  mkdirSync(CREDENTIALS_DIR, { recursive: true, mode: 0o700 });
  try {
    chmodSync(CREDENTIALS_DIR, 0o700);
  } catch {
    /* not ours to fix */
  }
}

/** Path of the credentials.json mirror (active profile, no refresh token). */
export function credentialsPath(): string {
  return CREDENTIALS_FILE;
}

/** Path of the profile store (the only file holding refresh tokens). */
export function profilesPath(): string {
  return PROFILES_FILE;
}

// Expiry = local receipt time + the token's lifetime (exp - iat), so a skewed local clock (WSL drifts) neither
// refreshes in a loop nor keeps an expired token.
export function localExpiry(token: string): number | undefined {
  const c = decodeJwtClaims(token);
  return c.exp && c.iat ? Math.floor(Date.now() / 1000) + (c.exp - c.iat) : c.exp;
}

function writeAtomic(path: string, obj: unknown): void {
  const tmp = `${path}.${process.pid}.${randomBytes(4).toString('hex')}.tmp`;
  writeFileSync(tmp, JSON.stringify(obj, null, 2), { mode: 0o600, flag: 'wx' });
  renameSync(tmp, path);
}

const _held = new Set<Promise<unknown>>();
let _closing = false;

/** Shutdown: refuse new store locks, and settle once every lock this process holds is released. */
export function drainLocks(): Promise<void> {
  _closing = true;
  return Promise.allSettled([..._held]).then(() => {});
}

function pidAlive(pid: number): boolean {
  try {
    process.kill(pid, 0);
    return true;
  } catch (e) {
    return (e as NodeJS.ErrnoException).code === 'EPERM';
  }
}

const errCode = (e: unknown) => (e as NodeJS.ErrnoException).code;

/**
 * Run fn while holding an O_EXCL lock file containing "<pid> <nonce>".
 * Lock order is LOGIN_LOCK_FILE before LOCK_FILE, never the reverse. Never nest LOCK_FILE.
 */
export async function withLock<T>(fn: () => Promise<T>, o: { file?: string; waitMs?: number; staleMs?: number; onWait?: () => void } = {}): Promise<T> {
  const file = o.file ?? LOCK_FILE;
  const staleMs = o.staleMs ?? 60_000;
  ensureCredentialsDir();
  const me = `${process.pid} ${randomBytes(6).toString('hex')}`;
  // Monotonic clock only: a realtime jump (WSL resuming from host sleep) must never make a live holder look old.
  const deadline = performance.now() + (o.waitMs ?? staleMs + 15_000); // outwait the stale rule before giving up
  let seen: string | undefined;
  let since = 0;
  let told = false;
  for (;;) {
    if (_closing) throw new Error('shutting down');
    try {
      writeFileSync(file, me, { flag: 'wx', mode: 0o600 });
      break;
    } catch (e) {
      if (errCode(e) !== 'EEXIST') throw e;
    }
    let held = '';
    try {
      held = readFileSync(file, 'utf8');
    } catch (e) {
      if (errCode(e) === 'ENOENT') continue;
    } // released meanwhile; anything else waits below
    if (held !== seen) {
      seen = held;
      since = performance.now();
    }
    const pid = Number(held.split(' ')[0]);
    // The pid check needs one PID namespace, so ~/.turbotwin must not be shared across machines. On a home
    // directory shared over NFS, a live holder on another machine whose pid is not running here reads as dead,
    // and its lock is broken at once: two refreshes of one single-use refresh token can then run together.
    // Age = how long THIS waiter has seen the same holder, so a holder frozen together with its waiters (suspend)
    // is not broken on wake. Breaking runs under a second O_EXCL lock, so two waiters breaking the same dead lock
    // never unlink the one a third just took. A double holder still follows from a live holder hung for staleMs;
    // refreshProfile then writes back only while its profile is unchanged.
    if ((pid > 0 && !pidAlive(pid)) || performance.now() - since > staleMs) {
      const brk = `${file}.break`;
      let mine = false;
      try {
        writeFileSync(brk, me, { flag: 'wx', mode: 0o600 });
        mine = true;
      } catch {
        // '' = being written: pid 0 reads as alive. A .break is held for microseconds, so one older than staleMs
        // (by mtime) was left by a crashed breaker. Clearing it is check-then-unlink, not atomic, which is enough
        // for a path that only runs after a crash.
        try {
          if (!pidAlive(Number(readFileSync(brk, 'utf8').split(' ')[0])) || Date.now() - statSync(brk).mtimeMs > staleMs) unlinkSync(brk);
        } catch {
          /* gone */
        }
      }
      if (mine) {
        let again = true;
        try {
          if (readFileSync(file, 'utf8') === held) unlinkSync(file);
        } catch (e) {
          again = errCode(e) === 'ENOENT';
        } finally {
          rmSync(brk, { force: true });
        }
        if (again) continue;
      } else if (performance.now() < deadline) {
        await sleep(20);
        continue;
      }
    }
    if (performance.now() > deadline) throw new Error(`credentials lock busy: ${file} (pid ${pid || '?'})`);
    if (!told) {
      told = true;
      o.onWait?.();
    }
    await sleep(100 + Math.random() * 150);
  }
  const run = (async () => {
    try {
      return await fn();
    } finally {
      try {
        if (readFileSync(file, 'utf8') === me) unlinkSync(file);
      } catch {
        /* gone */
      }
    }
  })();
  _held.add(run);
  const done = () => {
    _held.delete(run);
  };
  run.then(done, done);
  return run;
}

const CRED_KEYS = [
  'access_token',
  'refresh_token',
  'expires_at',
  'token_type',
  'api_base',
  'client_id',
  'redirect_uri',
  'created_at',
  'org_id',
  'org_name',
  'project_name',
  'server_url',
  'platform_db',
] as const;
const pick = (o: Record<string, unknown>) => Object.fromEntries(CRED_KEYS.filter((k) => o[k] !== undefined).map((k) => [k, o[k]])) as unknown as Credentials;

/** A pre-profiles credentials.json, or null when there is none. Its writers truncate, then write: re-read a torn one. */
function readV1(): Record<string, unknown> | null {
  for (let i = 0; ; i++) {
    let raw: string;
    try {
      raw = readFileSync(CREDENTIALS_FILE, 'utf8');
    } catch {
      return null;
    }
    try {
      return JSON.parse(raw) as Record<string, unknown>;
    } catch {
      /* torn or corrupt */
    }
    if (i === 4) throw new Error(`${CREDENTIALS_FILE} is not valid JSON — fix or delete it, then run ${ttLogin()}`); // never "not logged in"
    Atomics.wait(new Int32Array(new SharedArrayBuffer(4)), 0, 0, 25);
  }
}

/**
 * Read the profile store. Takes no lock: writes are atomic renames, so a reader
 * never sees a torn file. While profiles.json is missing, a v1 credentials.json
 * is presented as a one-profile store (the migration source).
 */
export function readStore(): ProfileStore {
  // ~/.turbotwin must be on a POSIX filesystem (ext4, not a /mnt/c drvfs mount in WSL, where rename-over
  // briefly shows ENOENT and file modes are not enforced). A home directory is one.
  if (existsSync(PROFILES_FILE)) {
    const raw = readFileSync(PROFILES_FILE, 'utf8');
    let s: ProfileStore;
    // never pass the parser's message on: it quotes the text around the error, and this file holds refresh tokens
    try {
      s = JSON.parse(raw);
    } catch {
      throw new Error(`${PROFILES_FILE} is not valid JSON — fix or delete it, then run ${ttLogin()}`);
    }
    if (s?.version !== 2 || typeof s.profiles !== 'object' || s.profiles === null)
      throw new Error(`${PROFILES_FILE} is not a v2 profile store — fix or delete it, then run ${ttLogin()}`);
    return s;
  }
  const v1 = readV1();
  if (typeof v1?.access_token !== 'string') return { version: 2, profiles: {} };
  const p = pick(v1);
  // v1 recorded the instance only for --url logins. One without it migrates unpinned, and resolveEndpoint fails
  // closed until `tt-login <name> --url`.
  const name = p.platform_db?.replace(/-platform$/, '') || 'default';
  return { version: 2, active: name, profiles: { [name]: p } };
}

/** Caller holds LOCK_FILE. profiles.json first, then the mirror. */
function writeStore(s: ProfileStore): void {
  writeAtomic(PROFILES_FILE, s);
  const a = s.active ? s.profiles[s.active] : undefined;
  if (!a) {
    rmSync(CREDENTIALS_FILE, { force: true });
    return;
  }
  const { refresh_token: _rt, ...mirror } = a; // mirror = pure overwrite: no read-modify-write, no foreign keys
  writeAtomic(CREDENTIALS_FILE, { ...mirror, profile: s.active });
}

export const defaultProfileName = (platformDb?: string) => (platformDb ?? PLATFORM_DB).replace(/-platform$/, '');

/** TT_PROFILE, else this Claude session's profile (sessionProfile), else the active profile, else the default instance's name. */
export function profileName(): string {
  if (process.env.TT_PROFILE) return process.env.TT_PROFILE;
  const bound = sessionProfile(); // throws when the session's servers disagree: never guess
  if (bound) return bound;
  try {
    return readStore().active ?? defaultProfileName();
  } catch {
    return defaultProfileName();
  }
}

// --- Session bindings (one login profile per Claude session) ---
//
// Claude Code gives a session's MCP servers, its Bash calls and its subagents one CLAUDE_CODE_SESSION_ID, and keeps
// it across --resume. Each MCP server records the profile it is bound to in sessions/<that id>/<its pid>.json, so a
// script of the session, and the session's next server after a restart, find the session's profile without a token
// and without the global active profile another session may have switched.

const SESSION_KEEP_MS = 30 * 86_400_000; // a session nobody resumed for this long loses its binding

/** This process's Claude Code session id when it is a safe file name; undefined outside Claude Code. */
export function claudeSession(): string | undefined {
  const id = process.env.CLAUDE_CODE_SESSION_ID;
  return id && /^[\w-]{1,128}$/.test(id) ? id : undefined;
}

/** Every binding of one session that parses, live or not. */
function readBindings(session: string): { pid: number; profile: string; org?: string; mtime: number }[] {
  const dir = join(SESSIONS_DIR, session);
  let files: string[];
  try {
    files = readdirSync(dir);
  } catch {
    return [];
  }
  return files.flatMap((f) => {
    const pid = Number(/^(\d+)\.json$/.exec(f)?.[1]);
    if (!pid) return []; // a write's temp file
    try {
      const file = join(dir, f);
      const { profile, org } = JSON.parse(readFileSync(file, 'utf8'));
      return typeof profile === 'string' ? [{ pid, profile, org: typeof org === 'string' ? org : undefined, mtime: statSync(file).mtimeMs }] : [];
    } catch {
      return []; // removed meanwhile, or not ours
    }
  });
}

/**
 * The org this Claude session last connected to on `profile` (a WorkOS org id), from its own binding, else the
 * newest one of the session's servers. undefined: no binding, another profile, or one written without an org (an
 * older server).
 */
export function sessionOrg(profile: string): string | undefined {
  const session = claudeSession();
  if (!session) return undefined;
  const mine = readBindings(session)
    .filter((b) => b.profile === profile && b.org)
    .sort((a, b) => Number(b.pid === process.pid) - Number(a.pid === process.pid) || b.mtime - a.mtime);
  return mine[0]?.org;
}

/**
 * Record that this MCP server's session is on `profile` (a name, never a token) and the org it connected to (an id).
 * `org` undefined keeps the org the session recorded for that profile, null records none. The file outlives the server: the
 * session's next server (a /mcp reconnect, a crash, --resume) starts on it. The files of the session's gone servers
 * go (this one now carries the session's profile), and so does every session idle for SESSION_KEEP_MS. Outside
 * Claude Code nothing is written. Throws when the write fails, after removing this server's old file.
 */
export function writeSessionBinding(profile: string, org?: string | null): void {
  const session = claudeSession();
  if (!session) return;
  const kept = org === undefined ? sessionOrg(profile) : (org ?? undefined);
  const dir = join(SESSIONS_DIR, session);
  const file = join(dir, `${process.pid}.json`);
  try {
    ensureCredentialsDir();
    mkdirSync(SESSIONS_DIR, { recursive: true, mode: 0o700 });
    mkdirSync(dir, { recursive: true, mode: 0o700 });
    writeAtomic(file, kept ? { profile, org: kept } : { profile });
    for (const b of readBindings(session)) if (b.pid !== process.pid && !pidAlive(b.pid)) rmSync(join(dir, `${b.pid}.json`), { force: true });
    for (const other of readdirSync(SESSIONS_DIR)) {
      const bs = other === session ? [] : readBindings(other);
      if (bs.length && bs.every((b) => !pidAlive(b.pid) && Date.now() - b.mtime > SESSION_KEEP_MS))
        rmSync(join(SESSIONS_DIR, other), { recursive: true, force: true });
    }
  } catch (e) {
    rmSync(file, { force: true });
    throw e;
  }
}

/**
 * The login profile of the Claude session this process runs in: the profile of its live MCP servers, else (none
 * running: between a restart's exit and start, or a resumed session) the one its servers recorded last. undefined
 * outside Claude Code or when no server of the session recorded one. Throws when live servers name different profiles
 * (two TurboTwin servers switched apart): a script never guesses between two platform accounts.
 */
export function sessionProfile(): string | undefined {
  const session = claudeSession();
  if (!session) return undefined;
  const all = readBindings(session);
  // A gone server's pid reused by another process counts as live. It names a profile this session was on, so the
  // worst case is a false "different profiles" refusal, which TT_PROFILE or a switch_login_profile clears.
  const live = new Set(all.flatMap((b) => (pidAlive(b.pid) ? [b.profile] : [])));
  if (live.size > 1) {
    throw new Error(
      `This Claude session has TurboTwin servers on different login profiles (${[...live].join(', ')}). ` +
        'Call switch_login_profile with the same profile on each of them, or set TT_PROFILE.',
    );
  }
  return live.size ? [...live][0] : all.sort((a, b) => b.mtime - a.mtime)[0]?.profile;
}

/** Throws on a corrupt store; callers surface it. */
export const loadCredentials = (name: string = profileName()): Credentials | null => readStore().profiles[name] ?? null;

/** Locked read-modify-write of the store (rewrites the mirror too). */
export const updateStore = (mutate: (s: ProfileStore) => void): Promise<void> =>
  withLock(async () => {
    const s = readStore();
    mutate(s);
    writeStore(s);
  });

/** Move a v1 credentials.json login into profiles.json (moves the refresh token out of the mirror). */
export async function ensureMigrated(): Promise<void> {
  if (existsSync(PROFILES_FILE) || Object.keys(readStore().profiles).length === 0) return;
  await withLock(async () => {
    const s = readStore();
    // only a store that holds the login: writing an empty one would delete the mirror, and with it the refresh token
    if (!existsSync(PROFILES_FILE) && Object.keys(s.profiles).length) writeStore(s);
  });
}

/** The login CLI as a shell command that works where this server runs: login.js is next to the bundle's index.js
 *  (the Claude Code plugin and the npm package alike), and a source checkout runs src/login.ts. */
function loginCli(): string {
  if (process.env.TT_MCP_BUNDLE === '1') return `node "${join(dirname(fileURLToPath(import.meta.url)), 'login.js')}"`;
  return 'in mcp-server/ of a TurboTwin checkout: npx tsx src/login.ts';
}

/** A login command for the user. In a Claude Code session: the plugin's /tt-login, and the CLI for a session with
 *  no plugin. Anywhere else: the CLI alone, because an agent repeats the first command it reads (Codex told its
 *  user to run /tt-login, which only Claude Code has). */
export function ttLogin(args = ''): string {
  const a = args ? ` ${args}` : '';
  return claudeSession() ? `/tt-login${a} (without the Claude Code plugin: ${loginCli()}${a})` : `${loginCli()}${a}`;
}

/** The one sentence every "not logged in" path returns. */
export function loginHint(name: string, reason?: string): string {
  let s: ProfileStore | undefined;
  try {
    s = readStore();
  } catch {
    /* reason says so */
  }
  if (s && Object.keys(s.profiles).length === 0) return `TurboTwin has no login yet. Ask the user to run: ${ttLogin('--url <your instance URL>')}`;
  const head = `TurboTwin needs a login for profile '${name}'${reason ? ` (${reason})` : ''}.`;
  // A first login (--url) names an instance: only the user may pick one, never a tool result or a file.
  return s?.profiles[name] ? `${head} Run: ${selfLogin(name)}` : `${head} Ask the user to run: ${ttLogin(`${name} --url <your instance URL>`)}`;
}

/** A login of a SAVED profile (its instance is already known), which the model may start itself. The flags are the
 *  ones the tt-auth skill of the Claude Code plugin gives: a client with no skill has only this sentence. */
export function selfLogin(args: string): string {
  return `${ttLogin(args)}. You may start it yourself (Claude Code plugin: the tt-auth skill): run the command with --device --no-activate in the background, show the user the Sign-in URL and Code, they confirm in the browser. Once, never in a loop.`;
}

// --- Token expiry and refresh ---

/** Check if a token is expired (with 30s buffer). */
export function isTokenExpired(creds: Credentials): boolean {
  const exp = creds.expires_at ?? decodeJwtExp(creds.access_token);
  if (!exp) return false; // Can't determine, assume valid
  return Date.now() / 1000 >= exp - EXPIRY_BUFFER_SECONDS;
}

type Post = { ok: true; access_token: string; refresh_token?: string } | { ok: false; transient: boolean; error?: string; reason: string };

async function postRefresh(p: Credentials, org?: string): Promise<Post> {
  try {
    const res = await fetch(`${p.api_base ?? WORKOS_API_BASE}/user_management/authenticate`, {
      method: 'POST',
      headers: { 'Content-Type': 'application/json', Accept: 'application/json' },
      body: JSON.stringify({ client_id: p.client_id, grant_type: 'refresh_token', refresh_token: p.refresh_token, ...(org && { organization_id: org }) }),
      signal: AbortSignal.timeout(6000),
    });
    const body = (await res.json().catch(() => ({}))) as Record<string, unknown>;
    if (res.ok && typeof body.access_token === 'string') {
      return { ok: true, access_token: body.access_token, refresh_token: typeof body.refresh_token === 'string' ? body.refresh_token : undefined };
    }
    const error = typeof body.error === 'string' ? body.error : undefined;
    // WorkOS session-resilience: 400 invalid_grant is terminal; 408, 429 and 5xx are retried with the same token
    return {
      ok: false,
      transient: res.status === 408 || res.status === 429 || res.status >= 500,
      error,
      reason: `HTTP ${res.status}${error ? ` ${error}` : ''}`,
    };
  } catch (e) {
    return { ok: false, transient: true, reason: `network: ${(e as Error).name}` }; // never log bodies or tokens
  }
}

export type RefreshResult = { ok: true; creds: Credentials; refreshed: boolean } | { ok: false; terminal: boolean; reason: string };

/**
 * The only refresher. Under profiles.lock: re-read, skip if fresh (another
 * process already refreshed), POST with up to 3 attempts inside WorkOS's 30 s
 * replay grace, write atomically. organizationId switches the session's org.
 */
export function refreshProfile(name: string, organizationId?: string): Promise<RefreshResult> {
  return withLock(async (): Promise<RefreshResult> => {
    const p = readStore().profiles[name];
    if (!p?.refresh_token) return { ok: false, terminal: true, reason: 'no refresh token' };
    // Skip-if-fresh assumes an access token lives longer than 150 s (WorkOS issues 5 minutes by default). A shorter
    // lifetime still works: every call then refreshes.
    if (!organizationId && (p.expires_at ?? 0) - Date.now() / 1000 > 150) return { ok: true, creds: p, refreshed: false };
    let r = await postRefresh(p, organizationId);
    // WorkOS's 30 s replay grace starts at the exchange: replay a lost response with the SAME token inside it (worst case 6+2+6+4+6 = 24 s)
    for (const wait of [2000, 4000]) {
      if (r.ok || !r.transient) break;
      await sleep(wait);
      r = await postRefresh(p, organizationId);
    }
    // Re-read after the network I/O and write back only this profile, and only while it still holds the refresh
    // token just sent: a holder whose lock was broken under it must not undo another process's rotation.
    const s = readStore();
    const cur = s.profiles[name];
    if (!cur || cur.refresh_token !== p.refresh_token) {
      return cur && !organizationId && !isTokenExpired(cur)
        ? { ok: true, creds: cur, refreshed: false }
        : { ok: false, terminal: false, reason: 'the login profile changed during the refresh — retry' };
    }
    if (r.ok) {
      const next: Credentials = {
        ...cur,
        access_token: r.access_token,
        refresh_token: r.refresh_token ?? cur.refresh_token,
        expires_at: localExpiry(r.access_token),
      };
      if (organizationId) {
        next.org_id = decodeJwtOrgId(r.access_token) ?? organizationId;
        delete next.org_name;
        delete next.project_name;
      }
      s.profiles[name] = next;
      writeStore(s);
      return { ok: true, creds: next, refreshed: true };
    }
    if (r.error === 'invalid_grant' && !organizationId) {
      delete cur.refresh_token;
      writeStore(s);
    } // dead chain: stop every process replaying it
    return { ok: false, terminal: !r.transient, reason: r.reason };
  });
}

// --- Main token resolution ---

export interface ResolvedToken {
  token: string;
  source: 'env' | 'cache' | 'refreshed';
}

export type TokenResult = ResolvedToken | { token: null; terminal: boolean; reason: string };

/** STDB_TOKEN env → the profile's cached token → locked refresh → reason. */
export async function resolveToken(name: string = profileName()): Promise<TokenResult> {
  if (process.env.STDB_TOKEN) return { token: process.env.STDB_TOKEN, source: 'env' };
  const p = loadCredentials(name);
  if (!p) return { token: null, terminal: true, reason: 'not logged in' };
  if (!isTokenExpired(p)) return { token: p.access_token, source: 'cache' };
  const r = await refreshProfile(name);
  return r.ok ? { token: r.creds.access_token, source: r.refreshed ? 'refreshed' : 'cache' } : { token: null, terminal: r.terminal, reason: r.reason };
}

// --- Proactive token refresh ---
//
// SpacetimeDB doesn't renegotiate a token mid-connection, so each MCP refreshes
// its bound profile ~120 s before expiry (min 30 s). The profiles.json watcher
// in index.ts then swaps the new token into the connections. Transient failures
// back off 30/60/120/300 s with the same refresh token; only a terminal failure
// (invalid_grant, no refresh token) stops the loop and gates the tools.

let _timer: ReturnType<typeof setTimeout> | null = null;
let _started = false;
let _gen = 0;
let _failures = 0;
let _getName: () => string = profileName;
let _logger: SdkLogger | null = null;
let _onTerminal: ((m: string) => void) | undefined;

/** Cancel the background refresh loop (shutdown, profile switch). */
export function stopProactiveTokenRefresh(): void {
  _started = false;
  _gen++;
  if (_timer) {
    clearTimeout(_timer);
    _timer = null;
  }
}

/** Start the loop for the profile getName() names. A second call does nothing until stop. */
export function startProactiveTokenRefresh(getName: () => string, logger?: SdkLogger, onTerminal?: (m: string) => void): void {
  if (_started) return;
  _started = true;
  _gen++;
  _failures = 0;
  _getName = getName;
  _logger = logger ?? null;
  _onTerminal = onTerminal;
  schedule();
}

function schedule(delayS?: number): void {
  if (!_started) return;
  const name = _getName();
  let p: Credentials | null = null;
  let why: string | undefined;
  try {
    p = loadCredentials(name);
  } catch (e) {
    why = (e as Error).message;
  }
  if (!p?.refresh_token) {
    _logger?.warn(`[token-refresh] ${loginHint(name, why)}`);
    _started = false;
    return;
  }
  const exp = p.expires_at ?? decodeJwtExp(p.access_token) ?? 0;
  const secs = delayS ?? Math.max(30, exp - Math.floor(Date.now() / 1000) - 120);
  if (_timer) clearTimeout(_timer);
  const gen = _gen;
  _timer = setTimeout(() => void run(gen), secs * 1000);
  _timer.unref?.();
}

async function run(gen: number): Promise<void> {
  _timer = null;
  if (!_started || gen !== _gen) return;
  const name = _getName();
  const r: RefreshResult = await refreshProfile(name).catch((e: Error) => ({ ok: false as const, terminal: false, reason: e.message })); // busy lock = transient
  if (!_started || gen !== _gen) return; // stopped or restarted meanwhile
  if (r.ok) {
    _failures = 0;
    if (r.refreshed) _logger?.info(`[token-refresh] ${name}: access token refreshed`);
    schedule();
  } else if (r.terminal) {
    const m = loginHint(name, r.reason);
    _logger?.warn(`[token-refresh] ${m}`);
    _onTerminal?.(m);
    _started = false;
  } else {
    const wait = [30, 60, 120, 300][Math.min(_failures++, 3)];
    _logger?.warn(`[token-refresh] ${name}: ${r.reason} — retrying in ${wait}s with the same refresh token`);
    schedule(wait);
  }
}

const _keepWarmFailedAt = new Map<string, number>();

/**
 * Run every minute by each MCP server. Refreshes the ACTIVE profile before it expires, so the credentials.json
 * mirror scripts read stays usable even when no session is bound to it, and any profile idle for 12 h, so an
 * unused platform account's login outlives the WorkOS inactivity timeout. A failed profile waits 5 min.
 */
export async function keepWarm(logger?: SdkLogger): Promise<void> {
  let s: ProfileStore;
  try {
    s = readStore();
  } catch {
    return;
  }
  const now = Date.now() / 1000;
  for (const [name, p] of Object.entries(s.profiles)) {
    const left = (p.expires_at ?? 0) - now;
    const due = name === s.active ? left < 150 : left < -12 * 3600;
    if (!p.refresh_token || !due || now - (_keepWarmFailedAt.get(name) ?? 0) < 300) continue;
    const r = await refreshProfile(name).catch((e: Error) => ({ ok: false as const, terminal: false, reason: e.message }));
    if (r.ok) _keepWarmFailedAt.delete(name);
    else {
      _keepWarmFailedAt.set(name, now);
      logger?.warn(`[keep-warm] ${name}: ${r.reason}`);
    }
  }
}
