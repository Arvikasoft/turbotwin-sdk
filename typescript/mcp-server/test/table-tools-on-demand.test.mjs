/**
 * The generic table tools (list_tables, get_table_info, query_table,
 * search_tables, poll_table_changes) answer from an EMPTY cache: rows one-off,
 * counts over HTTP /sql with a minted token, views subscribed on demand.
 * A table the manager has subscribed and applied answers from the cache with
 * no request at all, as before (the plugin UI polls query_table every 5 s).
 *
 * Run: npm test
 */
import { afterEach, test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { tempHome } from './temp-home.mjs';

tempHome('tt-table-tools-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN']) delete process.env[k];
const { onDemandTables, TableRegistry, handleListTables, handleGetTableInfo, handleQueryTable, handleSearchTables } = await import('@turbotwin/sdk');
const { createTableTools } = await import('../src/tools/table-tools.ts');
const { createWatchTools } = await import('../src/tools/watch-tools.ts');
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');

const snake = (f) => f.replace(/[A-Z]/g, (c) => `_${c.toLowerCase()}`);
const camel = (s) => s.replace(/_([a-z0-9])/g, (_m, c) => c.toUpperCase());

/** Per module: table -> { fields: {name: tag}, unique?, indexed?: [], view?: true }. */
const SCHEMA = {
  core: {
    digital_twin: { fields: { twinId: 'String', dtmi: 'String' }, unique: 'twinId', indexed: ['dtmi'] },
    edit_journal: { fields: { editId: 'U64', summary: 'String' }, unique: 'editId' },
    primitive_property_double: { fields: { propertyId: 'String', twinId: 'String', value: 'F64' }, unique: 'propertyId', indexed: ['twinId'] },
    import_run: { fields: { runId: 'String', receipt: 'String' }, unique: 'runId' },
  },
  multiplayer: {
    my_player_focuses: { fields: { presenceId: 'U64', focusedTwinId: 'String' }, view: true },
  },
  telemetry: {
    alert_event: { fields: { id: 'U64', ruleId: 'U64' }, unique: 'id' },
  },
};

const SERVER = {
  core: {
    digital_twin: [
      { twinId: 'pump-1', dtmi: 'dtmi:pump;1' },
      { twinId: 'pump-2', dtmi: 'dtmi:pump;1' },
      { twinId: 'valve-1', dtmi: 'dtmi:valve;1' },
    ],
    edit_journal: [{ editId: 1n, summary: 'renamed pump-1' }],
    primitive_property_double: [{ propertyId: 'p1', twinId: 'pump-1', value: 3.5 }],
    import_run: [{ runId: 'r1', receipt: 'x'.repeat(100) }],
  },
  multiplayer: {
    my_player_focuses: [{ presenceId: 7n, focusedTwinId: 'pump-1' }],
  },
  telemetry: {
    alert_event: [{ id: 4n, ruleId: 1n }],
  },
};

/** A literal of the fake's WHERE: 'text' or a number (u64 columns decode to bigint). */
const lit = (v) => (v.startsWith("'") ? v.slice(1, -1).replace(/''/g, "'") : BigInt(v));
const same = (a, b) => (typeof a === 'bigint' || typeof b === 'bigint' ? BigInt(a) === BigInt(b) : a === b);

