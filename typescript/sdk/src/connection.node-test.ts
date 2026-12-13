/**
 * Unit tests for ConnectionManager external/customer-module registration.
 *
 * Uses Vitest with a fake DbConnection so no real Spacetime server is
 * needed. Run: `npm test`.
 */
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { ConnectionManager, buildSubscriptionQueries, probeConnect, subscriptionBatches, type SdkConfig } from './connection.js';
import { ServiceRuntime } from './service/runtime.js';

const silentLogger = { info: () => {}, warn: () => {}, error: () => {} };

// Minimal builder/connection fakes mirroring the chain connectModule() drives:
//   builder().withUri().withDatabaseName().withTokenProvider().onConnect().onConnectError().onDisconnect().build()
// onConnect -> conn.subscriptionBuilder().onApplied().onError().subscribe(queries)
function makeFakeDbConnectionClass(
  recorder: {
    queries: string[];
    disconnects: number;
    tokens?: unknown[];
    builds?: number;
    subscribeError?: boolean;
    /** What the failFirstN failures report; default a plain token-exchange error. */
    connectError?: unknown;
  },
  /** Fail this many `build()` calls via onConnectError before succeeding. */
  failFirstN = 0,
  /** Then refuse this many like a module's client_connected: the socket drops before the identity message. */
  refuseFirstN = 0,
  /** Then close this many before the identity message with no socket error: the close is the only event. */
  closeFirstN = 0,
) {
  const fakeIdentity = { toHexString: () => '0xfake' };
  let failuresLeft = failFirstN;
  let refusalsLeft = refuseFirstN;
  let closesLeft = closeFirstN;

  function makeConn() {
    let onDisconnectCb: ((conn: unknown, err?: unknown) => void) | undefined;
    const conn = {
      subscriptionBuilder() {
        let appliedCb: (() => void) | undefined;
        let errorCb: ((...a: unknown[]) => void) | undefined;
        const sub = {
          onApplied(cb: () => void) {
            appliedCb = cb;
            return sub;
          },
          onError(cb: (...a: unknown[]) => void) {
            errorCb = cb;
            return sub;
          },
          subscribe(queries: string[]) {
            // Mirror the real spacetimedb SubscriptionBuilder, which THROWS here
            // (subscription_builder_impl.ts: "Subscriptions must have at least one
            // query"). A reducer-only module must skip subscribing entirely, not
            // subscribe to an empty list.
            if (queries.length === 0) throw new Error('Subscriptions must have at least one query');
            recorder.queries.push(...queries);
            if (recorder.subscribeError) errorCb?.({}, new Error('no such table: t'));
            else appliedCb?.(); // simulate immediate subscription-applied
          },
        };
        return sub;
      },
      disconnect() {
        recorder.disconnects++;
      },
      /** Mirrors DbConnectionImpl: set by its own disconnect(), including the
       *  self-initiated close after a drifted-shape row fails to decode. */
      isDisconnectRequested: false,
      // test hook to simulate a dropped socket
      _drop(err?: unknown) {
        onDisconnectCb?.(conn, err);
      },
      _setOnDisconnect(cb: (conn: unknown, err?: unknown) => void) {
        onDisconnectCb = cb;
      },
    };
    return conn;
  }

  class FakeDbConnection {
    static builder() {
      let onConnectCb: ((conn: any, identity: any, token: string) => void) | undefined;
      let onConnectErrorCb: ((ctx: unknown, err: unknown) => void) | undefined;
      let onDisconnectCb: ((conn: unknown, err?: unknown) => void) | undefined;
      const builder = {
        withUri() {
          return builder;
        },
        withDatabaseName() {
          return builder;
        },
        withToken(token?: string) {
          recorder.tokens?.push(token);
          return builder;
        },
        withTokenProvider() {
          return builder;
        },
        onConnect(cb: (conn: any, identity: any, token: string) => void) {
          onConnectCb = cb;
          return builder;
        },
        onConnectError(cb: (ctx: unknown, err: unknown) => void) {
          onConnectErrorCb = cb;
          return builder;
        },
        onDisconnect(cb: (conn: unknown, err?: unknown) => void) {
          onDisconnectCb = cb;
          return builder;
        },
        build() {
          if (recorder.builds !== undefined) recorder.builds++;
          if (failuresLeft > 0) {
            failuresLeft--;
            // Mirrors the real builder: onConnectError fires, build() still
            // returns (a connection that never opened).
            onConnectErrorCb?.({}, recorder.connectError ?? new Error('websocket-token exchange failed'));
            return undefined as unknown as ReturnType<typeof makeConn>;
          }
          if (refusalsLeft > 0) {
            refusalsLeft--;
            // What the real SDK emits for it: onerror ('connectError'), then onclose with 1006.
            const refused = makeConn();
            onConnectErrorCb?.({}, new Error('WebSocket error'));
            // The real close event arrives after build() returns.
            queueMicrotask(() => onDisconnectCb?.(refused, new Error('WebSocket closed (code 1006)')));
            return refused;
          }
          if (closesLeft > 0) {
            closesLeft--;
            const closed = makeConn();
            queueMicrotask(() => onDisconnectCb?.(closed, new Error('WebSocket closed (code 1006)')));
            return closed;
          }
          const conn = makeConn();
          if (onDisconnectCb) conn._setOnDisconnect(onDisconnectCb);
          onConnectCb?.(conn, fakeIdentity, 'token'); // fire connect synchronously
          return conn;
        },
      };
      return builder;
    }
  }
  return FakeDbConnection;
}

