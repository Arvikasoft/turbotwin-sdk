/**
 * Source adapters: CSV/TSV (papaparse), XLSX (SheetJS), JSON/JSONL (native),
 * GeoJSON, IFC (web-ifc), Parquet (hyparquet).
 * Everything normalizes to ParsedSource — sheets of row objects.
 * Browser + Node compatible (no DOM, no fs).
 *
 * New formats plug in via `registerSourceAdapter` — see the package README's
 * "Adding a format adapter" section. Built-ins register at module load through
 * the same interface.
 */
import Papa from 'papaparse';
import * as XLSX from 'xlsx';
import { geoJsonSourceFromValue, looksLikeGeoJsonRoot, parseGeoJson } from './geojson';
import type { SourceKind } from './spec';

export interface ParsedSheet {
  name: string;
  columns: string[];
  rows: Record<string, unknown>[];
}

export interface ParsedSource {
  kind: SourceKind;
  name: string;
  sheets: ParsedSheet[];
}

export interface ParseSourceInput {
  name: string;
  data: string | ArrayBuffer | Uint8Array;
  kind?: SourceKind;
  /** IFC only — see ParseIfcOptions.wasmUrl (browser bundlers). */
  ifcWasmUrl?: string;
}

/**
 * A source-format adapter. Implement this and call `registerSourceAdapter`
 * to make a new format importable everywhere import-core is used (webclient
 * dialog, MCP tools, scripts) — no core changes needed.
 */
export interface SourceAdapter {
  /** Registry key; becomes `ParsedSource.kind` (and part of the profile fingerprint). */
  kind: string;
  /** File extensions (lowercase, no dot) that sniff to this adapter. */
  extensions: string[];
  /** Set when parse needs binary input — string input is rejected with a clear error. */
  binary?: boolean;
  /**
   * Set when parse returns a Promise. Lets the sync `parseSource` fail fast
   * with a "use parseSourceAsync" error without starting the parse.
   */
  async?: boolean;
  /**
   * Parse to the normalized IR. May return a Promise — put heavy dependencies
   * behind a dynamic `import()` here so they load only when the format is used
   * (the built-in IFC/Parquet adapters do this). Async adapters are reachable
   * only via `parseSourceAsync`; the sync `parseSource` throws a "use
   * parseSourceAsync" error for them.
   */
  parse(input: ParseSourceInput): ParsedSource | Promise<ParsedSource>;
  /**
   * Claim a plain `.json` file by its parsed root (e.g. GeoJSON's
   * FeatureCollection, CityJSON's `type: "CityJSON"`). When this returns true
   * the JSON adapter delegates to `parseJsonValue` instead of the ordinary
   * array/object-of-arrays handling. Both must be provided together;
   * `parseJsonValue` is sync (the root is already parsed).
   */
  sniffJsonRoot?(root: unknown): boolean;
  parseJsonValue?(root: unknown, name: string): ParsedSource;
}

const adaptersByKind = new Map<string, SourceAdapter>();
const adaptersByExtension = new Map<string, SourceAdapter>();

/**
 * Register a format adapter. Throws on a kind or extension collision with an
 * already-registered adapter (including the built-ins) — overriding a format
 * is a fork decision, not a runtime one.
 */
export function registerSourceAdapter(adapter: SourceAdapter): void {
  if (adaptersByKind.has(adapter.kind)) {
    throw new Error(`Source adapter kind '${adapter.kind}' is already registered`);
  }
  if ((adapter.sniffJsonRoot === undefined) !== (adapter.parseJsonValue === undefined)) {
    throw new Error(`Source adapter '${adapter.kind}': sniffJsonRoot and parseJsonValue must be provided together`);
  }
  for (const ext of adapter.extensions) {
    const existing = adaptersByExtension.get(ext);
    if (existing) {
      throw new Error(`Source adapter '${adapter.kind}': extension '.${ext}' is already claimed by '${existing.kind}'`);
    }
  }
  adaptersByKind.set(adapter.kind, adapter);
  for (const ext of adapter.extensions) adaptersByExtension.set(ext, adapter);
}