/** A generated DbConnection stand-in: tables with a tableDef, a cache (`cache`), one-off sql() over `server`. */
function conn(module, server, cached) {
  const cache = cached ? structuredClone(server) : {};
  const queries = [];
  const subscribed = [];
  const unsubscribed = [];
  const db = {};
  for (const [table, def] of Object.entries(SCHEMA[module])) {
    const rows = () => cache[table] ?? [];
    db[table] = {
      tableDef: {
        sourceName: table,
        columns: Object.fromEntries(
          Object.entries(def.fields).map(([f, tag]) => [f, { columnMetadata: { name: snake(f) }, typeBuilder: { algebraicType: { tag } } }]),
        ),
        resolvedIndexes: [
          ...(def.unique ? [{ unique: true, columns: [def.unique] }] : []),
          ...(def.indexed ?? []).map((c) => ({ unique: false, columns: [c] })),
        ],
      },
      iter: () => rows()[Symbol.iterator](),
      count: () => BigInt(rows().length),
      ...(def.unique ? { [def.unique]: { find: (v) => rows().find((r) => same(r[def.unique], v)) } } : {}),
    };
  }
  return {
    db,
    cache,
    queries,
    subscribed,
    unsubscribed,
    async sql(q) {
      queries.push(q);
      const m = /^SELECT \* FROM (\w+)(?: WHERE (.+))?$/.exec(q);
      if (!m) throw new Error(`fake sql: unsupported ${q}`);
      if (SCHEMA[module][m[1]]?.view) throw new Error(`a one-off read of the view ${m[1]}`);
      const terms = (m[2]?.split(/\s+AND\s+/) ?? []).map((t) => /^(\w+) = (.+)$/.exec(t));
      return { tables: [{ rows: (server[m[1]] ?? []).filter((r) => terms.every(([, c, v]) => same(r[camel(c)], lit(v)))) }] };
    },
    subscriptionBuilder() {
      let applied = () => {};
      const b = {
        onApplied: (cb) => ((applied = cb), b),
        onError: () => b,
        subscribe(qs) {
          for (const q of qs) {
            const t = /FROM (\w+)/.exec(q)[1];
            subscribed.push(t);
            setTimeout(() => {
              cache[t] = [...(server[t] ?? [])];
              applied();
            }, 1);
          }
          return { unsubscribe: () => unsubscribed.push(...qs) };
        },
      };
      return b;
    },
  };
}

/**
 * An MCP ToolContext over fresh connections: `cached` = the manager subscribed and applied every table (today);
 * `seat: false` = the org mints the user no token (an org admin without a seat in the project).
 */
function context({ cached = false, seat = true } = {}) {
  const connections = Object.fromEntries(Object.keys(SCHEMA).map((m) => [m, conn(m, SERVER[m], cached)]));
  const ctx = {
    connections,
    config: {
      stdbUri: 'wss://fake.test',
      stdbToken: 'user-token',
      getScopedToken: async (db) => {
        if (!seat) throw new Error(`not authorized for ${db}`);
        return `minted-for-${db}`;
      },
    },
    connectionManager: {
      getModuleNames: () => ({ core: 'p-core', multiplayer: 'o-mp', telemetry: 'p-telemetry' }),
      isTableCached: () => cached,
      isView: (m, t) => SCHEMA[m]?.[t]?.view === true,
      getStatus: () => ({}),
      isFullyConnected: () => true,
    },
    tableRegistry: new TableRegistry(connections),
  };
  ctx.onDemand = onDemandTables((m) => ctx.connections[m]);
  return ctx;
}

const tool = (ctx, name) => [...createTableTools(ctx), ...createWatchTools(ctx)].find((t) => t.name === name);
const call = async (ctx, name, args = {}) => (await tool(ctx, name).handler(args)).content.map((c) => c.text);
const queries = (ctx) => Object.values(ctx.connections).flatMap((c) => c.queries);

/**
 * HTTP /sql COUNT(*) answered from SERVER, recording each request. As the real server, it refuses the user's own
 * login token and takes only one minted for that database; `fail` answers every request with that status.
 */
let counts = [];
function fakeFetch({ fail } = {}) {
  counts = [];
  globalThis.fetch = async (url, init) => {
    counts.push({ url: String(url), auth: init.headers.Authorization, body: init.body });
    const table = /FROM (\w+)/.exec(init.body)[1];
    const db = /database\/([^/]+)\/sql/.exec(String(url))[1];
    const status = fail ?? (init.headers.Authorization === `Bearer minted-for-${db}` ? 200 : 403);
    if (status !== 200) return { ok: false, status, text: async () => 'not allowed' };
    const rows = SERVER[{ 'p-core': 'core', 'p-telemetry': 'telemetry' }[db] ?? 'multiplayer'][table] ?? [];
    return { ok: true, json: async () => ({ rows: [{ n: rows.length }] }) };
  };
}
const realFetch = globalThis.fetch;
afterEach(() => {
  globalThis.fetch = realFetch;
});

/** Today's answer: the sync handler over a full cache. */
const today = (handler, args) => handler(new TableRegistry(context({ cached: true }).connections), args);

test('list_tables with an empty cache answers rowCount null with a note, never 0, and reads nothing', async () => {
  fakeFetch();
  const ctx = context();
  const [text] = await call(ctx, 'list_tables', {});
  const out = JSON.parse(text);
  const twin = out.tables.find((t) => t.name === 'digital_twin');
  assert.equal(twin.rowCount, null);
  assert.deepEqual(twin.fields, ['twinId', 'dtmi']);
  assert.match(out.rowCountNote, /not subscribed here/);
  assert.match(out.rowCountNote, /a view that is not loaded/);
  assert.deepEqual(queries(ctx), []);
  assert.deepEqual(counts, []);
});