function baseConfig(): SdkConfig {
  // Empty builtin db names => builtins are registered but skipped (not connected),
  // so the test only exercises the external module.
  return {
    stdbUri: 'ws://localhost:0',
    stdbCoreModule: '',
    stdbTelemetryModule: '',
    stdbMemoryModule: '',
    stdbMultiplayerModule: '',
    stdbToken: 'token',
  };
}

test('no databases selected is not an active connection', async () => {
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  await cm.connect();
  assert.equal(cm.isFullyConnected(), false);
  cm.disconnect();
});

test('registerExternalModule before connect: connects, subscribes, surfaces on connections', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const ok = cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { agent_users: {}, agent_assignments: {} },
    moduleName: 'external-module-db',
  });
  assert.equal(ok, true);

  const connections = await cm.connect();
  assert.ok(connections.external, 'external connection surfaced on connections.external');
  assert.equal(cm.isModuleConnected('external'), true);
  assert.equal(cm.isFullyConnected(), true);
  assert.equal(cm.getStatus().external.isConnected, true);
  // subscription queries derived from the table refs (no sourceName on these fakes, so their keys)
  assert.deepEqual(rec.queries.sort(), ['SELECT * FROM agent_assignments', 'SELECT * FROM agent_users']);
  assert.equal(cm.getModuleNames().external, 'external-module-db');
  cm.disconnect();
});

test('buildSubscriptionQueries never blanket-subscribes (schema-drift crash-loop guard)', () => {
  // An absent or empty table list means "subscribe to nothing" — NOT `SELECT * FROM *`,
  // which delivers unknown-table rows (warn-spam) and BSATN-misaligned known-table rows
  // (fatal RangeError) to a pinned-bindings client.
  assert.deepEqual(buildSubscriptionQueries(undefined), []);
  assert.deepEqual(buildSubscriptionQueries([]), []);
  assert.deepEqual(buildSubscriptionQueries(['a', 'b']), ['SELECT * FROM a', 'SELECT * FROM b']);
});

test('edit_journal is subscribed in a batch of its own, so a database without it keeps its other tables', () => {
  assert.deepEqual(subscriptionBatches(['a', 'edit_journal', 'b']), [
    ['SELECT * FROM a', 'SELECT * FROM b'],
    ['SELECT * FROM edit_journal'],
  ]);
  assert.deepEqual(subscriptionBatches(['a']), [['SELECT * FROM a']]);
  assert.deepEqual(subscriptionBatches(undefined), []);
});

test('reducer-only external module (no tables) connects without subscribing to anything', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  // No `tables`, no `tableNames` — the shape a service that only CALLS reducers uses
  // (e.g. report_service_logs / service_heartbeat against {org}-org).
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    moduleName: 'external-module-db',
  });

  const connections = await cm.connect();
  assert.ok(connections.external, 'connected — reducer calls need no subscription');
  assert.equal(cm.isModuleConnected('external'), true);
  assert.deepEqual(rec.queries, [], 'subscribed to nothing');
  cm.disconnect();
});

test('registerExternalModule rejects collisions with builtin/optional/duplicate names', () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const Fake = makeFakeDbConnectionClass(rec);
  assert.equal(cm.registerExternalModule({ name: 'core', DbConnectionClass: Fake, tables: {}, moduleName: 'x' }), false);
  assert.equal(cm.registerExternalModule({ name: 'org', DbConnectionClass: Fake, tables: {}, moduleName: 'x' }), false);
  assert.equal(cm.registerExternalModule({ name: 'external', DbConnectionClass: Fake, tables: {}, moduleName: 'x' }), true);
  assert.equal(cm.registerExternalModule({ name: 'external', DbConnectionClass: Fake, tables: {}, moduleName: 'y' }), false);
});

test('external module with empty db name registers but does not connect', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: '',
  });
  const connections = await cm.connect();
  assert.equal(connections.external, undefined);
  assert.equal(cm.isModuleConnected('external'), false);
  assert.equal(rec.queries.length, 0);
  cm.disconnect();
});

// Schema drift: a row whose shape drifted from the bindings fails to decode,
// and the Spacetime client then disconnects instead of killing the host
// process. The SDK sets
// isDisconnectRequested and its OWN ConnectionManager honours it — ours does
// not consult it (we build a fresh DbConnection per attempt), so without this
// guard the old crash-loop silently becomes a RECONNECT loop against the
// server while the process looks alive. Recovery is regenerate-bindings, never
// a retry.
test('a decode-drift disconnect does NOT reconnect and is surfaced as fatalError', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const reconnected: string[] = [];
  const disconnects: Array<{ moduleName: string; error?: string; fatal: boolean }> = [];
  cm.onReconnect((name) => reconnected.push(name));
  cm.onDisconnect((e) => disconnects.push(e));
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });

  const connections = await cm.connect();
  const conn = connections.external as any;
  conn.isDisconnectRequested = true; // the SDK tore it down itself
  conn._drop(
    new Error("Failed to decode a row of 'service_deployment' — generated bindings are out of date with the module schema."),
  );

  await new Promise((r) => setTimeout(r, 2400));
  assert.equal(reconnected.length, 0, 'must not reconnect into the same undecodable bytes');
  assert.equal(disconnects.length, 1, 'consumers get told, not just the log');
  assert.equal(disconnects[0].fatal, true);
  assert.equal(disconnects[0].moduleName, 'external');
  assert.match(disconnects[0].error ?? '', /out of date with the module schema/);
  const status = cm.getStatus().external;
  assert.match(status.fatalError ?? '', /out of date with the module schema/);
  assert.equal(status.isConnected, false);
  assert.ok(cm.hasFatalError(), 'health routes can see it instead of idling silently');
  cm.disconnect();
});

