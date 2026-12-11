/** Unique-index accessors the generated handles offer, per table (the value tables: propertyId). */
const UNIQUE = { digital_twin: 'twinId', dtdl_interface: 'dtmi', twin_property: 'propertyId' };
const uniqueOf = (t) => UNIQUE[t] ?? (t.startsWith('primitive_property_') || t === 'complex_property' ? 'propertyId' : undefined);
const camel = (s) => s.replace(/_([a-z0-9])/g, (_m, c) => c.toUpperCase());

/** `a = 'x' OR b = 3` / `a = 'x' AND b = 'y'` (one connective, as the read plans send); `col = :sender`. */
function predicate(where, identity) {
  const or = where.split(/\s+OR\s+/);
  const and = or.length > 1 ? null : where.split(/\s+AND\s+/);
  const terms = (and ?? or).map((term) => {
    const m = /^\s*(?:\w+\.)?(\w+)\s*=\s*(.+?)\s*$/.exec(term);
    if (!m) throw new Error(`fake sql: unsupported predicate ${term}`);
    const [, col, lit] = m;
    if (lit === ':sender') return (r) => r[camel(col)]?.toHexString?.() === identity.toHexString();
    const v = lit.startsWith("'") ? lit.slice(1, -1).replace(/''/g, "'") : BigInt(lit);
    // A u32 column decodes to a number, a u64 to a bigint.
    return (r) => (typeof r[camel(col)] === 'number' ? BigInt(r[camel(col)]) : r[camel(col)]) === v;
  });
  return and ? (r) => terms.every((t) => t(r)) : (r) => terms.some((t) => t(r));
}

/**
 * A fake generated DbConnection for tools that read on demand: `server` holds the
 * rows the database has, `db` the subscribed cache (empty unless `cached`), `sql()`
 * answers one-off reads from `server` (`SELECT * FROM t [WHERE ...]` and the
 * property-value semijoin), and `subscriptionBuilder()` copies a subscribed table's
 * server rows into the cache, then applies. `extra` is merged onto the connection
 * (reducers, procedures). `emit(table, row)` delivers an event row to the table's
 * onInsert listeners, as the server does, once per applied subscription of it (`live`).
 */
export function fakeConn({ identity, server = {}, cached = false, refuse = [], hang = [], extra = {} }) {
  const cache = cached ? structuredCloneRows(server) : {};
  const queries = [];
  const subscribed = [];
  const live = new Map(); // table -> applied subscriptions of it
  const listeners = new Map(); // table -> onInsert callbacks
  const db = new Proxy(
    {},
    {
      get(_t, key) {
        if (typeof key !== 'string') return undefined;
        const rows = () => cache[key] ?? [];
        const unique = uniqueOf(key);
        return {
          iter: () => rows()[Symbol.iterator](),
          count: () => BigInt(rows().length),
          onInsert: (cb) => listeners.set(key, [...(listeners.get(key) ?? []), cb]),
          removeOnInsert: (cb) =>
            listeners.set(
              key,
              (listeners.get(key) ?? []).filter((f) => f !== cb),
            ),
          ...(unique ? { [unique]: { find: (v) => rows().find((r) => r[unique] === v) } } : {}),
        };
      },
    },
  );
  const tableOf = (q) => /FROM\s+(\w+)/i.exec(q)[1];
  return {
    identity,
    ...extra,
    db,
    server,
    queries,
    subscribed,
    live,
    // Once per applied subscription of the table, as the TS SDK delivers an event row.
    emit(table, row) {
      for (let i = 0; i < (live.get(table) ?? 0); i++) for (const cb of listeners.get(table) ?? []) cb({}, row);
    },
    async sql(query) {
      queries.push(query);
      const join = /^SELECT s\.\* FROM (\w+) s JOIN (\w+) p ON s\.property_id = p\.property_id WHERE (.+)$/.exec(query);
      if (join) {
        const [, lhs, rhs, where] = join;
        const ids = new Set((server[rhs] ?? []).filter(predicate(where, identity)).map((r) => r.propertyId));
        return { tables: [{ rows: (server[lhs] ?? []).filter((r) => ids.has(r.propertyId)) }] };
      }
      const m = /^SELECT \* FROM (\w+)(?: WHERE (.*))?$/.exec(query);
      if (!m) throw new Error(`fake sql: unsupported query ${query}`);
      const rows = server[m[1]] ?? [];
      return { tables: [{ rows: m[2] ? rows.filter(predicate(m[2], identity)) : rows }] };
    },
    subscriptionBuilder() {
      let applied = () => {};
      let failed = () => {};
      const b = {
        onApplied: (cb) => ((applied = cb), b),
        onError: (cb) => ((failed = cb), b),
        subscribe(qs) {
          const mine = [];
          for (const q of qs) {
            const t = tableOf(q);
            subscribed.push(t);
            if (hang.includes(t)) continue;
            setTimeout(() => {
              if (refuse.includes(t)) return failed({}, new Error(`no such view ${t}`));
              cache[t] = [...(server[t] ?? [])];
              live.set(t, (live.get(t) ?? 0) + 1);
              mine.push(t);
              applied();
            }, 1);
          }
          return {
            unsubscribe() {
              for (const t of mine.splice(0)) live.set(t, live.get(t) - 1);
            },
          };
        },
      };
      return b;
    },
  };
}

function structuredCloneRows(server) {
  return Object.fromEntries(Object.entries(server).map(([t, rows]) => [t, [...rows]]));
}

export const hexId = (hex) => ({ toHexString: () => hex });

/**
 * `conn` (a hand-made fake whose cache stands for the database) with an `sql()`
 * that answers the one-off reads from that cache: `SELECT * FROM t [WHERE ...]`.
 */
export function withSql(conn) {
  conn.sql = async (query) => {
    const m = /^SELECT \* FROM (\w+)(?: WHERE (.*))?$/.exec(query);
    if (!m) throw new Error(`fake sql: unsupported query ${query}`);
    const rows = [...(conn.db?.[m[1]]?.iter?.() ?? [])];
    return { tables: [{ rows: m[2] ? rows.filter(predicate(m[2], conn.identity)) : rows }] };
  };
  return conn;
}
