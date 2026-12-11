import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { Identity } from 'spacetimedb';
import { findTable, discoverTables, TableRegistry } from './table-registry.js';

/**
 * Regression: get_table_info / query_table both told the model to pass a table name in
 * camelCase ("digitalTwin"), but the SpacetimeDB db accessors are snake_case
 * ("digital_twin"). The old fallback only lowercased — comparing "digital_twin" to
 * "digitaltwin" — so it never matched, and a model that believed the tool schema got a
 * hard `Table "digitalTwin" not found`. Verified live against the dev cluster before
 * fixing: `admin_user` resolved, `adminUser` 404'd.
 */

const fakeTable = (rows: unknown[] = []) => ({ iter: () => rows, count: () => rows.length });

// Minimal shape of what findTable walks: connections -> module db -> table accessors.
const connections = {
  core: { db: { digital_twin: fakeTable([{ twinId: 't1' }]), twin_property: fakeTable() } },
} as never;

test('snake_case (what list_tables returns) resolves', () => {
  const found = findTable(connections, 'digital_twin');
  assert.equal(found?.actualName, 'digital_twin');
  assert.equal(found?.module, 'core');
});

test('camelCase (what the tool schema used to demand) now resolves to the same table', () => {
  const found = findTable(connections, 'digitalTwin');
  assert.equal(found?.actualName, 'digital_twin'); // the REAL accessor, not the input
});

test('case and separators are both ignored', () => {
  for (const [name, expected] of [
    ['DigitalTwin', 'digital_twin'],
    ['DIGITAL_TWIN', 'digital_twin'],
    ['digitaltwin', 'digital_twin'],
    ['twinProperty', 'twin_property'],
  ]) {
    assert.equal(findTable(connections, name)?.actualName, expected, `expected "${name}" to resolve to ${expected}`);
  }
});

test('a genuinely unknown table still returns null (no over-eager fuzzy match)', () => {
  assert.equal(findTable(connections, 'nope'), null);
  // "twin" must NOT collapse into "digital_twin" — normalization strips separators,
  // it does not do substring matching.
  assert.equal(findTable(connections, 'twin'), null);
});

/**
 * Regression: generated bindings expose each table TWICE (camelCase accessor +
 * deprecated snake_case alias getter onto the SAME handle), so the old
 * `Object.keys(db)` walk in `discoverTables` reported — and iterated — every
 * table twice, and the camelCase copy missed the snake_case TABLE_METADATA.
 */

/** Mimics the generated `__withTableAccessorAliases` shim over a db view. */
function aliasedDb(tables: Record<string, unknown[]>, aliases: Record<string, string>) {
  const db: Record<string, unknown> = {};
  for (const [accessor, rows] of Object.entries(tables)) {
    Object.defineProperty(db, accessor, { enumerable: true, value: fakeTable(rows) });
  }
  for (const [snake, camel] of Object.entries(aliases)) {
    Object.defineProperty(db, snake, { enumerable: true, get: () => db[camel] });
  }
  return db;
}

const aliasedConnections = {
  core: {
    db: aliasedDb(
      { digitalTwin: [{ twinId: 'a' }], dtdlInterface: [] },
      { digital_twin: 'digitalTwin', dtdl_interface: 'dtdlInterface' },
    ),
  },
} as never;

test('discoverTables returns one entry per table, named by its server (snake) name', () => {
  const found = discoverTables(aliasedConnections);
  assert.equal(found.length, 2);
  assert.deepEqual(found.map((t) => t.name).sort(), ['digital_twin', 'dtdl_interface']);
  assert.equal(found.find((t) => t.name === 'digital_twin')!.rowCount, 1);
});

test('listTables resolves TABLE_METADATA for the deduped name', () => {
  const info = new TableRegistry(aliasedConnections).listTables().find((t) => t.name === 'digital_twin')!;
  assert.notEqual(info.description, '(no description)');
  assert.equal(info.primaryKey, 'twinId');
});

/**
 * Security: an org agent's cache holds every project's `my_memory_files` notes
 * (and every user's on an older agents module). The generic table tools must never list or return it;
 * only the memory tool, which filters by the asker, reads it.
 */
