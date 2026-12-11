import { describe, expect, it } from 'vite-plus/test';
import { readTwin } from './one-off-reads.js';
import { handleQueryTableOneOff } from './tool-handlers/table.js';
import type { SpacetimeConnections } from './connection.js';

type Row = Record<string, unknown>;

/** A caller-lane connection: an empty cache plus a one-off `sql()` over `rows` (no entry = no such table). */
function oneOffConn(rows: Record<string, Row[] | undefined>) {
  const queries: string[] = [];
  const handle = (t: string, key: string) => ({
    tableDef: {
      sourceName: t,
      columns: {
        [key]: {
          columnMetadata: { name: key.replace(/[A-Z]/g, (c) => `_${c.toLowerCase()}`) },
          typeBuilder: { algebraicType: { tag: 'String' } },
        },
      },
      resolvedIndexes: [{ unique: true, columns: [key] }],
    },
    iter: () => {
      throw new Error(`read the cache of ${t}`);
    },
    [key]: { find: () => undefined },
  });
  const sql = async (q: string) => {
    queries.push(q);
    const m = q.match(/^SELECT \* FROM (\w+)(?: WHERE (\w+) = '([^']*)')?$/);
    if (!m) throw new Error(`fake sql: unsupported ${q}`);
    const [, t, col, v] = m;
    const all = rows[t];
    if (!all) throw new Error(`no such table: \`${t}\``);
    const field = col?.replace(/_([a-z])/g, (_x, c: string) => c.toUpperCase());
    return { tables: [{ rows: field ? all.filter((r) => r[field] === v) : all }] };
  };
  const db = {
    digital_twin: handle('digital_twin', 'twinId'),
    dtdl_interface: handle('dtdl_interface', 'dtmi'),
    import_run: handle('import_run', 'runId'),
  };
  return { conn: { db, sql }, queries };
}

const TWINS = [
  { twinId: 't1', dtmi: 'dtmi:a;1' },
  { twinId: 't2', dtmi: 'dtmi:b;1' },
];

describe('one-off reads', () => {
  it('readTwin fetches one twin by id and leaves out a table the server does not have', async () => {
    // dtdl_interface is in the bindings but not on the server: left out, not an error.
    const { conn, queries } = oneOffConn({ digital_twin: TWINS });
    const snap = await readTwin(conn, 't1');
    const twin = (snap.db.digital_twin as { twinId: { find(id: string): Row | undefined } }).twinId.find('t1');
    expect(twin).toEqual(TWINS[0]);
    expect(snap.db.dtdl_interface).toBeUndefined();
    expect(queries).toEqual([
      `SELECT * FROM digital_twin WHERE twin_id = 't1'`,
      `SELECT * FROM dtdl_interface WHERE dtmi = 'dtmi:a;1'`,
    ]);
  });

  it('query_table on the caller lane sends an exact indexed filter as WHERE and never reads the cache', async () => {
    const { conn, queries } = oneOffConn({ digital_twin: TWINS });
    const out = await handleQueryTableOneOff({ core: conn } as unknown as SpacetimeConnections, {
      tableName: 'digital_twin',
      filterField: 'twinId',
      filterValue: 't1',
    });
    expect(queries).toEqual([`SELECT * FROM digital_twin WHERE twin_id = 't1'`]);
    expect(out).toContain('t1');
    expect(out).not.toContain('t2');
  });

  it('query_table reads a large-row table whole on the caller lane, and refuses it only when a cache is passed (the MCP)', async () => {
    const live = (c: unknown) => ({ core: c }) as unknown as SpacetimeConnections;
    const runs = [{ runId: 'r1' }, { runId: 'r2' }];
    const turbot = oneOffConn({ import_run: runs });
    const out = await handleQueryTableOneOff(live(turbot.conn), { tableName: 'import_run' });
    expect(turbot.queries).toEqual(['SELECT * FROM import_run']);
    expect(out).toContain('r2');

    const mcp = oneOffConn({ import_run: runs });
    const none = { cached: () => false, isView: () => false };
    const refused = await handleQueryTableOneOff(live(mcp.conn), { tableName: 'import_run' }, undefined, none);
    expect(mcp.queries).toEqual([]);
    expect(refused).toContain('import_run has large rows, which are never read whole');
  });
});
