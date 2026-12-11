// TurboTwin fork rules on top of upstream's automatic reconnection (#5927):
// quiet connection-loss rejections, SQL calls settle on a drop, the token
// provider on a first attempt, replay connections that never reconnect, and a
// row that fails to decode or a subscription that fails after it was applied
// reports why the connection ended. Any other message that fails to apply ends
// the connection as upstream's #6010 does.
import { afterEach, describe, expect, test, vi } from 'vitest';
import { ConnectionId } from '../src';
import { DisconnectedError, UnknownCallResultError } from '../src/lib/errors';
import { ServerMessage } from '../src/sdk/client_api/types';
import { ConnectionManager } from '../src/sdk/connection_manager.ts';
import { WebsocketTestAdapterFactory } from '../src/sdk/websocket_test_adapter';
import { DbConnection } from '../test-app/src/module_bindings';
import { anIdentity, encodeUser, makeQuerySetUpdate } from './utils';

type Report = { error?: Error; next?: number };

function build(
  options: {
    automaticReconnect?: boolean;
    token?: string;
    tokenProvider?: () => string | undefined | Promise<string | undefined>;
    replay?: boolean;
  } = {}
) {
  const factory = new WebsocketTestAdapterFactory();
  const disconnects: Report[] = [];
  let builder = DbConnection.builder()
    .withUri('ws://127.0.0.1:1234')
    .withDatabaseName('db')
    .withWSFn(factory.openWebSocket)
    .onDisconnect((_ctx, error, next) => disconnects.push({ error, next }));
  if (options.token) builder = builder.withToken(options.token);
  if (options.tokenProvider) {
    builder = builder.withTokenProvider(options.tokenProvider);
  }
  if (options.automaticReconnect ?? true) {
    builder = builder.withAutomaticReconnect();
  }
  if (options.replay) builder = builder.withReplay();
  return { connection: builder.build(), factory, disconnects };
}

async function establish(h: ReturnType<typeof build>): Promise<void> {
  await h.connection['wsPromise'];
  await Promise.resolve();
  h.factory.current.acceptConnection();
  h.factory.current.sendToClient(
    ServerMessage.InitialConnection({
      identity: anIdentity,
      connectionId: ConnectionId.random(),
      token: 'issued-token',
    })
  );
  await Promise.resolve();
}

function jwt(expSeconds: number): string {
  const claims = Buffer.from(
    JSON.stringify({ iat: expSeconds - 3600, exp: expSeconds })
  ).toString('base64url');
  return `header.${claims}.sig`;
}

afterEach(() => {
  vi.useRealTimers();
});

describe('connection-loss rejections are quiet', () => {
  test('calls nobody awaits do not become unhandled rejections; awaited calls still reject', async () => {
    const unhandled: unknown[] = [];
    const onUnhandled = (reason: unknown) => unhandled.push(reason);
    process.on('unhandledRejection', onUnhandled);
    const h = build();
    try {
      await establish(h);
      // In flight at the drop, nobody awaits them.
      void h.connection.callProcedure('test', new Uint8Array());
      void h.connection.sql('SELECT * FROM user');
      // In flight at the drop, awaited.
      const awaitedCall = expect(
        h.connection.callProcedure('test', new Uint8Array())
      ).rejects.toBeInstanceOf(UnknownCallResultError);
      const awaitedSql = expect(
        h.connection.sql('SELECT * FROM user')
      ).rejects.toBeInstanceOf(UnknownCallResultError);

      h.factory.current.close();
      await awaitedCall;
      await awaitedSql;

      // Made while the SDK reconnects: fails at once, quietly when not awaited.
      void h.connection.callProcedure('test', new Uint8Array());
      await expect(
        h.connection.callProcedure('test', new Uint8Array())
      ).rejects.toBeInstanceOf(DisconnectedError);

      await new Promise(resolve => setTimeout(resolve, 20));
      expect(unhandled).toEqual([]);
    } finally {
      h.connection.disconnect();
      process.off('unhandledRejection', onUnhandled);
    }
  });
});

