/**
 * resolveOrgInfo says why a lookup failed (an expired token, an unknown org, a network error), so the
 * switch never says "the platform module may be unreachable" whatever the platform answered. The
 * reason is one bounded line: it can be the server's text.
 *
 * Run: npm test
 */
import { test, afterAll } from 'vite-plus/test';
import assert from 'node:assert/strict';

const { resolveOrgInfo } = await import('../src/auth.ts');
const realFetch = globalThis.fetch;
afterAll(() => {
  globalThis.fetch = realFetch;
});

async function lookup(reply) {
  globalThis.fetch = async () => reply();
  let why;
  const info = await resolveOrgInfo('wss://cluster.example', 'tok', 'org_1', 'house-platform', (r) => {
    why = r;
  });
  return { info, why };
}

test("a failed lookup says why: the HTTP status and body, the platform's error, a network error", async () => {
  assert.deepEqual(await lookup(() => new Response('Token has expired\n\u001b[2J', { status: 401 })), { info: null, why: 'HTTP 401: Token has expired [2J' });
  assert.deepEqual(await lookup(() => new Response(JSON.stringify({ success: false, error: 'Organization not found' }), { status: 200 })), {
    info: null,
    why: 'the platform answered no org: Organization not found',
  });
  const net = await lookup(() => {
    throw new TypeError('fetch failed');
  });
  assert.deepEqual(net, { info: null, why: 'fetch failed' });
  assert.equal((await lookup(() => new Response('x'.repeat(500), { status: 502 }))).why.length, 200);
});

test('a lookup that answers says nothing', async () => {
  const r = await lookup(() => new Response(JSON.stringify({ success: true, data: { org_name: 'acme', stdb_database_name: 'acme-org' } }), { status: 200 }));
  assert.deepEqual(r, { info: { orgName: 'acme', orgDbName: 'acme' }, why: undefined });
});
