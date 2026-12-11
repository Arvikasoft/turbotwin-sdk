/**
 * Framework-free table tool handlers — shared logic between the MCP
 * server's table tools and the agent SDK's table tools.
 *
 * Tools: `list_tables`, `get_table_info`, `query_table`, `search_tables`,
 * `get_table_stats`.
 *
 *   1. **No `ReducerInvoker`.** All 5 tools are read-only queries over
 *      the caller's already-scoped SpacetimeConnections.
 *
 *   2. **No `TableConnectionLike` structural interface.** `TableRegistry`
 *      (`../table-registry.ts`) owns the connections abstraction.
 *      Handlers take a `TableRegistry` directly.
 *
 *   3. **No caller-scoping here.** The caller cannot escalate by naming a
 *      table, because every table was opened under the caller's
 *      identity when the SpacetimeConnections was created.
 *
 *   4. **The module enum has all 9 modules** (`TABLE_MODULE_ENUM`), the
 *      set `TableRegistry.listTables` / `searchTables` / `getStats` accept.
 *
 *   5. **`query_table` takes every option** `TableRegistry.queryTable`
 *      supports: `filterField`, `filterValue`, `filters[]`, `fields[]`,
 *      `sortBy`, `sortOrder`, `limit`, `offset`.
 *
 *   6. **Defaults live in the handler body** (`?? 50`, `?? 10`, `?? 0`,
 *      `?? 'asc'`), not in `.default()`: zod's `.default()` fires only
 *      for `undefined`, and a model may send an explicit `null`.
 *
 * Results are serialized with `serializeForTool` and pretty-printed, so
 * Identity / Timestamp / AlgebraicValue values come out readable.
 *
 * `discoverTables` dedupes the alias accessors, and the `TABLE_METADATA`
 * lookup is separator-insensitive (snake_case or camelCase).
 */
import { z } from 'zod';
import { isSubscriptionExcluded, type SdkConfig } from '../connection.js';
import { camel, fetchTable, sqlLit } from '../one-off-reads.js';
import {
  TABLE_METADATA,
  TableRegistry,
  discoverTables,
  findTable,
  rankSearchResults,
  type SearchResult,
} from '../table-registry.js';
import { executeTemporalSql } from '../temporal.js';
import { ALL_MODULE_NAMES, type AllModuleName, type SpacetimeConnections } from '../types.js';
import { serializeForTool } from '../types.js';

// ─────────────────────────────────────────────────────────────────────────────
// Serializer — pretty-printed, Identity / Timestamp / AlgebraicValue safe.
// ─────────────────────────────────────────────────────────────────────────────

function safeStringify(v: unknown): string {
  return JSON.stringify(serializeForTool(v), null, 2);
}

// ─────────────────────────────────────────────────────────────────────────────
// Module enum — the 9 modules TableRegistry lists tables of.
// ─────────────────────────────────────────────────────────────────────────────

export const TABLE_MODULE_ENUM = z.enum([
  'core',
  'telemetry',
  'memory',
  'multiplayer',
  'org',
  'simulator',
  'connector',
  'launcher',
  'bugReport',
]);

// ─────────────────────────────────────────────────────────────────────────────
// Zod schemas — `.optional().nullable()` uniformly, no `.default()` at
// schema level (defaults resolved in handler body — see point 6 above).
// ─────────────────────────────────────────────────────────────────────────────

