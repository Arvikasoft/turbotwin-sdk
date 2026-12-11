/**
 * Parquet adapter test — round-trips a small in-memory typed table through
 * `hyparquet-writer` (the companion writer package from the same author as
 * `hyparquet`) and parses it back through the adapter, asserting the sheet
 * shape and every cell-value conversion rule documented in `parquet.ts`'s
 * header. Mirrors `ifc.node-test.ts` / `geojson.node-test.ts`'s shape (no
 * fixture file needed — built on the fly, small enough to be inline).
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';

import { parquetWriteBuffer } from 'hyparquet-writer';

import { parseSource, parseSourceAsync, profileSource } from './index';

const MAX_SAFE = Number.MAX_SAFE_INTEGER; // 9007199254740991 (2^53 - 1)
const HUGE_ID = BigInt(MAX_SAFE) + 2n; // > 2^53 — must survive as a string, not a lossy Number

// Row 1: every column populated, incl. a struct-with-nested-list VARIANT cell.
// Row 2: a different-shaped VARIANT cell (a plain list) + the huge int64.
// Row 3: every column null — the "a null cell" requirement, applied broadly
//        so the null path is proven for every type at once.
const columnData = [
  { name: 'id', data: [42n, HUGE_ID, null], type: 'INT64' as const },
  { name: 'price', data: [1.5, 2.75, null], type: 'DOUBLE' as const },
  { name: 'name', data: ['Alice', 'Bob', null], type: 'STRING' as const },
  { name: 'active', data: [true, false, null], type: 'BOOLEAN' as const },
  {
    name: 'createdAt',
    data: [new Date('2026-01-01T00:00:00.000Z'), new Date('2026-02-02T12:34:56.000Z'), null],
    type: 'TIMESTAMP' as const,
  },
  {
    name: 'tags',
    data: [{ unit: 'm', list: [1, 2, 3] }, ['x', 'y'], null],
    type: 'VARIANT' as const,
  },
  {
    name: 'blob',
    data: [new Uint8Array([0x1, 0x2, 0xff]), new Uint8Array([0x0]), null],
    type: 'BYTE_ARRAY' as const,
  },
];

function buildFixture(): Uint8Array {
  // rowGroupSize: 1 forces 3 row groups for 3 rows — proves the adapter reads
  // ALL row groups, not just the first.
  const buf = parquetWriteBuffer({ columnData, rowGroupSize: 1 });
  return new Uint8Array(buf);
}

test('sync parseSource refuses parquet with a pointer to parseSourceAsync', () => {
  assert.throws(() => parseSource({ name: 'x.parquet', data: new Uint8Array() }), /parseSourceAsync/);
});

test('parseSourceAsync round-trips a typed table: sheet shape + every cell-value rule', async () => {
  const data = buildFixture();
  const source = await parseSourceAsync({ name: 'inventory.parquet', data });

  assert.equal(source.kind, 'parquet');
  assert.equal(source.sheets.length, 1);
  const sheet = source.sheets[0];
  assert.equal(sheet.name, 'inventory');

  // Columns in schema order, not alphabetical / row-key order.
  assert.deepEqual(sheet.columns, ['id', 'price', 'name', 'active', 'createdAt', 'tags', 'blob']);
  assert.equal(sheet.rows.length, 3); // all 3 row groups read, not just the first

  const [row1, row2, row3] = sheet.rows;

  // Rule 1: int64/BigInt → Number when safe, else String. Never a bigint.
  assert.equal(row1.id, 42);
  assert.equal(typeof row1.id, 'number');
  assert.equal(row2.id, HUGE_ID.toString());
  assert.equal(typeof row2.id, 'string');

  // Plain numeric/string/boolean columns pass through.
  assert.equal(row1.price, 1.5);
  assert.equal(row1.name, 'Alice');
  assert.equal(row1.active, true);
  assert.equal(row2.active, false);

  // Rule 2: TIMESTAMP (Date) → ISO-8601 string.
  assert.equal(row1.createdAt, '2026-01-01T00:00:00.000Z');
  assert.equal(typeof row1.createdAt, 'string');
  assert.equal(row2.createdAt, '2026-02-02T12:34:56.000Z');

  // Rule 4: nested/repeated (VARIANT struct/list) → JSON.stringify'd string.
  assert.equal(typeof row1.tags, 'string');
  assert.deepEqual(JSON.parse(row1.tags as string), { unit: 'm', list: [1, 2, 3] });
  assert.equal(typeof row2.tags, 'string');
  assert.deepEqual(JSON.parse(row2.tags as string), ['x', 'y']);

  // Rule 3: binary/BYTE_ARRAY → lowercase hex string (documented choice).
  assert.equal(row1.blob, '0102ff');
  assert.equal(row2.blob, '00');

  // Rule 5: null/undefined → null, for every column type at once.
  assert.equal(row3.id, null);
  assert.equal(row3.price, null);
  assert.equal(row3.name, null);
  assert.equal(row3.active, null);
  assert.equal(row3.createdAt, null);
  assert.equal(row3.tags, null);
  assert.equal(row3.blob, null);

  // No BigInt, Date, or Uint8Array ever leaks into a cell — every value in
  // every row is JSON-serializable (mirrors the downstream transform's
  // JSON.stringify contract).
  for (const row of sheet.rows) {
    for (const col of sheet.columns) {
      const v = row[col];
      assert.notEqual(typeof v, 'bigint', `${col}: bigint leaked into a cell`);
      assert.ok(!(v instanceof Date), `${col}: Date leaked into a cell`);
      assert.ok(!(v instanceof Uint8Array), `${col}: Uint8Array leaked into a cell`);
    }
    assert.doesNotThrow(() => JSON.stringify(row), `row not JSON-serializable: ${JSON.stringify(row)}`);
  }

  // Rides the generic profiler unchanged, same as every other adapter.
  const profile = await profileSource(source);
  assert.equal(profile.kind, 'parquet');
  assert.equal(profile.sheets[0].rowCount, 3);
});

test('a Uint8Array VIEW into a larger buffer (nonzero byteOffset) is handled correctly', async () => {
  // Regression guard for toArrayBuffer's copy-out path: a naive `data.buffer`
  // pass-through would hand hyparquet the WRONG bytes (the whole pool buffer,
  // wrong offset) whenever the view doesn't start at 0 / doesn't span the
  // whole underlying buffer — e.g. a slice from a larger read buffer.
  const inner = buildFixture();
  const padded = new Uint8Array(inner.byteLength + 37);
  padded.set(inner, 17);
  const view = padded.subarray(17, 17 + inner.byteLength);
  assert.notEqual(view.byteOffset, 0);

  const source = await parseSourceAsync({ name: 'view.parquet', data: view });
  assert.equal(source.sheets[0].rows.length, 3);
  assert.equal(source.sheets[0].rows[0].name, 'Alice');
});
