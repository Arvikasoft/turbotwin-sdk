/**
 * Rows → export-format graph JSON, chunked for the shipped conflict-aware
 * reducer `import_dtdl_graph_from_json_with_string_modes`.
 *
 * Chunk shape (what the reducer parses — see rust-core-module/reducers/import.rs):
 *   models:        { "digitalTwinsModels": [ <DTDL interface JSON> ] }
 *   twins:         { "digitalTwinsGraph": { "digitalTwins": [ { "$dtId", "$metadata": {"$model"},
 *                    "$turboTwin"?, "$telemetryLinks"?, ...properties } ] } }
 *   relationships: { "digitalTwinsGraph": { "relationships": [ { "$sourceId", "$targetId",
 *                    "$relationshipName" } ] } }
 *
 * Order is load-bearing: models → all twin chunks → relationship chunks
 * (the reducer skips relationships whose endpoints don't exist yet).
 *
 * This walker is also the validation engine: validateMapping() runs it with
 * a ValidationContext and discards the chunks.
 */
import { COLLECTED_ROWS_MARKER, collectedRowsDigest } from './collected';
import type { ParsedSource } from './adapters';
import { propertyNameForColumn } from './draft';
import { coerceTypeForPrimitive } from './spec';
import type { CoerceType, CollectMapping, DerivedColumn, EntityMapping, MappingSpec, PropertyMapping } from './spec';

// ============================================================================
// Validation context (webclient adapts subscribed rows into this — no STDB dep here)
// ============================================================================

export interface ModelInfo {
  dtmi: string;
  properties: { name: string; type?: string }[];
  relationships: { name: string; targetDtmi?: string }[];
  /**
   * Parent dtmis (DTDL `extends`). A property/relationship defined on an
   * ANCESTOR is inherited, so it is not "missing" on the submodel — without
   * this, modelPropertyAdds copies the base's property defs onto every
   * submodel, and a later model-only UpdateExisting import of that submodel
   * cascade-deletes the twin VALUES hanging off those child-owned defs (wiped
   * 7,699 AcmePlant tag twins live, 2026-08-26). Optional: a context that omits
   * it keeps the flat pre-fix behavior, and under Merge nothing counts as inherited.
   */
  extends?: string[];
  /**
   * What else this model itself declares: telemetry and component names, and
   * relationship properties as `<relationship>.<property>`. A re-sent model that
   * omits one deletes it, like a property. Optional: a context that omits it only
   * compares properties and relationships.
   */
  otherContent?: string[];
}

export interface ValidationContext {
  models: ModelInfo[];
  /** twin ids already in the project — relationship targets may live outside the file */
  existingTwinIds?: Set<string>;
  /**
   * The model of each twin already in the project, by twin id. Merge reads it to
   * see a row that would move a twin to another model. Optional: without it, no
   * move is detected and a derived parent keeps its draft.
   */
  existingTwinModels?: Map<string, string>;
}

// ============================================================================
// Results
// ============================================================================

export interface SpecIssue {
  severity: 'error' | 'warning';
  entity?: string;
  message: string;
  /** set when two sheets write the same twins: a caller can offer to skip one */
  sameTwins?: { first: string; second: string; twins: number };
}

export interface RowResult {
  sheet: string;
  /** 0-based data-row index within the sheet */
  rowIndex: number;
  twinId: string;
  dtmi: string;
  status: 'ok' | 'warning' | 'error';
  /**
   * The upsert guardrail (plan open question #4 resolution): whether this row
   * creates a new twin or overwrites an existing one. Only set when a
   * ValidationContext with existingTwinIds was provided.
   */
  action?: 'create' | 'overwrite';
  messages: string[];
}

export interface TransformCounts {
  models: number;
  twins: number;
  properties: number;
  relationships: number;
  skippedRows: number;
  /** rows that create new twins (0 when no context was provided) */
  creates: number;
  /** rows that overwrite existing twins — must be surfaced loudly before apply */
  overwrites: number;
  /** child rows packed into a parent twin's `collect` property */
  collectedRows: number;
  /** links left out: the row names a target twin that is in neither the file nor the project */
  unresolvedLinks?: number;
  /**
   * links sent without a check: the target is not in the file and no context was given to look in the
   * project. The server creates such a link only when its target twin exists. Not in `relationships`.
   */
  unverifiedLinks?: number;
  /** rows of the source sheets this mapping reads: what an import is sized by, since many of them can pack into one twin */
  sourceRows: number;
  /** the rows each list ends up with, after its filter and its unmatched parent keys */
  lists: {
    sheet: string;
    property: string;
    rows: number;
    /** existing twin id → the digest of the list this import writes on it, to compare with what it holds */
    digests: Map<string, number>;
  }[];
}

/**
 * The links of a transform that are not created, or not known to be, in plain words: one clause per
 * kind, none when every link has its target. The transform reports each as a spec warning with this
 * text; a verdict shown apart from the spec issues repeats them.
 */
export function linkLossLines(counts: Pick<TransformCounts, 'unresolvedLinks' | 'unverifiedLinks'>): string[] {
  const links = (n: number) => `${n} link${n === 1 ? ' has' : 's have'}`;
  const lines: string[] = [];
  if (counts.unresolvedLinks) lines.push(`${links(counts.unresolvedLinks)} no target twin and will not be created`);
  if (counts.unverifiedLinks) {
    lines.push(
      `${links(counts.unverifiedLinks)} a target twin that is not in the file, and the project was not checked: the server creates a link only when its target twin exists`,
    );
  }
  return lines;
}

/**
 * One property that transformSource found MISSING on a REUSED import-owned
 * model (`dtmi:import:*`) — the sheet maps a column onto it, but the model
 * (created by an earlier import) doesn't define that property yet. Queued
 * for an `add_model_property`-style upsert ahead of the twin chunks that
 * write it (see applyTransform's `addModelProperty` callback); the module's
 * bulk model-import path is diff-based and would delete unrelated content
 * (telemetry/components) it wasn't told about, so a single-property upsert
 * is the safe extension mechanism instead of resending the whole model.
 */
export interface ModelPropertyAdd {
  dtmi: string;
  name: string;
  /** lowercase DTDL primitive schema name, e.g. 'string' | 'double' | 'dateTime' */
  schema: string;
  /** the property's model description (a collect's row-shape note), English */
  description?: string;
}

export interface TransformResult {
  modelsJson: string | null;
  twinChunks: string[];
  relationshipChunks: string[];
  counts: TransformCounts;
  rowResults: RowResult[];
  specIssues: SpecIssue[];
  /** The ids of the models in `modelsJson`: `counts.models` of them. */
  modelIds: string[];
  /**
   * Missing properties on REUSED import-owned models, deduped by (dtmi, name).
   * Empty when no ValidationContext was supplied or nothing is missing.
   */
  modelPropertyAdds?: ModelPropertyAdd[];
  /**
   * The spec's entities as they write a twin that already exists, for a caller that
   * says what an import overwrites: after the Merge step, and without a displayName
   * where none is written there (a derived parent Merge keeps on a live model, or a
   * model with no displayName property).
   */
  overwriteEntities: EntityMapping[];
}

// ============================================================================
// Twin id
// ============================================================================

/** Deterministic slug — the idempotency key (plan Locked #4). */
export function slugifyTwinId(value: unknown): string {
  return String(value ?? '')
    .trim()
    .toLowerCase()
    .replace(/[^a-z0-9._-]+/g, '-')
    .replace(/-{2,}/g, '-')
    .replace(/^[-.]+|[-.]+$/g, '');
}

function buildTwinId(entity: EntityMapping, raw: unknown): string {
  return entity.twinId.transform === 'none' ? String(raw ?? '').trim() : slugifyTwinId(raw);
}

// ============================================================================
// Cell coercion
// ============================================================================

// Common linear industrial pairs. Any other pair passes the value through with a warning.
const UNIT_CONVERSIONS: Record<string, (v: number) => number> = {
  'degF->degC': (v) => ((v - 32) * 5) / 9,
  'degC->degF': (v) => (v * 9) / 5 + 32,
  'psi->kPa': (v) => v * 6.894757,
  'bar->kPa': (v) => v * 100,
  'ft->m': (v) => v * 0.3048,
  'in->mm': (v) => v * 25.4,
  'lb->kg': (v) => v * 0.45359237,
  'gal->L': (v) => v * 3.785411784,
};

export function supportedUnitConversions(): string[] {
  return Object.keys(UNIT_CONVERSIONS);
}

interface CoercedCell {
  value: unknown | null;
  warning?: string;
}

function toNumber(raw: unknown): number {
  return typeof raw === 'number' ? raw : Number(String(raw).trim());
}

export function coerceCell(raw: unknown, coerce: PropertyMapping['coerce']): CoercedCell {
  if (raw === null || raw === undefined || (typeof raw === 'string' && raw.trim() === '')) {
    return { value: null };
  }
  if (!coerce) return { value: raw };

  switch (coerce.type) {
    case 'string':
      return { value: raw instanceof Date ? raw.toISOString() : String(raw) };
    case 'double':
    case 'float': {
      let n = toNumber(raw);
      if (!Number.isFinite(n)) return { value: null, warning: `'${raw}' is not a number` };
      if (coerce.unit) {
        const conv = UNIT_CONVERSIONS[`${coerce.unit.from}->${coerce.unit.to}`];
        if (!conv) {
          return {
            value: n,
            warning: `unknown unit conversion ${coerce.unit.from}->${coerce.unit.to} — value passed through unconverted`,
          };
        }
        n = conv(n);
      }
      return { value: n };
    }
    case 'integer':
    case 'long': {
      const n = toNumber(raw);
      if (!Number.isFinite(n)) return { value: null, warning: `'${raw}' is not a number` };
      if (!Number.isInteger(n)) return { value: null, warning: `'${raw}' is not an integer` };
      return { value: n };
    }
    case 'boolean': {
      if (typeof raw === 'boolean') return { value: raw };
      const s = String(raw).trim().toLowerCase();
      if (['true', 'yes', 'y', '1'].includes(s)) return { value: true };
      if (['false', 'no', 'n', '0'].includes(s)) return { value: false };
      return { value: null, warning: `'${raw}' is not a boolean` };
    }
    case 'datetime':
    case 'date': {
      // The core module's graph import expects date/dateTime as MICROS since
      // epoch (i64, mirroring its own export format) — an ISO string is
      // silently dropped by the server (`as_i64()` → None, no warning).
      let d: Date;
      let utcCalendar = false; // whose midnight a date-only value means
      if (raw instanceof Date) {
        d = raw; // xlsx cellDates mints LOCAL-midnight dates for date cells
      } else if (typeof raw === 'number' || /^\d+(\.\d+)?$/.test(String(raw).trim())) {
        // A bare number in a date column is an Excel serial (days since
        // 1899-12-30) — new Date('46357') would silently mean year 46357.
        const serial = toNumber(raw);
        if (serial < 1 || serial > 2958465) {
          return { value: null, warning: `'${raw}' is not a plausible Excel date serial` };
        }
        d = new Date(Math.round((serial - 25569) * 86400_000));
        utcCalendar = true;
      } else {
        const s = String(raw).trim();
        d = new Date(s);
        utcCalendar = /^\d{4}-\d{2}-\d{2}($|T.*(Z|[+-]\d{2}:?\d{2})$)/.test(s); // ISO parses as UTC
      }
      if (Number.isNaN(d.getTime())) return { value: null, warning: `'${raw}' is not a date` };
      if (coerce.type === 'date') {
        const [y, m, day] = utcCalendar
          ? [d.getUTCFullYear(), d.getUTCMonth(), d.getUTCDate()]
          : [d.getFullYear(), d.getMonth(), d.getDate()];
        return { value: Date.UTC(y, m, day) * 1000 };
      }
      return { value: d.getTime() * 1000 };
    }
  }
}

