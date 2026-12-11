#!/usr/bin/env node

/**
 * TurboTwin CLI logout command.
 *
 * Removes one login profile from ~/.turbotwin/profiles.json. Logging out of
 * the active profile leaves no active profile (no silent fallback to another
 * platform account) and deletes the credentials.json mirror.
 *
 * Usage: tt-logout [profile]   (default: profileName(), i.e. TT_PROFILE, this Claude session's profile, else the active one)
 */

import { decodeJwtClaims, ensureMigrated, profileName, readStore, updateStore } from './auth.js';

async function main(): Promise<void> {
  await ensureMigrated();
  const name = process.argv[2] ?? profileName();
  const p = readStore().profiles[name];
  if (!p) {
    console.log(`No login profile '${name}'.`);
    return;
  }
  const claims = decodeJwtClaims(p.access_token);
  await updateStore((s) => {
    delete s.profiles[name];
    if (s.active === name) delete s.active;
  });
  console.log(`Logged out of '${name}' (${claims.email ?? claims.sub ?? 'unknown'}).`);
  const s = readStore();
  if (s.active) console.log(`Active profile: ${s.active}`);
  else if (Object.keys(s.profiles).length) console.log(`No active profile — run /tt-login <profile>. Remaining: ${Object.keys(s.profiles).join(', ')}`);
  else console.log('No login left — run /tt-login --url <your instance URL> to log in again.');
}

main().catch((error: unknown) => {
  console.error(error instanceof Error ? error.message : String(error));
  process.exit(1);
});
