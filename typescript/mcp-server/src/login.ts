#!/usr/bin/env node

/**
 * TurboTwin CLI login command.
 *
 * Usage: tt-login [profile] [--url <instance URL>] [--org <org_id>] [--client-id <id>] [--browser | --device] [--no-activate] | --status
 *
 * A login profile is one WorkOS login session for one platform account. Its
 * refresh token lives only in ~/.turbotwin/profiles.json; credentials.json
 * mirrors the active profile without it.
 *
 *   tt-login --url <URL>           first login: the platform account at that instance URL
 *                                  (https://<URL>/config.json names its server and WorkOS client)
 *   tt-login                       this Claude session's profile, else the active one (silent refresh while its login lives)
 *   tt-login <profile>             log in and make it the active profile: where NEW sessions start (no browser while
 *                                  its login lives). Running sessions keep theirs; /tt-login moves its own by switch_login_profile
 *   tt-login <name> --url <URL>    a named login for the platform account at that instance URL
 *   --org <org_id>                 sign in to (or switch the profile to) that org
 *   --client-id <id>               the WorkOS client for a new profile
 *   --browser                      loopback browser login instead of a device code
 *   --device                       a device code only: fail instead of falling back to the browser callback
 *                                  (a login Claude starts itself: the code page needs the user's click)
 *   --no-activate                  log in or refresh the profile but keep the active profile as it is
 *   --status                       list profiles (never prints a token)
 *
 * A profile records its platform account and WorkOS client when it is created
 * and never changes them; an unknown name without --url fails closed (unless
 * the env names a default instance: STDB_URI + WORKOS_CLIENT_ID). The
 * interactive part runs under ~/.turbotwin/login.lock, so concurrent logins
 * share one browser confirmation.
 */

import {
  DEFAULT_INSTANCE,
  LOGIN_LOCK_FILE,
  decodeJwtClaims,
  decodeJwtOrgId,
  defaultProfileName,
  ensureMigrated,
  isSecureUrl,
  profileName,
  readStore,
  refreshProfile,
  resolveEndpoint,
  resolveInstanceConfig,
  resolveOrgInfo,
  updateStore,
  withLock,
  type Credentials,
} from './auth.js';
import { DeviceAuthUnavailable, performBrowserAuth, performDeviceAuth } from './org-switch.js';

interface Args {
  profile?: string;
  url?: string;
  org?: string;
  clientId?: string;
  browser: boolean;
  device: boolean;
  status: boolean;
  noActivate: boolean;
}

function parseArgs(argv: string[]): Args {
  const a: Args = { browser: false, device: false, status: false, noActivate: false };
  for (let i = 0; i < argv.length; i++) {
    const v = argv[i];
    if (v === '--url') a.url = argv[++i];
    else if (v === '--org') a.org = argv[++i];
    else if (v === '--client-id') a.clientId = argv[++i];
    else if (v === '--browser') a.browser = true;
    else if (v === '--device') a.device = true;
    else if (v === '--status') a.status = true;
    else if (v === '--no-activate') a.noActivate = true;
    else if (v.startsWith('--')) throw new Error(`Unknown option ${v}`);
    else a.profile ??= v;
  }
  return a;
}

function printStatus(): void {
  const s = readStore();
  const now = Date.now() / 1000;
  const names = Object.keys(s.profiles);
  if (names.length === 0) console.log('No login profiles. Run /tt-login --url <your instance URL> to create one.');
  for (const name of names) {
    const p = s.profiles[name];
    const c = decodeJwtClaims(p.access_token);
    const left = (p.expires_at ?? c.exp ?? 0) - now;
    console.log(
      [
        `${s.active === name ? '*' : ' '} ${name}`,
        `instance=${(p.platform_db ?? '?').replace(/-platform$/, '')}`,
        `user=${c.email ?? c.sub ?? '?'}`,
        `org=${p.org_name ?? p.org_id ?? '-'}`,
        `token=${left > 0 ? `${Math.round(left / 60)} min` : 'expired'}`,
        `refresh=${p.refresh_token ? 'yes' : `NO — run /tt-login ${name}`}`,
        `client=${p.client_id}`,
        `iss=${c.iss ?? '?'}`,
        `session started ${p.created_at ? new Date(p.created_at * 1000).toISOString().slice(0, 10) : '?'}`,
      ].join('  '),
    );
  }
  if (process.env.TT_PROFILE) console.log(`TT_PROFILE=${process.env.TT_PROFILE}`);
}

/** Print why nothing happened and exit 1 (fail closed). */
function refuse(msg: string): never {
  console.log(msg);
  process.exit(1);
}