const _coerceExhaustive: (t: CoerceType) => void = () => undefined;
void _coerceExhaustive;

// ============================================================================
// Transform
// ============================================================================

function draftId(draft: Record<string, unknown>): string | null {
  const id = draft['@id'];
  return typeof id === 'string' && id ? id : null;
}

/**
 * Every draft this entity can write to. For `proposeNewByColumn` that is the
 * whole routed family, `defaultDraft` first so it acts as the entity's
 * representative model (relationship-definition checks, RowResult fallback).
 */
function entityDraftList(entity: EntityMapping): Record<string, unknown>[] {
  if (entity.target.mode === 'proposeNew') return [entity.target.draft];
  if (entity.target.mode === 'proposeNewByColumn') {
    const routed = Object.values(entity.target.drafts);
    return entity.target.defaultDraft ? [entity.target.defaultDraft, ...routed] : routed;
  }
  return [];
}

const DRAFT_TYPE = { property: 'Property', relationship: 'Relationship' } as const;

function draftContents(draft: Record<string, unknown>): Record<string, unknown>[] {
  return Array.isArray(draft.contents) ? (draft.contents as Record<string, unknown>[]) : [];
}

function draftExtends(draft: Record<string, unknown>): string[] {
  const ext = draft.extends;
  return (Array.isArray(ext) ? ext : [ext]).filter((e): e is string => typeof e === 'string' && !!e);
}

/**
 * A resolver over BOTH sources of truth: the drafts this payload will publish
 * and the models already in the project.
 *
 * Drafts first — a draft's contents are what the model is ABOUT to be, and the
 * family case (a submodel draft extending the base draft) has no live model to
 * consult at all. Reading only the context is why the inheritance-awareness
 * was inert: the webclient builds each `ModelInfo` from a FLATTENED lineage
 * and never sets `extends`, so the walk terminated on its first hop.
 */
function makeDefines(modelByDtmi: Map<string, ModelInfo> | null, draftByDtmi: Map<string, Record<string, unknown>>) {
  /**
   * Where `name` is defined on `dtmi` itself or the nearest ancestor that has
   * it (cycle-safe): the draft's content item or the model's entry, else null.
   */
  const definition = (
    dtmi: string,
    kind: 'property' | 'relationship',
    name: string,
  ): Record<string, unknown> | null => {
    const seen = new Set<string>();
    const stack = [dtmi];
    while (stack.length > 0) {
      const cur = stack.pop()!;
      if (seen.has(cur)) continue;
      seen.add(cur);
      const draft = draftByDtmi.get(cur);
      if (draft) {
        const want = DRAFT_TYPE[kind];
        const found = draftContents(draft).find((c) => {
          const t = Array.isArray(c['@type']) ? (c['@type'] as unknown[])[0] : c['@type'];
          return c?.name === name && t === want;
        });
        if (found) return found;
        stack.push(...draftExtends(draft));
        continue;
      }
      const model = modelByDtmi?.get(cur);
      if (!model) continue;
      const list: { name: string }[] = kind === 'property' ? model.properties : model.relationships;
      const found = list.find((x) => x.name === name);
      if (found) return found;
      stack.push(...(model.extends ?? []));
    }
    return null;
  };
  /** Is `name` defined on `dtmi` itself or any of its ancestors? */
  const defines = (dtmi: string, kind: 'property' | 'relationship', name: string): boolean =>
    definition(dtmi, kind, name) !== null;
  /** Would `name` still resolve on `dtmi` WITHOUT `dtmi`'s own declaration? */
  const inherits = (dtmi: string, kind: 'property' | 'relationship', name: string): boolean => {
    const draft = draftByDtmi.get(dtmi);
    const parents = draft ? draftExtends(draft) : (modelByDtmi?.get(dtmi)?.extends ?? []);
    return parents.some((p) => defines(p, kind, name));
  };
  return { definition, defines, inherits };
}

/**
 * A found property definition's schema as a name: a draft's `schema` string
 * or complex `@type` ('Array', 'Object'), a model entry's `type`; undefined
 * when there is none or it is unknown.
 */
function schemaName(def: Record<string, unknown> | null): string | undefined {
  const schema = def?.schema ?? def?.type;
  if (typeof schema === 'string') return schema;
  const t = (schema as Record<string, unknown> | undefined)?.['@type'];
  return typeof t === 'string' ? t : undefined;
}

/** DTDL primitive schema for a property mapping's coerce type (string when uncoerced). */
function dtdlSchemaForCoerce(coerce: PropertyMapping['coerce']): string {
  if (!coerce) return 'string';
  return coerce.type === 'datetime' ? 'dateTime' : coerce.type;
}

/**
 * Models the import engine created — re-import-updates-not-duplicates means
 * these are import-owned, so extending them with columns a later sheet maps
 * is by design. Hand-authored models outside this namespace are left alone:
 * a mapped column they lack still only warns (see the `existing` branch
 * below), it doesn't mutate a model someone else is curating.
 */
const IMPORT_OWNED_PREFIX = 'dtmi:import:';

/**
 * Add a Property/Relationship to a draft's contents unless that name already
 * exists — or is INHERITED.
 *
 * The inheritance half is the fix for the 2026-08-26 wipe. Copying a base's
 * property definition onto every submodel draft gives each submodel its own
 * child-owned def, twin values attach to THAT def, and a later model-only
 * `UpdateExisting` import of the submodel (empty `contents`) then reads as
 * "the author deleted every property" and cascades the values away. An
 * inherited name needs no copy: it already resolves through `extends`.
 */
function ensureDraftContent(
  draft: Record<string, unknown>,
  item: { '@type': string; name: string; schema?: string; description?: string },
  inherited?: (name: string) => boolean,
): void {
  if (!Array.isArray(draft.contents)) draft.contents = [];
  const contents = draft.contents as Record<string, unknown>[];
  if (contents.some((c) => c && c.name === item.name)) return;
  if (inherited?.(item.name)) return;
  contents.push(item);
}

/** The model dtmis a relationship is DEFINED on (the source end) — plural
 *  because a routed entity writes the same relationship onto every draft in
 *  its family. Empty when the source can't be resolved (direction 'in'
 *  without crossSheet). */
function relationshipSourceDtmis(
  entity: EntityMapping,
  r: EntityMapping['relationships'][number],
  activeEntities: EntityMapping[],
  entityDtmis: Map<EntityMapping, string[]>,
): string[] {
  if (r.direction === 'out') return entityDtmis.get(entity) ?? [];
  if (r.otherEnd.crossSheet) {
    const otherEntity = activeEntities.find((e) => e.sheet === r.otherEnd.crossSheet!.sheet);
    return (otherEntity && entityDtmis.get(otherEntity)) ?? [];
  }
  return [];
}

// ============================================================================
// Computed columns (constantColumn + derivedColumns)
// ============================================================================

interface ColumnAdd {
  name: string;
  compute: (row: Record<string, unknown>) => unknown;
  /** source columns to warn about when absent (a derived column's `from`) */
  requires?: string[];
}

/**
 * Add computed columns to a sheet, on a COPY — the caller's ParsedSource is
 * reused across specs/validate-then-transform runs and must never grow
 * columns behind its back. Adds run in order and see each other's output.
 */
function materializeColumns(
  sheetByName: Map<string, { name: string; columns: string[]; rows: Record<string, unknown>[] }>,
  sheetName: string,
  adds: ColumnAdd[],
  issues: SpecIssue[],
): void {
  if (adds.length === 0) return;
  const sheet = sheetByName.get(sheetName)!;
  const columns = [...sheet.columns];
  for (const a of adds) {
    if (columns.includes(a.name)) {
      issues.push({
        severity: 'warning',
        entity: sheetName,
        message: `computed column '${a.name}' overwrites an existing column in sheet '${sheetName}'`,
      });
    } else {
      columns.push(a.name);
    }
  }
  for (const a of adds) {
    for (const req of a.requires ?? []) {
      if (!columns.includes(req)) {
        issues.push({
          severity: 'warning',
          entity: sheetName,
          message: `computed column '${a.name}': source column '${req}' not found in sheet '${sheetName}'`,
        });
      }
    }
  }
  const rows = sheet.rows.map((row) => {
    const next = { ...row };
    for (const a of adds) next[a.name] = a.compute(next);
    return next;
  });
  sheetByName.set(sheetName, { ...sheet, columns, rows });
}

/** Compile a derived column into a row→string function, or null on a bad regex. */
function derivedColumnCompute(
  d: DerivedColumn,
  issues: SpecIssue[],
): ((row: Record<string, unknown>) => string) | null {
  const froms = Array.isArray(d.from) ? d.from : [d.from];
  const bad = (what: string, pattern: string, err: unknown) => {
    issues.push({
      severity: 'error',
      entity: d.sheet,
      message: `derived column '${d.name}': invalid ${what} regex '${pattern}' (${String(err)})`,
    });
    return null;
  };
  const keywords: [RegExp, string][] = [];
  for (const rule of d.keywordRules ?? []) {
    try {
      // classification patterns are written against prose — case-insensitive
      keywords.push([new RegExp(rule.pattern, 'i'), rule.value]);
    } catch (err) {
      return bad('keywordRules', rule.pattern, err);
    }
  }
  let extract: RegExp | null = null;
  if (d.regexExtract) {
    try {
      // extraction patterns encode real code shapes ('[A-Z]{2,4}') — case-SENSITIVE
      extract = new RegExp(d.regexExtract.pattern);
    } catch (err) {
      return bad('regexExtract', d.regexExtract.pattern, err);
    }
  }
  const group = d.regexExtract?.group ?? 1;
  const fallback = d.default ?? '';
  return (row) => {
    for (const col of froms) {
      const cell = row[col];
      if (isEmptyCell(cell)) continue;
      const s = String(cell).trim();
      const mapped = d.map?.[s];
      if (mapped) return mapped;
      for (const [re, value] of keywords) if (re.test(s)) return value;
      if (extract) {
        const m = extract.exec(s);
        const captured = m?.[group];
        if (captured) return captured;
      }
    }
    return fallback;
  };
}