export const TABLE_TOOL_SCHEMAS = {
  list_tables: z.object({
    module: TABLE_MODULE_ENUM.optional().nullable().describe('Filter by module'),
  }),
  get_table_info: z.object({
    // snake_case is what list_tables returns and what the db accessors actually are.
    // camelCase is still accepted (findTable ignores separators) — it used to 404.
    tableName: z
      .string()
      .describe(
        'The table name in snake_case, as returned by list_tables (e.g., "digital_twin", "twin_property", "primitive_telemetry_double")',
      ),
  }),
  query_table: z.object({
    tableName: z
      .string()
      .describe('The table name in snake_case, as returned by list_tables (e.g., "digital_twin", "twin_property")'),
    filterField: z.string().optional().nullable().describe('Field to filter by (e.g., "twinId", "streamId")'),
    filterValue: z.string().optional().nullable().describe('Value to filter for (case-insensitive for strings)'),
    filters: z
      .array(z.object({ field: z.string(), value: z.string() }))
      .optional()
      .nullable()
      .describe('Multiple AND filters: [{field, value}, ...]'),
    fields: z.array(z.string()).optional().nullable().describe('Fields to return (default: all)'),
    sortBy: z.string().optional().nullable().describe('Field to sort by'),
    sortOrder: z.enum(['asc', 'desc']).optional().nullable().describe('Sort direction (default asc)'),
    offset: z.number().optional().nullable().describe('Rows to skip (default 0)'),
    limit: z.number().optional().nullable().describe('Maximum rows to return (default 50)'),
  }),
  search_tables: z.object({
    query: z.string().describe('Text to search for across all string fields'),
    modules: z.array(TABLE_MODULE_ENUM).optional().nullable().describe('Modules to search in (default: all)'),
    limit: z.number().optional().nullable().describe('Maximum table results to return (default 10)'),
  }),
  get_table_stats: z.object({
    module: TABLE_MODULE_ENUM.optional().nullable().describe('Filter by module'),
  }),
} as const;

export const TABLE_TOOL_DESCRIPTIONS = {
  list_tables:
    'List all available tables in the SpacetimeDB local cache with their row counts, fields, and descriptions. Dynamically discovers tables from the live connection.',
  get_table_info:
    'Get detailed information about a specific table including its fields, indexes, primary key, and current row count.',
  query_table:
    'Read rows from a SpacetimeDB table in the local cache. READ-ONLY — it never creates, updates, or deletes anything, so it cannot fulfil a request to add or change data (use call_reducer for that). Can list all rows or filter by a specific field (or multiple AND filters), project selected fields, sort, and paginate. Returns serialized rows with BigInt/Timestamp/Identity values converted to strings.',
  search_tables:
    'Full-text search across all tables in the SpacetimeDB local cache. Searches string fields for the given query and returns matching tables with sample rows.',
  get_table_stats:
    'Get row counts for all tables in the local cache with per-module totals and byModule breakdown. Dynamically discovers all available tables.',
} as const;

export type TableToolName = keyof typeof TABLE_TOOL_DESCRIPTIONS;

// ─────────────────────────────────────────────────────────────────────────────
// Arg types
// ─────────────────────────────────────────────────────────────────────────────

export type ListTablesArgs = z.infer<typeof TABLE_TOOL_SCHEMAS.list_tables>;
export type GetTableInfoArgs = z.infer<typeof TABLE_TOOL_SCHEMAS.get_table_info>;
export type QueryTableArgs = z.infer<typeof TABLE_TOOL_SCHEMAS.query_table>;
export type SearchTablesArgs = z.infer<typeof TABLE_TOOL_SCHEMAS.search_tables>;
export type GetTableStatsArgs = z.infer<typeof TABLE_TOOL_SCHEMAS.get_table_stats>;

// ─────────────────────────────────────────────────────────────────────────────
// Handlers — all synchronous under the hood (TableRegistry methods are
// sync), but the return type is `string` for uniformity with the memory /
// twin / reducer slices. Consumers wrap in `async` at the tool factory.
// ─────────────────────────────────────────────────────────────────────────────

export function handleListTables(registry: TableRegistry, args: ListTablesArgs): string {
  const result = registry.listTables((args.module ?? undefined) as AllModuleName | undefined);
  return safeStringify({ tables: result, count: result.length });
}

export function handleGetTableInfo(registry: TableRegistry, args: GetTableInfoArgs): string {
  return safeStringify(registry.getTableInfo(args.tableName));
}

export function handleQueryTable(registry: TableRegistry, args: QueryTableArgs): string {
  return safeStringify(queryTableResult(registry, args));
}

