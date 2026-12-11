import { afterEach, beforeEach, describe, expect, test, vi } from 'vitest';
import { ConnectionId } from '../src';
import { ServerMessage } from '../src/sdk/client_api/types';
import {
  ConnectionManager,
  connectionManagerReconnectDelayMs,
} from '../src/sdk/connection_manager.ts';
import { WebSocketTokenError } from '../src/sdk/ws';
import type { WebSocketArgs } from '../src/sdk/ws';
import { WebsocketTestAdapterFactory } from '../src/sdk/websocket_test_adapter';
import { DbConnection } from '../test-app/src/module_bindings';
import { anIdentity, bobIdentity } from './utils';

// A real manager over a real DbConnection, because the defect lives between the
// two: the manager puts a token back, and the connection decides whether to use
// it. The mocks in connection_manager_reconnect.test.ts stop at that seam.

function jwt(name: string, expSeconds: number): string {
  const claims = Buffer.from(
    JSON.stringify({ name, iat: expSeconds - 900, exp: expSeconds })
  ).toString('base64url');
  return `header.${claims}.sig`;
}

/** A session with a working token and a token the auth layer has not handed out yet. */
function tokens() {
  const exp = Math.floor(Date.now() / 1000) + 880;
  return { A: jwt('A', exp), B: jwt('B', exp + 60) };
}

type Harness = ReturnType<typeof setup>;

function setup(options: {
  token?: string;
  provider?: () => string | undefined;
  names?: Record<string, string>;
}) {
  const factory = new WebsocketTestAdapterFactory();
  const rejected = new Set<string | undefined>();
  const posts: (string | undefined)[] = [];
  const postTimes: number[] = [];
  const net = { down: false };
  const labels = new Map(
    Object.entries(options.names ?? {}).map(([name, t]) => [t, name])
  );

  const makeBuilder = () => {
    let builder = DbConnection.builder()
      .withUri('ws://127.0.0.1:1234')
      .withDatabaseName('db')
      .withWSFn(async (args: WebSocketArgs) => {
        const token = args.authToken;
        posts.push(token ? (labels.get(token) ?? token) : undefined);
        postTimes.push(Date.now());
        if (net.down) throw new Error('network down');
        if (rejected.has(token)) {
          throw new WebSocketTokenError(401, 'Invalid token');
        }
        return factory.openWebSocket(args);
      });
    if (options.token) builder = builder.withToken(options.token);
    if (options.provider) builder = builder.withTokenProvider(options.provider);
    return builder;
  };

  // A private manager: the exported singleton keeps entries across tests.
  const manager = new (ConnectionManager as any).constructor();
  const conn = manager.retain('k', makeBuilder());
  return {
    factory,
    rejected,
    posts,
    postTimes,
    net,
    manager,
    makeBuilder,
    conn,
  };
}

/** The server accepts the socket that is open now. */
async function accept(
  h: Harness,
  issued = 'issued',
  identity = anIdentity
): Promise<void> {
  await vi.advanceTimersByTimeAsync(0);
  h.factory.current.acceptConnection();
  h.factory.current.sendToClient(
    ServerMessage.InitialConnection({
      identity,
      connectionId: ConnectionId.random(),
      token: issued,
    })
  );
  await vi.advanceTimersByTimeAsync(0);
}

/** Advance until `count` POSTs have happened. */
async function untilPosts(h: Harness, count: number): Promise<void> {
  while (h.posts.length < count) await vi.advanceTimersByTimeAsync(50);
}

/**
 * A live session on token A loses its socket. The server rejects A, the forced
 * provider call still reads A, and the second 401 ends the connection. That is
 * POST 2 and POST 3; the manager has a rebuild scheduled afterwards.
 */
async function loseSessionToRejection(h: Harness, A: string): Promise<void> {
  await accept(h);
  h.rejected.add(A);
  h.factory.current.close();
  await untilPosts(h, 3);
  await vi.advanceTimersByTimeAsync(0);
}

