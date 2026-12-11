#!/usr/bin/env node

/**
 * Print a login profile's access token for a script: by default the profile of
 * the Claude Code session the script runs in, so two sessions on two platform
 * accounts never hand each other's token to their scripts.
 *
 * Usage: tt-token [--profile <name>] [--json]
 *
 *   TT_TOKEN=$(tt-token) python3 my_script.py
 *
 * Profile: --profile, else TT_PROFILE, else the profile this session's
 * TurboTwin MCP servers are bound to (~/.turbotwin/sessions/<session id>/,
 * auth.ts sessionProfile), else the active profile, with a warning inside a
 * Claude session (another session may have switched it). Servers of one
 * session on two profiles: it fails.
 *
 * The token comes from the MCP's own resolveToken: a cached token, or one
 * refresh under the shared lock. --json prints {profile, access_token,
 * server_url, platform_db, org_id, expires_at}; send the token only to that
 * server. Never prints a refresh token. Exit 1 with the reason on stderr.
 */

import { claudeSession, decodeJwtOrgId, ensureMigrated, loadCredentials, loginHint, profileName, resolveToken, sessionProfile } from './auth.js';

function fail(msg: string): never {
  console.error(msg);
  process.exit(1);
}

async function main(): Promise<void> {
  const argv = process.argv.slice(2);
  let flag: string | undefined;
  let json = false;
  for (let i = 0; i < argv.length; i++) {
    if (argv[i] === '--profile') flag = argv[++i] || fail('--profile needs a name');
    else if (argv[i] === '--json') json = true;
    else fail(`Unknown argument ${argv[i]}. Usage: tt-token [--profile <name>] [--json]`);
  }
  // A login profile's token: an STDB_TOKEN, when set, is already in the caller's env.
  delete process.env.STDB_TOKEN;
  // A session whose TurboTwin servers recorded no binding (none ran, or one from plugin 0.8.0 or older) gets the
  // active profile with this warning. The active profile is whichever one another session activated last.
  if (!flag && !process.env.TT_PROFILE && claudeSession() && !sessionProfile()) {
    console.error(
      'warning: this Claude session has no TurboTwin login profile bound (its TurboTwin MCP server records none), so this ' +
        'is the ACTIVE profile, which another session may have switched. Run /tt-login <profile>, start the session ' +
        'with TT_PROFILE=<profile> claude, or pass --profile <name>.',
    );
  }
  await ensureMigrated();
  const name = flag ?? profileName();
  const r = await resolveToken(name);
  if (r.token === null) fail(r.terminal ? loginHint(name, r.reason) : `Could not refresh login profile '${name}' (${r.reason}); retry in a minute.`);
  if (!json) {
    process.stdout.write(r.token);
    return;
  }
  const p = loadCredentials(name);
  console.log(
    JSON.stringify({
      profile: name,
      access_token: r.token,
      server_url: p?.server_url ?? null,
      platform_db: p?.platform_db ?? null,
      org_id: decodeJwtOrgId(r.token) ?? null,
      expires_at: p?.expires_at ?? null,
    }),
  );
}

main().catch((error: unknown) => fail(error instanceof Error ? error.message : String(error)));