describe('without automatic reconnection', () => {
  test('calls in flight at a drop reject; later calls reject at once; none is unhandled', async () => {
    const unhandled: unknown[] = [];
    const onUnhandled = (reason: unknown) => unhandled.push(reason);
    process.on('unhandledRejection', onUnhandled);
    const h = build({ automaticReconnect: false });
    try {
      await establish(h);
      void h.connection.callProcedure('test', new Uint8Array());
      const inFlight = expect(
        h.connection.callProcedure('test', new Uint8Array())
      ).rejects.toBeInstanceOf(UnknownCallResultError);
      const inFlightSql = expect(
        h.connection.sql('SELECT * FROM user')
      ).rejects.toBeInstanceOf(UnknownCallResultError);

      h.factory.current.close();
      await inFlight;
      await inFlightSql;
      expect(h.disconnects).toHaveLength(1);

      void h.connection.callProcedure('test', new Uint8Array());
      await expect(
        h.connection.callProcedure('test', new Uint8Array())
      ).rejects.toBeInstanceOf(DisconnectedError);
      await expect(
        h.connection.sqlTemporal('SELECT * FROM user')
      ).rejects.toBeInstanceOf(DisconnectedError);

      await new Promise(resolve => setTimeout(resolve, 20));
      expect(unhandled).toEqual([]);
    } finally {
      process.off('unhandledRejection', onUnhandled);
    }
  });
});

describe('token provider on a first attempt', () => {
  test('a builder with a provider and no token asks the provider', async () => {
    const h = build({ tokenProvider: async () => 'fresh-token' });
    await h.connection['wsPromise'];
    expect(h.factory.current.connectArgs?.authToken).toBe('fresh-token');
    h.connection.disconnect();
  });

  test('an expired configured token is replaced (a ConnectionManager rebuild)', async () => {
    const expired = jwt(Math.floor(Date.now() / 1000) - 60);
    const h = build({ token: expired, tokenProvider: () => 'fresh-token' });
    await h.connection['wsPromise'];
    expect(h.factory.current.connectArgs?.authToken).toBe('fresh-token');
    h.connection.disconnect();
  });

  test('a configured token that has not expired is used, as in upstream', async () => {
    const valid = jwt(Math.floor(Date.now() / 1000) + 3600);
    const provider = vi.fn(() => 'fresh-token');
    const h = build({ token: valid, tokenProvider: provider });
    await h.connection['wsPromise'];
    expect(h.factory.current.connectArgs?.authToken).toBe(valid);
    expect(provider).not.toHaveBeenCalled();
    h.connection.disconnect();
  });
});

describe('replay connections', () => {
  test('ignore withAutomaticReconnect: a drop ends the connection', async () => {
    vi.useFakeTimers();
    const h = build({ replay: true });
    await establish(h);
    h.factory.current.close();
    expect(h.connection.isReconnecting).toBe(false);
    expect(h.disconnects).toHaveLength(1);
    expect(h.disconnects[0].next).toBeUndefined();
    expect(vi.getTimerCount()).toBe(0);
  });
});

describe('an envelope that fails to decode', () => {
  test('a replay connection reports why it ended', async () => {
    const h = build({ replay: true });
    await establish(h);
    h.factory.current.sendRawToClient(new Uint8Array([255]));
    await vi.waitFor(() => expect(h.disconnects).toHaveLength(1));
    expect(h.disconnects[0].error?.message).toContain(
      'Failed to decode a TurboTwin envelope'
    );
    expect(h.connection.isDisconnectRequested).toBe(true);
    expect(h.factory.sockets).toHaveLength(1);
  });
});