/** query_table's answer as an object (poll_table_changes diffs its rows). */
export function queryTableResult(registry: TableRegistry, args: QueryTableArgs): ReturnType<TableRegistry['queryTable']> {
  return registry.queryTable(args.tableName, {
    filterField: args.filterField ?? undefined,
    filterValue: args.filterValue ?? undefined,
    // Cast because zod's `.array(.object(...)).optional().nullable()` infers
    // the inner-object properties as optional even though `z.string()` makes
    // them required — the schema shape matches TableRegistry's requirement
    // (both `field` and `value` required in each element).
    filters: (args.filters ?? undefined) as Array<{ field: string; value: string }> | undefined,
    fields: args.fields ?? undefined,
    sortBy: args.sortBy ?? undefined,
    sortOrder: (args.sortOrder ?? 'asc') as 'asc' | 'desc',
    offset: args.offset ?? 0,
    limit: args.limit ?? 50,
  });
}

export function handleSearchTables(registry: TableRegistry, args: SearchTablesArgs): string {
  const result = registry.searchTables(args.query, {
    modules: (args.modules ?? undefined) as AllModuleName[] | undefined,
    limit: args.limit ?? 10,
  });
  return safeStringify(result);
}

export function handleGetTableStats(registry: TableRegistry, args: GetTableStatsArgs): string {
  return safeStringify(registry.getStats((args.module ?? undefined) as AllModuleName | undefined));
}

// ─────────────────────────────────────────────────────────────────────────────
// One-off handlers — the same five tools over connections whose cache holds
// few or no rows: the agent SDK's per-user lane (a caller's core + telemetry,
// nothing subscribed) and the MCP (every module, a small standing set).
//
//   - query_table and search_tables fetch the rows of the table they read with
//     a one-off query (one-off-reads.ts), one table at a time. query_table sends
//     a filter on any indexed column (`twinId` on a value table) as an exact
//     WHERE. A table of `noWholeRead` is never read whole, and a table that
//     grows with twins only under MAX_SCAN_ROWS (one COUNT(*)): query_table asks
//     for an exact indexed filter instead, search_tables skips the table and names it;
//   - list_tables, get_table_info and get_table_stats read no rows: row counts
//     come from the server as the asker (`counter`: HTTP /sql `COUNT(*)`),
//     fields from the table's definition in the bindings. list_tables counts
//     nothing, get_table_info its one table, get_table_stats at most MAX_COUNTS;
//     a table not counted (budget, no lane, a failed or rate-limited count)
//     answers rowCount null with the reason in `rowCountNote`;
//   - `cache` (CachedTables) names the tables whose rows the cache holds whole:
//     those are read and counted there, as the sync handlers do. A view is read
//     only from the cache (a one-off read does not materialize one).
// The sync handlers above then run unchanged over those rows and counts.
// ─────────────────────────────────────────────────────────────────────────────
// A call that may read a table whole reads all of it (a WebSocket one-off
// takes no LIMIT), up to MAX_SCAN_ROWS rows of a twin-scaled table. There is
// no paging: that needs HTTP /sql rows decoded into the SDK's row shapes.

export type RowCountKind = 'core' | 'telemetry';
/**
 * COUNT(*) requests one call sends at most, and keeps in flight. Each is one
 * HTTP /sql request, and every module /v1/ request from Turbot's egress IP
 * shares one edge bucket (100/min, burst 50) with token mints and
 * query_temporal; /sql runs one statement per request, so counts cannot batch.
 */
const MAX_COUNTS = 20;
const COUNT_CONCURRENCY = 4;
const OVER_BUDGET = `one call counts at most ${MAX_COUNTS} tables (get_table_info counts any one)`;
const UNCOUNTED = 'not counted';

/** A live table handle's definition from the generated bindings (TableCache's own field). */
interface TableDefLike {
  sourceName?: string;
  // A column is a ColumnBuilder (`typeBuilder`, `columnMetadata`) or, with no metadata, a bare TypeBuilder.
  columns?: Record<
    string,
    {
      columnMetadata?: { name?: string };
      typeBuilder?: { algebraicType?: { tag?: string } };
      algebraicType?: { tag?: string };
    }
  >;
  /** Every index, unique or not; `columns` are row field names. */
  resolvedIndexes?: Array<{ unique?: boolean; columns?: string[] }>;
}
const defOf = (handle: unknown): TableDefLike | undefined => (handle as { tableDef?: TableDefLike } | null)?.tableDef;

/**
 * Rows a call reads whole from a table that grows with the project's twins (it
 * has a twin id column); over it, the call asks for an exact indexed filter.
 */
