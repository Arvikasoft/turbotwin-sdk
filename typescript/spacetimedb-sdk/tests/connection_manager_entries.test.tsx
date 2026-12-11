// @vitest-environment happy-dom
import { cleanup, render } from '@testing-library/react';
import * as React from 'react';
import { afterEach, expect, test } from 'vitest';
import { ConnectionId } from '../src';

// Checks the built `dist`, so run `pnpm build` first (CI does). tsup bundles
// each package entry on its own, so each entry holds its own ConnectionManager
// pool, and the React providers fill only the pool of `spacetimedb/react`. The
// same source tree under `src` has one pool and cannot show this.
function fakeBuilder(moduleName: string) {
  const connection = {
    isActive: false,
    connectionId: ConnectionId.random(),
    disconnect() {},
    removeOnConnect() {},
    removeOnAutomaticReconnect() {},
    removeOnDisconnect() {},
    removeOnConnectError() {},
  };
  const builder = {
    getUri: () => 'ws://entries-test',
    getModuleName: () => moduleName,
    build: () => connection,
    withAutomaticReconnect: () => builder,
    onConnect: () => builder,
    onAutomaticReconnect: () => builder,
    onDisconnect: () => builder,
    onConnectError: () => builder,
  };
  return { builder, connection };
}

afterEach(cleanup);

test('ConnectionManager of spacetimedb/react reaches the pool of its providers', async () => {
  // @ts-expect-error: tsc emits index.d.ts, which does not cover index.mjs.
  const react = await import('../dist/react/index.mjs');
  // @ts-expect-error: as above.
  const root = await import('../dist/index.mjs');
  const first = fakeBuilder('db');
  render(
    <react.SpacetimeDBMultiProvider connections={{ db: first.builder }}>
      <div />
    </react.SpacetimeDBMultiProvider>
  );
  const key = react.ConnectionManager.getKey('ws://entries-test', 'db');

  expect(react.ConnectionManager.getConnection(key)).toBe(first.connection);
  const second = fakeBuilder('db');
  expect(react.ConnectionManager.rebuild(key, second.builder)).toBe(
    second.connection
  );

  // The trap this export closes: the root entry's pool has no such entry.
  expect(root.ConnectionManager.getConnection(key)).toBeNull();
  expect(root.ConnectionManager.rebuild(key, second.builder)).toBeNull();
});