function resolveColumnOrConst(
  row: Record<string, unknown>,
  src: { column: string; template?: string } | { const: string },
): string | null {
  if ('const' in src) return src.const;
  const raw = row[src.column];
  if (raw === null || raw === undefined || String(raw).trim() === '') return null;
  const value = String(raw).trim();
  return src.template ? src.template.replace(/\{value\}/g, value) : value;
}

/** Byte-budgeted greedy packing of pre-serialized items into wrapper docs. */
function chunkItems(items: string[], prefix: string, suffix: string, maxBytes: number, issues: SpecIssue[]): string[] {
  const enc = new TextEncoder();
  const overhead = enc.encode(prefix + suffix).length;
  const chunks: string[] = [];
  let current: string[] = [];
  let currentBytes = overhead;
  for (const item of items) {
    const itemBytes = enc.encode(item).length + 1; // +1 for separator comma
    if (current.length > 0 && currentBytes + itemBytes > maxBytes) {
      chunks.push(prefix + current.join(',') + suffix);
      current = [];
      currentBytes = overhead;
    }
    if (current.length === 0 && overhead + itemBytes > maxBytes) {
      issues.push({
        severity: 'warning',
        message: `a single item exceeds chunkBytes (${itemBytes} > ${maxBytes}) — sent as an oversized chunk`,
      });
    }
    current.push(item);
    currentBytes += itemBytes;
  }
  if (current.length > 0) chunks.push(prefix + current.join(',') + suffix);
  return chunks;
}

interface SheetIndex {
  /** rowIndex-aligned twin ids ('' = row skipped) */
  twinIds: string[];
  /** lazy per-keyColumn: raw key value → twin id */
  keyIndexes: Map<string, Map<string, string>>;
}

/** One checked `collect` of an entity, filled from its child sheet before pass 1. */
interface CollectPlan {
  c: CollectMapping;
  /** the parent column the child key equals */
  matchColumn: string;
  /** the key of each field in a row object, in `c.fields` order */
  names: string[];
  /** trimmed parent key → that parent's child rows, sorted */
  byKey: Map<string, { rowIndex: number; values: unknown[] }[]>;
  /** trimmed parent key → the first coercion warning and how many there were */
  warnings: Map<string, { first: string; count: number }>;
  /** parent keys a parent row picked up */
  consumed: Set<string>;
  /** the child rows those parent rows took */
  collected: number;
  /** existing twin id → the digest of its list */
  digests: Map<string, number>;
}

const NUMERIC_COERCE = new Set<CoerceType>(['double', 'float', 'integer', 'long']);

/** The row-shape note a collected property's model definition carries, for humans and Turbot. */
function collectDescription(c: CollectMapping, names: string[]): string {
  const shape = c.fields.map((f, i) => {
    const t = f.coerce?.type ?? 'string';
    return `${names[i]}: ${t === 'date' || t === 'datetime' ? `${t} (ISO text)` : t}`;
  });
  const order = c.orderBy ? ` ordered by ${names[c.fields.findIndex((f) => f.column === c.orderBy)]}` : '';
  // DTDL v3 caps a description at 512 characters
  return `${COLLECTED_ROWS_MARKER}'${c.sheet}': {${shape.join(', ')}}${order}`.slice(0, 512);
}

/** Read the child sheet into per-parent-key row lists (filtered, coerced, sorted). */
function fillCollectPlan(
  plan: CollectPlan,
  child: { rows: Record<string, unknown>[] },
  rowResults: RowResult[],
  counts: TransformCounts,
): void {
  const { c } = plan;
  for (const [rowIndex, row] of child.rows.entries()) {
    if (!rowPassesWhere(row, c.where ?? [])) {
      counts.skippedRows += 1;
      continue;
    }
    if (isEmptyCell(row[c.parentKey])) {
      rowResults.push({
        sheet: c.sheet,
        rowIndex,
        twinId: '',
        dtmi: '',
        status: 'warning',
        messages: [`empty parent key (column '${c.parentKey}') — row not imported`],
      });
      counts.skippedRows += 1;
      continue;
    }
    const key = String(row[c.parentKey]).trim();
    const values = c.fields.map((f, i) => {
      const { value, warning } = coerceCell(row[f.column], f.coerce);
      if (warning) {
        const w = plan.warnings.get(key);
        if (w) w.count += 1;
        else
          plan.warnings.set(key, { first: `${plan.names[i]} (${c.sheet} row ${rowIndex + 1}): ${warning}`, count: 1 });
      }
      // A date travels as ISO text inside the JSON string: the server never
      // parses it, and microseconds would be unreadable there.
      if (value !== null && (f.coerce?.type === 'date' || f.coerce?.type === 'datetime')) {
        const iso = new Date((value as number) / 1000).toISOString();
        return f.coerce.type === 'date' ? iso.slice(0, 10) : iso;
      }
      return value ?? null; // a null is KEPT: the row survives with a gap
    });
    const list = plan.byKey.get(key);
    if (list) list.push({ rowIndex, values });
    else plan.byKey.set(key, [{ rowIndex, values }]);
  }
  const orderAt = c.orderBy ? c.fields.findIndex((f) => f.column === c.orderBy) : -1;
  if (orderAt < 0) return; // source row order
  const numeric = NUMERIC_COERCE.has(c.fields[orderAt].coerce?.type ?? 'string');
  for (const list of plan.byKey.values()) {
    // Array.prototype.sort is stable: equal keys keep source order; nulls last
    list.sort((a, b) => {
      const x = a.values[orderAt];
      const y = b.values[orderAt];
      if (x === null || y === null) return x === null ? (y === null ? 0 : 1) : -1;
      if (numeric) return (x as number) - (y as number);
      const sx = String(x);
      const sy = String(y);
      return sx < sy ? -1 : sx > sy ? 1 : 0;
    });
  }
}

export interface TransformOptions {
  context?: ValidationContext;
}

const nameList = (names: string[]): string =>
  names
    .slice(0, 10)
    .map((n) => `'${n}'`)
    .join(', ') + (names.length > 10 ? ` and ${names.length - 10} more` : '');

/**
 * The model most of an entity's twins are on already, or null. Those twins came
 * from an earlier file, and a draft of its own would move them. `split` is set
 * when some of the existing ids live on another model.
 */
function mostlyExistingModel(entity: EntityMapping, rows: Record<string, unknown>[], ctx: ValidationContext) {
  const onModel = new Map<string, number>();
  for (const row of rows) {
    const dtmi = ctx.existingTwinModels?.get(buildTwinId(entity, row[entity.twinId.from]));
    if (dtmi) onModel.set(dtmi, (onModel.get(dtmi) ?? 0) + 1);
  }
  const [dtmi, count] = [...onModel].sort((a, b) => b[1] - a[1])[0] ?? [];
  return dtmi && count! * 2 > rows.length ? { dtmi, count: count!, split: onModel.size > 1 } : null;
}

/**
 * What the core would delete from live model `dtmi` if it were handed this draft.
 * It diffs against the model's own definitions and reads the inheritance chain as
 * it stood before the payload, so a name is safe only on the draft itself, or
 * through an `extends` the live model already has and the draft keeps. A wrong
 * answer here only stops a draft from being sent, which deletes nothing.
 */
function liveContentLacking(
  dtmi: string,
  modelByDtmi: Map<string, ModelInfo>,
  drafts: Map<string, Record<string, unknown>>,
): string[] {
  const live = modelByDtmi.get(dtmi);
  const draft = drafts.get(dtmi);
  if (!live || !draft) return [];
  const contents = draftContents(draft);
  const own = makeDefines(null, new Map([[dtmi, { contents }]]));
  const afterSend = makeDefines(modelByDtmi, drafts);
  const before = makeDefines(modelByDtmi, new Map());
  const kept = (kind: 'property' | 'relationship', name: string) =>
    own.defines(dtmi, kind, name) || (afterSend.defines(dtmi, kind, name) && before.inherits(dtmi, kind, name));
  const ownOther = new Set(
    contents.flatMap((c) => [
      c?.name,
      ...(Array.isArray(c?.properties) ? (c.properties as { name: string }[]) : []).map((p) => `${c.name}.${p.name}`),
    ]),
  );
  return [
    ...new Set([
      ...live.properties.filter((p) => !kept('property', p.name)).map((p) => p.name),
      ...live.relationships.filter((r) => !kept('relationship', r.name)).map((r) => r.name),
      ...(live.otherContent ?? []).filter((n) => !ownOther.has(n)),
    ]),
  ];
}

/** Live schemas that take a cell as text. Any other that reads as 'string' takes no cell at all. */
const TEXT_SCHEMAS = new Set(['string', 'decimal', 'uuid', 'bytes', 'enum']);

/**
 * Reads each column the way the live model's definition takes it. The core types a
 * value by the live schema, and one that does not fit is dropped with only a log
 * line: a number on a string column, or text on a number column. Read this way, a
 * number goes as text, and a cell that is not a number is a row warning here.
 */
function coerceLikeLiveModel(
  entity: EntityMapping,
  dtmi: string,
  liveDefinition: ReturnType<typeof makeDefines>['definition'],
  issues: SpecIssue[],
): EntityMapping {
  const properties = entity.properties.flatMap((p): PropertyMapping[] => {
    const schema = p.property.includes('.') ? undefined : schemaName(liveDefinition(dtmi, 'property', p.property));
    if (!schema) return [p];
    const want = coerceTypeForPrimitive(schema);
    const mapped = dtdlSchemaForCoerce(p.coerce);
    if (want === 'string' && !TEXT_SCHEMAS.has(schema)) {
      issues.push({
        severity: 'warning',
        entity: entity.sheet,
        message: `Column '${p.column}' is not imported: model '${dtmi}' defines '${p.property}' as ${schema}, which a cell cannot fill.`,
      });
      return [];
    }
    if (p.coerce?.type === want) return [p];
    if ((p.coerce?.type ?? 'string') !== want) {
      issues.push({
        severity: 'warning',
        entity: entity.sheet,
        message: `Column '${p.column}' was mapped as ${mapped}, but model '${dtmi}' defines '${p.property}' as ${schema}. ${
          want === 'string'
            ? 'Its values are written as text.'
            : 'It is read that way, and a cell that does not fit is left out and shows on its row.'
        }`,
      });
    }
    return [{ ...p, coerce: { ...p.coerce, type: want } }];
  });
  return { ...entity, properties };
}