const MAX_SCAN_ROWS = 50_000;
/** complex_property holds collected rows, so a row cap does not bound its size. */
const isValueTable = (src: string) => src === 'complex_property' || src.startsWith('primitive_property_');
/** Tables of large rows: an asset's whole manifest, an import receipt (about 48 KB), mesh chunks and scene nodes. */
const LARGE_ROW_TABLES: ReadonlySet<string> = new Set([
  'asset_metadata',
  'import_run',
  'asset_chunk_store',
  'asset_chunk_hash_index',
  'asset_file_chunk_ref',
  'asset_canonical_node',
  'asset_rendition_node',
  'asset_scene_node',
]);
/**
 * A table (by server name) no call reads whole: the property value tables and
 * the tables of large rows. query_table asks for an exact indexed filter;
 * search_tables skips it and poll_table_changes refuses it.
 */
export const needsExactFilter = (src: string): boolean => isValueTable(src) || LARGE_ROW_TABLES.has(src);
/**
 * needsExactFilter for the MCP (a `cache` is passed); a call without one (Turbot's
 * per-user lane) refuses only the value tables, so Turbot's answers stay as measured:
 * Turbot can still read a large-row table (import_run) whole.
 */
const noWholeRead = (src: string, cache: CachedTables | undefined): boolean =>
  cache ? needsExactFilter(src) : isValueTable(src);
const wholeReadRefusal = (src: string) =>
  isValueTable(src)
    ? `${src} holds property values, which are never read whole`
    : `${src} has large rows, which are never read whole`;
const growsWithTwins = (handle: unknown) => Object.keys(defOf(handle)?.columns ?? {}).some((c) => /twinId$/i.test(c));
// A table with no twin id column (models, config, streams) is read whole with
// no row count first.

/** The single-column indexes of a table, by row field name (true = unique). */
const indexedFields = (handle: unknown) =>
  new Map(
    (defOf(handle)?.resolvedIndexes ?? [])
      .filter((i) => i.columns?.length === 1)
      .map((i) => [i.columns![0], !!i.unique] as const),
  );

/**
 * The filters on an indexed column as an exact SQL predicate (`col = lit AND …`),
 * so the server returns only those rows; null when no filter is on an index.
 * `final`: one filter on a unique index, which the registry matches exactly too
 * (`find` on a string key, an exact text match on a number), so no match means no row.
 */
function exactWhere(handle: unknown, filters: Array<{ field: string; value: string }>) {
  const columns = defOf(handle)?.columns ?? {};
  const indexes = indexedFields(handle);
  const terms: string[] = [];
  let final = false;
  for (const { field, value } of filters) {
    const name = field in columns ? field : camel(field);
    const tag = (columns[name]?.typeBuilder ?? columns[name])?.algebraicType?.tag ?? '';
    const lit = tag === 'String' ? sqlLit(value) : /^[UI](8|16|32|64|128|256)$/.test(tag) && /^\d+$/.test(value) ? value : null;
    if (!indexes.has(name) || lit === null) continue;
    terms.push(`${columns[name].columnMetadata?.name ?? name} = ${lit}`);
    final ||= filters.length === 1 && indexes.get(name)!;
  }
  return terms.length ? { where: terms.join(' AND '), final } : null;
}
/** The server name of the table behind accessor `key` (the key itself when the bindings have no definition). */
export const tableSourceName = (handle: unknown, key: string): string => defOf(handle)?.sourceName ?? key;
const sourceOf = tableSourceName;
const emptyTable = { iter: () => [][Symbol.iterator](), count: () => 0n };
type Handle = { iter?: () => Iterable<unknown> };
/** One live table: its module, handle, server name and every accessor key that names it. */
type Job = { kind: AllModuleName; handle: Handle; src: string; keys: string[] };
/** Row count per table handle, or why it was not counted. */
type Counts = Map<unknown, number | string>;

/**
 * What the cache of the handlers' connections holds, for a consumer that still
 * subscribes tables (the MCP). Without it, no table is read from the cache.
 */
