/**
 * One-off reads: what a caller-scoped read tool reads, fetched per call with
 * one-off SQL (`conn.sql`) over the asker's own WebSocket, never from a
 * subscribed cache.
 *
 * The per-user project connections subscribe no value table (a full project
 * subscription can hold more rows than a small agent process has memory for).
 * Each read tool names the
 * tables and filters it needs; this file fetches exactly those rows and hands
 * the unchanged shared handlers a db-shaped snapshot of them (`iter`, `count`,
 * and the unique-index `find`s the live table offers). The rows come from the
 * same connection, identity and row decoder as the cache did, so the answers
 * are the same, and Turbot holds them only for the call.
 *
 * The WebSocket one-off lane takes subscription SQL: `SELECT * FROM t [WHERE]`
 * with `=`, `<`, `AND`, `OR` and index semijoins; no LIMIT, COUNT or column
 * list. Counts that would otherwise read a whole table use HTTP /sql
 * (tool-handlers/table.ts).
 */
import { PROPERTY_VALUE_TABLES } from './property-tables.js';
import { TELEMETRY_TABLE_NAMES } from './telemetry-tables.js';
import { displayNameCandidates, type TwinNamesDbLike } from './twin-names.js';

/** Table (snake_case source name) -> SQL predicate, or null for every row. */
export type ReadPlan = Record<string, string | null>;

/** The slice of a generated DbConnection a caller read uses. */
interface OneOffConnection {
  db?: Record<string, unknown>;
  sql?(query: string): Promise<{ tables?: Array<{ rows?: unknown[] }> }>;
}

/** A db-shaped view over fetched rows, keyed by table source name. */
export interface Snapshot {
  db: Record<string, unknown>;
}

/** A SQL string literal (one-off reads are SELECT-only and run with the asker's own rights). */
export const sqlLit = (v: string): string => `'${v.replace(/'/g, "''")}'`;

/** `col = 'a' OR col = 'b'` (a non-empty list). */
export const anyOf = (col: string, values: string[]): string => values.map((v) => `${col} = ${sqlLit(v)}`).join(' OR ');

/** Server says the table is not in this module (a module published before the table landed). */
const isMissingTable = (e: unknown) => /no such table/i.test(e instanceof Error ? e.message : String(e));

/** snake_case -> camelCase (a row field name from its column name). */
export const camel = (s: string) => s.replace(/_([a-z0-9])/g, (_m, c: string) => c.toUpperCase());

function sameValue(a: unknown, b: unknown): boolean {
  if (a === b) return true;
  const hex = (v: unknown) => (v as { toHexString?: () => string } | null)?.toHexString?.();
  return hex(a) !== undefined && hex(a) === hex(b);
}

/**
 * A table handle over `rows`: `iter()`, `count()` (a bigint, like the cache's),
 * and `<accessor>.find(v)` for exactly the unique-index accessors the live
 * handle has, so a handler's index path and its scan path behave as they did
 * on the cache.
 */
function snapshotTable(rows: unknown[], live: Record<string, unknown> | undefined): unknown {
  const base = { iter: () => rows[Symbol.iterator](), count: () => BigInt(rows.length) };
  return new Proxy(base, {
    get(target, key) {
      if (key in target) return target[key as keyof typeof target];
      if (typeof key !== 'string' || typeof (live?.[key] as { find?: unknown })?.find !== 'function') return undefined;
      return {
        find: (v: unknown) =>
          rows.find((r) => {
            const row = r as Record<string, unknown>;
            return sameValue(key in row ? row[key] : row[camel(key)], v);
          }),
      };
    },
  });
}

/**
 * The rows of one one-off SELECT on `conn`; null when the server has no such
 * table (a module published before the table landed). Any other failure
 * throws: the tool reports it rather than answer from nothing.
 */
export async function fetchRows(conn: unknown, query: string): Promise<unknown[] | null> {
  const c = conn as OneOffConnection | null | undefined;
  if (!c?.sql) throw new Error('this connection cannot run a one-off read');
  try {
    const res = await c.sql(query);
    return (res.tables ?? []).flatMap((t) => t.rows ?? []);
  } catch (e) {
    if (isMissingTable(e)) return null;
    throw e;
  }
}