test('my_memory_files is never listed or queried', () => {
  const conns = {
    memory: {
      db: aliasedDb(
        { myMemoryFiles: [{ scope: `user:${'b'.repeat(64)}`, path: 'p.md', content: 'BOB PRIVATE NOTE' }], myHandoffBundles: [] },
        { my_memory_files: 'myMemoryFiles', my_handoff_bundles: 'myHandoffBundles' },
      ),
    },
  } as never;
  assert.deepEqual(
    discoverTables(conns).map((t) => t.name),
    ['my_handoff_bundles'],
  );
  for (const name of ['my_memory_files', 'myMemoryFiles', 'MY_MEMORY_FILES']) assert.equal(findTable(conns, name), null);
  const registry = new TableRegistry(conns);
  const result = registry.queryTable('my_memory_files');
  assert.ok('error' in result && !JSON.stringify(result).includes('BOB'));
  assert.ok(!JSON.stringify(registry.searchTables('PRIVATE')).includes('BOB'));
});

/**
 * Regression: the client cache's `count()` returns a bigint, so `getStats` summed
 * `0 + 2n` and get_table_stats threw "Cannot mix BigInt and other types".
 */
test('row counts from a bigint count() are numbers, and get_table_stats sums them', () => {
  const bigintTable = (rows: unknown[]) => ({ iter: () => rows, count: () => BigInt(rows.length) });
  const conns = {
    core: { db: { digital_twin: bigintTable([{ twinId: 't1' }, { twinId: 't2' }]), dtdl_interface: bigintTable([]) } },
  } as never;
  assert.deepEqual(
    discoverTables(conns).map((t) => t.rowCount),
    [2, 0],
  );
  const stats = new TableRegistry(conns).getStats();
  assert.equal(stats.totalRows, 2);
  assert.deepEqual(stats.byModule, { core: 2 });
});

/**
 * Regression: a filter on an enum column compared "[object Object]" with the value and matched
 * nothing, and a snake_case field name matched no row key, so a filter on presence_state by
 * display_name and actor_type found no row at all. `fields` dropped snake_case names silently.
 */
const presence = () =>
  new TableRegistry({
    multiplayer: {
      db: {
        presence_state: fakeTable([
          { presenceId: 1n, displayName: 'Turbot', actorType: { tag: 'Agent' }, userIdentity: new Identity(0xabn) },
          { presenceId: 2n, displayName: 'Turbot fan', actorType: { tag: 'Player' }, userIdentity: new Identity(0xcdn) },
        ]),
      },
    },
  } as never);
const ids = (result: unknown) => (result as { rows: Array<{ presenceId: string }> }).rows.map((r) => r.presenceId);

test('a filter on an enum column matches its tag, ignoring case', () => {
  for (const value of ['Agent', 'agent']) {
    assert.deepEqual(ids(presence().queryTable('presence_state', { filters: [{ field: 'actorType', value }] })), ['1']);
  }
});

test('snake_case and camelCase field names filter alike', () => {
  for (const [name, type] of [
    ['display_name', 'actor_type'],
    ['displayName', 'actorType'],
  ]) {
    const filters = [
      { field: name, value: 'Turbot' },
      { field: type, value: 'Agent' },
    ];
    assert.deepEqual(ids(presence().queryTable('presence_state', { filters })), ['1']);
  }
});

test('an Identity filter matches its hex and the decimal query_table prints', () => {
  for (const value of [new Identity(0xabn).toHexString(), 0xabn.toString()]) {
    assert.deepEqual(ids(presence().queryTable('presence_state', { filterField: 'user_identity', filterValue: value })), ['1']);
  }
});

test('fields takes snake_case names and names the fields no row has', () => {
  const result = presence().queryTable('presence_state', { fields: ['presence_id', 'user_identity', 'nope'] }) as {
    fields: string[];
    unknownFields?: string[];
  };
  assert.deepEqual(result.fields, ['presenceId', 'userIdentity']);
  assert.deepEqual(result.unknownFields, ['nope']);
  assert.ok(!('unknownFields' in presence().queryTable('presence_state', { fields: ['displayName'] })));
});

/**
 * Regression: resolving a snake_case filter to its camelCase key lost the unique index that the
 * bindings expose only under the snake_case accessor, so an exact lookup became a substring scan.
 */
