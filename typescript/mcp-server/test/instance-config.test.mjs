/**
 * Unit test for resolveInstanceConfig.
 * Serves a fake webclient /config.json from a throwaway local http server and
 * asserts the domain → endpoint mapping (serverUrl / workosClientId / derived
 * platformDb) and the fail-closed null returns.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createServer } from 'node:http';
import { resolveInstanceConfig, resolveEndpoint, redirectUriForPort, REGISTERED_CALLBACK_PORTS } from '../src/auth.ts';
import { errorHtml } from '../src/org-switch.ts';

/** Spin up a throwaway http server; returns { origin, close }. */
async function serve(handler) {
  const server = createServer(handler);
  await new Promise((resolve) => server.listen(0, '127.0.0.1', resolve));
  const { port } = server.address();
  return {
    origin: `http://127.0.0.1:${port}`,
    close: () => new Promise((r) => server.close(r)),
  };
}

/** Serve `body` (an object → JSON) at /config.json, 404 elsewhere. */
function configHandler(body) {
  return (req, res) => {
    if (req.url === '/config.json') {
      res.writeHead(200, { 'Content-Type': 'application/json' });
      res.end(JSON.stringify(body));
    } else {
      res.writeHead(404);
      res.end('not found');
    }
  };
}

test('resolveInstanceConfig maps a served config.json (RuntimeConfig shape)', async () => {
  const srv = await serve(
    configHandler({
      serverUrl: 'https://cluster.example.cloud',
      stamp: 'acme',
      workos: {
        clientId: 'client_ACME123',
        launcherClientId: 'client_ACMELAUNCH',
        redirectUri: 'https://acme.example/callback',
      },
      appName: 'Acme',
      enableSchemaDrop: false,
    }),
  );
  try {
    // Trailing slash tolerated; https origin is derived.
    const got = await resolveInstanceConfig(`${srv.origin}/`);
    assert.deepEqual(got, {
      serverUrl: 'https://cluster.example.cloud',
      workosClientId: 'client_ACME123',
      platformDb: 'acme-platform', // DERIVED, never in config.json
    });
  } finally {
    await srv.close();
  }
});

test('resolveInstanceConfig returns null on 404', async () => {
  const srv = await serve((req, res) => {
    res.writeHead(404);
    res.end('nope');
  });
  try {
    assert.equal(await resolveInstanceConfig(srv.origin), null);
  } finally {
    await srv.close();
  }
});

test('resolveInstanceConfig fails closed on missing required fields', async () => {
  // Has serverUrl but no instance id / clientId → must not half-resolve.
  const srv = await serve(configHandler({ serverUrl: 'https://x.cloud', appName: 'X' }));
  try {
    assert.equal(await resolveInstanceConfig(srv.origin), null);
  } finally {
    await srv.close();
  }
});

test('resolveInstanceConfig returns null on a dead host / bad input', async () => {
  assert.equal(await resolveInstanceConfig(''), null);
  // Nothing listening on this port → fetch rejects → caught → null.
  assert.equal(await resolveInstanceConfig('http://127.0.0.1:1'), null);
});

test('resolveEndpoint: credentials.json (from tt-login --url) wins over env + default', () => {
  const prev = process.env.STDB_URI;
  process.env.STDB_URI = 'wss://env.example'; // must be ignored when creds carry an instance
  try {
    const got = resolveEndpoint({
      access_token: 't',
      token_type: 'Bearer',
      api_base: 'x',
      client_id: 'c',
      redirect_uri: 'r',
      created_at: 0,
      server_url: 'https://acme.example.com',
      platform_db: 'acme-platform',
    });
    assert.deepEqual(got, { serverUri: 'wss://acme.example.com', platformDb: 'acme-platform' });
  } finally {
    if (prev === undefined) delete process.env.STDB_URI;
    else process.env.STDB_URI = prev;
  }
});

test("resolveEndpoint: an STDB_TOKEN (no creds) gets only the env's server, never a built-in one", () => {
  const prev = process.env.STDB_URI;
  try {
    delete process.env.STDB_URI;
    assert.deepEqual(resolveEndpoint(null), { serverUri: '', platformDb: 'turbotwin-platform' }); // '' = session.ts refuses
    process.env.STDB_URI = 'wss://your-instance.example.com';
    assert.equal(resolveEndpoint(null).serverUri, 'wss://your-instance.example.com');
  } finally {
    if (prev === undefined) delete process.env.STDB_URI;
    else process.env.STDB_URI = prev;
  }
});

test('resolveInstanceConfig refuses a plain-http instance or serverUrl; loopback http is allowed', async () => {
  const realFetch = globalThis.fetch;
  let calls = 0;
  globalThis.fetch = (...a) => {
    calls++;
    return realFetch(...a);
  };
  try {
    assert.equal(await resolveInstanceConfig('http://your-instance.example.com'), null);
    assert.equal(calls, 0, 'a plain-http instance is never fetched');
  } finally {
    globalThis.fetch = realFetch;
  }
  const cfg = { stamp: 'acme', workos: { clientId: 'client_ACME' } };
  for (const [serverUrl, ok] of [
    ['http://cluster.example', false],
    ['http://127.0.0.1:3000', true],
    ['http://[::1]:3000', true],
    ['https://cluster.example', true],
  ]) {
    const srv = await serve(configHandler({ ...cfg, serverUrl }));
    try {
      const got = await resolveInstanceConfig(srv.origin); // http://127.0.0.1 origin: allowed
      assert.equal(got?.serverUrl ?? null, ok ? serverUrl : null, serverUrl);
    } finally {
      await srv.close();
    }
  }
});

test('resolveEndpoint refuses a saved profile whose server is plain http; loopback http is allowed', () => {
  const creds = (server_url) => ({
    access_token: 't',
    token_type: 'Bearer',
    api_base: 'x',
    client_id: 'c',
    created_at: 0,
    server_url,
    platform_db: 'acme-platform',
  });
  assert.throws(() => resolveEndpoint(creds('http://cluster.example')), /is not https/);
  assert.equal(resolveEndpoint(creds('http://127.0.0.1:3000')).serverUri, 'ws://127.0.0.1:3000');
});

test('resolveInstanceConfig refuses an instance id that is not [a-z0-9-]{1,40}', async () => {
  for (const [id, ok] of [
    ['acme-2', true],
    ['../../x', false],
    ['Acme', false],
    ['x\u001b[31m', false],
    ['a'.repeat(41), false],
  ]) {
    const srv = await serve(configHandler({ serverUrl: 'https://cluster.example', stamp: id, workos: { clientId: 'client_ACME' } }));
    try {
      assert.equal((await resolveInstanceConfig(srv.origin))?.platformDb ?? null, ok ? `${id}-platform` : null, id);
    } finally {
      await srv.close();
    }
  }
});

test("errorHtml escapes the callback's error_description", () => {
  const html = errorHtml('<script>alert("x")</script> & \'q\'');
  assert.ok(!html.includes('<script>'));
  assert.match(html, /&#60;script&#62;alert\(&#34;x&#34;\)&#60;\/script&#62; &#38; &#39;q&#39;/);
});

test('redirectUriForPort uses 127.0.0.1, the only plain-http redirect WorkOS production accepts', () => {
  for (const port of REGISTERED_CALLBACK_PORTS) {
    assert.equal(redirectUriForPort(port), `http://127.0.0.1:${port}/callback`);
  }
});