test('list_tables over the full cache answers what it answered before', async () => {
  fakeFetch();
  const [text] = await call(context({ cached: true }), 'list_tables', {});
  assert.equal(text, today(handleListTables, {}));
  assert.deepEqual(counts, []);
});

test('get_table_info with an empty cache counts over HTTP with a token minted for that database', async () => {
  fakeFetch();
  const ctx = context();
  const out = JSON.parse((await call(ctx, 'get_table_info', { tableName: 'digital_twin' }))[0]);
  assert.equal(out.rowCount, 3);
  assert.deepEqual(
    counts.map((c) => [c.auth, c.body]),
    [['Bearer minted-for-p-core', 'SELECT COUNT(*) AS n FROM digital_twin']],
  );
  assert.match(counts[0].url, /^https:\/\/fake\.test\/v1\/database\/p-core\/sql$/);
  assert.deepEqual(queries(ctx), [], 'no row is read');
  // The full cache answers as before, without a request.
  fakeFetch();
  assert.equal(
    (await call(context({ cached: true }), 'get_table_info', { tableName: 'digital_twin' }))[0],
    today(handleGetTableInfo, { tableName: 'digital_twin' }),
  );
  assert.deepEqual(counts, []);
});

test('get_table_info answers rowCount null with a note when the count fails', async () => {
  fakeFetch({ fail: 429 });
  const ctx = context();
  const out = JSON.parse((await call(ctx, 'get_table_info', { tableName: 'digital_twin' }))[0]);
  assert.equal(out.rowCount, null);
  assert.match(out.rowCountNote, /the count failed \(HTTP 429: not allowed\)/);
  assert.deepEqual(queries(ctx), [], 'only a refused token reads the table');
});

test('query_table without a filter reads a table that grows with twins', async () => {
  fakeFetch();
  const ctx = context();
  const out = JSON.parse((await call(ctx, 'query_table', { tableName: 'digital_twin' }))[0]);
  assert.equal(out.rows.length, 3);
  assert.deepEqual(queries(ctx), ['SELECT * FROM digital_twin']);
});

test('a user the org mints no token for gets the same answers, counted over their own connection', async () => {
  fakeFetch();
  const ctx = context({ seat: false });
  const info = JSON.parse((await call(ctx, 'get_table_info', { tableName: 'digital_twin' }))[0]);
  assert.equal(info.rowCount, 3);
  assert.equal(info.rowCountNote, undefined);
  const rows = JSON.parse((await call(ctx, 'query_table', { tableName: 'digital_twin' }))[0]);
  assert.equal(rows.rows.length, 3);
  const found = JSON.parse((await call(ctx, 'search_tables', { query: 'pump' }))[0]);
  assert.ok(found.tableMatches.some((m) => m.table === 'digital_twin'));

  // A table that needs an exact filter stays uncounted: it is never read whole.
  const values = JSON.parse((await call(ctx, 'get_table_info', { tableName: 'primitive_property_double' }))[0]);
  assert.equal(values.rowCount, null);
  assert.match(values.rowCountNote, /HTTP 403/);
  assert.ok(!queries(ctx).some((q) => /primitive_property_double|import_run/.test(q)));
});

test('query_table with an empty cache sends an exact indexed filter as WHERE, and answers as over the full cache', async () => {
  fakeFetch();
  for (const args of [
    { tableName: 'digital_twin', filterField: 'twinId', filterValue: 'pump-2' },
    { tableName: 'digital_twin', filters: [{ field: 'dtmi', value: 'dtmi:pump;1' }], fields: ['twinId'] },
    { tableName: 'primitive_property_double', filterField: 'twinId', filterValue: 'pump-1' },
  ]) {
    const ctx = context();
    const [text] = await call(ctx, 'query_table', args);
    assert.equal(text, today(handleQueryTable, args), JSON.stringify(args));
    assert.equal(queries(ctx).length, 1);
    assert.match(queries(ctx)[0], / WHERE /);
  }
});