/**
 * Would moving the entity's twins from `live` to draft `dtmi` drop a property they
 * have? A property survives when the draft (or what it extends) defines it, or when
 * this entity writes it, because the transform adds every written name to its draft.
 */
function movePrunes(
  entity: EntityMapping,
  dtmi: string,
  live: ModelInfo,
  draftDefines: ReturnType<typeof makeDefines>['defines'],
): boolean {
  const written = new Set([
    ...entity.properties.map((p) => p.property),
    ...entity.collect.map((c) => c.property),
    ...(entity.displayName ? ['displayName'] : []),
  ]);
  return live.properties.some((p) => !written.has(p.name) && !draftDefines(dtmi, 'property', p.name));
}

/** Relationship names this file writes with the entity's twins as the source (see relationshipSourceDtmis). */
function writtenRelationships(entity: EntityMapping, entities: EntityMapping[]): string[] {
  return entities.flatMap((e) =>
    e.relationships
      .filter((r) => (r.direction === 'out' ? e === entity : r.otherEnd.crossSheet?.sheet === entity.sheet))
      .map((r) => r.name),
  );
}

/**
 * What Merge promises, made true for the model a row lands on. Active only under
 * MergeExisting with project context, so every other mode's output is untouched.
 *
 * The core keeps a twin's other data under Merge, but it treats models the same in
 * both modes (so a Merge-mode DTDL file can still rename a property): a model it is
 * handed loses whatever that model lacks, with the values on every twin. So:
 * - a live import-owned draft that lacks live content is not sent. The entity
 *   targets the live model, and the transform adds its new columns one by one;
 * - a derived parent whose ids mostly exist on one model stays on that model, and
 *   writes no displayName over the one those twins have. `newParentNames` holds a
 *   parent that also creates ids: those rows still write theirs;
 * - a new model whose ids mostly exist on one import-owned model, and on no other,
 *   and that lacks some of that model's properties is not created: the entity
 *   targets that model, and its new columns are added. A relationship the model
 *   lacks keeps the draft (only properties can be added);
 * - a row on a live model writes each column the way that model's definition takes it.
 *
 * Any other draft that would delete live content (a routed family, or a model no
 * import owns) is refused where the models are sent, because only there is it known
 * which drafts go and what they hold. A twin that still moves to a model lacking
 * some of its properties is refused after the rows (the core's remodel drops them).
 */
function normaliseForMerge(
  spec: MappingSpec,
  sheetByName: Map<string, ParsedSource['sheets'][number]>,
  ctx: ValidationContext | undefined,
  issues: SpecIssue[],
): { spec: MappingSpec; newParentNames: Set<EntityMapping> } {
  const newParentNames = new Set<EntityMapping>();
  if (spec.options.conflictMode !== 'MergeExisting' || !ctx) return { spec, newParentNames };
  const modelByDtmi = new Map(ctx.models.map((m) => [m.dtmi, m]));
  const drafts = new Map<string, Record<string, unknown>>();
  for (const d of spec.entities.flatMap(entityDraftList)) {
    const id = draftId(d);
    if (id) drafts.set(id, d);
  }
  const { definition: liveDefinition, defines: liveDefines } = makeDefines(modelByDtmi, new Map());
  const { defines: draftDefines } = makeDefines(modelByDtmi, drafts);
  const onLiveModel = (entity: EntityMapping, dtmi: string) =>
    coerceLikeLiveModel({ ...entity, target: { mode: 'existing', dtmi } }, dtmi, liveDefinition, issues);

  const entities = spec.entities.map((entity): EntityMapping => {
    if (entity.target.mode === 'existing') {
      const live = onLiveModel(entity, entity.target.dtmi);
      // Its only column is the key: as a name, that would replace a real one on a twin that exists.
      if (entity.derivedFrom && entity.displayName) newParentNames.add(live);
      return live;
    }
    const rows = sheetByName.get(entity.sheet)?.rows;
    if (entity.derivedFrom && entity.target.mode === 'proposeNew' && rows) {
      const found = mostlyExistingModel(entity, rows, ctx);
      if (found && modelByDtmi.has(found.dtmi)) {
        issues.push({
          severity: 'warning',
          entity: entity.sheet,
          message: `${found.count} of ${rows.length} parent twins from column '${entity.derivedFrom.column}' already exist on model '${found.dtmi}', so they stay on that model and keep their data.`,
        });
        const createsSome = found.count < rows.length;
        const parent = onLiveModel(
          { ...entity, displayName: createsSome ? entity.displayName : undefined },
          found.dtmi,
        );
        if (createsSome) newParentNames.add(parent);
        return parent;
      }
    }
    const dtmi = entity.target.mode === 'proposeNew' ? draftId(entity.target.draft) : null;
    if (!entity.derivedFrom && dtmi && rows) {
      // A new model for twins an earlier file put on an import-owned model, when the
      // move would drop some of their properties: that model takes this file's
      // columns, so no twin moves and none loses a value. A move that keeps every
      // property goes ahead. Split ids or a model no import owns stay put, and the
      // move is refused below.
      const found = mostlyExistingModel(entity, rows, ctx);
      if (
        found &&
        found.dtmi !== dtmi &&
        !found.split &&
        found.dtmi.startsWith(IMPORT_OWNED_PREFIX) &&
        modelByDtmi.has(found.dtmi) &&
        movePrunes(entity, dtmi, modelByDtmi.get(found.dtmi)!, draftDefines) &&
        // Only properties can be added to a live model (modelPropertyAdds), so a
        // relationship it lacks keeps the draft, and the move is refused below.
        // The core module has no way to add a relationship to a live model.
        writtenRelationships(entity, spec.entities).every((r) => liveDefines(found.dtmi, 'relationship', r))
      ) {
        issues.push({
          severity: 'warning',
          entity: entity.sheet,
          message: `${found.count} of ${rows.length} twins of sheet '${entity.sheet}' already exist on model '${found.dtmi}', so they stay on that model and keep their data, and '${dtmi}' is not created.`,
        });
        return onLiveModel(entity, found.dtmi);
      }
    }
    if (dtmi?.startsWith(IMPORT_OWNED_PREFIX) && liveContentLacking(dtmi, modelByDtmi, drafts).length > 0) {
      return onLiveModel(entity, dtmi);
    }
    return entity;
  });
  return { spec: { ...spec, entities }, newParentNames };
}