// Our own disconnect() of a connection we replace sets its isDisconnectRequested,
// and its close arrives after the successor exists. That close must not mark the
// module fatal: it did, on every updateToken / manualReconnect / switchModules.
test('closing a replaced connection does not mark the module fatal', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const disconnects: Array<{ fatal: boolean }> = [];
  cm.onDisconnect((e) => disconnects.push(e));
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });

  const old = (await cm.connect()).external as any;
  // Like DbConnectionImpl.disconnect(): flag it, the close event follows.
  old.disconnect = () => {
    old.isDisconnectRequested = true;
    setTimeout(() => old._drop(), 0);
  };
  assert.equal(await cm.manualReconnect('external' as never), true);
  await new Promise((r) => setTimeout(r, 20));

  const status = cm.getStatus().external;
  assert.equal(status.fatalError, undefined);
  assert.equal(status.isConnected, true, 'the successor stays up');
  assert.equal(disconnects.length, 0, 'a replaced connection is not reported as this module going down');
  cm.disconnect();
});

test('a new attempt clears an earlier fatalError', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });

  const conn = (await cm.connect()).external as any;
  conn.isDisconnectRequested = true;
  conn._drop(new Error('generated bindings are out of date with the module schema'));
  assert.ok(cm.hasFatalError());

  assert.equal(await cm.manualReconnect('external' as never), true);
  assert.equal(cm.hasFatalError(), false);
  assert.equal(cm.getStatus().external.isConnected, true);
  cm.disconnect();
});

// A replaced attempt can still be in flight: its subscription never applied, so its
// 30s timeout is armed. When it fires it must not take down the successor.
test('the timeout of a replaced attempt leaves its successor alone', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  const built: Array<{ disconnected: boolean }> = [];
  class HoldFirst {
    static builder() {
      let onConnect: any, onDisc: any;
      const b: any = {
        withUri: () => b,
        withDatabaseName: () => b,
        withToken: () => b,
        withTokenProvider: () => b,
        onConnect(cb: any) {
          onConnect = cb;
          return b;
        },
        onConnectError: () => b,
        onDisconnect(cb: any) {
          onDisc = cb;
          return b;
        },
        build() {
          const first = built.length === 0;
          const conn: any = {
            isDisconnectRequested: false,
            disconnected: false,
            disconnect() {
              conn.isDisconnectRequested = conn.disconnected = true;
              setTimeout(() => onDisc(conn), 0);
            },
            subscriptionBuilder() {
              let applied: any;
              const sub: any = {
                onApplied(cb: any) {
                  applied = cb;
                  return sub;
                },
                onError: () => sub,
                subscribe() {
                  if (!first) applied(); // the first attempt's subscription never applies
                },
              };
              return sub;
            },
          };
          built.push(conn);
          onConnect(conn, { toHexString: () => '0xfake' }, 'token');
          return conn;
        },
      };
      return b;
    }
  }
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({ name: 'external', DbConnectionClass: HoldFirst as never, tables: { t: {} }, moduleName: 'db' });

  cm.connect().catch(() => {}); // the first attempt's promise rejects at its timeout; that is fine
  await vi.advanceTimersByTimeAsync(10);
  assert.equal(await cm.manualReconnect('external' as never), true);
  await vi.advanceTimersByTimeAsync(35_000);

  assert.equal(built.length, 2, 'no third connection');
  assert.equal(built[1].disconnected, false, 'the successor stays up');
  assert.equal(cm.getStatus().external.isConnected, true);
  cm.disconnect();
});

test('switching a module to no database clears its old errors', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });

  const conn = (await cm.connect()).external as any;
  conn.isDisconnectRequested = true;
  conn._drop(new Error('generated bindings are out of date with the module schema'));
  assert.ok(cm.hasFatalError());

  await cm.switchModules({ external: '' } as never);
  const status = cm.getStatus().external;
  assert.equal(status.fatalError, undefined);
  assert.equal(status.connectionError, undefined);
  assert.equal(cm.hasFatalError(), false);
  cm.disconnect();
});

