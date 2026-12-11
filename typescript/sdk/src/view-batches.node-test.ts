/**
 * Views never share a subscribe batch with plain tables.
 *
 * Since SpacetimeDB 2.16 a subscribe that reads a view is refused with
 * BudgetExceeded when the database's energy account is empty, and a batch fails
 * WHOLE: a view in the plain-table batch would blind the client to every table in
 * it. This pins the rule over the REAL generated bindings of every module the SDK
 * carries, the view detection against the `#[view]` items of the module sources,
 * the error check on the server's text, and the ConnectionManager's handling of a
 * refused view batch.
 */
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';

import {
  ConnectionManager,
  defaultTableNames,
  isBudgetExceeded,
  planSubscriptions,
  subscriptionBatches,
  viewTableNames,
  type SdkConfig,
} from './connection.js';
import { tables as asset } from './generated/asset/index.js';
import { tables as bugReport } from './generated/bugReport/index.js';
import { tables as connector } from './generated/connector/index.js';
import { tables as core } from './generated/core/index.js';
import { tables as launcher } from './generated/launcher/index.js';
import { tables as memory } from './generated/memory/index.js';
import { tables as multiplayer } from './generated/multiplayer/index.js';
import { tables as org } from './generated/org/index.js';
import { tables as platform } from './generated/platform/index.js';
import { tables as simulator } from './generated/simulator/index.js';
import { tables as telemetry } from './generated/telemetry/index.js';

const MODULES: Record<string, Record<string, unknown>> = {
  asset,
  bugReport,
  connector,
  core,
  launcher,
  memory,
  multiplayer,
  org,
  platform,
  simulator,
  telemetry,
};

/** Every server-side table name of a module (the refs carry each table twice, by accessor and alias). */
const sourceNames = (tables: Record<string, unknown>) => [
  ...new Set(Object.values(tables).map((r) => (r as { sourceName: string }).sourceName)),
];

/** The text a client gets for a refused view read (stdb/crates/engine/src/error.rs, ViewError::InternalError). */
const BUDGET_TEXT = 'The module instance encountered a fatal error: View execution exceeded its budget';

test('no subscribe batch of any module holds a view together with a plain table', () => {
  let viewsSeen = 0;
  for (const [module, tables] of Object.entries(MODULES)) {
    const views = viewTableNames(tables);
    viewsSeen += views.size;
    // The full list, not only the default one: a consumer's own list may name any table.
    for (const names of [sourceNames(tables), defaultTableNames(module, tables)!]) {
      const batches = subscriptionBatches(names, views);
      for (const batch of batches) {
        const inBatch = batch.map((q) => q.replace('SELECT * FROM ', ''));
        const nViews = inBatch.filter((t) => views.has(t)).length;
        assert.ok(
          nViews === 0 || inBatch.length === 1,
          `${module}: batch ${JSON.stringify(inBatch)} mixes a view with other tables`,
        );
      }
      // Nothing is lost or doubled by the split.
      assert.deepEqual(
        batches.flat().sort(),
        names.map((t) => `SELECT * FROM ${t}`).sort(),
        `${module}: split changed the tables`,
      );
    }
  }
  assert.ok(viewsSeen > 0, 'no view found in any module: the detection broke');
});

test('view detection agrees with the #[view] items of the module sources', (t) => {
  const root = fileURLToPath(new URL('../../../modulelib/src/', import.meta.url));
  if (!existsSync(root)) return t.skip('module sources not in this checkout');
  const rustViews = new Set<string>();
  const walk = (dir: string) => {
    for (const e of readdirSync(dir, { withFileTypes: true })) {
      const path = `${dir}${e.name}`;
      if (e.isDirectory()) walk(`${path}/`);
      else if (e.name.endsWith('.rs'))
        for (const m of readFileSync(path, 'utf8').matchAll(
          /#\[(?:spacetimedb::)?view\(\s*(?:accessor|name)\s*=\s*([a-z0-9_]+)/g,
        ))
          rustViews.add(m[1]);
    }
  };
  walk(root);
  assert.ok(rustViews.size > 20, `found only ${rustViews.size} #[view] items: the pattern broke`);
  for (const [module, tables] of Object.entries(MODULES)) {
    const expected = sourceNames(tables)
      .filter((n) => rustViews.has(n))
      .sort();
    assert.deepEqual([...viewTableNames(tables)].sort(), expected, `${module}: detected views differ from the #[view] items`);
  }
});

test('views get a batch each, after the plain tables and the own-batch tables', () => {
  const views = new Set(['my_a', 'my_b']);
  assert.deepEqual(planSubscriptions(['a', 'my_a', 'edit_journal', 'b', 'my_b'], views), {
    main: ['a', 'b'],
    own: ['edit_journal'],
    views: ['my_a', 'my_b'],
  });
  assert.deepEqual(subscriptionBatches(['a', 'my_a', 'edit_journal', 'b', 'my_b'], views), [
    ['SELECT * FROM a', 'SELECT * FROM b'],
    ['SELECT * FROM edit_journal'],
    ['SELECT * FROM my_a'],
    ['SELECT * FROM my_b'],
  ]);
  assert.deepEqual(subscriptionBatches(['my_a'], views), [['SELECT * FROM my_a']]);
});