describe('ConnectionManager rebuild after the server rejects a token', () => {
  beforeEach(() => {
    vi.useFakeTimers();
  });
  afterEach(() => {
    vi.useRealTimers();
    vi.unstubAllGlobals();
  });

  test('a rebuild after a second 401 uses the provider token, not the rejected one', async () => {
    const { A, B } = tokens();
    let current = A; // the re-mint has not landed yet
    const h = setup({ provider: () => current, names: { A, B } });
    await loseSessionToRejection(h, A);
    expect(h.posts).toEqual(['A', 'A', 'A']);

    current = B; // the re-mint lands
    await untilPosts(h, 4);
    expect(h.posts.slice(3)).toEqual(['B']);

    await accept(h);
    const snapshot = h.manager.getSnapshot('k');
    expect(snapshot.isActive).toBe(true);
    expect(snapshot.connectionError).toBeUndefined();
  });

  test('a resume event during the re-mint does not lose the connection until exp', async () => {
    const { A, B } = tokens();
    const focus: Array<() => void> = [];
    vi.stubGlobal('window', {
      addEventListener: (name: string, h: () => void) => {
        if (name === 'focus') focus.push(h);
      },
      removeEventListener: () => {},
    });
    let current = A;
    const h = setup({ provider: () => current, names: { A, B } });
    await accept(h);
    h.rejected.add(A);
    h.factory.current.close();
    await untilPosts(h, 2); // the first 401; the next retry waits on a backoff

    // The resume opens a socket at once, so the provider still reads A.
    const before = Date.now();
    await vi.advanceTimersByTimeAsync(0);
    for (const onFocus of [...focus]) onFocus();
    await vi.advanceTimersByTimeAsync(0);
    expect(h.posts).toEqual(['A', 'A', 'A']);
    expect(Date.now()).toBe(before);

    current = B;
    await vi.advanceTimersByTimeAsync(connectionManagerReconnectDelayMs(0));
    expect(h.posts).toEqual(['A', 'A', 'A', 'B']);
  });

  test('a re-mint that fails for a while recovers at the next rebuild after it lands', async () => {
    const { A, B } = tokens();
    let current = A;
    const h = setup({ provider: () => current, names: { A, B } });
    await loseSessionToRejection(h, A);

    await vi.advanceTimersByTimeAsync(20_000); // the auth layer is down
    expect(h.posts.slice(3).every(p => p === 'A')).toBe(true);

    current = B;
    const count = h.posts.length;
    await vi.advanceTimersByTimeAsync(connectionManagerReconnectDelayMs(30));
    expect(h.posts[count]).toBe('B');
    expect(h.posts).toHaveLength(count + 1);
  });

  test('a provider that throws fails the attempt, and the next rebuild asks it again', async () => {
    const { A, B } = tokens();
    let current: string | undefined = A;
    const h = setup({
      provider: () => {
        if (!current) throw new Error('no live token');
        return current;
      },
      names: { A, B },
    });
    await loseSessionToRejection(h, A);

    current = undefined;
    const count = h.posts.length;
    await vi.advanceTimersByTimeAsync(10_000);
    expect(h.posts).toHaveLength(count); // nothing reaches the server

    current = B;
    await untilPosts(h, count + 1);
    expect(h.posts[count]).toBe('B');
  });

  test('a provider that keeps returning a rejected token stays on the rebuild backoff', async () => {
    const { A } = tokens();
    const provider = vi.fn(() => A);
    const h = setup({ provider, names: { A } });
    await loseSessionToRejection(h, A);

    await untilPosts(h, 3 + 8);
    const gaps = h.postTimes.slice(3).map((t, i) => t - h.postTimes[i + 2]);
    expect(gaps).toEqual(
      Array.from({ length: 8 }, (_, i) => connectionManagerReconnectDelayMs(i))
    );
    expect(gaps.at(-1)).toBe(30_000);
    // Initial connection, the forced refresh, and one call per rebuild.
    expect(provider).toHaveBeenCalledTimes(2 + 8);
  });

  test('a token rejected before any connect also makes the rebuild ask the provider', async () => {
    const { A, B } = tokens();
    const provider = vi.fn(() => B);
    const h = setup({ token: A, provider, names: { A, B } });
    h.rejected.add(A);
    await untilPosts(h, 1);
    expect(provider).not.toHaveBeenCalled();

    await untilPosts(h, 2);
    expect(h.posts).toEqual(['A', 'B']);
    expect(provider).toHaveBeenCalledOnce();
  });

  test('a provider with no token keeps the rejected token, not an anonymous identity', async () => {
    const { A } = tokens();
    let current: string | undefined = A;
    const h = setup({ provider: () => current, names: { A } });
    await loseSessionToRejection(h, A);

    current = undefined;
    await untilPosts(h, 4);
    expect(h.posts[3]).toBe('A');
  });

  test('a provider with an empty token keeps the rejected token, not an anonymous identity', async () => {
    const { A } = tokens();
    let current = A;
    const h = setup({ provider: () => current, names: { A } });
    await loseSessionToRejection(h, A);

    current = '';
    await untilPosts(h, 4);
    expect(h.posts[3]).toBe('A');
  });

  test('a provider token for another identity ends the connection, and the rebuild takes that identity', async () => {
    const { A, B } = tokens();
    let current = A;
    const h = setup({ provider: () => current, names: { A, B } });
    await accept(h);
    expect(h.manager.getSnapshot('k').identity).toEqual(anIdentity);

    h.rejected.add(A);
    current = B;
    h.factory.current.close();
    await untilPosts(h, 3);
    expect(h.posts).toEqual(['A', 'A', 'B']);
    await accept(h, 'issued', bobIdentity);
    expect(h.manager.getSnapshot('k').isActive).toBe(false);

    // A rebuild replays the session token once. Its 401 makes the next rebuild ask.
    await untilPosts(h, 5);
    expect(h.posts.slice(3)).toEqual(['A', 'B']);
    await accept(h, 'issued', bobIdentity);
    const snapshot = h.manager.getSnapshot('k');
    expect(snapshot.isActive).toBe(true);
    expect(snapshot.identity).toEqual(bobIdentity);
  });

  test('retain() during the rebuild wait also asks the provider', async () => {
    const { A, B } = tokens();
    let current = A;
    const h = setup({ provider: () => current, names: { A, B } });
    await loseSessionToRejection(h, A);

    current = B;
    h.manager.retain('k', h.makeBuilder());
    await vi.advanceTimersByTimeAsync(0);
    expect(h.posts).toEqual(['A', 'A', 'A', 'B']);
  });

  test('rebuild() with a replacement builder uses that builder token', async () => {
    const { A, B } = tokens();
    const provider = vi.fn(() => A);
    const h = setup({ provider, names: { A, B } });
    await loseSessionToRejection(h, A);
    provider.mockClear();

    h.manager.rebuild('k', h.makeBuilder().withToken(B));
    await vi.advanceTimersByTimeAsync(0);
    expect(h.posts.at(-1)).toBe('B');
    expect(provider).not.toHaveBeenCalled();
  });
});