test('an ordinary socket drop still reconnects (guard is not over-broad)', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const reconnected: string[] = [];
  const nonFatal: Array<{ error?: string; fatal: boolean }> = [];
  cm.onReconnect((name) => reconnected.push(name));
  cm.onDisconnect((e) => nonFatal.push(e));
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });

  const connections = await cm.connect();
  // isDisconnectRequested stays false — a 1006-style blip, not a decode failure.
  // The connection died YOUNG (< STABLE_CONNECTION_MS), so backoffAfterDisconnect
  // escalates the first retry to 2×INITIAL_BACKOFF_MS = 2000ms: hence the 2400ms wait.
  (connections.external as any)._drop(new Error('socket closed'));
  await new Promise((r) => setTimeout(r, 2400));
  assert.ok(reconnected.includes('external'));
  assert.equal(cm.getStatus().external.fatalError, undefined);
  assert.equal(cm.hasFatalError(), false);
  // The reason is retained and delivered even for a retryable drop, so a consumer
  // can tell a blip from drift instead of polling isModuleConnected().
  assert.equal(nonFatal.length, 1);
  assert.equal(nonFatal[0].fatal, false);
  assert.match(nonFatal[0].error ?? '', /socket closed/);
  cm.disconnect();
});

// Downstream report: every LATER failure self-heals (onDisconnect → scheduleReconnect),
// but a failed FIRST connect used to reject and stop there — so one transient
// error at boot left the module dead for the process lifetime, and a consumer
// that caught connect()'s rejection and carried on ran forever against a module
// that would never come back ("the viewer silently falls back to the grid world").
test('a failed FIRST connect still retries with backoff', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const reconnected: string[] = [];
  cm.onReconnect((name) => reconnected.push(name));
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 1), // first build() fails
    tables: { t: {} },
    moduleName: 'db',
  });

  // The caller's contract is unchanged: connect() still rejects.
  await assert.rejects(() => cm.connect(), /Connection error for external/);
  assert.equal(cm.isModuleConnected('external'), false);
  assert.match(cm.getStatus().external.connectionError ?? '', /websocket-token exchange failed/);

  // ...and the manager heals itself instead of waiting for manualReconnect().
  await new Promise((r) => setTimeout(r, 2400));
  assert.ok(reconnected.includes('external'), 'first-connect failure must retry');
  assert.equal(cm.isModuleConnected('external'), true);
  assert.deepEqual(rec.queries, ['SELECT * FROM t']);
  cm.disconnect();
});

// A user's MCP retried every org module forever with no reason anywhere: the
// server drops a socket its module refused without a close frame, so all the client sees
// is 1006. The module's own message comes back from the same gate over HTTP /call.
test("a login the module refuses shows the module's reason in getStatus()", async () => {
  const fetchSpy = vi
    .spyOn(globalThis, 'fetch')
    .mockImplementation(async () => new Response("Connection rejected: JWT org_id 'org_a' != expected 'org_b'", { status: 403 }));
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass({ queries: [], disconnects: 0 }, 0, 1),
    tables: { t: {} },
    moduleName: 'acme-agents',
  });
  await assert.rejects(() => cm.connect());
  await vi.waitFor(() =>
    assert.equal(
      cm.getStatus().external.connectionError,
      "acme-agents refused this login: Connection rejected: JWT org_id 'org_a' != expected 'org_b'",
    ),
  );
  const [url, init] = fetchSpy.mock.calls[0];
  assert.equal(String(url), 'http://localhost:0/v1/database/acme-agents/call/__tt_connect_probe');
  assert.deepEqual(init?.headers, { Authorization: 'Bearer token', 'Content-Type': 'application/json' });
  cm.disconnect();
  fetchSpy.mockRestore();
});

test('probeConnect reports a refusal only for a 403, and the status for any answer', async () => {
  const fetchSpy = vi.spyOn(globalThis, 'fetch');
  fetchSpy.mockResolvedValueOnce(new Response('No such procedure', { status: 404 }));
  assert.deepEqual(await probeConnect('wss://h', 'db', 't'), { status: 404 });
  fetchSpy.mockResolvedValueOnce(new Response('database is paused', { status: 503 }));
  assert.deepEqual(await probeConnect('wss://h', 'db', 't'), { status: 503 });
  fetchSpy.mockResolvedValueOnce(new Response('Connection rejected', { status: 403 }));
  assert.deepEqual(await probeConnect('wss://h', 'db', 't'), { status: 403, refusal: 'Connection rejected' });
  fetchSpy.mockRejectedValueOnce(new Error('offline'));
  assert.equal(await probeConnect('wss://h', 'db', 't'), undefined);
  fetchSpy.mockRestore();
});

test('schema drift surfaces in getStatus() for the checked db only', async () => {
  // A live /schema with none of the baked core tables → every one is missing on the server.
  vi.spyOn(globalThis, 'fetch').mockImplementation(
    async () =>
      new Response(
        JSON.stringify({
          sections: [{ Typespace: { types: [] } }, { Tables: [{ source_name: 'unrelated', product_type_ref: 0 }] }],
        }),
      ),
  );
  const cm = new ConnectionManager({ ...baseConfig(), stdbCoreModule: 'acme-p-core' }, silentLogger);
  const core = (cm as any).moduleConfigs.find((c: { name: string }) => c.name === 'core');
  (cm as any).checkSchemaDrift(core);
  for (let i = 0; i < 100 && !cm.getStatus().core.schemaDrift; i++) await new Promise((r) => setTimeout(r, 10));
  const drift = cm.getStatus().core.schemaDrift;
  assert.ok(drift && drift.missingOnServer.length > 0, 'missing tables reported');
  assert.deepEqual(drift.differs, []);
  core.moduleName = 'acme-q-core'; // what switchModules does before reconnecting
  assert.equal(cm.getStatus().core.schemaDrift, undefined, 'cleared when pointed at another db');
});