test('a snake_case filter on a unique string index stays exact; an index on another type takes the scan', () => {
  const deployments = [{ databaseName: 'x-p1-core' }, { databaseName: 'x-p2-core' }];
  const people = [{ userIdentity: new Identity(0xabn) }];
  const registry = new TableRegistry({
    org: {
      db: {
        org_module_deployment: {
          ...fakeTable(deployments),
          database_name: { find: (value: unknown) => deployments.find((d) => d.databaseName === value) },
        },
        person: {
          ...fakeTable(people),
          user_identity: {
            find: () => {
              throw new Error('find takes an Identity, not text');
            },
          },
        },
      },
    },
  } as never);
  const names = (value: string) =>
    (
      registry.queryTable('org_module_deployment', { filterField: 'database_name', filterValue: value }) as {
        rows: Array<{ databaseName: string }>;
      }
    ).rows.map((r) => r.databaseName);
  assert.deepEqual(names('core'), []);
  assert.deepEqual(names('x-p1-core'), ['x-p1-core']);
  const hex = new Identity(0xabn).toHexString();
  assert.equal(
    (registry.queryTable('person', { filterField: 'user_identity', filterValue: hex }) as { rows: unknown[] }).rows.length,
    1,
  );
});

/**
 * Regression: query_table's filter value is a string by schema, and `find` compares with
 * the key's own type, so one filter on a u64 primary key found nothing while any other
 * filter returned the same row.
 */
const keyed = (key: string, rows: Record<string, unknown>[]) => ({
  iter: () => rows,
  count: () => rows.length,
  [key]: { find: (v: unknown) => rows.find((r) => r[key] === v) },
});

test('one filter on a u64 primary key finds the row from its string value', () => {
  const row = { propertyId: 1025n, twinId: 'pump-01', value: 148.2 };
  const registry = new TableRegistry({ core: { db: { primitive_property_double: keyed('propertyId', [row]) } } } as never);
  const query = (value: string) =>
    registry.queryTable('primitive_property_double', { filters: [{ field: 'propertyId', value }] }) as { totalCount: number };
  assert.equal(query('1025').totalCount, 1);
  assert.equal(query('102').totalCount, 0);
});

test('one filter on a string primary key stays an exact match, not a substring', () => {
  const registry = new TableRegistry({ core: { db: { digital_twin: keyed('twinId', [{ twinId: 'pump-01' }]) } } } as never);
  const query = (value: string) =>
    registry.queryTable('digital_twin', { filters: [{ field: 'twinId', value }] }) as { totalCount: number };
  assert.equal(query('pump-01').totalCount, 1);
  assert.equal(query('pump').totalCount, 0);
});

/**
 * Regression: a Timestamp stringifies to "[object Object]", so a sort on a Timestamp
 * column compared equal strings and kept cache order, and `limit: 1` returned a row
 * that was not the latest. A sortBy no row has sorted nothing, with no sign of it.
 */
const runRows = [3n, 1n, 2n].map((micros) => ({
  runId: `r${micros}`,
  // The fields of the client SDK's Timestamp, which has no toString or valueOf either.
  recordedAt: { __timestamp_micros_since_unix_epoch__: micros },
}));
const runs = () => new TableRegistry({ core: { db: { import_run: fakeTable(runRows) } } } as never);
const runIds = (result: unknown) => (result as { rows: Array<{ runId: string }> }).rows.map((r) => r.runId);

test('a Timestamp column sorts by time, both ways, before the limit', () => {
  assert.deepEqual(runIds(runs().queryTable('import_run', { sortBy: 'recordedAt' })), ['r1', 'r2', 'r3']);
  assert.deepEqual(runIds(runs().queryTable('import_run', { sortBy: 'recordedAt', sortOrder: 'desc', limit: 1 })), ['r3']);
});

test('a sortBy no row has is an error that names the fields', () => {
  assert.deepEqual(runs().queryTable('import_run', { sortBy: 'recorded_at' }), {
    error: 'Cannot sort import_run by "recorded_at": no row has that field',
    availableFields: ['runId', 'recordedAt'],
  });
});

test('a sortBy on an empty table is no error: there is nothing to check it against', () => {
  const empty = new TableRegistry({ core: { db: { import_run: fakeTable([]) } } } as never);
  assert.ok(!('error' in empty.queryTable('import_run', { sortBy: 'recordedAt' })));
});