test('isBudgetExceeded recognises the server text, in the shapes the SDK hands over', () => {
  assert.equal(isBudgetExceeded(BUDGET_TEXT), true);
  assert.equal(isBudgetExceeded(new Error(`${BUDGET_TEXT}, executing: \`SELECT * FROM my_asset\``)), true);
  assert.equal(isBudgetExceeded({ event: new Error(BUDGET_TEXT) }), true);
  assert.equal(isBudgetExceeded('no such table: my_asset'), false);
  assert.equal(isBudgetExceeded(new Error('The module instance encountered a fatal error: boom')), false);
  assert.equal(isBudgetExceeded(undefined), false);
});

// A fake connection whose subscribe outcome is scripted per query.
function fakeConnection(outcome: (query: string, attempt: number) => unknown) {
  const subscribes: string[] = [];
  const attempts = new Map<string, number>();
  class FakeDbConnection {
    static builder() {
      let onConnect: (conn: unknown, identity: unknown, token: string) => void = () => {};
      const builder = {
        withUri: () => builder,
        withDatabaseName: () => builder,
        withToken: () => builder,
        withTokenProvider: () => builder,
        onConnect(cb: typeof onConnect) {
          onConnect = cb;
          return builder;
        },
        onConnectError: () => builder,
        onDisconnect: () => builder,
        build() {
          const conn = {
            subscriptionBuilder() {
              let applied: () => void = () => {};
              let failed: (...a: unknown[]) => void = () => {};
              const sub = {
                onApplied: (cb: () => void) => ((applied = cb), sub),
                onError: (cb: (...a: unknown[]) => void) => ((failed = cb), sub),
                subscribe(queries: string[]) {
                  const key = queries.join(' | ');
                  subscribes.push(key);
                  const attempt = (attempts.get(key) ?? 0) + 1;
                  attempts.set(key, attempt);
                  const err = outcome(key, attempt);
                  if (err === undefined) applied();
                  else failed({}, err);
                },
              };
              return sub;
            },
            disconnect() {},
            isDisconnectRequested: false,
          };
          queueMicrotask(() => onConnect(conn, { toHexString: () => '0xfake' }, 't'));
          return conn;
        },
      };
      return builder;
    }
  }
  return { FakeDbConnection, subscribes };
}

const config: SdkConfig = {
  stdbUri: 'ws://localhost:0',
  stdbCoreModule: '',
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
  stdbToken: 'token',
};
const silent = { info: () => {}, warn: () => {}, error: () => {} };
const TABLES = ['presence_state', 'discoverable_sessions', 'my_sessions'];

async function connectWith(outcome: (query: string, attempt: number) => unknown) {
  const { FakeDbConnection, subscribes } = fakeConnection(outcome);
  const cm = new ConnectionManager(config, silent);
  cm.registerExternalModule({
    name: 'external',
    DbConnectionClass: FakeDbConnection,
    moduleName: 'ext-db',
    tables: multiplayer,
    tableNames: TABLES,
  });
  await cm.connect();
  return { cm, subscribes };
}

test('a view batch refused for no credits is reported with its cause and not retried; the table batch stays subscribed', async () => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
  try {
    const { cm, subscribes } = await connectWith((q) => (q.includes('my_sessions') ? new Error(BUDGET_TEXT) : undefined));
    assert.deepEqual(subscribes, [
      'SELECT * FROM presence_state',
      'SELECT * FROM discoverable_sessions',
      'SELECT * FROM my_sessions',
    ]);
    await vi.advanceTimersByTimeAsync(10 * 60_000);
    assert.equal(subscribes.filter((q) => q.includes('my_sessions')).length, 1, 'retried a budget refusal');
    const status = cm.getStatus().external;
    assert.equal(status.isConnected, true);
    assert.equal(status.subscriptionError, undefined, 'the table batch must stay healthy');
    assert.match(status.viewErrors!.my_sessions, /view my_sessions not subscribed: .*energy account is empty \(no credits\)/);
    cm.disconnect();
  } finally {
    vi.useRealTimers();
  }
});

test('a view batch that fails for another reason is retried, and the table batch is not resubscribed', async () => {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
  try {
    const { cm, subscribes } = await connectWith((q, attempt) =>
      q.includes('my_sessions') && attempt < 2 ? new Error('no such table: my_sessions') : undefined,
    );
    assert.equal(subscribes.filter((q) => q.includes('my_sessions')).length, 1);
    await vi.advanceTimersByTimeAsync(60_000);
    assert.equal(subscribes.filter((q) => q.includes('my_sessions')).length, 2, 'the failed view was not retried');
    assert.equal(subscribes.filter((q) => q.includes('presence_state')).length, 1);
    assert.equal(cm.getStatus().external.viewErrors, undefined);
    cm.disconnect();
  } finally {
    vi.useRealTimers();
  }
});