// A failed switch must not leave the old database's closed connection exposed
// under the module name: its client cache keeps project A's rows, so a reader
// would take them for project B's (the memory proof read A's module_user as B's).
test('switchModules: a refused switch leaves no stale connection under the module name', async () => {
  class Fake {
    static builder() {
      let db = '';
      let onC: (c: unknown, id: unknown, t: string) => void = () => {};
      let onErr: (c: unknown, e: Error) => void = () => {};
      const b = {
        withUri: () => b,
        withDatabaseName: (n: string) => {
          db = n;
          return b;
        },
        withToken: () => b,
        withTokenProvider: () => b,
        onConnect: (cb: typeof onC) => {
          onC = cb;
          return b;
        },
        onConnectError: (cb: typeof onErr) => {
          onErr = cb;
          return b;
        },
        onDisconnect: () => b,
        build() {
          if (db === 'b-core') {
            onErr({}, new Error('Access denied: no project role assigned'));
            return undefined;
          }
          const conn = {
            db: { moduleUser: { iter: () => [{ role: { tag: 'Reader' } }] } },
            subscriptionBuilder() {
              const s = {
                a: () => {},
                onApplied: (cb: () => void) => {
                  s.a = cb;
                  return s;
                },
                onError: () => s,
                subscribe: () => s.a(),
              };
              return s;
            },
            disconnect() {}, // like DbConnectionImpl: the client cache is not cleared
          };
          onC(conn, { toHexString: () => '0xaa' }, 't');
          return conn;
        },
      };
      return b;
    }
  }
  const cm = new ConnectionManager(
    {
      stdbUri: 'ws://x',
      stdbToken: 't',
      stdbCoreModule: 'a-core',
      stdbTelemetryModule: '',
      stdbMemoryModule: '',
      stdbMultiplayerModule: '',
    } as SdkConfig,
    silentLogger,
  );
  (cm as unknown as { moduleConfigs: Array<{ name: string; DbConnectionClass: unknown }> }).moduleConfigs.find(
    (c) => c.name === 'core',
  )!.DbConnectionClass = Fake;
  assert.equal(cm.isFullyConnected(), false);
  const connections = await cm.connect();
  assert.equal(connections.telemetry, null);
  assert.equal(cm.isFullyConnected(), true, 'Core is the only requested database');
  await cm.switchModules({ core: 'b-core' });
  assert.equal(cm.isFullyConnected(), false, 'a requested database failed to connect');
  const core = cm.getConnections()!.core;
  cm.disconnect();
  assert.equal(core, undefined, 'the closed project-A connection is still exposed as core');
});

// Upstream npm `spacetimedb` asks a token provider only after one connect succeeded, so a
// builder with a provider and no withToken() connects anonymously the first time.
test('every build passes the current token to withToken()', async () => {
  const rec = { queries: [] as string[], disconnects: 0, tokens: [] as unknown[] };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });
  await cm.connect();
  await cm.updateToken('token-2');
  await cm.manualReconnect('external');
  assert.deepEqual(rec.tokens, ['token', 'token-2']);
  cm.disconnect();
});

// A client_connected refusal can reach the client as a close only (no socket error). That
// close must settle connect() at once, with the module's own reason.
test('a refusal that arrives only as a close rejects connect() promptly with the reason', async () => {
  vi.spyOn(globalThis, 'fetch').mockImplementation(
    async () => new Response('Connection rejected: not a member', { status: 403 }),
  );
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass({ queries: [], disconnects: 0 }, 0, 0, 1),
    tables: { t: {} },
    moduleName: 'acme-agents',
  });
  const outcome = await Promise.race([
    cm.connect().then(
      () => new Error('connect() resolved'),
      (e: Error) => e,
    ),
    new Promise<Error>((r) => setTimeout(() => r(new Error('connect() still pending after 5 s')), 5000)),
  ]);
  assert.match(outcome.message, /acme-agents refused this login: Connection rejected: not a member/);
  cm.disconnect();
});

test('after a failed first connect, getConnections() is set and the retry fills it in', async () => {
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass({ queries: [], disconnects: 0 }, 1),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  assert.ok(cm.getConnections(), 'connections exist after a failed first connect');
  assert.equal(cm.getConnections()!.external, undefined, 'no connection that never opened');
  await new Promise((r) => setTimeout(r, 2400));
  assert.ok(cm.getConnections()!.external, 'the scheduled retry put its connection in');
  cm.disconnect();
});

test('a second connect() after a failed first one starts no second retry chain', async () => {
  const rec = { queries: [] as string[], disconnects: 0, builds: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 1),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  assert.ok((await cm.connect()).external);
  await new Promise((r) => setTimeout(r, 2400));
  assert.equal(rec.builds, 2, 'the retry armed by the first connect() built a third connection');
  assert.equal(cm.isModuleConnected('external'), true);
  cm.disconnect();
});

// A refresh of the same identity keeps a live socket: the server checks `exp` only at the
// handshake. Re-dialling per refresh re-sent every subscription every few minutes.
test('updateToken() keeps a live connection and its subscription', async () => {
  const rec = { queries: [] as string[], disconnects: 0, builds: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });
  await cm.connect();
  const live = cm.getConnections()!.external;
  const reconnected: string[] = [];
  cm.onReconnect((name) => reconnected.push(name));
  await cm.updateToken('token-2');
  assert.deepEqual(
    { builds: rec.builds, disconnects: rec.disconnects, subscribes: rec.queries.length, reconnected },
    { builds: 1, disconnects: 0, subscribes: 1, reconnected: [] },
  );
  assert.equal(cm.getConnections()!.external, live);
  assert.equal(cm.getConfig().stdbToken, 'token-2');
  cm.disconnect();
});