/** Registered adapters, registration order (built-ins first). For UIs building file-picker accept lists etc. */
export function sourceAdapters(): readonly SourceAdapter[] {
  return [...adaptersByKind.values()];
}

/** SheetJS is non-streaming — cap input and hint conversion (plan §Risks). */
export const XLSX_MAX_BYTES = 50 * 1024 * 1024;

export function sniffKind(fileName: string): SourceKind | undefined {
  const ext = fileName.toLowerCase().split('.').pop() ?? '';
  return adaptersByExtension.get(ext)?.kind;
}

function toText(data: string | ArrayBuffer | Uint8Array): string {
  if (typeof data === 'string') return data;
  return new TextDecoder().decode(data instanceof Uint8Array ? data : new Uint8Array(data));
}

function byteLength(data: string | ArrayBuffer | Uint8Array): number {
  if (typeof data === 'string') return data.length;
  return data instanceof Uint8Array ? data.byteLength : data.byteLength;
}

function columnUnion(rows: Record<string, unknown>[]): string[] {
  const cols = new Set<string>();
  for (const row of rows) for (const k of Object.keys(row)) cols.add(k);
  return [...cols];
}

/** Dot-path flatten nested plain objects; arrays and scalars pass through. */
function flattenRow(
  obj: Record<string, unknown>,
  prefix = '',
  out: Record<string, unknown> = {},
): Record<string, unknown> {
  for (const [k, v] of Object.entries(obj)) {
    const key = prefix ? `${prefix}.${k}` : k;
    if (v !== null && typeof v === 'object' && !Array.isArray(v)) {
      flattenRow(v as Record<string, unknown>, key, out);
    } else {
      out[key] = v;
    }
  }
  return out;
}

function baseName(fileName: string): string {
  const stem = fileName.replace(/\.[^.]+$/, '');
  return stem || 'data';
}

function parseDelimited(name: string, text: string, delimiter?: string): ParsedSource {
  const result = Papa.parse<Record<string, unknown>>(text, {
    header: true,
    skipEmptyLines: true,
    ...(delimiter ? { delimiter } : {}),
  });
  // 'Delimiter' auto-detect failure is recoverable (single-column files have
  // no delimiter; papaparse falls back to ',' and parses fine). Quotes aren't.
  const fatal = result.errors.find((e) => e.type === 'Quotes');
  if (fatal) throw new Error(`CSV parse error: ${fatal.message}`);
  const rows = result.data;
  return {
    kind: delimiter === '\t' ? 'tsv' : 'csv',
    name,
    sheets: [{ name: baseName(name), columns: result.meta.fields ?? columnUnion(rows), rows }],
  };
}

function parseXlsx(name: string, data: string | ArrayBuffer | Uint8Array): ParsedSource {
  if (byteLength(data) > XLSX_MAX_BYTES) {
    throw new Error(
      `XLSX file exceeds ${Math.round(XLSX_MAX_BYTES / 1024 / 1024)} MB — convert it to CSV (one file per sheet) and import that instead.`,
    );
  }
  // cellDates: date-formatted cells arrive as Date objects instead of raw
  // Excel serial numbers (46357 → year 46357 under a naive new Date(String)).
  const wb =
    typeof data === 'string'
      ? XLSX.read(data, { type: 'binary', cellDates: true })
      : XLSX.read(data instanceof Uint8Array ? data : new Uint8Array(data), { type: 'array', cellDates: true });
  const sheets: ParsedSheet[] = wb.SheetNames.map((sheetName) => {
    const rows = XLSX.utils.sheet_to_json<Record<string, unknown>>(wb.Sheets[sheetName], {
      defval: null,
    });
    return { name: sheetName, columns: columnUnion(rows), rows };
  }).filter((s) => s.rows.length > 0);
  return { kind: 'xlsx', name, sheets };
}