export function transformSource(
  inputSpec: MappingSpec,
  source: ParsedSource,
  opts: TransformOptions = {},
): TransformResult {
  let spec = inputSpec;
  const ctx = opts.context;
  const issues: SpecIssue[] = [];
  const rowResults: RowResult[] = [];
  const counts: TransformCounts = {
    models: 0,
    twins: 0,
    properties: 0,
    relationships: 0,
    skippedRows: 0,
    creates: 0,
    overwrites: 0,
    collectedRows: 0,
    sourceRows: 0,
    lists: [],
  };

  const sheetByName = new Map(source.sheets.map((s) => [s.name, s]));
  const modelByDtmi = ctx ? new Map(ctx.models.map((m) => [m.dtmi, m])) : null;

  // ---- Computed columns: constants, then derived ---------------------------
  // Queued per sheet and flushed twice: real sheets now, derivedFrom synthetic
  // sheets after they exist (the grouping-level case — derivedFrom mints the
  // rows, constantColumn gives them their parent FK).
  const pendingColumns = new Map<string, ColumnAdd[]>();
  const queueColumn = (sheet: string, add: ColumnAdd) => {
    const list = pendingColumns.get(sheet);
    if (list) list.push(add);
    else pendingColumns.set(sheet, [add]);
  };
  const constantValues = new Map<string, string>();
  for (const entity of spec.entities) {
    if (!entity.constantColumn) continue;
    const { name, value } = entity.constantColumn;
    const key = `${entity.sheet}::${name}`;
    const prev = constantValues.get(key);
    if (prev !== undefined) {
      if (prev !== value) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `constantColumn '${name}' declared twice on sheet '${entity.sheet}' with different values ('${prev}' vs '${value}') — sheets are shared between entities`,
        });
      }
      continue;
    }
    constantValues.set(key, value);
    queueColumn(entity.sheet, { name, compute: () => value });
  }
  for (const d of spec.derivedColumns ?? []) {
    const compute = derivedColumnCompute(d, issues);
    if (!compute) continue;
    queueColumn(d.sheet, {
      name: d.name,
      compute,
      requires: Array.isArray(d.from) ? d.from : [d.from],
    });
  }
  const flushColumns = () => {
    for (const [sheetName, adds] of pendingColumns) {
      if (!sheetByName.has(sheetName)) continue;
      materializeColumns(sheetByName, sheetName, adds, issues);
      pendingColumns.delete(sheetName);
    }
  };
  flushColumns();

  // ---- Derived entities: materialize synthetic sheets first ----------------
  // One row per DISTINCT value of a column in a real sheet (e.g. Sites from
  // the pump sheet's `Site` column) — after this they behave like any sheet,
  // including as relationship targets (slugified ids match resolve:'twinId').
  for (const entity of spec.entities) {
    if (!entity.derivedFrom) continue;
    if (sheetByName.has(entity.sheet)) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `derived entity name '${entity.sheet}' collides with a real sheet — pick a distinct name`,
      });
      continue;
    }
    const base = sheetByName.get(entity.derivedFrom.sheet);
    if (!base) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `derivedFrom sheet '${entity.derivedFrom.sheet}' not found in source`,
      });
      continue;
    }
    const column = entity.derivedFrom.column;
    if (!base.columns.includes(column)) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `derivedFrom column '${column}' not found in sheet '${entity.derivedFrom.sheet}'`,
      });
      continue;
    }
    const distinct = new Set<string>();
    for (const row of base.rows) {
      const v = row[column];
      if (!isEmptyCell(v)) distinct.add(String(v).trim());
    }
    sheetByName.set(entity.sheet, {
      name: entity.sheet,
      columns: [column],
      rows: [...distinct].sort().map((v) => ({ [column]: v })),
    });
  }

  flushColumns();
  for (const sheetName of pendingColumns.keys()) {
    issues.push({
      severity: 'error',
      entity: sheetName,
      message: `computed column(s) target sheet '${sheetName}', which is not in the source`,
    });
  }
  // After the sheets exist: a derived parent's ids come from its materialized rows.
  const merge = normaliseForMerge(spec, sheetByName, ctx, issues);
  spec = merge.spec;

  // ---- Spec-level checks + entity setup -----------------------------------
  // One name holds one list: the second sheet's rows would replace the first's.
  // One sheet on two parents under one name replaces nothing: each parent gets its own rows.
  const listSheets = new Map<string, Set<string>>();
  for (const c of spec.entities.flatMap((e) => e.collect)) {
    listSheets.set(c.property, (listSheets.get(c.property) ?? new Set()).add(c.sheet));
  }
  for (const [property, sheets] of listSheets) {
    if (sheets.size < 2) continue;
    issues.push({
      severity: 'error',
      entity: [...sheets].pop(),
      message: `Sheets ${nameList([...sheets])} all collect into '${property}', so the last one would replace the rows of the others. Give each sheet its own property name.`,
    });
  }

  const activeEntities: EntityMapping[] = [];
  /** the entity's REPRESENTATIVE model (routed entities: the default draft) */
  const entityDtmi = new Map<EntityMapping, string>();
  /** every model the entity can write to — one, except for proposeNewByColumn */
  const entityDtmis = new Map<EntityMapping, string[]>();
  /** proposeNewByColumn: routing-value → dtmi, plus the unmatched fallback */
  const entityRoute = new Map<
    EntityMapping,
    { column: string; byValue: Map<string, string>; fallback: string | null }
  >();
  const proposedDrafts = new Map<string, Record<string, unknown>>();
  // Resolves over the drafts AND the live models; closes over `proposedDrafts`
  // by reference, so drafts registered further down this loop are visible.
  const { definition, defines, inherits } = makeDefines(modelByDtmi, proposedDrafts);
  /** Entities whose displayName mapping is unwritable (existing model lacks the property). */
  const dropDisplayName = new Set<EntityMapping>();
  /** Missing properties on REUSED import-owned models, keyed by `${dtmi}::${name}`. */
  const modelPropertyAdds = new Map<string, ModelPropertyAdd>();
  /** warned about once per model after the entity loop: a wide sheet would fill the issue list */
  const addedToModel = new Map<string, Set<string>>();
  /** each entity's checked collects (an entity without any has no entry) */
  const entityCollects = new Map<EntityMapping, CollectPlan[]>();

  for (const entity of spec.entities) {
    const sheet = sheetByName.get(entity.sheet);
    if (!sheet) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `sheet '${entity.sheet}' not found in source (has: ${source.sheets.map((s) => s.name).join(', ')})`,
      });
      continue;
    }
    const drafts = entityDraftList(entity);
    if (entity.target.mode !== 'existing' && drafts.length === 0) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `proposeNewByColumn for sheet '${entity.sheet}' has no drafts`,
      });
      continue;
    }
    if (drafts.some((d) => !draftId(d))) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `${entity.target.mode} draft for sheet '${entity.sheet}' has no '@id'`,
      });
      continue;
    }
    // Clone: drafts get augmented below (and live in caller state, e.g. the
    // studio's React spec) — never mutate the input spec.
    for (const d of drafts) proposedDrafts.set(draftId(d)!, structuredClone(d));
    const dtmis = entity.target.mode === 'existing' ? [entity.target.dtmi] : drafts.map((d) => draftId(d)!);
    const dtmi = dtmis[0];
    if (entity.target.mode === 'existing' && modelByDtmi && !modelByDtmi.has(dtmi)) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `target model '${dtmi}' does not exist in the project`,
      });
      continue;
    }
    if (entity.target.mode === 'proposeNewByColumn') {
      const byValue = new Map<string, string>();
      for (const [value, d] of Object.entries(entity.target.drafts)) byValue.set(value, draftId(d)!);
      entityRoute.set(entity, {
        column: entity.target.column,
        byValue,
        fallback: entity.target.defaultDraft ? draftId(entity.target.defaultDraft) : null,
      });
    }

    const cols = new Set(sheet.columns);
    const requireColumn = (col: string, what: string, fatal = false) => {
      if (!cols.has(col)) {
        issues.push({
          severity: fatal ? 'error' : 'warning',
          entity: entity.sheet,
          message: `${what} column '${col}' not found in sheet '${entity.sheet}'`,
        });
        return false;
      }
      return true;
    };
    if (!requireColumn(entity.twinId.from, 'twin id', true)) continue;
    if (entity.target.mode === 'proposeNewByColumn' && !requireColumn(entity.target.column, 'model routing', true)) {
      continue;
    }
    if (entity.displayName) requireColumn(entity.displayName.from, 'displayName');
    // displayName is written as a regular property, and UpdateExisting property
    // inserts are STRICT server-side — mapped onto an EXISTING model without a
    // 'displayName' property it would fail the whole twin chunk (live failure
    // 2026-07-03). Drop it up front with a warning instead; proposeNew drafts
    // get the property injected below.
    if (entity.displayName && entity.target.mode === 'existing') {
      const model = modelByDtmi?.get(dtmi);
      if (model && !defines(dtmi, 'property', 'displayName')) {
        if (dtmi.startsWith(IMPORT_OWNED_PREFIX)) {
          modelPropertyAdds.set(`${dtmi}::displayName`, { dtmi, name: 'displayName', schema: 'string' });
        } else {
          issues.push({
            severity: 'warning',
            entity: entity.sheet,
            message: `displayName mapping skipped: model '${dtmi}' has no 'displayName' property`,
          });
          dropDisplayName.add(entity);
        }
      }
    }
    // model-aware: does the property exist on the target model? A property
    // defined on an ANCESTOR is inherited, not missing (see ModelInfo.extends).
    const checkModelProperty = (name: string, schema: string, description?: string) => {
      const model = modelByDtmi?.get(dtmi);
      if (!model || defines(dtmi, 'property', name)) return;
      if (dtmi.startsWith(IMPORT_OWNED_PREFIX)) {
        modelPropertyAdds.set(`${dtmi}::${name}`, { dtmi, name, schema, ...(description && { description }) });
        addedToModel.set(dtmi, (addedToModel.get(dtmi) ?? new Set<string>()).add(name));
      } else {
        issues.push({
          severity: 'warning',
          entity: entity.sheet,
          message: `property '${name}' is not defined on model '${dtmi}'`,
        });
      }
    };
    for (const p of entity.properties) {
      requireColumn(p.column, `property '${p.property}'`);
      if (p.property.startsWith('$')) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `property name '${p.property}' collides with a reserved $-field`,
        });
      }
      // component paths 'a.b' live on the component's model
      if (!p.property.includes('.')) checkModelProperty(p.property, dtdlSchemaForCoerce(p.coerce));
    }
    for (const r of entity.relationships) {
      requireColumn(r.otherEnd.fromColumn, `relationship '${r.name}'`);
      if (r.otherEnd.crossSheet && !sheetByName.has(r.otherEnd.crossSheet.sheet)) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `relationship '${r.name}' references missing sheet '${r.otherEnd.crossSheet.sheet}'`,
        });
      }
      if (r.otherEnd.crossSheet && (r.otherEnd.template || r.otherEnd.parentDelimiter)) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `relationship '${r.name}': crossSheet cannot combine with template/parentDelimiter — the looked-up row's twin id is already final`,
        });
      }
      if (r.otherEnd.template && !r.otherEnd.template.includes('{value}')) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `relationship '${r.name}': template must contain '{value}'`,
        });
      }
    }
    for (const w of entity.where ?? []) {
      requireColumn(w.column, `where filter (${w.op})`);
      if (w.value === undefined && !['notEmpty', 'empty'].includes(w.op)) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `where filter on '${w.column}': op '${w.op}' requires a value`,
        });
      }
    }
    const plans: CollectPlan[] = [];
    for (const c of entity.collect) {
      const fail = (message: string) =>
        issues.push({ severity: 'error', entity: entity.sheet, message: `collect '${c.property}': ${message}` });
      const child = sheetByName.get(c.sheet);
      if (!child) {
        fail(`sheet '${c.sheet}' not found in source`);
        continue;
      }
      const missing = [c.parentKey, ...c.fields.map((f) => f.column), ...(c.where ?? []).map((w) => w.column)].filter(
        (col) => !child.columns.includes(col),
      );
      if (missing.length > 0) {
        fail(`column(s) ${[...new Set(missing)].map((m) => `'${m}'`).join(', ')} not found in sheet '${c.sheet}'`);
        continue;
      }
      const matchColumn = c.matchColumn ?? entity.twinId.from;
      if (!cols.has(matchColumn)) {
        fail(`match column '${matchColumn}' not found in sheet '${entity.sheet}'`);
        continue;
      }
      if (c.orderBy !== undefined && !c.fields.some((f) => f.column === c.orderBy)) {
        fail(`orderBy '${c.orderBy}' must be one of the field columns`);
        continue;
      }
      const badWhere = (c.where ?? []).find((w) => w.value === undefined && !['notEmpty', 'empty'].includes(w.op));
      if (badWhere) {
        fail(`where filter on '${badWhere.column}': op '${badWhere.op}' requires a value`);
        continue;
      }
      if (
        c.property.startsWith('$') ||
        c.property === 'displayName' ||
        entity.properties.some((p) => p.property === c.property) ||
        plans.some((p) => p.c.property === c.property && p.c.sheet === c.sheet)
      ) {
        fail(`property name '${c.property}' is reserved or already mapped on '${entity.sheet}'`);
        continue;
      }
      const names = c.fields.map((f) => f.name ?? propertyNameForColumn(f.column));
      if (new Set(names).size !== names.length) {
        fail(`two fields share a name (${names.join(', ')})`);
        continue;
      }
      // The child sheet ALSO mapped as twins keyed on the parent key: every
      // child row would overwrite one twin per parent (last row wins).
      const keyed = spec.entities.find((e) => e !== entity && e.sheet === c.sheet && e.twinId.from === c.parentKey);
      if (keyed) {
        fail(
          `sheet '${c.sheet}' has several rows per ${c.parentKey}; it is collected into '${entity.sheet}', not twins — remove the entity on '${c.sheet}'`,
        );
        continue;
      }
      // The JSON text goes into a string property: a model or draft that
      // already defines the name as anything else (Array<Object>, double)
      // fails the models chunk or the value write at the server.
      const wrongSchema = dtmis
        .map((d) => schemaName(definition(d, 'property', c.property)))
        .find((schema) => schema !== undefined && schema.toLowerCase() !== 'string');
      if (wrongSchema) {
        fail(`the model defines '${c.property}' as ${wrongSchema}; a collected property must be a string (JSON text)`);
        continue;
      }
      checkModelProperty(c.property, 'string', collectDescription(c, names));
      plans.push({
        c,
        matchColumn,
        names,
        byKey: new Map(),
        warnings: new Map(),
        consumed: new Set(),
        collected: 0,
        digests: new Map(),
      });
    }
    if (plans.length > 0) entityCollects.set(entity, plans);
    if (entity.geo) {
      requireColumn(entity.geo.latFrom, 'geo latitude');
      requireColumn(entity.geo.lonFrom, 'geo longitude');
    }
    activeEntities.push(entity);
    entityDtmi.set(entity, dtmi);
    entityDtmis.set(entity, dtmis);
  }

  for (const [dtmi, names] of addedToModel) {
    const list = [...names].map((n) => `'${n}'`).join(', ');
    issues.push({
      severity: 'warning',
      message:
        names.size === 1
          ? `property ${list} will be added to the import-owned model '${dtmi}'`
          : `${names.size} properties will be added to the import-owned model '${dtmi}': ${list}`,
    });
  }

  // Relationship-name checks need all entity dtmis resolved first.
  if (modelByDtmi) {
    for (const entity of activeEntities) {
      for (const r of entity.relationships) {
        // The relationship must be defined on the SOURCE end's model (or an ancestor).
        for (const sourceModelDtmi of relationshipSourceDtmis(entity, r, activeEntities, entityDtmis)) {
          const model = modelByDtmi.get(sourceModelDtmi);
          if (model && !defines(sourceModelDtmi, 'relationship', r.name)) {
            issues.push({
              severity: 'warning',
              entity: entity.sheet,
              message: `relationship '${r.name}' is not defined on model '${sourceModelDtmi}'`,
            });
          }
        }
      }
    }
    // A draft's relationship target must be a project model or a draft of this
    // spec. The server takes an unknown one, and every edge lands on a model
    // nobody has (#1488: an AI draft guessed Hole for the project's DrillHole).
    for (const [dtmi, draft] of proposedDrafts) {
      for (const c of draftContents(draft)) {
        const t = Array.isArray(c['@type']) ? (c['@type'] as unknown[])[0] : c['@type'];
        if (t !== 'Relationship' || typeof c.target !== 'string') continue;
        if (proposedDrafts.has(c.target) || modelByDtmi.has(c.target)) continue;
        issues.push({
          severity: 'error',
          entity: activeEntities.find((e) => entityDtmis.get(e)?.includes(dtmi))?.sheet,
          message: `relationship '${String(c.name)}' on draft '${dtmi}' targets '${c.target}', which is not a model in the project or in this mapping. Point it at one of those models, or remove the target.`,
        });
      }
    }
  }

  // proposeNew drafts must DEFINE everything the spec writes onto them —
  // UpdateExisting imports are strict server-side, so a mapped property,
  // displayName, or relationship missing from the draft's contents fails the
  // whole chunk (live failure 2026-07-03: AI draft without a displayName
  // Property + a displayName mapping). The AI/canvas author the draft and the
  // mappings separately, so guarantee coverage deterministically here; the
  // model chunk upserts, which also repairs a draft imported before this fix.
  // A routed entity (proposeNewByColumn) covers EVERY draft in its family: any
  // row can land on any of them.
  for (const entity of activeEntities) {
    for (const entityDraftDtmi of entityDtmis.get(entity) ?? []) {
      const draft = proposedDrafts.get(entityDraftDtmi);
      if (!draft) continue;
      const inheritedProp = (name: string) => inherits(entityDraftDtmi, 'property', name);
      if (entity.displayName) {
        ensureDraftContent(draft, { '@type': 'Property', name: 'displayName', schema: 'string' }, inheritedProp);
      }
      for (const p of entity.properties) {
        if (p.property.includes('.')) continue; // component paths live on the component's model
        ensureDraftContent(
          draft,
          { '@type': 'Property', name: p.property, schema: dtdlSchemaForCoerce(p.coerce) },
          inheritedProp,
        );
      }
      for (const { c, names } of entityCollects.get(entity) ?? []) {
        const description = collectDescription(c, names);
        ensureDraftContent(
          draft,
          { '@type': 'Property', name: c.property, schema: 'string', description },
          inheritedProp,
        );
        // A draft (this one or a base draft) that already defines the string
        // property gets the note too, unless its author wrote one. A live
        // model's definition is not ours to change here.
        const def = definition(entityDraftDtmi, 'property', c.property);
        const onDraft = def && [...proposedDrafts.values()].some((d) => draftContents(d).includes(def));
        if (onDraft && !def.description) def.description = description;
      }
    }
  }
  for (const entity of activeEntities) {
    for (const r of entity.relationships) {
      for (const sourceModelDtmi of relationshipSourceDtmis(entity, r, activeEntities, entityDtmis)) {
        const draft = proposedDrafts.get(sourceModelDtmi);
        if (draft) {
          ensureDraftContent(draft, { '@type': 'Relationship', name: r.name }, (n) =>
            inherits(sourceModelDtmi, 'relationship', n),
          );
        }
      }
    }
  }

  // ---- Pass 1: twins -------------------------------------------------------
  const twinItems: string[] = [];
  /** twinId → the model its first row wrote it on */
  const allTwinIds = new Map<string, string>();
  const firstSeen = new Map<string, string>(); // twinId → "sheet row N"
  const firstEntity = new Map<string, EntityMapping>();
  /** the twins two sheets both write, by the first sheet then the second, with each side's models */
  const sharedTwins = new Map<
    EntityMapping,
    Map<EntityMapping, { ids: Set<string>; from: Set<string>; to: Set<string> }>
  >();
  // Per ENTITY, not per sheet — two entities can map the same sheet (e.g. a
  // side table sharing a sheet with the main register, separated by `where`),
  // and a shared index would clobber the first entity's row→twin ids.
  const entityIndexes = new Map<EntityMapping, SheetIndex>();
  const entityResults = new Map<EntityMapping, Map<number, RowResult>>();
  /** dtmis a row actually landed on — the models this import may republish */
  const usedDtmis = new Set<string>();
  /** Merge: twins this file moves to another model, by `from` then `to` */
  const moves = new Map<string, Map<string, number>>();
  let repeatedRows = 0;
  for (const plans of entityCollects.values()) {
    for (const plan of plans) fillCollectPlan(plan, sheetByName.get(plan.c.sheet)!, rowResults, counts);
  }
  const enc = new TextEncoder();

  for (const entity of activeEntities) {
    const sheet = sheetByName.get(entity.sheet)!;
    let attempted = 0;
    const entityDefaultDtmi = entityDtmi.get(entity)!;
    const route = entityRoute.get(entity);
    const index: SheetIndex = { twinIds: [], keyIndexes: new Map() };
    entityIndexes.set(entity, index);
    entityResults.set(entity, new Map());

    for (const [rowIndex, row] of sheet.rows.entries()) {
      if (!rowPassesWhere(row, entity.where ?? [])) {
        // deliberate filter, not a data problem — no row result
        index.twinIds[rowIndex] = '';
        counts.skippedRows += 1;
        continue;
      }
      attempted += 1;
      const messages: string[] = [];
      const twinId = buildTwinId(entity, row[entity.twinId.from]);
      index.twinIds[rowIndex] = twinId;

      // proposeNewByColumn: the routing column picks this row's model
      let dtmi = entityDefaultDtmi;
      if (route) {
        const key = isEmptyCell(row[route.column]) ? '' : String(row[route.column]).trim();
        const routed = route.byValue.get(key) ?? route.fallback;
        if (!routed) {
          rowResults.push({
            sheet: entity.sheet,
            rowIndex,
            twinId,
            dtmi: '',
            status: 'error',
            messages: [`no draft for routing value '${key}' in column '${route.column}' (and no defaultDraft)`],
          });
          counts.skippedRows += 1;
          index.twinIds[rowIndex] = '';
          continue;
        }
        dtmi = routed;
      }

      if (!twinId) {
        rowResults.push({
          sheet: entity.sheet,
          rowIndex,
          twinId: '',
          dtmi,
          status: 'error',
          messages: [`empty twin id (column '${entity.twinId.from}')`],
        });
        counts.skippedRows += 1;
        index.twinIds[rowIndex] = '';
        continue;
      }
      if (firstSeen.has(twinId)) {
        messages.push(`duplicate twin id '${twinId}' (first at ${firstSeen.get(twinId)}) — last row wins`);
      } else {
        firstSeen.set(twinId, `${entity.sheet} row ${rowIndex + 1}`);
        firstEntity.set(twinId, entity);
      }

      // create-vs-overwrite guardrail — only meaningful with project context
      let action: RowResult['action'];
      if (ctx?.existingTwinIds) {
        action = ctx.existingTwinIds.has(twinId) ? 'overwrite' : 'create';
      }
      // counted once the twin is kept (an oversized collect drops it below)
      let rowProperties = 0;
      let rowCollected = 0;

      const obj: Record<string, unknown> = {
        $dtId: twinId,
        $metadata: { $model: dtmi },
      };

      const keepsItsName = merge.newParentNames.has(entity) && ctx?.existingTwinModels?.has(twinId);
      if (entity.displayName && !dropDisplayName.has(entity) && !keepsItsName) {
        const dn = row[entity.displayName.from];
        if (dn !== null && dn !== undefined && String(dn).trim() !== '') {
          obj.displayName = String(dn);
        }
      }

      for (const p of entity.properties) {
        const { value, warning } = coerceCell(row[p.column], p.coerce);
        if (warning) messages.push(`${p.property}: ${warning}`);
        if (value !== null && value !== undefined) {
          obj[p.property] = value;
          rowProperties += 1;
        }
      }

      for (const plan of entityCollects.get(entity) ?? []) {
        const key = isEmptyCell(row[plan.matchColumn]) ? '' : String(row[plan.matchColumn]).trim();
        const rows = plan.byKey.get(key) ?? [];
        plan.consumed.add(key);
        // a parent with no child rows gets '[]', so a re-import clears stale rows
        const listed = rows.map((r) => Object.fromEntries(plan.names.map((n, i) => [n, r.values[i]])));
        obj[plan.c.property] = JSON.stringify(listed);
        if (action === 'overwrite') plan.digests.set(twinId, collectedRowsDigest(listed));
        rowProperties += 1;
        rowCollected += rows.length;
        plan.collected += rows.length;
        const w = plan.warnings.get(key);
        if (w) messages.push(`${plan.c.property}: ${w.first}${w.count > 1 ? ` (and ${w.count - 1} more)` : ''}`);
      }

      let turboTwin: Record<string, unknown> | null = null;
      if (entity.geo) {
        const lat = numericCell(row[entity.geo.latFrom]);
        const lon = numericCell(row[entity.geo.lonFrom]);
        if (Number.isFinite(lat) && Number.isFinite(lon)) {
          const location: Record<string, number> = { latitude: lat, longitude: lon };
          if (entity.geo.elevationFrom) {
            const elev = numericCell(row[entity.geo.elevationFrom]);
            if (Number.isFinite(elev)) location.elevation = elev;
          }
          turboTwin = { locationMode: 'Static', location };
        } else if (!isEmptyCell(row[entity.geo.latFrom]) || !isEmptyCell(row[entity.geo.lonFrom])) {
          messages.push(`invalid geo coordinates (${row[entity.geo.latFrom]}, ${row[entity.geo.lonFrom]})`);
        }
      }
      if (entity.visualAsset) {
        const path = resolveColumnOrConst(row, entity.visualAsset.assetPathFrom);
        if (path) {
          // A block with no location keys leaves the twin's position alone, and
          // the visual asset is read separately. `locationMode: 'None'` would clear it.
          turboTwin = turboTwin ?? {};
          turboTwin.visualAsset = { assetPath: path };
        }
      }
      if (turboTwin) obj.$turboTwin = turboTwin;

      if (entity.telemetryLinks.length > 0) {
        const links: { streamName: string; telemetryName: string }[] = [];
        for (const link of entity.telemetryLinks) {
          const streamName = resolveColumnOrConst(row, link.streamNameFrom);
          if (streamName) links.push({ streamName, telemetryName: link.telemetryPath });
        }
        if (links.length > 0) obj.$telemetryLinks = links;
      }

      const item = JSON.stringify(obj);
      if (rowCollected > 0) {
        const bytes = enc.encode(item).length;
        if (bytes > spec.options.chunkBytes) {
          // never truncate: a cut list would read as the whole hole
          rowResults.push({
            sheet: entity.sheet,
            rowIndex,
            twinId,
            dtmi,
            status: 'error',
            messages: [
              `collected ${rowCollected} rows = ${(bytes / 1e6).toFixed(2)} MB, over the per-twin limit of ${(spec.options.chunkBytes / 1e6).toFixed(2)} MB — split with where or fewer fields`,
            ],
          });
          counts.skippedRows += 1;
          index.twinIds[rowIndex] = '';
          continue;
        }
      }
      twinItems.push(item);
      usedDtmis.add(dtmi);
      counts.properties += rowProperties;
      counts.collectedRows += rowCollected;
      // Twin counts are per distinct id: a repeated row writes the same twin again.
      if (allTwinIds.has(twinId)) {
        // Merge keeps what the earlier row wrote when this one adds only its own
        // lists on the same model: no repeat to warn about. Anything else (a
        // displayName, a property, a position, another model) overwrites it.
        const collected = new Set((entityCollects.get(entity) ?? []).map((plan) => plan.c.property));
        const first = firstEntity.get(twinId)!;
        // Two parents derived from key columns: each names the twin by that key, so neither replaces a name.
        const keyNames = entity.derivedFrom && first.derivedFrom;
        const onlyCollects = Object.keys(obj).every(
          (k) => k === '$dtId' || k === '$metadata' || collected.has(k) || (keyNames && k === 'displayName'),
        );
        if (spec.options.conflictMode !== 'MergeExisting' || allTwinIds.get(twinId) !== dtmi || !onlyCollects) {
          if (first.sheet === entity.sheet) {
            repeatedRows += 1;
          } else {
            const pairs = sharedTwins.get(first) ?? new Map();
            sharedTwins.set(first, pairs);
            const pair = pairs.get(entity) ?? {
              ids: new Set<string>(),
              from: new Set<string>(),
              to: new Set<string>(),
            };
            pairs.set(entity, pair);
            pair.ids.add(twinId);
            pair.from.add(allTwinIds.get(twinId)!);
            pair.to.add(dtmi);
          }
        }
      } else {
        allTwinIds.set(twinId, dtmi);
        counts.twins += 1;
        if (action === 'overwrite') counts.overwrites += 1;
        else if (action === 'create') counts.creates += 1;
        const from = ctx?.existingTwinModels?.get(twinId);
        if (spec.options.conflictMode === 'MergeExisting' && from && from !== dtmi) {
          const to = moves.get(from) ?? new Map<string, number>();
          moves.set(from, to.set(dtmi, (to.get(dtmi) ?? 0) + 1));
        }
      }
      const rowResult: RowResult = {
        sheet: entity.sheet,
        rowIndex,
        twinId,
        dtmi,
        status: messages.length > 0 ? 'warning' : 'ok',
        action,
        messages,
      };
      rowResults.push(rowResult);
      entityResults.get(entity)!.set(rowIndex, rowResult);
    }

    // EVERY row failed. Nothing couples "emit the model chunk" to "at least one
    // twin survived", so without this the apply is enabled, publishes the whole
    // model family (a destructive server-side diff) and writes not one twin.
    // The realistic trigger is classifier drift: a `map`/`keywordRules` set
    // that stopped covering the source's codes after a new data drop.
    if (attempted > 0 && entityResults.get(entity)!.size === 0) {
      issues.push({
        severity: 'error',
        entity: entity.sheet,
        message: `all ${attempted} mapped row(s) of sheet '${entity.sheet}' failed — nothing would be written`,
      });
    }

    // Child rows no parent row picked up: one warning row each, never a silent drop.
    for (const plan of entityCollects.get(entity) ?? []) {
      let orphans = 0;
      let collectable = 0;
      for (const [key, rows] of plan.byKey) {
        collectable += rows.length;
        if (plan.consumed.has(key)) continue;
        for (const r of rows) {
          orphans += 1;
          rowResults.push({
            sheet: plan.c.sheet,
            rowIndex: r.rowIndex,
            twinId: '',
            dtmi: '',
            status: 'warning',
            messages: [`no parent row in '${entity.sheet}' with ${plan.matchColumn}='${key}' — row not imported`],
          });
        }
      }
      counts.skippedRows += orphans;
      if (collectable > 0 && orphans === collectable) {
        issues.push({
          severity: 'error',
          entity: entity.sheet,
          message: `collect '${plan.c.property}': none of the ${collectable} row(s) of sheet '${plan.c.sheet}' matches a parent (${plan.c.parentKey} vs '${entity.sheet}'.${plan.matchColumn}) — check parentKey and matchColumn`,
        });
      }
    }
  }

  if (repeatedRows > 0) {
    issues.push({
      severity: 'warning',
      message: `${repeatedRows} row${repeatedRows === 1 ? ' repeats' : 's repeat'} a twin id from an earlier row in this file, so it makes ${counts.twins} twin${counts.twins === 1 ? '' : 's'}. The last row's values win.`,
    });
  }

  for (const [firstOne, pairs] of sharedTwins) {
    for (const [secondOne, { ids, from, to }] of pairs) {
      const [first, second] = [firstOne.sheet, secondOne.sheet];
      const n = ids.size;
      const these = `${n} twin${n === 1 ? '' : 's'}`;
      const sameTwins = { first, second, twins: n };
      const mode = spec.options.conflictMode;
      const moved = [...to].some((dtmi) => [...from].some((f) => f !== dtmi));
      // The second write re-models the twin, and Merge's re-model drops what the new model does not define.
      const written = [...firstOne.properties.map((p) => p.property), ...firstOne.collect.map((c) => c.property)];
      const lost =
        mode === 'MergeExisting' && moved
          ? [...new Set(written)].filter((name) => [...to].some((dtmi) => !defines(dtmi, 'property', name)))
          : [];
      if (lost.length > 0) {
        issues.unshift({
          severity: 'error',
          entity: second,
          message: `Sheets '${first}' and '${second}' make the same ${these}, on different models. Merge would remove ${nameList(lost)} and their values: each twin ends up on the model '${second}' maps to, which does not define them. Map both sheets to one model, or skip one.`,
          sameTwins,
        });
        continue;
      }
      const outcome = {
        MergeExisting: `${n === 1 ? 'It gets' : 'Each gets'} the columns of both, and where both set a value, '${second}' wins.`,
        UpdateExisting: `'${second}' is written last, so only its data stays.`,
        SkipExisting: `'${first}' is written first, and '${second}' does not replace its text and number values.`,
        FailOnConflict: 'The import would stop at the first of them, because by then that twin exists.',
      }[mode];
      const onModel = moved && mode !== 'FailOnConflict' && mode !== 'SkipExisting';
      issues.push({
        severity: 'warning',
        entity: second,
        message: `Sheets '${first}' and '${second}' make the same ${these}: their ids are the same. ${outcome}${onModel ? ` They also map to different models, and each twin ends up on the one '${second}' maps to.` : ''} Skip one sheet if it should not write to these twins.`,
        sameTwins,
      });
    }
  }

  for (const [from, targets] of moves) {
    const properties = modelByDtmi?.get(from)?.properties ?? [];
    for (const [to, n] of targets) {
      const pruned = [...new Set(properties.map((p) => p.name))].filter((name) => !defines(to, 'property', name));
      if (pruned.length === 0) {
        issues.push({
          severity: 'warning',
          message: `${n} twin${n === 1 ? ' moves' : 's move'} from model '${from}' to '${to}'. They keep their properties.`,
        });
        continue;
      }
      // Moves are recorded under Merge only, and Merge never prunes: an error, first
      // in the list, opening with the loss.
      issues.unshift({
        severity: 'error',
        message: `Merge would remove ${nameList(pruned)} and their values from ${n} twin${n === 1 ? '' : 's'}: ${n === 1 ? 'it moves' : 'they move'} from model '${from}' to '${to}', which does not define them. Map the sheet onto the existing model '${from}' to keep them, or choose Replace to move the twins and remove those values.`,
      });
    }
  }

  // A heuristic, so a warning only: an entity hung under another by a
  // crossSheet `contains` with over 10 twins per parent on average often is a
  // child table (intervals, surveys, readings) that belongs in a collect. A
  // legitimate child-twin import (equipment under a site) can trip it too.
  for (const entity of activeEntities) {
    for (const r of entity.relationships) {
      if (r.name !== 'contains' || r.direction !== 'in' || !r.otherEnd.crossSheet) continue;
      const parent = activeEntities.find((e) => e.sheet === r.otherEnd.crossSheet!.sheet);
      const parentTwins = parent ? entityResults.get(parent)!.size : 0;
      const childTwins = entityResults.get(entity)!.size;
      if (parent && parentTwins > 0 && childTwins > 10 * parentTwins) {
        issues.push({
          severity: 'warning',
          entity: entity.sheet,
          message: `sheet '${entity.sheet}' makes ${childTwins} twins under ${parentTwins} '${parent.sheet}' twins — if these are rows of one parent (intervals, surveys, readings), consider a collect on '${parent.sheet}' instead of one twin per row`,
        });
      }
    }
  }

  // ---- Pass 2: relationships ----------------------------------------------
  const relItems: string[] = [];
  const containsEdges: [string, string][] = []; // [source, target] for cycle check
  let unresolvedLinks = 0;
  let unverifiedLinks = 0;
  // per entity — two entities on one sheet each have their own row results

  const keyIndexFor = (sheetName: string, keyColumn: string): Map<string, string> => {
    // crossSheet names a SHEET; with several entities on it, first one wins.
    const owner = activeEntities.find((e) => e.sheet === sheetName);
    const index = owner ? entityIndexes.get(owner) : undefined;
    const cacheKey = keyColumn;
    if (!index) return new Map();
    let ki = index.keyIndexes.get(cacheKey);
    if (!ki) {
      ki = new Map();
      const sheet = sheetByName.get(sheetName)!;
      for (const [i, row] of sheet.rows.entries()) {
        const key = String(row[keyColumn] ?? '').trim();
        const id = index.twinIds[i];
        if (key && id) ki.set(key, id);
      }
      index.keyIndexes.set(cacheKey, ki);
    }
    return ki;
  };

  for (const entity of activeEntities) {
    if (entity.relationships.length === 0) continue;
    const sheet = sheetByName.get(entity.sheet)!;
    const index = entityIndexes.get(entity)!;

    for (const [rowIndex, row] of sheet.rows.entries()) {
      const selfId = index.twinIds[rowIndex];
      if (!selfId) continue; // row was skipped
      const result = entityResults.get(entity)!.get(rowIndex);

      for (const r of entity.relationships) {
        const raw = row[r.otherEnd.fromColumn];
        if (isEmptyCell(raw)) continue; // missing FK is normal, not a warning

        let otherId: string | null;
        let unverified = false;
        if (r.otherEnd.crossSheet) {
          otherId =
            keyIndexFor(r.otherEnd.crossSheet.sheet, r.otherEnd.crossSheet.keyColumn).get(String(raw).trim()) ?? null;
          if (!otherId) {
            addRowWarning(
              result,
              `${r.name}: no row in sheet '${r.otherEnd.crossSheet.sheet}' with ${r.otherEnd.crossSheet.keyColumn}='${String(raw).trim()}'`,
            );
            unresolvedLinks += 1;
            continue;
          }
        } else {
          const known = (id: string) => allTwinIds.has(id) || (ctx?.existingTwinIds?.has(id) ?? false);
          let value = String(raw).trim();
          if (r.otherEnd.parentDelimiter) {
            const cut = value.lastIndexOf(r.otherEnd.parentDelimiter);
            if (cut <= 0) continue; // no parent segment — a hierarchy root, not a warning
            value = value.slice(0, cut);
          }
          if (r.otherEnd.template) {
            // Templated ids are exact by construction (they name existing
            // project twins) — used verbatim, never slugified.
            otherId = r.otherEnd.template.replace(/\{value\}/g, value);
          } else {
            // The FK value IS a twin id. Prefer it RAW when it resolves — entities
            // whose twinId uses transform 'none' keep ids verbatim (IFC GlobalIds
            // are case-sensitive, '$'-bearing; slugify destroys them, which
            // silently dropped EVERY relationship on 2026-07-03). Fall back to the
            // slugified form, the convention for slugified twin ids.
            otherId = known(value) ? value : slugifyTwinId(value);
          }
          if (!otherId) {
            addRowWarning(result, `${r.name}: '${value}' is not a usable twin id`);
            unresolvedLinks += 1;
            continue;
          }
          if (!known(otherId)) {
            if (ctx) {
              addRowWarning(result, `${r.name}: target twin '${otherId}' not found in file or project`);
              unresolvedLinks += 1;
              continue;
            }
            // No context, so nothing says whether the project has it: the link goes to the server, unchecked.
            addRowWarning(
              result,
              `${r.name}: target twin '${otherId}' is not in the file, and the project was not checked`,
            );
            unverified = true;
          }
        }

        const [sourceId, targetId] = r.direction === 'in' ? [otherId, selfId] : [selfId, otherId];
        if (sourceId === targetId) {
          // e.g. a survey sheet keyed on hole_id, hung under the hole by hole_id
          addRowWarning(result, `${r.name}: twin '${selfId}' would link to itself — skipped`);
          continue;
        }
        relItems.push(JSON.stringify({ $sourceId: sourceId, $targetId: targetId, $relationshipName: r.name }));
        if (unverified) unverifiedLinks += 1;
        else counts.relationships += 1;
        if (r.name === 'contains') containsEdges.push([sourceId, targetId]);
      }
    }
  }

  counts.unresolvedLinks = unresolvedLinks;
  counts.unverifiedLinks = unverifiedLinks;
  for (const message of linkLossLines(counts)) issues.push({ severity: 'warning', message });

  // contains-cycle detection (in-file edges only)
  const cycle = findCycle(containsEdges);
  if (cycle) {
    issues.push({
      severity: 'warning',
      message: `'contains' hierarchy has a cycle: ${cycle.join(' → ')}`,
    });
  }

  // ---- Models + chunks -----------------------------------------------------
  // Blast-radius guard. `import_dtdl_graph` diffs each model it is handed and
  // DELETES whatever the live one carries that the draft does not, so every
  // extra model in `modelsJson` is a model at risk. A routed family therefore
  // publishes only the drafts rows actually landed on, plus the bases those
  // extend (an unpublished base would fail the submodel's `extends`). A single
  // `proposeNew` draft is always published — that is the pre-P2 blast radius,
  // one sheet, one model.
  const keepDraft = new Set<string>();
  const markDraft = (dtmi: string) => {
    if (keepDraft.has(dtmi)) return;
    keepDraft.add(dtmi);
    const d = proposedDrafts.get(dtmi);
    if (d) for (const parent of draftExtends(d)) markDraft(parent);
  };
  for (const dtmi of usedDtmis) markDraft(dtmi);
  for (const [entity, dtmis] of entityDtmis) {
    if (entity.target.mode !== 'proposeNewByColumn') continue;
    for (const dtmi of dtmis) if (!keepDraft.has(dtmi)) proposedDrafts.delete(dtmi);
  }

  // Merge never replaces a model: normaliseForMerge kept what it could, and this
  // one has to be the user's choice.
  if (modelByDtmi && spec.options.conflictMode === 'MergeExisting') {
    for (const dtmi of proposedDrafts.keys()) {
      const lacking = liveContentLacking(dtmi, modelByDtmi, proposedDrafts);
      if (lacking.length === 0) continue;
      issues.unshift({
        severity: 'error',
        entity: [...entityDtmis].find(([, dtmis]) => dtmis.includes(dtmi))?.[0].sheet,
        message: `Merge would remove ${nameList(lacking)} and their values from every twin on model '${dtmi}', because this file's draft of that model does not define them. Map the sheet to the existing model to keep them, or choose Replace to remove them.`,
      });
    }
  }

  counts.models = proposedDrafts.size;
  const sheetsRead = new Set(
    activeEntities.flatMap((e) => [e.derivedFrom?.sheet ?? e.sheet, ...e.collect.map((c) => c.sheet)]),
  );
  for (const s of source.sheets) if (sheetsRead.has(s.name)) counts.sourceRows += s.rows.length;
  counts.lists = [...entityCollects.values()].flat().map((plan) => ({
    sheet: plan.c.sheet,
    property: plan.c.property,
    rows: plan.collected,
    digests: plan.digests,
  }));
  const modelsJson =
    proposedDrafts.size > 0 ? JSON.stringify({ digitalTwinsModels: [...proposedDrafts.values()] }) : null;

  const chunkBytes = spec.options.chunkBytes;
  const twinChunks = chunkItems(twinItems, '{"digitalTwinsGraph":{"digitalTwins":[', ']}}', chunkBytes, issues);
  const relationshipChunks = chunkItems(relItems, '{"digitalTwinsGraph":{"relationships":[', ']}}', chunkBytes, issues);

  return {
    modelsJson,
    twinChunks,
    relationshipChunks,
    counts,
    rowResults,
    specIssues: issues,
    modelIds: [...proposedDrafts.keys()],
    modelPropertyAdds: [...modelPropertyAdds.values()],
    overwriteEntities: spec.entities.map((e) =>
      e.displayName && (merge.newParentNames.has(e) || dropDisplayName.has(e)) ? { ...e, displayName: undefined } : e,
    ),
  };
}