// A module that is down re-dials at once with the new token, not after the backoff a dead token grew.
test('updateToken() re-dials a module that is down, with the new token', async () => {
  const rec = { queries: [] as string[], disconnects: 0, tokens: [] as unknown[] };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 1),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  const reconnected: string[] = [];
  cm.onReconnect((name) => reconnected.push(name));
  await cm.updateToken('token-2');
  assert.equal(cm.isModuleConnected('external'), true);
  assert.deepEqual({ tokens: rec.tokens, reconnected }, { tokens: ['token', 'token-2'], reconnected: ['external'] });
  cm.disconnect();
});

// A second connect() is a new start, like manualReconnect: it must not wait on the backoff
// of the attempts before it, which can grow to 30 minutes.
test('a second connect() starts from the initial backoff', async () => {
  const fetchSpy = vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass({ queries: [], disconnects: 0 }, 0, 0, 2),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  await assert.rejects(() => cm.connect());
  const { currentBackoffMs, reconnectAttempts } = cm.getStatus().external;
  assert.deepEqual({ currentBackoffMs, reconnectAttempts }, { currentBackoffMs: 2000, reconnectAttempts: 1 });
  cm.disconnect();
  fetchSpy.mockRestore();
});

// A failed attempt arms its own retry. The retry timer armed one more and doubled the
// backoff again, so a socket that closed before it was ready backed off 4x per attempt.
test('a refused retry doubles the backoff once and arms one retry', async () => {
  const fetchSpy = vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const rec = { queries: [] as string[], disconnects: 0, builds: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 0, 0, 2),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  await new Promise((r) => setTimeout(r, 2400));
  assert.equal(rec.builds, 2, 'the first retry ran');
  const { currentBackoffMs, reconnectAttempts } = cm.getStatus().external;
  assert.deepEqual({ currentBackoffMs, reconnectAttempts }, { currentBackoffMs: 4000, reconnectAttempts: 2 });
  cm.disconnect();
  fetchSpy.mockRestore();
});

// A half-open org socket. A graceful close of it waits for a close frame that
// never comes, so its close event arrives only at the TCP timeout, 13 min later.
test('missed heartbeats replace the connection now, and the old close arriving late leaves the new one up', async ({
  onTestFinished,
}) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const rec = { queries: [] as string[], disconnects: 0, builds: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  const disconnects: unknown[] = [];
  cm.onDisconnect((e) => disconnects.push(e));
  cm.registerExternalModule({ name: 'external', DbConnectionClass: makeFakeDbConnectionClass(rec), moduleName: 'db' });
  const connections = await cm.connect();
  const old = connections.external as any;
  old.disconnect = () => {
    old.isDisconnectRequested = true;
    setTimeout(() => old._drop(new Error('WebSocket closed (code 1006)')), 13 * 60_000);
  };
  const rt = new ServiceRuntime({
    serviceId: 1,
    getReducers: () => ({ serviceHeartbeat: connections.external === old ? () => new Promise(() => {}) : async () => {} }),
    getHealth: () => ({}),
    reconnect: () => cm.manualReconnect('external' as never),
    logger: silentLogger,
  });

  rt.startHeartbeat();
  await vi.advanceTimersByTimeAsync(81_000);
  assert.notEqual(connections.external, old, 'replaced without waiting for the old close');
  assert.equal(rec.builds, 2);
  await vi.advanceTimersByTimeAsync(15 * 60_000);
  assert.equal(rec.builds, 2, 'the late close armed no second reconnect');
  assert.equal(cm.isModuleConnected('external'), true);
  assert.deepEqual(disconnects, []);
  await rt.stop();
  cm.disconnect();
});

// A health route restarts a container whose org connection stays down. A connection
// that drops again young is still down, as for the backoff (backoffAfterDisconnect).
test('downForMs counts from the drop until a connection stays up', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({ name: 'external', DbConnectionClass: makeFakeDbConnectionClass(rec), moduleName: 'db' });
  const connections = await cm.connect();
  const external = 'external' as never;
  assert.equal(cm.downForMs(external), 0);

  await vi.advanceTimersByTimeAsync(60_000);
  (connections.external as any)._drop(new Error('WebSocket closed (code 1006)'));
  await vi.advanceTimersByTimeAsync(1_000);
  assert.equal(cm.isModuleConnected(external), true, 'the retry reconnected');
  assert.equal(cm.downForMs(external), 1_000, 'a young connection is not up yet');
  (connections.external as any)._drop(new Error('WebSocket closed (code 1006)'));
  await vi.advanceTimersByTimeAsync(4_000);
  assert.equal(cm.downForMs(external), 5_000, 'counted from the first drop');
  await vi.advanceTimersByTimeAsync(30_000);
  assert.equal(cm.downForMs(external), 0);
  cm.disconnect();
});

