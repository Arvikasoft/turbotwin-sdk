import { describe, expect, it } from 'vitest';

import { DbConnectionBuilder } from '../src/sdk/db_connection_builder';
import { DbConnectionImpl } from '../src/sdk/db_connection_impl';
import type { WebSocketAdapter, WebSocketArgs } from '../src/sdk/ws';

const remoteModule = {
  tables: {},
  reducers: [],
  procedures: [],
  versionInfo: { cliVersion: '2.8.0' },
};

function noopSocket(): WebSocketAdapter {
  return {
    protocol: 'v1.bsatn.spacetimedb',
    send: () => {},
    close: () => {},
    set onclose(_h: (ev: CloseEvent) => void) {},
    set onopen(_h: () => void) {},
    set onmessage(_m: (msg: { data: Uint8Array }) => void) {},
    set onerror(_e: (msg: ErrorEvent) => void) {},
  };
}

/** A builder wired to a fake socket, recording the token of every attempt. */
function harness(): {
  builder: DbConnectionBuilder<any>;
  tokens: (string | undefined)[];
} {
  const tokens: (string | undefined)[] = [];
  const builder = new DbConnectionBuilder<any>(
    remoteModule as any,
    config => new DbConnectionImpl(config as any) as any
  )
    .withUri('ws://example.test')
    .withDatabaseName('db')
    .withWSFn(async (args: WebSocketArgs) => {
      tokens.push(args.authToken);
      return noopSocket();
    });
  return { builder, tokens };
}

const flush = () => new Promise(resolve => setTimeout(resolve, 0));

describe('auth token resolution per connection attempt', () => {
  // THE regression: `ConnectionManager` re-runs the SAME builder object on every
  // reconnect. With a baked-in string that means an expired credential is
  // replayed forever; a provider must be re-read for each attempt.
  it('re-reads the provider on every build from one builder', async () => {
    const { builder, tokens } = harness();
    const issued = ['token-1', 'token-2', 'token-3'];
    builder.withTokenProvider(() => issued.shift());

    builder.build();
    builder.build();
    builder.build();
    await flush();

    expect(tokens).toEqual(['token-1', 'token-2', 'token-3']);
  });

  it('accepts an async provider', async () => {
    const { builder, tokens } = harness();
    builder.withTokenProvider(async () => 'fresh');

    builder.build();
    await flush();

    expect(tokens).toEqual(['fresh']);
  });

  // A dead refresh must not silently fall back to another token. The attempt
  // fails with `connectError`, and `ConnectionManager` retries. (With
  // `withToken()` as well, the first attempt uses that token, as in upstream.)
  it('does not connect when the provider throws', async () => {
    const { builder, tokens } = harness();
    builder.withTokenProvider(() => {
      throw new Error('refresh token is dead');
    });

    const connection = builder.build();
    await flush();

    expect(tokens).toEqual([]);
    expect(connection.isActive).toBe(false);
  });

  it('still supports a plain token string unchanged', async () => {
    const { builder, tokens } = harness();
    builder.withToken('static');

    builder.build();
    builder.build();
    await flush();

    expect(tokens).toEqual(['static', 'static']);
  });
});