function isEmptyCell(v: unknown): boolean {
  return v === null || v === undefined || (typeof v === 'string' && v.trim() === '');
}

/**
 * A number or numeric text, else NaN. Number() reads a blank cell as 0, which
 * would write a real coordinate, and a Date (xlsx cellDates) as epoch milliseconds.
 */
export function numericCell(v: unknown): number {
  return typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' ? Number(v) : NaN;
}

/** ALL clauses must hold (AND). Binary ops compare String(cell).trim(). */
function rowPassesWhere(row: Record<string, unknown>, where: EntityMapping['where']): boolean {
  for (const w of where ?? []) {
    const cell = row[w.column];
    const s = isEmptyCell(cell) ? '' : String(cell).trim();
    const v = w.value ?? '';
    const ok =
      w.op === 'notEmpty'
        ? s !== ''
        : w.op === 'empty'
          ? s === ''
          : w.op === 'equals'
            ? s === v
            : w.op === 'notEquals'
              ? s !== v
              : w.op === 'contains'
                ? s.includes(v)
                : !s.includes(v); // notContains
    if (!ok) return false;
  }
  return true;
}

function addRowWarning(result: RowResult | undefined, message: string): void {
  if (!result) return;
  result.messages.push(message);
  if (result.status === 'ok') result.status = 'warning';
}