// The heartbeat replaces a stable connection with manualReconnect. Its close is never
// heard (isStale), so the outage starts at the replacement, not at an older drop.
test('downForMs after replacing a stable connection counts from the replacement', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const rec = { queries: [] as string[], disconnects: 0 };
  const ok = makeFakeDbConnectionClass(rec);
  const failing = makeFakeDbConnectionClass(rec, Infinity);
  let fail = false;
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: { builder: () => (fail ? failing : ok).builder() } as never,
    moduleName: 'db',
  });
  const connections = await cm.connect();
  const external = 'external' as never;
  (connections.external as any)._drop(new Error('WebSocket closed (code 1006)'));
  await vi.advanceTimersByTimeAsync(10 * 60_000);
  assert.equal(cm.downForMs(external), 0, 'the retry has been up for 10 min');

  assert.equal(await cm.manualReconnect(external), true);
  assert.equal(cm.downForMs(external), 0, 'a young replacement, counted from the replacement');
  await vi.advanceTimersByTimeAsync(60_000);
  fail = true;
  assert.equal(await cm.manualReconnect(external), false);
  await vi.advanceTimersByTimeAsync(500);
  assert.equal(cm.downForMs(external), 500, 'a failed replacement, counted from the replacement');
  cm.disconnect();
});

// A subscription error leaves the socket live (the connect resolves, a retry heals it).
test('a reconnect whose subscription fails is up for downForMs', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  vi.spyOn(globalThis, 'fetch').mockRejectedValue(new Error('offline'));
  const rec = { queries: [] as string[], disconnects: 0, subscribeError: false };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tables: { t: {} },
    moduleName: 'db',
  });
  const connections = await cm.connect();
  await vi.advanceTimersByTimeAsync(60_000);
  rec.subscribeError = true;
  (connections.external as any)._drop(new Error('WebSocket closed (code 1006)'));
  await vi.advanceTimersByTimeAsync(1_000);
  assert.equal(cm.isModuleConnected('external' as never), true, 'the retry reconnected');
  await vi.advanceTimersByTimeAsync(60_000);
  assert.equal(cm.downForMs('external' as never), 0);
  cm.disconnect();
});

// A paused, suspended or bootstrapping database answers the connect probe with 503 (an RF upgrade pauses it).
// Each failed attempt escalated the backoff (1, 2, 4 … s up to 30 min), so a client that
// met a short pause could wait half an hour. A 503 retries every 2.5-5 s instead, at most
// 12 times per outage, then the usual backoff resumes from where it was.
// Math.random() = 1 takes the jitter out, so each wait is the nominal one.
async function expectShortRetries(rec: { builds: number }, cm: ConnectionManager): Promise<void> {
  await assert.rejects(() => cm.connect());
  const at = async (ms: number, builds: number, backoffMs: number) => {
    await vi.advanceTimersByTimeAsync(ms);
    assert.equal(rec.builds, builds, `builds after +${ms} ms`);
    assert.equal(cm.getStatus().external.currentBackoffMs, backoffMs, `backoff after +${ms} ms`);
  };
  await at(0, 1, 1000);
  await at(4_900, 1, 1000); // not at 1 s: a fixed 5 s
  await at(100, 2, 1000);
  await at(50_000, 12, 1000);
  await vi.advanceTimersByTimeAsync(5_000);
  assert.equal(rec.builds, 13);
  // 12 short retries spent: the 13th failure backs off as usual, from 1 s.
  assert.ok(cm.getStatus().external.currentBackoffMs > 1000);
  cm.disconnect();
}

// The token route belongs to no database: its 503 is mostly the edge's per-IP rate limit
// (token-lifecycle.md), so a short retry there would keep the shared limit tripped.
test('a 503 from the token exchange keeps the escalating backoff', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  vi.spyOn(Math, 'random').mockReturnValue(1);
  onTestFinished(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });
  // What Spacetime's openWebSocket throws for a non-OK /v1/identity/websocket-token answer.
  const connectError = Object.assign(new Error('Failed to verify token: Service Temporarily Unavailable'), { status: 503 });
  const rec = { queries: [] as string[], disconnects: 0, builds: 0, connectError };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 100),
    tables: { t: {} },
    moduleName: 'db',
  });
  await assert.rejects(() => cm.connect());
  await vi.advanceTimersByTimeAsync(0);
  assert.equal(cm.getStatus().external.currentBackoffMs, 2000);
  await vi.advanceTimersByTimeAsync(2000);
  assert.equal(rec.builds, 2);
  assert.equal(cm.getStatus().external.currentBackoffMs, 4000);
  await vi.advanceTimersByTimeAsync(4000);
  assert.equal(rec.builds, 3);
  assert.equal(cm.getStatus().external.currentBackoffMs, 8000);
  cm.disconnect();
});

test('a socket that closes before it is admitted, on a database that answers 503, retries the same way', async ({
  onTestFinished,
}) => {
  vi.useFakeTimers();
  vi.spyOn(Math, 'random').mockReturnValue(1);
  // The failed upgrade carries no status; the probe on the same database gets the 503.
  vi.spyOn(globalThis, 'fetch').mockImplementation(async () => new Response('database is paused', { status: 503 }));
  onTestFinished(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });
  const rec = { queries: [] as string[], disconnects: 0, builds: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec, 0, 100),
    tables: { t: {} },
    moduleName: 'db',
  });
  await expectShortRetries(rec, cm);
});