export interface CachedTables {
  /** The rows of `table` (its server name) are in `module`'s cache whole: read and count them there. */
  cached(module: AllModuleName, table: string): boolean;
  /** `table` is a view, which a one-off read does not materialize: it is read only from the cache. */
  isView(module: AllModuleName, table: string): boolean;
}

/**
 * `out` (a table handler's JSON over a count-only registry) with rowCount null
 * for every uncounted table and the reasons in `rowCountNote`; get_table_stats'
 * totals sum the counted tables only.
 */
function markUncounted(out: string, jobs: Job[], counts: Counts): Record<string, unknown> {
  const why = new Map<string, string>();
  for (const j of jobs) {
    const c = counts.get(j.handle);
    if (typeof c === 'string') for (const k of j.keys) why.set(`${j.kind}\0${k}`, c);
  }
  type Entry = { name?: string; table?: string; module?: string; rowCount?: number | null };
  const o = JSON.parse(out) as Entry & {
    tables?: Entry[];
    availableTables?: Entry[];
    stats?: Entry[];
    totalRows?: number;
    byModule?: Record<string, number>;
    rowCountNote?: string;
  };
  const reasons = new Set<string>();
  for (const e of [o, ...(o.tables ?? []), ...(o.availableTables ?? []), ...(o.stats ?? [])]) {
    // A table name repeats across modules (edit_journal): the reason is the module's own.
    const w = why.get(`${e.module}\0${e.name ?? e.table ?? ''}`);
    if (w === undefined || !('rowCount' in e)) continue;
    e.rowCount = null;
    reasons.add(w);
  }
  if (o.stats) {
    const sum = (es: Entry[]) => es.reduce((s, e) => s + (e.rowCount ?? 0), 0);
    o.totalRows = sum(o.stats);
    for (const m of Object.keys(o.byModule ?? {})) o.byModule![m] = sum(o.stats.filter((e) => e.module === m));
  }
  if (reasons.size) o.rowCountNote = `rowCount null: ${[...reasons].join('; ')}`;
  return o;
}

/** The row count of `table` (its server name) in the asker's `module` database; a string is a refusal. */
export type RowCounter = (module: AllModuleName, table: string) => Promise<number | string>;

/**
 * The rows of `table` in database `db` as `config` sees them (HTTP /sql `COUNT(*)`):
 * the server counts, so no row reaches the caller. A table this token cannot see
 * counts 0, as its subscription read empty; any other error throws.
 */
export async function countTableOverHttp(config: SdkConfig, db: string, table: string): Promise<number> {
  const r = await executeTemporalSql(config, db, `SELECT COUNT(*) AS n FROM ${table}`);
  if (r.error) {
    if (/no such table/i.test(r.error)) return 0;
    throw new Error(r.error);
  }
  return Number((r.rows[0] as { n?: unknown } | undefined)?.n ?? 0);
}

/**
 * Row counts as the asker over HTTP /sql `COUNT(*)` in its core or telemetry
 * database, with the per-call config `resolveSdkConfig` mints (the agent SDK's
 * createCallerTemporalConfigResolver).
 */
export function countOverHttp(resolveSdkConfig: (kind: RowCountKind) => Promise<SdkConfig | string>): RowCounter {
  return async (kind, table) => {
    if (kind !== 'core' && kind !== 'telemetry') return `no per-user SQL lane for ${kind}`;
    const cfg = await resolveSdkConfig(kind);
    if (typeof cfg === 'string') return cfg;
    return countTableOverHttp(cfg, kind === 'core' ? cfg.stdbCoreModule : cfg.stdbTelemetryModule, table);
  };
}

const dbOf = (live: SpacetimeConnections, kind: AllModuleName) => (live[kind] as { db?: Record<string, Handle> } | undefined)?.db;
const modulesOf = (live: SpacetimeConnections) => ALL_MODULE_NAMES.filter((m) => live[m]);

/** Every live table of the connected modules, once per handle (the accessor aliases share one). */
function jobsOf(live: SpacetimeConnections): Job[] {
  const jobs = new Map<unknown, Job>();
  for (const kind of modulesOf(live)) {
    const db = dbOf(live, kind);
    for (const key of Object.keys(db ?? {})) {
      const handle = db![key];
      if (typeof handle?.iter !== 'function') continue;
      const job = jobs.get(handle) ?? { kind, handle, src: sourceOf(handle, key), keys: [] };
      job.keys.push(key);
      jobs.set(handle, job);
    }
  }
  return [...jobs.values()];
}