/** Returns one cycle as a node path, or null. Iterative DFS with colors. */
function findCycle(edges: [string, string][]): string[] | null {
  const adj = new Map<string, string[]>();
  for (const [s, t] of edges) {
    let list = adj.get(s);
    if (!list) adj.set(s, (list = []));
    list.push(t);
  }
  const state = new Map<string, 1 | 2>(); // 1=in progress, 2=done
  const parent = new Map<string, string>();

  for (const start of adj.keys()) {
    if (state.has(start)) continue;
    const stack: [string, number][] = [[start, 0]];
    state.set(start, 1);
    while (stack.length > 0) {
      const top = stack[stack.length - 1];
      const nexts = adj.get(top[0]) ?? [];
      if (top[1] < nexts.length) {
        const next = nexts[top[1]++];
        if (state.get(next) === 1) {
          // reconstruct cycle
          const path = [next, top[0]];
          let cur = top[0];
          while (parent.has(cur) && cur !== next) {
            cur = parent.get(cur)!;
            path.push(cur);
          }
          return path.reverse();
        }
        if (!state.has(next)) {
          state.set(next, 1);
          parent.set(next, top[0]);
          stack.push([next, 0]);
        }
      } else {
        state.set(top[0], 2);
        stack.pop();
      }
    }
  }
  return null;
}