describe('a row that fails to decode, with automatic reconnection', () => {
  // Enough bytes to start decoding a `user` row, not enough to finish.
  const driftedUserRow = () =>
    ServerMessage.TransactionUpdate({
      querySets: [
        makeQuerySetUpdate(
          0,
          'user',
          encodeUser({ identity: anIdentity, username: 'bob' }).subarray(0, 20)
        ),
      ],
    });

  test('the disconnect event carries the error, and no reconnect starts', async () => {
    vi.useFakeTimers();
    const h = build();
    await establish(h);
    h.factory.current.sendToClient(driftedUserRow());
    await vi.advanceTimersByTimeAsync(0);
    expect(h.disconnects).toHaveLength(1);
    expect(h.disconnects[0].error?.message).toContain(
      "Failed to decode a row of 'user'"
    );
    expect(h.disconnects[0].next).toBeUndefined();
    expect(h.connection.isReconnecting).toBe(false);
    await vi.advanceTimersByTimeAsync(120_000);
    expect(h.factory.sockets).toHaveLength(1);
  });

  test('a disconnect the application asks for reports no error', async () => {
    const h = build();
    await establish(h);
    h.connection.disconnect();
    expect(h.disconnects).toEqual([{ error: undefined, next: undefined }]);
  });

  test('ConnectionManager records the error and does not rebuild', async () => {
    vi.useFakeTimers();
    const factory = new WebsocketTestAdapterFactory();
    const builder = DbConnection.builder()
      .withUri('ws://127.0.0.1:1234')
      .withDatabaseName('decode-drift')
      .withWSFn(factory.openWebSocket);
    const key = ConnectionManager.getKey(
      builder.getUri(),
      builder.getModuleName()
    );
    const connection = ConnectionManager.retain(key, builder);
    await establish({ connection, factory, disconnects: [] });

    factory.current.sendToClient(driftedUserRow());
    await vi.advanceTimersByTimeAsync(120_000);

    expect(
      ConnectionManager.getSnapshot(key)?.connectionError?.message
    ).toContain("Failed to decode a row of 'user'");
    expect(ConnectionManager.getConnection(key)).toBeNull();
    expect(factory.sockets).toHaveLength(1);

    // Retry: one new connection, and the error is gone.
    const rebuilt = ConnectionManager.rebuild(key, builder);
    expect(rebuilt).not.toBeNull();
    expect(ConnectionManager.getSnapshot(key)?.connectionError).toBeUndefined();
    await vi.advanceTimersByTimeAsync(120_000);
    expect(factory.sockets).toHaveLength(2);
    ConnectionManager.release(key);
  });
});

// Upstream #6010: a message that fails to apply ends the connection. Until
// v2.16.0 the fork logged such a message and went on with the next one. A row
// that fails to decode keeps the fork's own reason (the tests above).
describe('a message that fails to apply, other than by a row decode', () => {
  const userRow = (username: string) =>
    ServerMessage.TransactionUpdate({
      querySets: [
        makeQuerySetUpdate(
          0,
          'user',
          encodeUser({ identity: anIdentity, username })
        ),
      ],
    });

  test.each([true, false])(
    "ends the connection with upstream's error (automatic reconnection %s)",
    async automaticReconnect => {
      vi.useFakeTimers();
      const h = build({ automaticReconnect });
      await establish(h);
      const cause = new Error('apply failed');
      // The public table type hides the cache's `applyOperations`.
      const userCache = h.connection.db.user as unknown as {
        applyOperations: () => unknown;
      };
      vi.spyOn(userCache, 'applyOperations').mockImplementationOnce(() => {
        throw cause;
      });

      // Node rethrows an error from a WebSocket listener on the next tick,
      // which ends the host process.
      expect(() =>
        h.factory.current.sendToClient(userRow('bob'))
      ).not.toThrow();
      await vi.advanceTimersByTimeAsync(0);

      expect(h.disconnects).toHaveLength(1);
      expect(h.disconnects[0].error?.message).toBe('Invalid server message');
      expect(h.disconnects[0].error?.cause).toBe(cause);
      expect(h.disconnects[0].next).toBeUndefined();
      expect(h.connection.isActive).toBe(false);
      expect(h.connection.isReconnecting).toBe(false);
      expect(h.factory.current.closed).toBe(true);

      // A message that arrives later is not applied, and no reconnect starts.
      h.factory.current.sendToClient(userRow('sally'));
      await vi.advanceTimersByTimeAsync(120_000);
      expect(h.connection.db.user.count()).toEqual(0n);
      expect(h.disconnects).toHaveLength(1);
      expect(h.factory.sockets).toHaveLength(1);
    }
  );
});

describe('a subscription that fails after it was applied', () => {
  const failedSubscription = () =>
    ServerMessage.SubscriptionError({
      requestId: undefined,
      querySetId: { id: 0 },
      error: 'the query can no longer run',
    });

  test.each([true, false])(
    'the disconnect event carries the error (automatic reconnection %s)',
    async automaticReconnect => {
      const h = build({ automaticReconnect });
      await establish(h);
      h.factory.current.sendToClient(failedSubscription());
      await vi.waitFor(() => expect(h.disconnects).toHaveLength(1));
      expect(h.disconnects[0].error?.message).toContain(
        'the query can no longer run'
      );
      expect(h.connection.isDisconnectRequested).toBe(true);
      expect(h.factory.sockets).toHaveLength(1);
    }
  );
});