describe('ConnectionManager rebuild keeps the session token otherwise', () => {
  beforeEach(() => {
    vi.useFakeTimers();
  });
  afterEach(() => {
    vi.useRealTimers();
  });

  test('a rebuild after a plain failure reuses the session token and does not ask the provider', async () => {
    const { A, B } = tokens();
    const current = { token: A };
    const provider = vi.fn(() => current.token);
    const h = setup({ provider, names: { A, B } });
    await accept(h);
    expect(provider).toHaveBeenCalledOnce();

    current.token = B;
    h.net.down = true; // the rebuilt connection has a plain network failure
    h.factory.current.serverClose(1008); // terminal, so the manager rebuilds
    await untilPosts(h, 3);
    expect(h.posts).toEqual(['A', 'A', 'A']);
    expect(provider).toHaveBeenCalledOnce();

    h.net.down = false;
    await untilPosts(h, 4);
    expect(h.posts[3]).toBe('A');
    expect(provider).toHaveBeenCalledOnce();
  });

  test('the next connect ends the rejection: a later rebuild reuses the new session token', async () => {
    const { A, B } = tokens();
    let current = A;
    const provider = vi.fn(() => current);
    const h = setup({ provider, names: { A, B } });
    await loseSessionToRejection(h, A);
    current = B;
    await untilPosts(h, 4);
    await accept(h);
    provider.mockClear();

    current = A; // must not be read
    h.factory.current.serverClose(1008);
    await untilPosts(h, 5);
    expect(h.posts[4]).toBe('B');
    expect(provider).not.toHaveBeenCalled();
  });

  test('an anonymous connection keeps its issued token, also after a rejection', async () => {
    const h = setup({});
    await accept(h, 'issued');
    expect(h.posts).toEqual([undefined]);

    h.factory.current.serverClose(1008);
    await untilPosts(h, 2);
    expect(h.posts[1]).toBe('issued');

    await accept(h, 'issued');
    h.rejected.add('issued');
    h.factory.current.serverClose(1008);
    await untilPosts(h, 4);
    await vi.advanceTimersByTimeAsync(0);
    expect(h.posts.slice(2)).toEqual(['issued', 'issued']);
  });

  test('a static token with no provider is replayed on the rebuild backoff', async () => {
    const h = setup({ token: 'static' });
    h.rejected.add('static');
    await untilPosts(h, 4);
    expect(h.posts).toEqual(['static', 'static', 'static', 'static']);
    expect(h.postTimes[3] - h.postTimes[2]).toBe(
      connectionManagerReconnectDelayMs(2)
    );
  });

  test('a session token with a provider is used first, and the provider is not asked', async () => {
    const { A, B } = tokens();
    const provider = vi.fn(() => B);
    const h = setup({ token: A, provider, names: { A, B } });
    await accept(h);
    expect(h.posts).toEqual(['A']);
    expect(provider).not.toHaveBeenCalled();
  });
});