/**
 * Row counts as the asker (`counter`) of the first MAX_COUNTS of `jobs`,
 * COUNT_CONCURRENCY at a time. A table it does not count maps to why: over the
 * budget, or the lane refused or failed (a 429 from the shared egress bucket
 * included), after which it sends no further count.
 */
async function countRows(jobs: Job[], counter: RowCounter | undefined): Promise<Counts> {
  const counts: Counts = new Map();
  for (const j of jobs.slice(MAX_COUNTS)) counts.set(j.handle, OVER_BUDGET);
  const queue = jobs.slice(0, MAX_COUNTS);
  const count = counter ?? (async () => 'no per-user SQL lane is configured');
  let failed: string | null = null;
  const run = async () => {
    for (let job = queue.shift(); job; job = queue.shift()) {
      if (failed !== null) {
        counts.set(job.handle, failed);
        continue;
      }
      try {
        const n = await count(job.kind, job.src);
        if (typeof n === 'string') failed = n;
        counts.set(job.handle, n);
      } catch (e) {
        failed = `the count failed (${e instanceof Error ? e.message : String(e)})`;
        counts.set(job.handle, failed);
      }
    }
  };
  await Promise.all(Array.from({ length: COUNT_CONCURRENCY }, run));
  return counts;
}

/**
 * Why `job`'s table may not be read whole on this call, or null when it may:
 * a noWholeRead table never is, a table that grows with twins only under
 * MAX_SCAN_ROWS rows (one COUNT(*); an unknown size refuses).
 */
async function scanRefusal(job: Job, counter: RowCounter | undefined, cache: CachedTables | undefined): Promise<string | null> {
  if (noWholeRead(job.src, cache)) return wholeReadRefusal(job.src);
  if (!growsWithTwins(job.handle)) return null;
  const n = (await countRows([job], counter)).get(job.handle);
  if (typeof n === 'string') return `${job.src} could not be sized before reading it (${n})`;
  return (n ?? 0) > MAX_SCAN_ROWS ? `${job.src} has ${n} rows, more than one call reads whole (${MAX_SCAN_ROWS})` : null;
}

/**
 * A registry over count-only copies of the live tables: same keys and alias
 * sharing (so discovery names them as before), `count()` from `counts`, and
 * `iter()` yielding the table's field names `count` times. No row is read.
 * An uncounted table counts 1 (so its fields are listed); `markUncounted`
 * then answers its rowCount as null. A handle in `real` stays itself: its rows are in the cache.
 */
function countRegistry(live: SpacetimeConnections, counts: Counts, real: ReadonlySet<unknown>): TableRegistry {
  const mirror: Record<string, { db: Record<string, unknown> }> = {};
  for (const kind of modulesOf(live)) {
    const db = dbOf(live, kind);
    if (!db) continue;
    const copies = new Map<unknown, unknown>();
    const out: Record<string, unknown> = {};
    for (const key of Object.keys(db)) {
      const handle = db[key];
      if (typeof handle?.iter !== 'function') continue;
      if (!copies.has(handle)) {
        const c = counts.get(handle) ?? UNCOUNTED;
        const n = typeof c === 'number' ? c : 1;
        const row = Object.fromEntries(Object.keys(defOf(handle)?.columns ?? {}).map((f) => [f, undefined]));
        copies.set(
          handle,
          real.has(handle)
            ? handle
            : {
                count: () => BigInt(n),
                *iter() {
                  for (let i = 0; i < n; i++) yield row;
                },
              },
        );
      }
      out[key] = copies.get(handle);
    }
    mirror[kind] = { db: out };
  }
  return new TableRegistry(mirror as unknown as SpacetimeConnections);
}

const VIEW_NOT_LOADED = 'a view that is not loaded (query_table or get_table_info loads it)';

/**
 * Run `handle` over the count-only registry of the connected tables. A table
 * the cache holds (`cache`; with `views`, every view too) answers from the cache;
 * the other tables `pick` chooses are counted (in its order, within the budget);
 * every other table answers rowCount null with `why` (a view: VIEW_NOT_LOADED).
 * A count never refuses the call.
 */