async function main(): Promise<void> {
  const a = parseArgs(process.argv.slice(2));
  await ensureMigrated();
  if (a.status) {
    printStatus();
    return;
  }

  const store = readStore();
  let name = a.profile ?? (a.url ? undefined : profileName());
  let inst: { serverUrl: string; platformDb: string; clientId: string };
  if (a.url) {
    // plain http only on loopback: every token of this profile goes to that instance's server
    if (/^http:\/\//i.test(a.url.trim()) && !isSecureUrl(a.url.trim())) {
      refuse(`Refusing ${a.url}: TurboTwin logs in only over https (plain http only for localhost). Nothing was changed.`);
    }
    const ic = await resolveInstanceConfig(a.url);
    if (!ic) refuse(`Could not read ${a.url}/config.json, or it names a server that is not https — check your instance URL. Nothing was changed.`);
    console.log(`  Instance: ${a.url} (server ${ic.serverUrl})`);
    name ??= ic.platformDb.replace(/-platform$/, '');
    inst = { serverUrl: ic.serverUrl, platformDb: ic.platformDb, clientId: ic.workosClientId };
  } else {
    const e = store.profiles[name!];
    if (e?.server_url && e.platform_db) inst = { serverUrl: e.server_url, platformDb: e.platform_db, clientId: e.client_id };
    else if (!e && name === defaultProfileName() && DEFAULT_INSTANCE) inst = DEFAULT_INSTANCE;
    else if (!e && !a.profile) refuse('No TurboTwin instance configured - run /tt-login --url <your instance URL>. Nothing was changed.');
    else if (e) refuse(`Login profile '${name}' does not record its platform account — run /tt-login ${name} --url <your instance URL>. Nothing was changed.`);
    else refuse(`Unknown login profile '${name}'. For another platform account run /tt-login ${name} --url <your instance URL>. Nothing was changed.`);
  }
  if (!isSecureUrl(inst.serverUrl)) {
    refuse(`Refusing server ${inst.serverUrl}: TurboTwin sends tokens only over https (plain http only for localhost). Nothing was changed.`);
  }
  const profile = name!;
  const clientId = a.clientId ?? inst.clientId;
  // A profile is one platform account and one WorkOS client for its whole life: re-pointing it would move every
  // session bound to it onto another account. (A pre-profile login without a recorded instance may get one here.)
  const prev = store.profiles[profile];
  if (
    prev &&
    (prev.client_id !== clientId || (prev.platform_db && prev.platform_db !== inst.platformDb) || (prev.server_url && prev.server_url !== inst.serverUrl))
  ) {
    refuse(
      `Login profile '${profile}' is a login for ${prev.platform_db ?? 'another platform account'} on ${prev.server_url ?? '?'} (client ${prev.client_id}). ` +
        `Nothing was changed — pick another profile name, or run /tt-logout ${profile} first.`,
    );
  }
  const sameTarget = (p?: Credentials) => !!p?.refresh_token && p.client_id === clientId && p.platform_db === inst.platformDb;

  // Silent path: the profile's refresh chain still lives.
  const fast = async (): Promise<Credentials | null> => {
    if (!sameTarget(readStore().profiles[profile])) return null;
    const r = await refreshProfile(profile, a.org);
    if (r.ok) return r.creds;
    if (!r.terminal) {
      console.log(`Could not reach WorkOS (${r.reason}). Your login for '${profile}' is intact — retry in a minute.`);
      process.exit(1);
    }
    console.log(`The stored login for '${profile}' is no longer valid (${r.reason}); signing in again.`);
    return null;
  };

  let creds = await fast();
  creds ??= await withLock(
    async () => {
      const again = await fast(); // another login may have finished while we waited
      if (again) return again;
      const wantOrg = a.org ?? readStore().profiles[profile]?.org_id;
      let c = a.browser
        ? null
        : await performDeviceAuth(clientId).catch((e: unknown) =>
            e instanceof DeviceAuthUnavailable && !a.device ? (console.log(`${e.message}; using the browser callback instead.`), null) : Promise.reject(e),
          );
      c ??= await performBrowserAuth({ workosClientId: clientId, organizationId: wantOrg });
      c.server_url = inst.serverUrl; // pinned: every reader aims this profile's token here, whatever its own env says
      c.platform_db = inst.platformDb;
      const fresh = c;
      await updateStore((s) => {
        s.profiles[profile] = fresh;
      }); // persist before anything else can fail
      if (wantOrg && wantOrg !== decodeJwtOrgId(c.access_token)) {
        const r = await refreshProfile(profile, wantOrg);
        if (r.ok) c = r.creds;
        else console.log(`Could not switch to org ${wantOrg} (${r.reason}); keeping the org you signed in to.`);
      }
      return c;
    },
    {
      file: LOGIN_LOCK_FILE,
      staleMs: 7 * 60_000,
      onWait: () => console.log('Another TurboTwin login is waiting for confirmation in your browser — finish that one; this command continues when it does.'),
    },
  );

  if (!a.noActivate)
    await updateStore((s) => {
      s.active = profile;
    });
  const orgId = decodeJwtOrgId(creds.access_token);
  let orgName = creds.org_name;
  if (orgId) {
    const ep = resolveEndpoint(creds);
    const info = await resolveOrgInfo(ep.serverUri, creds.access_token, orgId, ep.platformDb);
    if (info) {
      orgName = info.orgName;
      await updateStore((s) => {
        const p = s.profiles[profile];
        if (p) Object.assign(p, { org_id: orgId, org_name: info.orgName });
      });
    }
  }

  const claims = decodeJwtClaims(creds.access_token);
  console.log('Login successful!');
  console.log(`  User: ${claims.email ?? claims.sub ?? 'unknown'}`);
  if (orgId) console.log(`  Org ID: ${orgId}`);
  if (orgName) console.log(`  Org: ${orgName}`);
  console.log(`  Token expires: ${creds.expires_at ? new Date(creds.expires_at * 1000).toISOString() : 'unknown'}`);
  console.log(`  Profile: ${profile}${a.noActivate ? '' : ' (active)'}`);
}

main().catch((error: unknown) => {
  console.error(error instanceof Error ? error.message : String(error));
  process.exit(1);
});
