/**
 * One fixture project, two ways to read it (tests only):
 *   - `cacheConnections`: a subscribed cache (`iter`, `count`, unique `find`),
 *     what the static per-project set and the old caller pool read;
 *   - `oneOffConnections`: an empty cache (its `iter` and `find` throw) plus a
 *     fake `sql()` that answers the one-off queries @turbotwin/sdk one-off-reads.ts sends:
 *     `SELECT * FROM t [WHERE col = lit [OR|AND col = lit ...]]` and the
 *     display-name semijoin. An unknown table answers like the server.
 * A tool gives the same answer over both when it reads only through one-off
 * queries; one cache read throws.
 */
type Row = Record<string, unknown>;
export type Fixture = { core: Record<string, Row[]>; telemetry?: Record<string, Row[]> };

/** Unique-index accessors the generated handles offer, per table. */
const UNIQUE: Record<string, string> = { digital_twin: 'twinId', dtdl_interface: 'dtmi', twin_property: 'propertyId' };
const uniqueOf = (table: string) =>
  UNIQUE[table] ?? (table.startsWith('primitive_property_') || table === 'complex_property' ? 'propertyId' : undefined);
const camel = (s: string) => s.replace(/_([a-z0-9])/g, (_m, c: string) => c.toUpperCase());

function cacheTable(table: string, rows: Row[]) {
  const key = uniqueOf(table);
  return {
    iter: () => rows[Symbol.iterator](),
    count: () => BigInt(rows.length),
    ...(key ? { [key]: { find: (v: unknown) => rows.find((r) => r[key] === v) } } : {}),
  };
}

export function cacheConnections(f: Fixture) {
  const mod = (tables: Record<string, Row[]>) => ({
    db: Object.fromEntries(Object.entries(tables).map(([t, rows]) => [t, cacheTable(t, rows)])),
  });
  return { core: mod(f.core), ...(f.telemetry ? { telemetry: mod(f.telemetry) } : {}) } as any;
}

/** `'it''s'` -> `it's`, `42` -> 42n (a u64 column in this fixture), `true`. */
function literal(s: string): unknown {
  const t = s.trim();
  if (t.startsWith("'")) return t.slice(1, -1).replace(/''/g, "'");
  if (t === 'true' || t === 'false') return t === 'true';
  return BigInt(t);
}

/** `a = 'x' OR b = 'y'` / `a = 'x' AND b = 'y'` (one connective, as the read plans send). */
function predicate(where: string): (r: Row) => boolean {
  const or = where.split(/\s+OR\s+/);
  const and = or.length > 1 ? null : where.split(/\s+AND\s+/);
  const terms = (and ?? or).map((term) => {
    const m = term.match(/^\s*(?:\w+\.)?(\w+)\s*=\s*(.+?)\s*$/);
    if (!m) throw new Error(`fake sql: unsupported predicate ${term}`);
    const [, col, lit] = m;
    const v = literal(lit);
    return (r: Row) => r[camel(col)] === v;
  });
  return and ? (r) => terms.every((t) => t(r)) : (r) => terms.some((t) => t(r));
}

/**
 * HTTP /sql for the fixture, answering only `SELECT COUNT(*) AS n FROM t`
 * (as the server does: `[{ schema, rows }]`), and the per-module config a
 * caller's resolveSdkConfig returns. Every request body lands in `bodies`.
 */
export function countLane(f: Fixture) {
  const bodies: string[] = [];
  const fetch = async (url: string, init: { body: string }): Promise<unknown> => {
    bodies.push(init.body);
    const tables = url.includes('-telemetry/') ? (f.telemetry ?? {}) : f.core;
    const m = init.body.match(/^SELECT COUNT\(\*\) AS n FROM (\w+)$/);
    if (!m) return new Response(`fake /sql: unsupported ${init.body}`, { status: 400 });
    if (!tables[m[1]]) return new Response(`no such table: \`${m[1]}\``, { status: 400 });
    const schema = { elements: [{ name: { some: 'n' }, algebraic_type: { U64: [] } }] };
    return new Response(JSON.stringify([{ schema, rows: [[tables[m[1]].length]] }]), { status: 200 });
  };
  const resolveSdkConfig = async (kind: 'core' | 'telemetry') => {
    const db = `acme-p-${kind}`;
    return { stdbUri: 'wss://stdb.test', stdbToken: 'minted', stdbCoreModule: db, stdbTelemetryModule: db } as any;
  };
  return { fetch, resolveSdkConfig, bodies };
}

/** The connections a caller lane resolves, with every query recorded in `queries`. */
export function oneOffConnections(f: Fixture) {
  const queries: string[] = [];
  const mod = (tables: Record<string, Row[]>) => {
    const db: Record<string, unknown> = {};
    for (const t of Object.keys(tables)) {
      const key = uniqueOf(t);
      const fields = Object.keys(tables[t][0] ?? {});
      const tag = (v: unknown) => (typeof v === 'string' ? 'String' : typeof v === 'bigint' ? 'U64' : 'Other');
      db[t] = {
        // The generated definition: server name, columns (wire name, type),
        // indexes (the unique key, and the btree on twinId every value table has).
        tableDef: {
          sourceName: t,
          columns: Object.fromEntries(
            fields.map((f) => [
              f,
              {
                columnMetadata: { name: f.replace(/[A-Z]/g, (c) => `_${c.toLowerCase()}`) },
                typeBuilder: { algebraicType: { tag: tag(tables[t][0][f]) } },
              },
            ]),
          ),
          resolvedIndexes: [
            ...(key ? [{ unique: true, columns: [key] }] : []),
            ...(fields.includes('twinId') && key !== 'twinId' ? [{ unique: false, columns: ['twinId'] }] : []),
          ],
        },
        // An empty cache: what a connection that subscribes no rows holds.
        count: () => 0n,
        iter: () => {
          throw new Error(`read the cache of ${t}`);
        },
        ...(key
          ? {
              [key]: {
                find: () => {
                  throw new Error(`read the cache index of ${t}`);
                },
              },
            }
          : {}),
      };
    }
    return { db, sql: fakeSql((t) => tables[t], queries) };
  };
  const conns = { core: mod(f.core), ...(f.telemetry ? { telemetry: mod(f.telemetry) } : {}) } as any;
  return { conns, queries };
}

/**
 * A connection's one-off `sql()` over `rowsOf(table)` (undefined = no such
 * table): `SELECT * FROM t [WHERE ...]` and the display-name semijoin.
 */
export function fakeSql(rowsOf: (table: string) => Row[] | undefined, queries: string[] = []) {
  return async (q: string) => {
    queries.push(q);
    const join = q.match(/^SELECT s\.\* FROM (\w+) s JOIN (\w+) p ON s\.property_id = p\.property_id WHERE (.+)$/);
    if (join) {
      const [, lhs, rhs, where] = join;
      const ids = new Set((rowsOf(rhs) ?? []).filter(predicate(where)).map((r) => r.propertyId));
      return { tables: [{ tableName: lhs, rows: (rowsOf(lhs) ?? []).filter((r) => ids.has(r.propertyId)) }] };
    }
    const m = q.match(/^SELECT \* FROM (\w+)(?: WHERE (.+))?$/);
    if (!m) throw new Error(`fake sql: unsupported query ${q}`);
    const [, table, where] = m;
    const rows = rowsOf(table);
    if (!rows) throw new Error(`no such table: \`${table}\`. If the table exists, it may be marked private.`);
    return { tables: [{ tableName: table, rows: where ? rows.filter(predicate(where)) : rows }] };
  };
}