async function counted(
  live: SpacetimeConnections,
  counter: RowCounter | undefined,
  pick: (jobs: Job[]) => Job[],
  why: string,
  handle: (r: TableRegistry) => string,
  cache: CachedTables | undefined,
  views = false,
): Promise<Record<string, unknown>> {
  const jobs = jobsOf(live);
  const isView = (j: Job) => cache?.isView(j.kind, j.src) === true;
  const real = new Set(jobs.filter((j) => cache?.cached(j.kind, j.src) || (views && isView(j))).map((j) => j.handle));
  const counts = await countRows(
    pick(jobs).filter((j) => !real.has(j.handle) && !isView(j)),
    counter,
  );
  for (const j of jobs) if (!real.has(j.handle) && !counts.has(j.handle)) counts.set(j.handle, isView(j) ? VIEW_NOT_LOADED : why);
  return markUncounted(handle(countRegistry(live, counts, real)), jobs, counts);
}

/** list_tables over `live`: counts nothing; a table in `cache` answers its cached count. */
export async function handleListTablesOneOff(
  live: SpacetimeConnections,
  args: ListTablesArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<string> {
  return safeStringify(
    await counted(
      live,
      counter,
      () => [],
      cache
        ? 'not subscribed here (get_table_info counts one table)'
        : 'list_tables does not count rows (get_table_info counts one table)',
      (r) => handleListTables(r, args),
      cache,
    ),
  );
}

/**
 * get_table_info over `live`: counts its one table (a table in `cache` and a
 * view from the cache); not found, the answer lists table names only.
 */
export async function handleGetTableInfoOneOff(
  live: SpacetimeConnections,
  args: GetTableInfoArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<string> {
  return safeStringify(
    await counted(
      live,
      counter,
      (jobs) => jobs.filter((j) => j.handle === findTable(live, args.tableName)?.table),
      'not counted',
      (r) => handleGetTableInfo(r, args),
      cache,
      true,
    ),
  );
}

/**
 * query_table over `live` as an object, or a sentence that refuses the read. A
 * table in `cache` and a view are read from the cache; any other table with an
 * exact indexed WHERE, or whole when scanRefusal allows it.
 */
export async function queryTableOneOff(
  live: SpacetimeConnections,
  args: QueryTableArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<ReturnType<TableRegistry['queryTable']> | string> {
  const found = findTable(live, args.tableName);
  // Not found: the answer lists every table, uncounted.
  if (!found)
    return (await counted(
      live,
      counter,
      () => [],
      'not counted (get_table_info counts one table)',
      (r) => handleQueryTable(r, args),
      cache,
    )) as ReturnType<TableRegistry['queryTable']>;

  const src = sourceOf(found.table, found.actualName);
  if (cache?.cached(found.module, src) || cache?.isView(found.module, src))
    return queryTableResult(new TableRegistry(live), args);

  // Filters on an indexed column (unique or not: `twinId` on a value table)
  // go to the server as an exact WHERE, and the registry's substring filter
  // runs on those rows. With no exact hit, or no indexed filter, the whole
  // table is read only when scanRefusal allows it. An exact hit answers with
  // the exact rows only, not the substring ones.
  const filters = [
    ...(args.filterField && args.filterValue != null ? [{ field: args.filterField, value: args.filterValue }] : []),
    ...((args.filters ?? []) as Array<{ field: string; value: string }>),
  ];
  const liveTable = found.table as unknown as Record<string, unknown>;
  const exact = exactWhere(found.table, filters);
  let rows = exact ? await fetchTable(live[found.module], `SELECT * FROM ${src} WHERE ${exact.where}`, liveTable) : null;
  const hits = Number((rows as { count?: () => bigint } | null)?.count?.() ?? 0);
  if (!exact || (!exact.final && hits === 0)) {
    const why = await scanRefusal({ kind: found.module, handle: found.table, src, keys: [] }, counter, cache);
    if (why) {
      const fields = [...indexedFields(found.table).keys()].join(', ');
      return (
        `${exact ? 'No row has exactly those values, and ' : ''}${why}. ` +
        `Filter with an exact value on an indexed field (${fields})` +
        `${isValueTable(src) ? '; get_twin_info and query_collected_rows read one twin' : ''}.`
      );
    }
    rows = await fetchTable(live[found.module], `SELECT * FROM ${src}`, liveTable);
  }
  const one = { [found.module]: { db: { [found.actualName]: rows ?? emptyTable } } };
  return queryTableResult(new TableRegistry(one as unknown as SpacetimeConnections), args);
}

/** query_table over `live` (see queryTableOneOff). */
export async function handleQueryTableOneOff(
  live: SpacetimeConnections,
  args: QueryTableArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<string> {
  const out = await queryTableOneOff(live, args, counter, cache);
  return typeof out === 'string' ? out : safeStringify(out);
}

/**
 * search_tables over `live`, one table at a time: fetch, search, drop, so a call
 * holds one table. A table in `cache` is searched there. A noWholeRead table
 * is never read whole, a table that grows with twins only under MAX_SCAN_ROWS
 * (sized in one budgeted pass), a view only from the cache. Skipped ones are named.
 */
export async function handleSearchTablesOneOff(
  live: SpacetimeConnections,
  args: SearchTablesArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<string> {
  const modules: string[] = args.modules ?? modulesOf(live);
  const jobs: Job[] = discoverTables(live)
    .filter((t) => modules.includes(t.module))
    .map((t) => {
      const handle = dbOf(live, t.module)![t.name];
      return { kind: t.module, handle, src: sourceOf(handle, t.name), keys: [t.name] };
    });
  const inCache = (j: Job) => cache?.cached(j.kind, j.src) === true;
  const isView = (j: Job) => cache?.isView(j.kind, j.src) === true;
  const counts = await countRows(
    jobs.filter((j) => !inCache(j) && !isView(j) && !noWholeRead(j.src, cache) && growsWithTwins(j.handle)),
    counter,
  );
  const results: SearchResult[] = [];
  const skipped: Array<{ table: string; why: string }> = [];
  for (const j of jobs) {
    const n = counts.get(j.handle);
    const why = inCache(j)
      ? null
      : isView(j)
        ? args.modules
          ? isSubscriptionExcluded(j.kind, j.src)
            ? 'a heavy view, not searched (query_table reads it)'
            : 'a view that is not loaded yet (retry in a few seconds)'
          : 'a view (name its module in `modules` to search it)'
        : noWholeRead(j.src, cache)
          ? isValueTable(j.src)
            ? 'property values are not searched (search_twins finds twins by name)'
            : 'large rows are not searched (query_table reads them by an exact filter)'
          : typeof n === 'string'
            ? n
            : (n ?? 0) > MAX_SCAN_ROWS
              ? `${n} rows, more than one call reads whole (${MAX_SCAN_ROWS})`
              : null;
    if (why) {
      skipped.push({ table: j.keys[0], why });
      continue;
    }
    const rows = inCache(j)
      ? j.handle
      : await fetchTable(live[j.kind], `SELECT * FROM ${j.src}`, j.handle as unknown as Record<string, unknown>);
    if (!rows) continue;
    const one = new TableRegistry({ [j.kind]: { db: { [j.keys[0]]: rows } } } as unknown as SpacetimeConnections);
    results.push(...one.searchTables(args.query, { limit: 1 }).tableMatches);
  }
  return safeStringify({ ...rankSearchResults(args.query, results, args.limit ?? 10), ...(skipped.length ? { skipped } : {}) });
}

/** get_table_stats over `live`: the documented tables (TABLE_METADATA) are counted first. */
export async function handleGetTableStatsOneOff(
  live: SpacetimeConnections,
  args: GetTableStatsArgs,
  counter?: RowCounter,
  cache?: CachedTables,
): Promise<string> {
  return safeStringify(
    await counted(
      live,
      counter,
      (jobs) =>
        jobs
          .filter((j) => !args.module || args.module === j.kind)
          .sort((a, b) => Number(!TABLE_METADATA[a.src]) - Number(!TABLE_METADATA[b.src])),
      'not counted',
      (r) => handleGetTableStats(r, args),
      cache,
    ),
  );
}
