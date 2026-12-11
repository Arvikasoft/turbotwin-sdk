/**
 * The suite's own isolation: every test file runs with a throwaway home that
 * os.homedir() follows on every OS, and with BROWSER=none (test/setup-home.mjs).
 * On Windows os.homedir() reads USERPROFILE and ignores HOME, so a suite that set
 * only HOME used the developer's real ~/.turbotwin, and tt-login runs with its
 * fake client ids opened WorkOS "Invalid client ID" pages in the browser.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync } from 'node:fs';
import { homedir, tmpdir } from 'node:os';
import { join } from 'node:path';
import { homeEnv } from './temp-home.mjs';
import { browserCommandFor } from '../src/org-switch.ts';

test('a test file starts with a temp home that os.homedir() follows', () => {
  assert.equal(homedir(), process.env.HOME);
  assert.ok(homedir().startsWith(tmpdir()), `${homedir()} is not under ${tmpdir()}`);
});

test('a child process given homeEnv(home) has that home', () => {
  const home = mkdtempSync(join(tmpdir(), 'tt-child-home-'));
  const seen = execFileSync(process.execPath, ['-e', "process.stdout.write(require('node:os').homedir())"], {
    env: { ...process.env, ...homeEnv(home) },
  }).toString();
  assert.equal(seen, home);
});

test('with BROWSER=none a sign-in URL is printed, never opened', () => {
  const url = 'https://api.workos.com/user_management/authorize?client_id=client_test';
  assert.equal(process.env.BROWSER, 'none');
  assert.equal(browserCommandFor(url), null);
  assert.ok(browserCommandFor(url, {}), 'without BROWSER=none an https WorkOS URL opens');
  assert.ok(browserCommandFor('https://example-12.authkit.app/device', {}), 'an AuthKit URL opens');
  assert.equal(browserCommandFor('https://example.com/authorize', {}), null, 'only WorkOS and AuthKit hosts open');
  assert.equal(browserCommandFor('http://api.workos.com/authorize', {}), null, 'only https opens');
  assert.equal(browserCommandFor('not a url', {}), null);
});