/** `fetchRows` as a table handle shaped like `live` (see snapshotTable); null = no such table. */
export async function fetchTable(conn: unknown, query: string, live: Record<string, unknown>): Promise<unknown> {
  const rows = await fetchRows(conn, query);
  return rows ? snapshotTable(rows, live) : null;
}

/**
 * Fetch every table of `plan` from `conn` and return the snapshot. A table the
 * connection's bindings do not know, or the server does not have, is left out
 * (the handlers' deploy-skew paths treat it as absent, as with the cache).
 */
export async function readSnapshot(conn: unknown, plan: ReadPlan): Promise<Snapshot> {
  const db = (conn as OneOffConnection | null | undefined)?.db;
  const entries = await Promise.all(
    Object.entries(plan).map(async ([table, where]) => {
      const live = db?.[table] as Record<string, unknown> | undefined;
      if (!live) return null;
      const t = await fetchTable(conn, `SELECT * FROM ${table}${where ? ` WHERE ${where}` : ''}`, live);
      return t ? ([table, t] as const) : null;
    }),
  );
  return { db: Object.fromEntries(entries.filter((e) => e !== null)) };
}

/**
 * On the caller lane (`oneOff`), the snapshot `read` fetches; otherwise `conn`
 * itself, whose subscribed cache holds every table (a static per-project set).
 */
export async function viewOf<T>(conn: T, oneOff: boolean, read: (c: T) => Promise<Snapshot>): Promise<T> {
  return oneOff && conn ? ((await read(conn)) as unknown as T) : conn;
}

/** One snapshot from several; a table in more than one keeps the later's rows. */
export function mergeSnapshots(...snaps: Snapshot[]): Snapshot {
  return { db: Object.assign({}, ...snaps.map((s) => s.db)) };
}

/**
 * One twin: its `digital_twin` row, its properties and their values (every
 * value table carries `twin_id`), `system_config` for its display name, and
 * its model. What get_twin_info, query_collected_rows and query_property_as_of read.
 */
export async function readTwin(conn: unknown, twinId: string): Promise<Snapshot> {
  const id = `twin_id = ${sqlLit(twinId)}`;
  const plan: ReadPlan = { digital_twin: id, twin_property: id, system_config: null };
  for (const t of PROPERTY_VALUE_TABLES) plan[t] = id;
  const snap = await readSnapshot(conn, plan);
  const twin = (
    snap.db.digital_twin as { twinId?: { find(id: string): { dtmi: string } | undefined } } | undefined
  )?.twinId?.find(twinId);
  if (!twin) return snap;
  return mergeSnapshots(snap, await readSnapshot(conn, { dtdl_interface: `dtmi = ${sqlLit(twin.dtmi)}` }));
}

/**
 * The rows every twin's display name comes from: `system_config`, the
 * candidate-named `twin_property` rows and their string values, so
 * `buildTwinDisplayNameMap` on the snapshot gives what it gave on the cache.
 * O(twins) short rows, never the other properties.
 */
export async function readDisplayNames(conn: unknown): Promise<Snapshot> {
  const config = await readSnapshot(conn, { system_config: null });
  const names = displayNameCandidates(config.db as TwinNamesDbLike);
  const live = (conn as OneOffConnection).db?.primitive_property_string as Record<string, unknown> | undefined;
  // One index semijoin per candidate: the values of those properties only.
  const [props, ...values] = await Promise.all([
    readSnapshot(conn, { twin_property: anyOf('name', names) }),
    ...(live ? names : []).map((n) =>
      fetchRows(
        conn,
        `SELECT s.* FROM primitive_property_string s JOIN twin_property p ON s.property_id = p.property_id WHERE p.name = ${sqlLit(n)}`,
      ),
    ),
  ]);
  const rows = (values as (unknown[] | null)[]).flatMap((r) => r ?? []);
  const strings: Snapshot = { db: live ? { primitive_property_string: snapshotTable(rows, live) } : {} };
  return mergeSnapshots(config, props as Snapshot, strings);
}