// A caller pool opens the simulator and the connector through switchModules,
// which registers them lazily: their table lists must hold there too.
test('a simulator or connector registered by switchModules keeps its table override', async () => {
  const cm = new ConnectionManager(
    { ...baseConfig(), stdbSimulatorTables: ['edit_journal'], stdbConnectorTables: [] },
    silentLogger,
  );
  const load = (name: string) =>
    (
      cm as unknown as { loadOptionalModuleBindings(n: string, db: string): Promise<{ tableNames: string[] } | null> }
    ).loadOptionalModuleBindings(name, `x-${name}`);
  assert.deepEqual((await load('simulator'))?.tableNames, ['edit_journal']);
  assert.deepEqual((await load('connector'))?.tableNames, []);
});

// A standing own-row query (`{ table, where }`) rides the manager's connect wait and
// its re-subscribe on reconnect, like a plain table name.
test('a { table, where } entry subscribes with its WHERE and again after a reconnect', async () => {
  const rec = { queries: [] as string[], disconnects: 0 };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tableNames: ['a', { table: 'presence_state', where: 'user_identity = :sender' }],
    tables: { a: { indexes: [{}] }, presence_state: { indexes: [{}] } },
    moduleName: 'db',
  });
  await cm.connect();
  const expected = ['SELECT * FROM a', 'SELECT * FROM presence_state WHERE user_identity = :sender'];
  assert.deepEqual(rec.queries, expected);

  rec.queries.length = 0;
  assert.equal(await cm.manualReconnect('external'), true);
  assert.deepEqual(rec.queries, expected);
  cm.disconnect();
});

test('the asset, bug-report and launcher modules honour their table overrides', async () => {
  type Loader = { loadOptionalModuleBindings(n: string, db: string): Promise<{ tableNames: unknown[] } | null> };
  const cm = new ConnectionManager(
    {
      ...baseConfig(),
      stdbAssetTables: [{ table: 'asset_metadata', where: 'asset_id = 1' }],
      stdbBugReportTables: [],
      stdbLauncherTables: ['app'],
    },
    silentLogger,
  ) as unknown as Loader;
  assert.deepEqual((await cm.loadOptionalModuleBindings('asset', 'x'))?.tableNames, [
    { table: 'asset_metadata', where: 'asset_id = 1' },
  ]);
  assert.deepEqual((await cm.loadOptionalModuleBindings('bugReport', 'x'))?.tableNames, []);
  assert.deepEqual((await cm.loadOptionalModuleBindings('launcher', 'x'))?.tableNames, ['app']);

  // Without an override each keeps its full default list.
  const plain = new ConnectionManager(baseConfig(), silentLogger) as unknown as Loader;
  for (const name of ['asset', 'bugReport', 'launcher']) {
    assert.ok(((await plain.loadOptionalModuleBindings(name, 'x'))?.tableNames.length ?? 0) > 0, name);
  }
});

test('buildSubscriptionQueries and the batches take { table, where } entries', () => {
  assert.deepEqual(buildSubscriptionQueries(['a', { table: 'b', where: 'id = 1' }, { table: 'c' }]), [
    'SELECT * FROM a',
    'SELECT * FROM b WHERE id = 1',
    'SELECT * FROM c',
  ]);
  // The batch split goes by the table name: edit_journal keeps its own batch with a filter.
  assert.deepEqual(subscriptionBatches(['a', { table: 'edit_journal', where: 'edit_id > 5' }]), [
    ['SELECT * FROM a'],
    ['SELECT * FROM edit_journal WHERE edit_id > 5'],
  ]);
  // A filtered view keeps its own batch too, so a refused view fails only itself.
  assert.deepEqual(subscriptionBatches([{ table: 'v', where: 'x = 1' }, 'a'], new Set(['v'])), [
    ['SELECT * FROM a'],
    ['SELECT * FROM v WHERE x = 1'],
  ]);
});

test('isTableCached names the tables subscribed whole whose subscription applied, isView the views', async () => {
  const rec = { queries: [] as string[], disconnects: 0, subscribeError: false };
  const cm = new ConnectionManager(baseConfig(), silentLogger);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: makeFakeDbConnectionClass(rec),
    tableNames: ['a', 'edit_journal', { table: 'presence_state', where: 'user_identity = :sender' }, 'v'],
    tables: { a: { indexes: [{}] }, edit_journal: { indexes: [{}] }, presence_state: { indexes: [{}] }, v: {} },
    moduleName: 'db',
  });
  assert.equal(cm.isTableCached('external', 'a'), false, 'nothing is cached before the connect');
  await cm.connect();
  assert.equal(cm.isTableCached('external', 'a'), true);
  assert.equal(cm.isTableCached('external', 'edit_journal'), true, 'a table of its own batch');
  assert.equal(cm.isTableCached('external', 'presence_state'), false, 'a filtered entry holds only some rows');
  assert.equal(cm.isTableCached('external', 'b'), false);
  assert.equal(cm.isView('external', 'v'), true);
  assert.equal(cm.isView('external', 'a'), false);

  // A reconnect whose subscriptions are refused: its tables are no longer in the cache.
  rec.subscribeError = true;
  assert.equal(await cm.manualReconnect('external'), true);
  assert.equal(cm.isTableCached('external', 'a'), false);
  cm.disconnect();
});
