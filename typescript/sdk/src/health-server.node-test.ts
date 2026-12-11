/**
 * HealthServer route dispatch.
 *
 * Extra routes are caller-supplied. These guard the probe routes and custom
 * route dispatch — a container whose
 * health probe 404s gets killed by the orchestrator.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { HealthServer } from './service/health-server.js';

const PORT = 31_117;

test('serves /health and / from getStatus, extra routes from the caller, 404 otherwise', async () => {
  const server = new HealthServer(() => ({ status: 'healthy', agents: [{ name: 'knowledge' }] }), {
    '/agents': () => ({ agents: [{ name: 'knowledge' }] }),
  });
  server.start(PORT);

  try {
    const get = async (path: string) => {
      const res = await fetch(`http://localhost:${PORT}${path}`);
      return { status: res.status, body: (await res.json()) as Record<string, unknown> };
    };

    const health = await get('/health');
    assert.equal(health.status, 200);
    assert.equal(health.body.status, 'healthy');

    const root = await get('/');
    assert.equal(root.status, 200, 'orchestrator probes / as often as /health');

    // A consumer may opt into custom routes independently of AgentRunner.
    const agents = await get('/agents');
    assert.equal(agents.status, 200);
    assert.deepEqual(agents.body, { agents: [{ name: 'knowledge' }] });

    const missing = await get('/nope');
    assert.equal(missing.status, 404);
  } finally {
    await server.stop();
  }
});

test('a container with no extra routes still answers /health', async () => {
  const server = new HealthServer(() => ({ status: 'ok', tick: 42 }));
  server.start(PORT + 1);
  try {
    const res = await fetch(`http://localhost:${PORT + 1}/health`);
    assert.equal(res.status, 200);
    assert.deepEqual(await res.json(), { status: 'ok', tick: 42 });
  } finally {
    await server.stop();
  }
});

/**
 * The status code used to be hardcoded 200, so a consumer could compute an honest
 * status and have it land only in the BODY — which no container probe reads. A
 * service alive but doing nothing was indistinguishable from a healthy one, and
 * nothing a consumer could express could fail the probe.
 *
 * Load-bearing because of the schema-drift disconnect: a row that no longer
 * decodes against the bindings closes the connection, which leaves the process alive and deliberately not reconnecting, so without a
 * failing probe the container idles silently AND the crash-loop rescue never arms
 * (it only fires for a container that actually fails).
 */
test('an explicitly unhealthy payload fails the probe; every legacy value still passes', async () => {
  const port = 31_118;
  let payload: unknown = { status: 'healthy' };
  const server = new HealthServer(() => payload);
  server.start(port);

  try {
    const code = async () => (await fetch(`http://localhost:${port}/health`)).status;

    // Every status value any consumer emitted before this existed.
    for (const status of ['healthy', 'ok', 'starting']) {
      payload = { status };
      assert.equal(await code(), 200, `${status} must stay 200 (no probe behaviour change)`);
    }

    payload = { status: 'unhealthy' };
    assert.equal(await code(), 503, 'drifted/idle service must fail the probe');

    payload = { healthy: false };
    assert.equal(await code(), 503, 'the boolean spelling works too');

    // A payload with no status field at all (e.g. the /agents route shape).
    payload = { agents: [] };
    assert.equal(await code(), 200);
  } finally {
    await server.stop();
  }
});

test('an explicit statusCode predicate overrides the default', async () => {
  const port = 31_119;
  const server = new HealthServer(
    () => ({ connected: false }),
    {},
    { statusCode: (p) => ((p as { connected?: boolean }).connected ? 200 : 503) },
  );
  server.start(port);
  try {
    assert.equal((await fetch(`http://localhost:${port}/health`)).status, 503);
  } finally {
    await server.stop();
  }
});
