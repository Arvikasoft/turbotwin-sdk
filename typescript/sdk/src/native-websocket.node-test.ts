/**
 * The SDK runs on the runtime's own WebSocket. The SpacetimeDB client opens
 * its socket as `new WebSocket(url, protocols)` and sends the bearer token on a
 * separate fetch, so the WebSocket that Node.js 22 and browsers have is enough and
 * the undici polyfill is gone. These pin that: the client opens its socket on the
 * global with a URL and protocols only; no source file or manifest field names
 * undici or replaces the global; the entry point runs the runtime check first; and a
 * runtime with no WebSocket fails at import with a message that says what to use.
 *
 * Nothing here imports the whole SDK: that costs seconds of CPU, and the timing
 * tests that run beside this file in the same suite do not like a busy machine.
 */
import { test, vi, afterEach } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { DbConnection } from './generated/memory/index.js';

type GlobalWithWebSocket = { WebSocket?: unknown };

afterEach(() => {
  vi.unstubAllGlobals();
});

test('the SpacetimeDB client opens its socket on the global WebSocket with a URL and protocols only', async () => {
  let socketOpened!: (args: unknown[]) => void;
  const opened = new Promise<unknown[]>((resolve) => (socketOpened = resolve));
  class RecordingWebSocket {
    binaryType = 'blob';
    protocol = '';
    readyState = 0;
    onopen: unknown = null;
    onclose: unknown = null;
    onmessage: unknown = null;
    onerror: unknown = null;
    constructor(...args: unknown[]) {
      socketOpened(args);
    }
    send() {}
    close() {}
  }
  // The bearer token goes to this fetch, never to the socket.
  const fetched: { url: string; authorization: string | null }[] = [];
  vi.spyOn(globalThis, 'fetch').mockImplementation(async (input, init) => {
    fetched.push({ url: String(input), authorization: new Headers(init?.headers).get('authorization') });
    return new Response(JSON.stringify({ token: 'short-lived' }));
  });
  vi.stubGlobal('WebSocket', RecordingWebSocket);

  const connection = DbConnection.builder()
    .withUri('ws://127.0.0.1:1')
    .withDatabaseName('acme-agents')
    .withToken('long-lived')
    .build();
  try {
    const [url, protocols, ...rest] = await opened;
    assert.deepEqual(rest, [], 'no third argument: no headers and no other undici-only options');
    const socketUrl = new URL(url as string);
    assert.equal(
      `${socketUrl.protocol}//${socketUrl.host}${socketUrl.pathname}`,
      'ws://127.0.0.1:1/v1/database/acme-agents/subscribe',
    );
    assert.equal(socketUrl.searchParams.get('token'), 'short-lived', 'the short-lived token rides in the URL');
    assert.ok(
      Array.isArray(protocols) && protocols.length > 0 && protocols.every((p) => typeof p === 'string'),
      'protocols is a list of names',
    );
    assert.deepEqual(fetched, [{ url: 'http://127.0.0.1:1/v1/identity/websocket-token', authorization: 'Bearer long-lived' }]);
  } finally {
    connection.disconnect();
  }
});

const SRC = fileURLToPath(new URL('.', import.meta.url));
const UNDICI_IMPORT = /(?:\bfrom\s*|\bimport\s*\(\s*|\brequire\s*\(\s*|^\s*import\s+)['"]undici(?:\/[^'"]*)?['"]/m;
const GLOBAL_WEBSOCKET_WRITE = /\.WebSocket\s*=(?!=)|defineProperty\(\s*(?:globalThis|global)\s*,\s*['"]WebSocket['"]/;

/** The hand-written source: everything under src/ except tests and the generated bindings. */
function sourceFiles(dir: string): string[] {
  return readdirSync(dir, { withFileTypes: true }).flatMap((entry) => {
    const path = join(dir, entry.name);
    if (entry.isDirectory()) return entry.name === 'generated' ? [] : sourceFiles(path);
    return /\.[cm]?[jt]sx?$/.test(entry.name) && !entry.name.endsWith('.node-test.ts') ? [path] : [];
  });
}

test('no source file or manifest field names undici, and no source replaces the global WebSocket', () => {
  const files = sourceFiles(SRC);
  assert.ok(files.includes(join(SRC, 'index.ts')), 'the scan reaches the entry point');
  const matching = (pattern: RegExp) => files.filter((file) => pattern.test(readFileSync(file, 'utf8')));
  assert.deepEqual(matching(UNDICI_IMPORT), [], 'these files import undici');
  assert.deepEqual(matching(GLOBAL_WEBSOCKET_WRITE), [], 'these files replace the global WebSocket');
  const manifest = JSON.parse(readFileSync(join(SRC, '..', 'package.json'), 'utf8'));
  for (const field of ['dependencies', 'devDependencies', 'optionalDependencies', 'peerDependencies']) {
    assert.equal(manifest[field]?.undici, undefined, `package.json ${field} names undici`);
  }
});

test('the entry point runs the runtime check', () => {
  const entry = readFileSync(join(SRC, 'index.ts'), 'utf8');
  assert.match(entry, /^import '\.\/require-websocket\.js';$/m);
});

test('a runtime without a global WebSocket fails at import and says what to use', async () => {
  vi.stubGlobal('WebSocket', undefined);
  vi.resetModules();
  await assert.rejects(import('./require-websocket.js'), /turbotwin-sdk needs a global WebSocket.*Node\.js 22 or newer/);
});

test('with a global WebSocket the check passes and leaves it in place', async () => {
  const runtime = (globalThis as GlobalWithWebSocket).WebSocket;
  assert.equal(typeof runtime, 'function', 'this runtime has a global WebSocket (Node.js 22 or newer)');
  vi.resetModules();
  await import('./require-websocket.js');
  assert.equal((globalThis as GlobalWithWebSocket).WebSocket, runtime);
});
