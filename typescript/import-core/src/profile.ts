/**
 * Column profiling: stats + type inference over the first N rows.
 * The SourceProfile (not the file) is what crosses to an LLM in P1.
 */
import type { ParsedSheet, ParsedSource } from './adapters';
import type { ColumnProfile, InferredType, SheetProfile, SourceProfile } from './spec';

export interface ProfileOptions {
  /** rows used for stats (header always) — default 1000 */
  statsRows?: number;
  /** distinct sample values kept per column — default 5 */
  maxSamples?: number;
}

const ENUM_MAX_VALUES = 24;
const DATE_HINT = /(\d{4}-\d{1,2}(-\d{1,2})?|\d{1,2}[/.-]\d{1,2}[/.-]\d{2,4}|\d{1,2}:\d{2})/;

function isNullish(v: unknown): boolean {
  return v === null || v === undefined || (typeof v === 'string' && v.trim() === '');
}

function isNumeric(v: unknown): boolean {
  if (typeof v === 'number') return Number.isFinite(v);
  if (typeof v === 'string') {
    const t = v.trim();
    return t !== '' && !Number.isNaN(Number(t));
  }
  return false;
}

function isBooleanLike(v: unknown): boolean {
  return typeof v === 'boolean' || (typeof v === 'string' && /^(true|false)$/i.test(v.trim()));
}

function isDateLike(v: unknown): boolean {
  if (v instanceof Date) return true;
  return typeof v === 'string' && DATE_HINT.test(v) && !Number.isNaN(Date.parse(v));
}

const LAT_NAME = /^(lat|latitude)$/i;
const LON_NAME = /^(lon|lng|long|longitude)$/i;

function inferType(name: string, values: unknown[], distinct: number): InferredType {
  if (values.length === 0) return 'string';
  if (values.every(isBooleanLike)) return 'boolean';
  if (values.every(isNumeric)) {
    const nums = values.map((v) => Number(typeof v === 'string' ? v.trim() : v));
    if (LAT_NAME.test(name) && nums.every((n) => n >= -90 && n <= 90)) return 'latlon';
    if (LON_NAME.test(name) && nums.every((n) => n >= -180 && n <= 180)) return 'latlon';
    return 'number';
  }
  if (values.every(isDateLike)) return 'datetime';
  if (distinct <= ENUM_MAX_VALUES && distinct < values.length * 0.5 && values.length >= 8) {
    return 'enum';
  }
  return 'string';
}

function profileColumn(name: string, rows: Record<string, unknown>[], maxSamples: number): ColumnProfile {
  const nonNull: unknown[] = [];
  for (const row of rows) {
    const v = row[name];
    if (!isNullish(v)) nonNull.push(v);
  }
  const asString = (v: unknown) => (v instanceof Date ? v.toISOString() : String(v));
  const distinctValues = new Set(nonNull.map(asString));
  const inferredType = inferType(name, nonNull, distinctValues.size);
  const samples = [...distinctValues].slice(0, maxSamples);
  return {
    name,
    inferredType,
    nonNullRatio: rows.length === 0 ? 0 : nonNull.length / rows.length,
    uniqueRatio: nonNull.length === 0 ? 0 : distinctValues.size / nonNull.length,
    samples,
    enumValues: inferredType === 'enum' ? [...distinctValues].slice(0, ENUM_MAX_VALUES).sort() : null,
  };
}

function profileSheet(sheet: ParsedSheet, statsRows: number, maxSamples: number): SheetProfile {
  const window = sheet.rows.slice(0, statsRows);
  return {
    name: sheet.name,
    roleGuess: 'twins',
    rowCount: sheet.rows.length,
    columns: sheet.columns.map((c) => profileColumn(c, window, maxSamples)),
  };
}

/**
 * sha256(kind + normalized per-sheet column sets) — stable across re-exports of
 * the same system. Sheet names are deliberately excluded: single-sheet names are
 * synthetic (file basename) and would break template matching on rename.
 */
export async function fingerprintSource(src: ParsedSource): Promise<string> {
  const normalized = [
    src.kind,
    ...src.sheets
      .map((s) =>
        [...s.columns]
          .map((c) => c.trim().toLowerCase())
          .sort()
          .join(','),
      )
      .sort(),
  ].join('\n');
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(normalized));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

export async function profileSource(src: ParsedSource, opts: ProfileOptions = {}): Promise<SourceProfile> {
  const statsRows = opts.statsRows ?? 1000;
  const maxSamples = opts.maxSamples ?? 5;
  return {
    kind: src.kind,
    name: src.name,
    fingerprint: await fingerprintSource(src),
    rowCountEstimate: src.sheets.reduce((n, s) => n + s.rows.length, 0),
    sheets: src.sheets.map((s) => profileSheet(s, statsRows, maxSamples)),
  };
}