test('query_table refuses a table that needs an exact filter when none is given, and reads none of it', async () => {
  fakeFetch();
  for (const tableName of ['import_run', 'primitive_property_double']) {
    const ctx = context();
    const [text] = await call(ctx, 'query_table', { tableName });
    assert.match(text, /never read whole\. Filter with an exact value on an indexed field/);
    assert.deepEqual(queries(ctx), []);
  }
  const ctx = context();
  const out = JSON.parse((await call(ctx, 'query_table', { tableName: 'import_run', filterField: 'runId', filterValue: 'r1' }))[0]);
  assert.equal(out.totalCount, 1);
  assert.deepEqual(queries(ctx), ["SELECT * FROM import_run WHERE run_id = 'r1'"]);
});

test('query_table on a subscribed table answers from the cache with no read (the plugin UI poll)', async () => {
  fakeFetch();
  const ctx = context({ cached: true });
  const args = { tableName: 'edit_journal', sortBy: 'editId', sortOrder: 'desc', limit: 5 };
  assert.equal((await call(ctx, 'query_table', args))[0], today(handleQueryTable, args));
  assert.equal((await call(ctx, 'query_table', { tableName: 'my_player_focuses' }))[0], today(handleQueryTable, { tableName: 'my_player_focuses' }));
  assert.deepEqual(queries(ctx), []);
  assert.deepEqual(counts, []);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, [], 'a view the manager holds is not subscribed again');
});

for (const [module, table, sortBy] of [
  ['core', 'edit_journal', 'editId'],
  ['telemetry', 'alert_event', 'id'],
]) {
  test(`the plugin UI's 5 s poll of ${table} reads one-off once with no wait or note, then the cache; 5 minutes after the last poll it is released`, async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    try {
      fakeFetch();
      const ctx = context();
      const args = { tableName: table, sortBy, sortOrder: 'desc', limit: 100 };
      // No timer advances: the first poll answers while its subscription is still pending.
      assert.deepEqual(await call(ctx, 'query_table', args), [today(handleQueryTable, args)], 'no note: the one-off answer is complete');
      assert.equal(queries(ctx).length, 1, 'the first poll reads one-off');
      await vi.advanceTimersByTimeAsync(5000);
      assert.deepEqual(await call(ctx, 'query_table', args), [today(handleQueryTable, args)]);
      assert.deepEqual(ctx.connections[module].subscribed, [table], 'one subscription for both polls');
      assert.equal(queries(ctx).length, 1, 'the second poll reads the cache');
      assert.deepEqual(counts, []);

      await vi.advanceTimersByTimeAsync(5 * 60_000 + 1000);
      assert.deepEqual(ctx.connections[module].unsubscribed, [`SELECT * FROM ${table}`]);
      assert.deepEqual(ctx.onDemand.active(), []);
    } finally {
      vi.useRealTimers();
    }
  });
}

test('query_table on a view with an empty cache subscribes it on demand, then answers from the cache', async () => {
  fakeFetch();
  const ctx = context();
  const args = { tableName: 'my_player_focuses' };
  assert.deepEqual(await call(ctx, 'query_table', args), [today(handleQueryTable, args)]);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_player_focuses']);
  assert.deepEqual(queries(ctx), [], 'a view is never read one-off');
  // Loaded, it is read from the cache: no second subscribe.
  await call(ctx, 'query_table', args);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_player_focuses']);
});

test('search_tables with an empty cache reads each table one-off and names the tables it skips', async () => {
  fakeFetch();
  const ctx = context();
  const out = JSON.parse((await call(ctx, 'search_tables', { query: 'pump' }))[0]);
  const before = JSON.parse(today(handleSearchTables, { query: 'pump' }));
  // The tables it searched match as over the full cache; the skipped ones are named.
  const skipped = new Set(out.skipped.map((s) => s.table));
  assert.deepEqual(
    out.tableMatches,
    before.tableMatches.filter((m) => !skipped.has(m.table)),
  );
  assert.deepEqual(
    out.skipped.map((s) => s.table),
    ['primitive_property_double', 'import_run', 'my_player_focuses'],
  );
  assert.match(out.skipped[2].why, /name its module/);
  assert.ok(!queries(ctx).some((q) => /primitive_property_double|import_run/.test(q)), 'never read whole');
  assert.deepEqual(ctx.connections.multiplayer.subscribed, []);

  // Named, a module's views are subscribed and searched.
  const mp = JSON.parse((await call(ctx, 'search_tables', { query: 'pump', modules: ['multiplayer'] }))[0]);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_player_focuses']);
  assert.deepEqual(
    mp.tableMatches.map((m) => m.table),
    ['my_player_focuses'],
  );
  assert.equal(mp.skipped, undefined);
});