/** A string that holds a JSON list or object (a collected sheet's rows), not one plain value. */
export function isPackedValue(value: unknown): boolean {
  if (typeof value !== 'string' || !/^\s*[[{]/.test(value)) return false;
  try {
    return typeof JSON.parse(value) === 'object';
  } catch {
    return false; // "[draft] Booster"
  }
}

/**
 * Whether the property in `snap` holds collected rows: one point read of its first
 * row per model, since a model's property keeps one shape.
 */
async function holdsPackedValues(conn: unknown, snap: Snapshot): Promise<boolean> {
  type Rows = { iter(): Iterable<{ twinId: string; dtmi: string; propertyId: bigint }> };
  const twins = (snap.db.digital_twin as Rows | undefined)?.iter() ?? [];
  const dtmiOf = new Map(Array.from(twins, (t) => [t.twinId, t.dtmi]));
  const firstOfModel = new Map<string | undefined, bigint>();
  for (const p of (snap.db.twin_property as Rows | undefined)?.iter() ?? []) {
    const dtmi = dtmiOf.get(p.twinId);
    if (!firstOfModel.has(dtmi)) firstOfModel.set(dtmi, p.propertyId);
  }
  const rows = await Promise.all(
    [...firstOfModel.values()].map((id) => fetchRows(conn, `SELECT * FROM primitive_property_string WHERE property_id = ${id}`)),
  );
  return rows.some((r) => (r as Array<{ value: unknown }> | null)?.some((row) => isPackedValue(row.value)));
}

/**
 * Every plain value of the property called `name` across the project, with its
 * `twin_property` rows and `digital_twin`: one index semijoin per value table,
 * O(twins) rows. Never `complex_property`, and no string column when the property
 * holds collected rows: those are JSON strings with no size bound.
 *
 * Limit: a property that is a list on one model and plain text on another reads
 * no string column, so the plain ones go uncounted (the tool's note says so),
 * because a WebSocket one-off read has no per-model semijoin. A list and plain
 * text on twins of ONE model still reads the column; the tool then leaves the
 * lists out by isPackedValue.
 */
export async function readPropertyValues(conn: unknown, name: string): Promise<Snapshot> {
  const db = (conn as OneOffConnection).db ?? {};
  const base = await readSnapshot(conn, { twin_property: `name = ${sqlLit(name)}`, digital_twin: null });
  const packed = !!db.primitive_property_string && (await holdsPackedValues(conn, base));
  const tables = PROPERTY_VALUE_TABLES.filter(
    (t) => t !== 'complex_property' && db[t] && !(packed && t === 'primitive_property_string'),
  );
  const values = await Promise.all(
    tables.map((t) =>
      fetchTable(
        conn,
        `SELECT s.* FROM ${t} s JOIN twin_property p ON s.property_id = p.property_id WHERE p.name = ${sqlLit(name)}`,
        db[t] as Record<string, unknown>,
      ),
    ),
  );
  const fetched = tables.flatMap((t, i) => (values[i] ? [[t, values[i]]] : []));
  return mergeSnapshots(base, { db: Object.fromEntries(fetched) });
}

/** `plan` plus every twin's display-name rows (list_twins, search_twins, find_twins_missing, spatial). */
export async function readWithNames(conn: unknown, plan: ReadPlan): Promise<Snapshot> {
  const [snap, names] = await Promise.all([readSnapshot(conn, plan), readDisplayNames(conn)]);
  return mergeSnapshots(snap, names);
}

/** One snapshot from several over `conn`; a table in more than one keeps the rows of each (a row may repeat). */
function unionSnapshots(conn: unknown, ...snaps: Snapshot[]): Snapshot {
  const live = (conn as OneOffConnection).db ?? {};
  const rows = new Map<string, unknown[]>();
  for (const s of snaps)
    for (const [t, h] of Object.entries(s.db))
      rows.set(t, [...(rows.get(t) ?? []), ...(h as { iter(): Iterable<unknown> }).iter()]);
  return { db: Object.fromEntries([...rows].map(([t, r]) => [t, snapshotTable(r, live[t] as Record<string, unknown>)])) };
}

/** `snap` plus `conn`'s procedures and reducers: for a handler that reads the snapshot, then calls the module. */
export function withCalls(conn: unknown, snap: Snapshot): Snapshot {
  const c = conn as { procedures?: unknown; reducers?: unknown } | null | undefined;
  return { ...snap, procedures: c?.procedures, reducers: c?.reducers } as Snapshot;
}

// ── The read plans of the twin tools: what each reads, for every consumer (agent SDK, MCP server) ──

/** Every telemetry table whole: each holds one row per stream, its latest reading.
 *  get_recent_telemetry, list_telemetry_streams, watch_telemetry. */
export const readTelemetry = (conn: unknown): Promise<Snapshot> =>
  readSnapshot(conn, Object.fromEntries(TELEMETRY_TABLE_NAMES.map((t) => [t, null])));

/** The core side of list_telemetry_streams: each stream's linked twins. */
export const readStreamLinks = (conn: unknown): Promise<Snapshot> => readSnapshot(conn, { twin_telemetry_link: null });

/** Every twin with its display name: list_twins, search_twins. */
export const readTwinList = (conn: unknown): Promise<Snapshot> => readWithNames(conn, { digital_twin: null });

/** find_twins_missing: twins, metadata, names and the placement rows `kind` checks. */
export const readTwinsMissing = (conn: unknown, kind: 'location' | 'binding' | string): Promise<Snapshot> =>
  readWithNames(conn, {
    digital_twin: null,
    turbotwin_metadata: null,
    ...(kind === 'location' ? { twin_position: null } : { twin_asset_binding: null, model_asset_binding: null }),
  });

/** list_edits: the live journal, or for a from/to window only the module's `journal_history` procedure. */
export const readJournal = async (conn: unknown, args: { from?: string | null; to?: string | null }): Promise<Snapshot> =>
  args.from || args.to ? withCalls(conn, { db: {} }) : readSnapshot(conn, { edit_journal: null });

/** undo_edit: the live journal, then the module's undo procedures and reducer. */
export const readUndoJournal = async (conn: unknown): Promise<Snapshot> =>
  withCalls(conn, await readSnapshot(conn, { edit_journal: null }));

/** The core side of find_twins_in and whats_in_my_view: positions, metadata (who is Dynamic), twins and names. */
export const readSpatialCore = (conn: unknown): Promise<Snapshot> =>
  readWithNames(conn, { twin_position: null, digital_twin: null, turbotwin_metadata: null });

/** The telemetry side of the spatial tools: each Dynamic twin's live pose. */
export const readTransforms = (conn: unknown): Promise<Snapshot> => readSnapshot(conn, { twin_transform: null });

/** Line twins whose properties find_path reads to find the filter's name in another case. */
const PATH_NAME_PROBE = 20;

/**
 * find_path: the stored lines (`complex_property`, of `lineProperty` only when given), positions and
 * metadata for twin ends, names, and the values of the filter's property.
 *
 * The filter's property is matched by its exact name first; when no twin has that name, by the
 * name the first line twins spell differently in case (as the handler matches it in the cache).
 *
 * Without `lineProperty` every complex value is read, since the line tag is not a column.
 * The case-insensitive fallback looks at the properties of the first PATH_NAME_PROBE line twins only.
 */
export async function readPathNetwork(
  conn: unknown,
  args: { lineProperty?: string | null; filter?: { property: string } | null },
): Promise<Snapshot> {
  const linesRead = readWithNames(conn, {
    complex_property: args.lineProperty ? `name = ${sqlLit(args.lineProperty)}` : null,
    twin_position: null,
    turbotwin_metadata: null,
  });
  if (!args.filter) return unionSnapshots(conn, await linesRead);
  const property = args.filter.property;
  const [lines, exact] = await Promise.all([linesRead, readPropertyValues(conn, property)]);
  type Rows = { iter(): Iterable<{ twinId: string; name: string }> } | undefined;
  if ([...((exact.db.twin_property as Rows)?.iter() ?? [])].length > 0) return unionSnapshots(conn, lines, exact);
  const lineTwins = [...new Set(Array.from((lines.db.complex_property as Rows)?.iter() ?? [], (r) => r.twinId))];
  if (lineTwins.length === 0) return unionSnapshots(conn, lines, exact);
  const probe = await readSnapshot(conn, { twin_property: anyOf('twin_id', lineTwins.slice(0, PATH_NAME_PROBE)) });
  const lower = property.toLowerCase();
  const spelled = Array.from((probe.db.twin_property as Rows)?.iter() ?? []).find((p) => p.name.toLowerCase() === lower)?.name;
  return unionSnapshots(conn, lines, spelled ? await readPropertyValues(conn, spelled) : exact);
}