function rowsFromJsonValue(value: unknown, fallbackSheet: string): ParsedSheet[] {
  if (Array.isArray(value)) {
    const rows = value
      .filter((v): v is Record<string, unknown> => v !== null && typeof v === 'object')
      .map((r) => flattenRow(r));
    return [{ name: fallbackSheet, columns: columnUnion(rows), rows }];
  }
  if (value !== null && typeof value === 'object') {
    // Object of arrays → each key becomes a sheet (multi-entity JSON export)
    const sheets: ParsedSheet[] = [];
    for (const [key, v] of Object.entries(value)) {
      if (Array.isArray(v) && v.every((e) => e !== null && typeof e === 'object')) {
        const rows = (v as Record<string, unknown>[]).map((r) => flattenRow(r));
        sheets.push({ name: key, columns: columnUnion(rows), rows });
      }
    }
    if (sheets.length > 0) return sheets;
  }
  throw new Error('JSON source must be an array of objects, or an object whose values are arrays of objects.');
}

function parseJson(name: string, text: string): ParsedSource {
  let value: unknown;
  try {
    value = JSON.parse(text);
  } catch (e) {
    throw new Error(`JSON parse error: ${e instanceof Error ? e.message : String(e)}`);
  }
  // A plain `.json` file whose root another adapter recognises (GeoJSON
  // FeatureCollection/Feature, and any registered adapter with sniffJsonRoot)
  // routes to that adapter — ordinary JSON imports (arrays of objects, or an
  // object whose values are arrays of objects) are unaffected since their
  // root never matches a claimer.
  for (const adapter of adaptersByKind.values()) {
    if (adapter.sniffJsonRoot?.(value)) return adapter.parseJsonValue!(value, name);
  }
  return { kind: 'json', name, sheets: rowsFromJsonValue(value, baseName(name)) };
}

function parseJsonl(name: string, text: string): ParsedSource {
  const rows: Record<string, unknown>[] = [];
  for (const [i, line] of text.split(/\r?\n/).entries()) {
    const trimmed = line.trim();
    if (!trimmed) continue;
    try {
      const v = JSON.parse(trimmed);
      if (v !== null && typeof v === 'object' && !Array.isArray(v)) rows.push(flattenRow(v));
    } catch (e) {
      throw new Error(`JSONL parse error on line ${i + 1}: ${e instanceof Error ? e.message : String(e)}`);
    }
  }
  return { kind: 'jsonl', name, sheets: [{ name: baseName(name), columns: columnUnion(rows), rows }] };
}

// ---------------------------------------------------------------------------
// Built-in adapters — registered through the same interface contributors use.
// ---------------------------------------------------------------------------

registerSourceAdapter({
  kind: 'csv',
  extensions: ['csv'],
  parse: (input) => parseDelimited(input.name, toText(input.data)),
});

registerSourceAdapter({
  kind: 'tsv',
  extensions: ['tsv', 'tab'],
  parse: (input) => parseDelimited(input.name, toText(input.data), '\t'),
});

registerSourceAdapter({
  kind: 'xlsx',
  extensions: ['xlsx', 'xls'],
  parse: (input) => parseXlsx(input.name, input.data),
});

registerSourceAdapter({
  kind: 'json',
  extensions: ['json'],
  parse: (input) => parseJson(input.name, toText(input.data)),
});

registerSourceAdapter({
  kind: 'jsonl',
  extensions: ['jsonl', 'ndjson'],
  parse: (input) => parseJsonl(input.name, toText(input.data)),
});

registerSourceAdapter({
  kind: 'geojson',
  extensions: ['geojson'],
  parse: (input) => parseGeoJson(input.name, toText(input.data)),
  sniffJsonRoot: looksLikeGeoJsonRoot,
  parseJsonValue: (root, name) => geoJsonSourceFromValue(root, name),
});