test('search_tables over the full cache answers what it answered before', async () => {
  fakeFetch();
  const ctx = context({ cached: true });
  assert.equal((await call(ctx, 'search_tables', { query: 'pump' }))[0], today(handleSearchTables, { query: 'pump' }));
  assert.deepEqual(queries(ctx), []);
});

test('poll_table_changes reads the table one-off on each poll and diffs it, and refuses a table that needs a filter', async () => {
  fakeFetch();
  const server = structuredClone(SERVER.core);
  const ctx = context();
  ctx.connections.core = conn('core', server, false);
  const base = JSON.parse((await call(ctx, 'poll_table_changes', { tableName: 'digital_twin' }))[0]);
  assert.equal(base.baseline, true);
  assert.equal(base.rowCount, 3);
  server.digital_twin.push({ twinId: 'pump-3', dtmi: 'dtmi:pump;1' });
  const next = JSON.parse((await call(ctx, 'poll_table_changes', { tableName: 'digital_twin' }))[0]);
  assert.equal(next.added, 1);
  assert.deepEqual(next.changes.added, [{ twinId: 'pump-3', dtmi: 'dtmi:pump;1' }]);
  assert.deepEqual(ctx.connections.core.queries, ['SELECT * FROM digital_twin', 'SELECT * FROM digital_twin']);

  const refused = JSON.parse((await call(ctx, 'poll_table_changes', { tableName: 'primitive_property_double' }))[0]);
  assert.match(refused.error, /never read whole, so poll_table_changes cannot watch it/);
  assert.equal(ctx.connections.core.queries.length, 2);

  // Subscribed, a poll reads the cache.
  const full = context({ cached: true });
  const cachedBase = JSON.parse((await call(full, 'poll_table_changes', { tableName: 'edit_journal' }))[0]);
  assert.equal(cachedBase.rowCount, 1);
  assert.deepEqual(queries(full), []);
});

test('query_table keeps a view it loaded on demand from going idle: each read ensures it', async () => {
  fakeFetch();
  const ctx = context();
  const ensure = ctx.onDemand.ensure;
  let ensures = 0;
  ctx.onDemand.ensure = (needs, o) => ((ensures += 1), ensure(needs, o));
  for (let i = 0; i < 3; i++) await call(ctx, 'query_table', { tableName: 'my_player_focuses' });
  assert.equal(ensures, 3, 'ensure() is what moves the idle deadline');
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_player_focuses'], 'subscribed once');
});

test('search_tables with a module never subscribes a view the default subscription leaves out, and names it', async () => {
  SCHEMA.multiplayer.my_scope_peers = { fields: { presenceId: 'U64' }, view: true };
  try {
    fakeFetch();
    const ctx = context();
    const out = JSON.parse((await call(ctx, 'search_tables', { query: 'pump', modules: ['multiplayer'] }))[0]);
    assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_player_focuses']);
    assert.deepEqual(out.skipped, [{ table: 'my_scope_peers', why: 'a heavy view, not searched (query_table reads it)' }]);
  } finally {
    delete SCHEMA.multiplayer.my_scope_peers;
  }
});

test('an uncounted rowCount null stays in its own module: the same table name elsewhere keeps its count', async () => {
  SCHEMA.multiplayer.edit_journal = SCHEMA.core.edit_journal;
  try {
    fakeFetch({ fail: 429 });
    const ctx = context();
    // core is subscribed and applied; the multiplayer copy is counted over HTTP, and refused.
    ctx.connectionManager.isTableCached = (m) => m === 'core';
    ctx.connections.core = conn('core', SERVER.core, true);
    const out = JSON.parse((await call(ctx, 'list_tables', {}))[0]);
    const rows = out.tables.filter((t) => t.name === 'edit_journal').map((t) => [t.module, t.rowCount]);
    assert.deepEqual(rows, [
      ['core', 1],
      ['multiplayer', null],
    ]);
  } finally {
    delete SCHEMA.multiplayer.edit_journal;
  }
});

test('get_connection_status lists the on-demand subscriptions', async () => {
  const ctx = context();
  await call(ctx, 'query_table', { tableName: 'my_player_focuses' });
  const status = createConnectionTools({ ...ctx, profile: undefined }).find((t) => t.name === 'get_connection_status');
  const out = JSON.parse((await status.handler({})).content[0].text);
  assert.deepEqual(out.onDemand, [{ module: 'multiplayer', table: 'my_player_focuses', sql: 'SELECT * FROM my_player_focuses', ready: true }]);
});
