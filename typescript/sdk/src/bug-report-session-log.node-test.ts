/**
 * Session log under a (faked) browser surface. Pins the bug-report context
 * that is hard to see in a live session: route changes land in session.log,
 * and the system-info header carries the build, the hardware line and the
 * per-module connection state with its release aging rule.
 *
 * Own file on purpose: `installSessionLog` installs once per module instance,
 * and `bug-report.node-test.ts` installs it without a window.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { installSessionLog, getSessionLogText, noteConnectionState } from './bug-report';

const loc = { href: 'https://x.test/a', hostname: 'x.test', pathname: '/a', search: '', hash: '' };
const g = globalThis as Record<string, unknown>;
g.location = loc;
g.window = {
  location: loc,
  addEventListener: () => {},
  screen: { width: 1, height: 1 },
  devicePixelRatio: 1,
  innerWidth: 1,
  innerHeight: 1,
};
Object.defineProperty(globalThis, 'navigator', {
  value: { userAgent: 'ua', language: 'en', onLine: true, hardwareConcurrency: 8 },
  configurable: true,
});
g.history = {
  pushState: () => {
    loc.pathname = '/b';
    loc.search = '?q=1';
  },
  replaceState: () => {},
};

test('route changes and connection state reach the session log', () => {
  installSessionLog({ appName: 'Test app', build: 'abc1234' });
  history.pushState(null, '', '/b?q=1');
  noteConnectionState('org-core', 'disconnected');
  noteConnectionState('old-org', 'released');
  noteConnectionState('new-org', 'released');
  const text = getSessionLogText();
  assert.match(text, /NAV +\/b\?q=1$/m);
  assert.match(text, /^Build: abc1234$/m);
  assert.match(text, /^CPU: 8$/m);
  assert.match(text, /^Connections: org-core=disconnected \d+s ago, old-org=released \d+s ago, new-org=released \d+s ago$/m);

  // A release ages out of the summary after ten minutes; a drop never does.
  const realNow = Date.now;
  Date.now = () => realNow() + 11 * 60_000;
  try {
    noteConnectionState('new-org', 'released');
    assert.match(getSessionLogText(), /^Connections: org-core=disconnected \d+s ago, new-org=released \d+s ago$/m);
  } finally {
    Date.now = realNow;
  }
});