registerSourceAdapter({
  kind: 'ifc',
  extensions: ['ifc'],
  binary: true,
  async: true,
  parse: async (input) => {
    const { parseIfc } = await import('./ifc');
    return parseIfc(input.name, input.data as ArrayBuffer | Uint8Array, {
      wasmUrl: input.ifcWasmUrl,
    });
  },
});

registerSourceAdapter({
  kind: 'parquet',
  extensions: ['parquet'],
  binary: true,
  async: true,
  parse: async (input) => {
    const { parseParquet } = await import('./parquet');
    return parseParquet(input.name, input.data as ArrayBuffer | Uint8Array);
  },
});

// ---------------------------------------------------------------------------
// Entry points
// ---------------------------------------------------------------------------

function resolveAdapter(input: ParseSourceInput): SourceAdapter {
  const kind = input.kind ?? sniffKind(input.name);
  if (!kind) {
    const known = [...adaptersByExtension.keys()].map((e) => `.${e}`).join(', ');
    throw new Error(`Cannot determine source format of '${input.name}' — expected ${known}`);
  }
  const adapter = adaptersByKind.get(kind);
  if (!adapter) {
    throw new Error(`No source adapter registered for kind '${kind}'`);
  }
  if (adapter.binary && typeof input.data === 'string') {
    throw new Error(`${adapter.kind.toUpperCase()} input must be binary (ArrayBuffer/Uint8Array), not string`);
  }
  return adapter;
}

export function parseSource(input: ParseSourceInput): ParsedSource {
  const adapter = resolveAdapter(input);
  const asyncError = () =>
    new Error(
      `'${input.name}' is a ${adapter.kind.toUpperCase()} file — parse it with parseSourceAsync (its parser is async)`,
    );
  if (adapter.async) throw asyncError();
  const result = adapter.parse(input);
  if (result instanceof Promise) {
    // Adapter forgot the `async` flag. Don't leak the orphan rejection.
    result.catch(() => {});
    throw asyncError();
  }
  return result;
}

/** Like parseSource, but also handles async adapters (IFC via web-ifc wasm, Parquet via hyparquet). */
export async function parseSourceAsync(input: ParseSourceInput): Promise<ParsedSource> {
  const adapter = resolveAdapter(input);
  return adapter.parse(input);
}

/**
 * Several parsed files as the sheets of one source, so a collar file and its
 * interval files can be mapped together and collected. A one-sheet file's sheet
 * takes the file's name ('Sheet1' says nothing), and a name already taken gets the
 * file's name or a number. Sorted first, so the names do not depend on the order
 * the files were dropped in. The profile fingerprint ignores sheet names and order,
 * and one source comes back as it is, so a template saved for it still matches.
 */
export function mergeSources(sources: ParsedSource[]): ParsedSource {
  if (sources.length === 1) return sources[0];
  const ordered = [...sources].sort((a, b) => (a.name < b.name ? -1 : a.name > b.name ? 1 : 0));
  const taken = new Set<string>();
  const sheets = ordered.flatMap((src) =>
    src.sheets.map((s) => {
      // ':' separates sheet and column in the canvas's cross-sheet lookup
      const file = baseName(src.name).replace(/:/g, '-');
      const several = src.sheets.length > 1;
      const wanted = several ? s.name : file;
      let name = taken.has(wanted) && several ? `${file} - ${s.name}` : wanted;
      for (let n = 2; taken.has(name); n++) name = `${wanted} (${n})`;
      taken.add(name);
      return { ...s, name };
    }),
  );
  const kinds = new Set(ordered.map((s) => s.kind));
  return {
    kind: kinds.size === 1 ? ordered[0].kind : 'mixed',
    name: ordered.map((s) => s.name).join(' + '),
    sheets,
  };
}
