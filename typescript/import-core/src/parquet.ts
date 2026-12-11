/**
 * Parquet source adapter (hyparquet — "tiny pure-JS reader", plan format
 * matrix P3): projects a Parquet file's rows into ONE sheet, columns in
 * schema order. Parquet is natively tabular (rows + columns) — unlike
 * GeoJSON's feature→row projection (geojson.ts), there is no virtual-sheet
 * gymnastics here, just a direct read.
 *
 * hyparquet's read API is async (a Parquet footer read + row-group decode,
 * same shape of constraint as web-ifc's wasm init) — Parquet therefore rides
 * `parseSourceAsync` exactly like IFC (`ifc.ts`): sniffable kind, async parse,
 * and the SYNC `parseSource` path throws a clear "use parseSourceAsync" error
 * (see `adapters.ts`'s `parseSource`/`parseSourceAsync`).
 *
 * ── Cell-value conversion rules ─────────────────────────────────────────────
 * Sheet cells must stay JSON-serializable primitives (the transform stage
 * `JSON.stringify`s rows into the graph-JSON reducer payload), but Parquet is
 * typed and hyparquet decodes several column kinds to non-JSON-safe JS values:
 *
 * 1. **INT64/UINT64 columns decode to `bigint`** (plain, un-annotated 64-bit
 *    integers — `JSON.stringify` throws on a raw `bigint`). Converted to a
 *    `number` when it fits in `Number.MAX_SAFE_INTEGER` (±2^53-1, exact
 *    round-trip), else to a decimal `string` (still human-legible / rejoinable
 *    for id columns, just not exact-precision-losing coerced to a float).
 * 2. **DATE/TIMESTAMP columns decode to `Date` objects** → ISO-8601 string
 *    (`Date#toISOString`).
 * 3. **Binary/BYTE_ARRAY columns → lowercase hex string** (no `0x` prefix).
 *    hyparquet defaults to force-decoding *any* un-annotated `BYTE_ARRAY`
 *    column as UTF-8 text (`utf8: true`), which mangles genuine binary bytes
 *    into a lossy/garbled string — reading with `utf8: false` keeps them as a
 *    `Uint8Array` instead (columns explicitly annotated `STRING`/`UTF8` are
 *    unaffected either way, see hyparquet's `convert.js`). Hex was chosen over
 *    base64 for this adapter only because it's marginally easier to eyeball
 *    in the mapping canvas' sample grid; base64 would be an equally valid,
 *    equally information-preserving choice — this is the one documented spot
 *    if that trade-off ever needs revisiting.
 * 4. **Nested/repeated values** (LIST/STRUCT/VARIANT columns — hyparquet
 *    assembles these into plain JS arrays/objects, e.g. `{ tags: ['a','b'] }`
 *    or a decoded GeoParquet geometry) → `JSON.stringify`d into the cell —
 *    the same pathological-input guard `geojson.ts`'s `cellValue` uses for
 *    nested `properties` values, applied here to any nested Parquet column.
 * 5. **null/undefined → `null`.**
 *
 * One sheet per file (name = file basename, matching every other tabular
 * adapter's convention), columns in schema order (`parquetSchema`'s top-level
 * children, not `Object.keys` of the first assembled row — robust against a
 * row whose leading columns happen to sort differently), all row groups read
 * (`parquetReadObjects` has no `rowStart`/`rowEnd` bound, so every row group
 * in the file is read and assembled).
 */
import { parquetMetadataAsync, parquetReadObjects, parquetSchema } from 'hyparquet';
import type { ParsedSheet, ParsedSource } from './adapters';

/** hyparquet decodes the whole file in-memory from an ArrayBuffer — cap it like the other binary
 * adapters (XLSX 50 MB non-streaming, IFC 64 MB wasm memory) even though hyparquet itself is
 * efficient/streaming-capable over HTTP range requests; a local file drop still loads it all up front. */
export const PARQUET_MAX_BYTES = 100 * 1024 * 1024;

const MAX_SAFE_BIGINT = BigInt(Number.MAX_SAFE_INTEGER);

function baseName(fileName: string): string {
  const stem = fileName.replace(/\.[^.]+$/, '');
  return stem || 'data';
}

/**
 * hyparquet requires a real `ArrayBuffer` (it constructs `DataView`s and calls
 * `.slice()` expecting an `ArrayBuffer` return, see `parquetMetadataAsync`) —
 * a `Uint8Array` VIEW into a larger pooled buffer (nonzero `byteOffset`, or
 * `byteLength` short of the underlying buffer) must be copied out, not handed
 * through via `.buffer`, or hyparquet reads/decodes the wrong bytes.
 */
function toArrayBuffer(data: ArrayBuffer | Uint8Array): ArrayBuffer {
  if (data instanceof Uint8Array) {
    // Uint8Array#buffer is typed ArrayBufferLike (incl. SharedArrayBuffer) in
    // lib.dom — in every caller here (File/fetch/TextEncoder bytes) it's a
    // plain ArrayBuffer, never shared memory.
    if (data.byteOffset === 0 && data.byteLength === data.buffer.byteLength) return data.buffer as ArrayBuffer;
    return data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength) as ArrayBuffer;
  }
  return data;
}

function bytesToHex(bytes: Uint8Array): string {
  let hex = '';
  for (const b of bytes) hex += b.toString(16).padStart(2, '0');
  return hex;
}

/** Enforce the sheet-cell JSON-serializability contract, cell by cell (see file header). */
function cellValue(v: unknown): unknown {
  if (v === null || v === undefined) return null;
  if (typeof v === 'bigint') {
    return v >= -MAX_SAFE_BIGINT && v <= MAX_SAFE_BIGINT ? Number(v) : v.toString();
  }
  if (v instanceof Date) return v.toISOString();
  if (v instanceof Uint8Array) return bytesToHex(v);
  if (typeof v === 'object') return JSON.stringify(v); // Array or plain object (LIST/STRUCT/VARIANT)
  return v;
}

export async function parseParquet(name: string, data: ArrayBuffer | Uint8Array): Promise<ParsedSource> {
  const buffer = toArrayBuffer(data);
  if (buffer.byteLength > PARQUET_MAX_BYTES) {
    throw new Error(
      `Parquet file is ${(buffer.byteLength / 1024 / 1024).toFixed(0)} MB (max ${PARQUET_MAX_BYTES / 1024 / 1024} MB here) — split it into smaller files and import each.`,
    );
  }

  const metadata = await parquetMetadataAsync(buffer);
  // Top-level column names in schema order (not row-object key order).
  const columns = parquetSchema(metadata).children.map((c) => c.element.name);

  // rowFormat 'object': assembled `{ columnName: value }` rows (not [value]
  // positional arrays). utf8: false: see rule 3 above. No rowStart/rowEnd —
  // reads every row group in the file.
  const objectRows = await parquetReadObjects({ file: buffer, rowFormat: 'object', utf8: false });

  const rows: Record<string, unknown>[] = objectRows.map((row) => {
    const out: Record<string, unknown> = {};
    for (const col of columns) out[col] = cellValue((row as Record<string, unknown>)[col]);
    return out;
  });

  const sheet: ParsedSheet = { name: baseName(name), columns, rows };
  return { kind: 'parquet', name, sheets: [sheet] };
}
