/**
 * The runtime check behind `import '@turbotwin/sdk'`. The SpacetimeDB client opens its
 * socket on the runtime's own global WebSocket, as `new WebSocket(url, protocols)` and
 * nothing else (the bearer token goes to a separate fetch), so there is nothing to
 * install: browsers and Node.js 22 or newer have one. On a runtime without it, fail
 * here and say why; the client would ask the app to install undici.
 *
 * Its own module, imported first by index.ts, so this message comes before the rest of
 * the SDK loads. The reads are cast, not typed: `types` points at the source files, so a
 * bare `WebSocket` or `process` would force every consumer's tsconfig to include the DOM
 * or Node typings (same reason as the Promise.withResolvers read in index.ts).
 */
if (typeof (globalThis as { WebSocket?: unknown }).WebSocket !== 'function') {
  const node = (globalThis as { process?: { versions?: { node?: string } } }).process?.versions?.node;
  const where = node ? ` (Node.js ${node})` : '';
  throw new Error(`turbotwin-sdk needs a global WebSocket, and this runtime has none${where}. Use Node.js 22 or newer.`);
}

export {};
