/**
 * PnP-aware DTDL normalization: IoT PnP tolerance.
 *
 * Azure IoT Plug and Play model files (exported from IoT Hub, or the public
 * iot-plugandplay-models repo — Thermostat, TemperatureController, …) are
 * valid DTDL v2/v3 but lean on constructs plain hand-written TurboTwin models
 * rarely use:
 *   - semantic co-types on content items (`"@type": ["Telemetry",
 *     "Temperature"]`) plus a `unit` field (e.g. "degreeCelsius").
 *   - `"@type": "Component"` whose `schema` is a bare DTMI referencing
 *     another interface in the same upload (multi-interface array, or one
 *     interface per document).
 *   - `extends` as a string OR an array of strings.
 *   - inline complex schemas (Object/Enum/Map/Array), an interface-level
 *     `schemas` section of reusable schema definitions referenced by DTMI,
 *     `writable`, `displayName`/`description` as a plain string OR a
 *     localized object (`{"en": "...", "de": "..."}`).
 *   - `@context` as a string or an array, DTDL v2 (`dtmi:dtdl:context;2`)
 *     and v3 (`;3`).
 *   - v3 `Command` content and geospatial schemas.
 *
 * This module normalizes a raw (parsed) DTDL document — one interface, an
 * array of interfaces, or a JSON-LD `{"@graph": [...]}` wrapper — into the
 * exact shape the server's structured bulk-model surface accepts
 * (`add_models` / `AddModels`, `Vec<DTDLModel>` — see
 * `packages/turbotwin-sdk/src/generated/core/types.ts`'s `DtdlModel`, and
 * `webclient/src/components/Models/CreateModelDialog.tsx`'s `modelData` for
 * the confirmed-working construction of that exact shape). Targeting the
 * STRUCTURED surface — rather than re-serializing tolerant DTDL text back
 * through the free-text `add_models_from_json` parser — means every field
 * we emit is mechanically type-checked against a known contract instead of
 * guessed against an unreadable Rust parser's dialect. Per
 * `packages/turbotwin-sdk/src/reducer-docs/reducerDocs.json`,
 * `AddModelsFromJson` itself just "parses the JSON and adds all models with
 * dependency resolution" — i.e. it delegates to the same add-models logic
 * as `AddModels` after turning DTDL text into `DTDLModel`s, so this
 * shortcuts that exact same destination without depending on its text
 * grammar.
 *
 * Two exported entry points:
 *   - `normalizeDtdlPnp(documents)` — pure, never throws on a malformed
 *     item (degrades to a warning + omission instead); parses into a
 *     friendly `NormalizedInterface[]` (plain strings for displayName /
 *     description / comment — easy to unit-test, no server-shape coupling).
 *   - `dtdlModelsFromNormalized(interfaces)` — mechanical wire encoder that
 *     turns that friendly shape into the exact `add_models`-ready payload
 *     (`LocalizableString` objects, tagged `SchemaValue` unions) so callers
 *     never hand-roll the localization/tag encoding themselves.
 *
 * Server-shape limitations discovered while writing this (not introduced by
 * it — pre-existing surface limits):
 *   - No first-class `unit` field on Property/Telemetry. Semantic co-types
 *     and units are preserved in the existing free-text `comment` field
 *     (never silently dropped) — a warning is always emitted when this
 *     happens so it stays auditable.
 *   - `SchemaObjectField.schema` / `SchemaMap.valueSchema` / the `Array`
 *     schema's element are all PRIMITIVE-ONLY (no nested Object/Array/Map/
 *     Enum) — a field/element that resolves to something non-primitive is
 *     dropped with a warning rather than failing the whole schema.
 *   - `DtdlRelationshipData.targetDtmi` is a required string — a
 *     Relationship without an explicit `target` (legal DTDL) can't be
 *     represented; it is skipped with a warning.
 *   - `ContentType` has no `Command` variant — v3 Commands are always
 *     skipped with a warning (tolerated, not supported).
 *   - `GeospatialSchemaType` (Point/MultiPoint/LineString/MultiLineString/
 *     Polygon/MultiPolygon) IS a first-class schema already — geospatial
 *     schemas pass straight through, no special-casing needed.
 */

// ============================================================================
// Normalized (friendly) shapes
// ============================================================================

export type NormalizedSchema =
  | { kind: 'primitive'; name: string }
  | { kind: 'geospatial'; name: string }
  | { kind: 'array'; elementSchema: string }
  | { kind: 'map'; mapKeyName: string; mapValueName: string; valueSchema: string }
  | { kind: 'object'; fields: { name: string; schema: string }[] }
  | { kind: 'enum'; valueSchema: 'Integer' | 'String'; values: { name: string; value: number | string }[] };

export interface NormalizedProperty {
  name: string;
  schema: NormalizedSchema;
  writable: boolean;
  displayName: string;
  description: string;
  comment: string | null;
}

export interface NormalizedTelemetry {
  name: string;
  schema: NormalizedSchema;
  displayName: string;
  description: string;
  comment: string | null;
}

export interface NormalizedComponent {
  name: string;
  schemaDtmi: string;
  displayName: string;
  description: string;
  comment: string | null;
}

export interface NormalizedRelationship {
  name: string;
  targetDtmi: string;
  writable: boolean;
  /** 0 = unlimited (DTDL default when `maxMultiplicity` is omitted). */
  maxMultiplicity: number;
  displayName: string;
  description: string;
  comment: string | null;
}

export interface NormalizedInterface {
  dtmi: string;
  displayName: string;
  description: string;
  comment: string | null;
  context: string;
  extendsDtmis: string[];
  properties: NormalizedProperty[];
  telemetries: NormalizedTelemetry[];
  components: NormalizedComponent[];
  relationships: NormalizedRelationship[];
}

export interface NormalizeDtdlPnpResult {
  interfaces: NormalizedInterface[];
  warnings: string[];
}

// ============================================================================
// Primitive / geospatial name tables (DTDL-native lowerCamel spelling ↔ the
// PascalCase tag the server's generated types use — capitalizing the first
// letter is the whole transform in both directions).
// ============================================================================

const PRIMITIVE_NAMES = [
  'boolean',
  'byte',
  'bytes',
  'date',
  'dateTime',
  'decimal',
  'double',
  'duration',
  'float',
  'integer',
  'long',
  'short',
  'string',
  'time',
  'unsignedByte',
  'unsignedInteger',
  'unsignedLong',
  'unsignedShort',
  'uuid',
];
const PRIMITIVE_LOOKUP = new Map(PRIMITIVE_NAMES.map((n) => [n.toLowerCase(), n]));

const GEOSPATIAL_NAMES = ['point', 'multiPoint', 'lineString', 'multiLineString', 'polygon', 'multiPolygon'];
const GEOSPATIAL_LOOKUP = new Map(GEOSPATIAL_NAMES.map((n) => [n.toLowerCase(), n]));

const RECOGNIZED_CONTENT_TYPES = new Set(['Property', 'Telemetry', 'Relationship', 'Component']);
const RECOGNIZED_SCHEMA_TYPES = new Set(['Object', 'Enum', 'Map', 'Array']);

function capitalize(s: string): string {
  return s.length > 0 ? s.charAt(0).toUpperCase() + s.slice(1) : s;
}

function typeList(t: unknown): string[] {
  if (typeof t === 'string') return [t];
  if (Array.isArray(t)) return t.filter((x): x is string => typeof x === 'string');
  return [];
}

function isPlainObject(v: unknown): v is Record<string, unknown> {
  return !!v && typeof v === 'object' && !Array.isArray(v);
}

// ============================================================================
// Field-level tolerant conversions
// ============================================================================

/** `extends` as a bare string OR an array of strings → always an array. */
function normalizeExtends(raw: unknown, warnings: string[], ifaceDtmi: string): string[] {
  if (raw === undefined || raw === null) return [];
  if (typeof raw === 'string') return [raw];
  if (Array.isArray(raw)) {
    const strs = raw.filter((x): x is string => typeof x === 'string');
    if (strs.length !== raw.length) {
      warnings.push(`${ifaceDtmi}: 'extends' array contained non-string entries — those were dropped`);
    }
    return strs;
  }
  warnings.push(`${ifaceDtmi}: 'extends' has an unexpected shape — ignored`);
  return [];
}

/** `@context` as a string or an array (v2/v3, possibly with extension contexts) → a single string. */
function normalizeContext(raw: unknown, warnings: string[], ifaceDtmi: string): string {
  const DEFAULT_CONTEXT = 'dtmi:dtdl:context;3';
  if (typeof raw === 'string' && raw) return raw;
  if (Array.isArray(raw)) {
    const strs = raw.filter((x): x is string => typeof x === 'string');
    if (strs.length === 0) {
      warnings.push(`${ifaceDtmi}: '@context' array had no string entries — defaulted to ${DEFAULT_CONTEXT}`);
      return DEFAULT_CONTEXT;
    }
    const core = strs.find((s) => /^dtmi:dtdl:context;\d+$/.test(s)) ?? strs[0];
    if (strs.length > 1) {
      warnings.push(
        `${ifaceDtmi}: '@context' had ${strs.length} entries — using '${core}'; the server stores a single context string, so extension context(s) were dropped`,
      );
    }
    return core;
  }
  warnings.push(`${ifaceDtmi}: missing or invalid '@context' — defaulted to ${DEFAULT_CONTEXT}`);
  return DEFAULT_CONTEXT;
}

/** A plain string, OR a localized object (`{"en": "...", "de": "..."}`) → its 'en' (or first) value. */
function localizedToText(raw: unknown, warnings: string[], path: string): string {
  if (raw === undefined || raw === null) return '';
  if (typeof raw === 'string') return raw;
  if (isPlainObject(raw)) {
    const keys = Object.keys(raw).filter((k) => typeof raw[k] === 'string');
    if (keys.length === 0) return '';
    const chosen = keys.includes('en') ? 'en' : keys[0];
    if (keys.length > 1) {
      warnings.push(
        `${path}: localized string had ${keys.length} locales (${keys.join(', ')}) — using '${chosen}', the rest were dropped`,
      );
    }
    return String(raw[chosen]);
  }
  warnings.push(`${path}: unexpected displayName/description shape — ignored`);
  return '';
}

function trimmedOrNull(v: unknown): string | null {
  return typeof v === 'string' && v.trim() ? v.trim() : null;
}

/**
 * PnP semantic co-types (e.g. `Temperature`) and the `unit` field have no
 * first-class server field on Property/Telemetry — preserve them as
 * metadata the pipeline CAN carry (the existing free-text `comment` field)
 * rather than silently dropping them, and always warn so it's auditable.
 */
function mergeMetaComment(
  baseComment: unknown,
  unit: unknown,
  semanticTypes: string[],
  warnings: string[],
  path: string,
): string | null {
  const notes: string[] = [];
  const unitText = trimmedOrNull(unit);
  if (unitText) notes.push(`Unit: ${unitText}`);
  if (semanticTypes.length > 0) notes.push(`Semantic type: ${semanticTypes.join(', ')}`);
  const base = trimmedOrNull(baseComment);
  if (notes.length === 0) return base;
  warnings.push(`${path}: no server field for ${notes.join(' / ')} — preserved in 'comment' instead of being dropped`);
  return base ? `${base}; ${notes.join('; ')}` : notes.join('; ');
}

// ============================================================================
// Schema normalization (recursive: schemas-section DTMI lookups, inline
// Object/Enum/Map/Array; anything the server can't represent degrades to a
// warning + `null` rather than throwing).
// ============================================================================

function normalizeSchema(
  raw: unknown,
  schemasByDtmi: Map<string, unknown>,
  warnings: string[],
  path: string,
  visited: Set<string> = new Set(),
): NormalizedSchema | null {
  if (raw === undefined || raw === null) {
    warnings.push(`${path}: missing 'schema' — omitted`);
    return null;
  }

  if (typeof raw === 'string') {
    const prim = PRIMITIVE_LOOKUP.get(raw.toLowerCase());
    if (prim) return { kind: 'primitive', name: prim };
    const geo = GEOSPATIAL_LOOKUP.get(raw.toLowerCase());
    if (geo) return { kind: 'geospatial', name: geo };
    if (/^dtmi:/i.test(raw)) {
      if (visited.has(raw)) {
        warnings.push(`${path}: schema '${raw}' is a self-referential cycle — omitted`);
        return null;
      }
      const def = schemasByDtmi.get(raw);
      if (!def) {
        warnings.push(`${path}: schema DTMI '${raw}' was not found in this interface's 'schemas' section — omitted`);
        return null;
      }
      const nextVisited = new Set(visited);
      nextVisited.add(raw);
      return normalizeSchema(def, schemasByDtmi, warnings, path, nextVisited);
    }
    warnings.push(`${path}: unrecognized schema '${raw}' — omitted`);
    return null;
  }

  if (isPlainObject(raw)) {
    const types = typeList(raw['@type']);
    const kind = types.find((t) => RECOGNIZED_SCHEMA_TYPES.has(t));
    switch (kind) {
      case 'Object': {
        const rawFields = Array.isArray(raw.fields) ? raw.fields : [];
        const fields: { name: string; schema: string }[] = [];
        rawFields.forEach((f: unknown, i: number) => {
          if (!isPlainObject(f)) {
            warnings.push(`${path}: object field[${i}] is not an object — omitted`);
            return;
          }
          const fname = typeof f.name === 'string' ? f.name : `field${i}`;
          const fieldPath = `${path}.${fname}`;
          const fs = normalizeSchema(f.schema, schemasByDtmi, warnings, fieldPath, visited);
          if (!fs || fs.kind !== 'primitive') {
            warnings.push(`${fieldPath}: Object fields only support primitive schemas on this server — field omitted`);
            return;
          }
          fields.push({ name: fname, schema: fs.name });
        });
        if (fields.length === 0) {
          warnings.push(`${path}: Object schema has no representable (primitive) fields — omitted`);
          return null;
        }
        return { kind: 'object', fields };
      }
      case 'Enum': {
        const vsRaw = typeof raw.valueSchema === 'string' ? raw.valueSchema.toLowerCase() : '';
        const valueSchema: 'Integer' | 'String' = vsRaw === 'string' ? 'String' : 'Integer';
        const rawValues = Array.isArray(raw.enumValues) ? raw.enumValues : [];
        const values: { name: string; value: number | string }[] = [];
        rawValues.forEach((v: unknown, i: number) => {
          if (!isPlainObject(v)) return;
          const vname = typeof v.name === 'string' ? v.name : `value${i}`;
          const rawValue = 'enumValue' in v ? v.enumValue : v.value;
          values.push({ name: vname, value: valueSchema === 'Integer' ? Number(rawValue) : String(rawValue) });
        });
        if (values.length === 0) {
          warnings.push(`${path}: Enum schema has no usable values — omitted`);
          return null;
        }
        return { kind: 'enum', valueSchema, values };
      }
      case 'Map': {
        const mapKey = isPlainObject(raw.mapKey) ? raw.mapKey : undefined;
        const mapValue = isPlainObject(raw.mapValue) ? raw.mapValue : undefined;
        const mapKeyName = typeof mapKey?.name === 'string' ? mapKey.name : 'key';
        const mapValueName = typeof mapValue?.name === 'string' ? mapValue.name : 'value';
        const valueSchema = normalizeSchema(mapValue?.schema, schemasByDtmi, warnings, `${path}.mapValue`, visited);
        if (!valueSchema || valueSchema.kind !== 'primitive') {
          warnings.push(`${path}: Map values only support primitive schemas on this server — omitted`);
          return null;
        }
        return { kind: 'map', mapKeyName, mapValueName, valueSchema: valueSchema.name };
      }
      case 'Array': {
        const elementSchema = normalizeSchema(raw.elementSchema, schemasByDtmi, warnings, `${path}.element`, visited);
        if (!elementSchema || elementSchema.kind !== 'primitive') {
          warnings.push(`${path}: Array elements only support primitive schemas on this server — omitted`);
          return null;
        }
        return { kind: 'array', elementSchema: elementSchema.name };
      }
      default:
        warnings.push(`${path}: unrecognized inline schema '@type' [${types.join(', ')}] — omitted`);
        return null;
    }
  }

  warnings.push(`${path}: unexpected schema shape — omitted`);
  return null;
}

// ============================================================================
// Top-level document normalization
// ============================================================================

/** Accepts a single interface, an array of interfaces, or a JSON-LD `{"@graph": [...]}` wrapper. Never throws. */
function toDocumentArray(documents: unknown, warnings: string[]): unknown[] {
  if (Array.isArray(documents)) return documents;
  if (isPlainObject(documents)) {
    const graph = documents['@graph'];
    if (Array.isArray(graph)) return graph;
    return [documents];
  }
  warnings.push(
    "input is not a DTDL interface object, an array of interfaces, or a JSON-LD '@graph' document — nothing to import",
  );
  return [];
}

/**
 * Normalize a raw (already `JSON.parse`d) DTDL document into the interfaces
 * the server's structured bulk-model surface accepts, tolerating Azure IoT
 * Plug and Play conventions. NEVER throws — a malformed interface or content
 * item degrades to a warning + omission so one bad entry never sinks the
 * whole batch.
 */
export function normalizeDtdlPnp(documents: unknown): NormalizeDtdlPnpResult {
  const warnings: string[] = [];
  const rawList = toDocumentArray(documents, warnings);

  // Pass 1 — every id that looks like an Interface, so Component schema refs
  // within this same batch can be checked (informationally — an unresolved
  // ref is still passed through, since the target may already exist in the
  // project; see the Component case below).
  const knownDtmis = new Set<string>();
  for (const cand of rawList) {
    if (isPlainObject(cand) && typeof cand['@id'] === 'string' && typeList(cand['@type']).includes('Interface')) {
      knownDtmis.add(cand['@id']);
    }
  }

  const interfaces: NormalizedInterface[] = [];

  rawList.forEach((cand, idx) => {
    const label = `interface[${idx}]`;
    if (!isPlainObject(cand)) {
      warnings.push(`${label}: not an object — skipped`);
      return;
    }
    const dtmi = cand['@id'];
    if (typeof dtmi !== 'string' || !dtmi) {
      warnings.push(`${label}: missing '@id' — skipped`);
      return;
    }
    if (!typeList(cand['@type']).includes('Interface')) {
      warnings.push(`${dtmi}: '@type' does not include 'Interface' — skipped`);
      return;
    }

    const schemasByDtmi = new Map<string, unknown>();
    if (Array.isArray(cand.schemas)) {
      for (const s of cand.schemas) {
        if (isPlainObject(s) && typeof s['@id'] === 'string') schemasByDtmi.set(s['@id'], s);
      }
    }

    const extendsDtmis = normalizeExtends(cand.extends, warnings, dtmi);
    const context = normalizeContext(cand['@context'], warnings, dtmi);
    const displayName = localizedToText(cand.displayName, warnings, `${dtmi}.displayName`);
    const description = localizedToText(cand.description, warnings, `${dtmi}.description`);
    const comment = trimmedOrNull(cand.comment);

    const properties: NormalizedProperty[] = [];
    const telemetries: NormalizedTelemetry[] = [];
    const components: NormalizedComponent[] = [];
    const relationships: NormalizedRelationship[] = [];

    const contents = Array.isArray(cand.contents) ? cand.contents : [];
    contents.forEach((rawContent: unknown, cIdx: number) => {
      if (!isPlainObject(rawContent)) {
        warnings.push(`${dtmi}: contents[${cIdx}] is not an object — skipped`);
        return;
      }
      const name = typeof rawContent.name === 'string' ? rawContent.name : `(unnamed[${cIdx}])`;
      const cLabel = `${dtmi}.${name}`;
      const cTypes = typeList(rawContent['@type']);
      const base = cTypes.find((t) => RECOGNIZED_CONTENT_TYPES.has(t));
      const semanticTypes = cTypes.filter((t) => t !== base);

      if (!base) {
        if (cTypes.includes('Command')) {
          warnings.push(
            `${cLabel}: 'Command' content is not represented by the current DTDL intake — skipped (tolerated, not supported)`,
          );
        } else if (cTypes.length === 0) {
          warnings.push(`${cLabel}: content has no '@type' — skipped`);
        } else {
          warnings.push(`${cLabel}: unrecognized '@type' [${cTypes.join(', ')}] — skipped`);
        }
        return;
      }

      switch (base) {
        case 'Property': {
          const schema = normalizeSchema(rawContent.schema, schemasByDtmi, warnings, cLabel);
          if (!schema) return;
          properties.push({
            name,
            schema,
            writable: rawContent.writable === true,
            displayName: localizedToText(rawContent.displayName, warnings, `${cLabel}.displayName`),
            description: localizedToText(rawContent.description, warnings, `${cLabel}.description`),
            comment: mergeMetaComment(rawContent.comment, rawContent.unit, semanticTypes, warnings, cLabel),
          });
          return;
        }
        case 'Telemetry': {
          const schema = normalizeSchema(rawContent.schema, schemasByDtmi, warnings, cLabel);
          if (!schema) return;
          telemetries.push({
            name,
            schema,
            displayName: localizedToText(rawContent.displayName, warnings, `${cLabel}.displayName`),
            description: localizedToText(rawContent.description, warnings, `${cLabel}.description`),
            comment: mergeMetaComment(rawContent.comment, rawContent.unit, semanticTypes, warnings, cLabel),
          });
          return;
        }
        case 'Component': {
          const schemaDtmi = rawContent.schema;
          if (typeof schemaDtmi !== 'string' || !schemaDtmi) {
            warnings.push(`${cLabel}: Component 'schema' must be a DTMI string — skipped`);
            return;
          }
          if (!knownDtmis.has(schemaDtmi)) {
            warnings.push(
              `${cLabel}: Component schema '${schemaDtmi}' was not found among the interfaces in this upload — passed through; make sure it already exists in the project`,
            );
          }
          components.push({
            name,
            schemaDtmi,
            displayName: localizedToText(rawContent.displayName, warnings, `${cLabel}.displayName`),
            description: localizedToText(rawContent.description, warnings, `${cLabel}.description`),
            comment: trimmedOrNull(rawContent.comment),
          });
          return;
        }
        case 'Relationship': {
          const targetDtmi = rawContent.target;
          if (typeof targetDtmi !== 'string' || !targetDtmi) {
            warnings.push(
              `${cLabel}: Relationship has no explicit 'target' — the server requires a concrete target DTMI, skipped`,
            );
            return;
          }
          relationships.push({
            name,
            targetDtmi,
            writable: rawContent.writable === true,
            maxMultiplicity: typeof rawContent.maxMultiplicity === 'number' ? rawContent.maxMultiplicity : 0,
            displayName: localizedToText(rawContent.displayName, warnings, `${cLabel}.displayName`),
            description: localizedToText(rawContent.description, warnings, `${cLabel}.description`),
            comment: trimmedOrNull(rawContent.comment),
          });
          return;
        }
        default:
          return;
      }
    });

    interfaces.push({
      dtmi,
      displayName,
      description,
      comment,
      context,
      extendsDtmis,
      properties,
      telemetries,
      components,
      relationships,
    });
  });

  return { interfaces, warnings };
}

// ============================================================================
// Wire encoder — NormalizedInterface[] → the exact `add_models` payload
// shape (mirrors CreateModelDialog.tsx's `modelData`: `LocalizableString`
// entries + tagged `SchemaValue` unions). Kept dependency-free (no import
// from turbotwin-sdk's generated types) — callers pass the result straight
// to `client.reducers.addModels({ models })` / `core.reducers.addModels(...)`.
// ============================================================================

function localizable(text: string): { entries: { key: string; value: string }[] } {
  const t = text.trim();
  return { entries: t ? [{ key: 'en', value: t }] : [] };
}

function schemaValueWire(schema: NormalizedSchema): Record<string, unknown> {
  switch (schema.kind) {
    case 'primitive':
      return { tag: 'Primitive', value: { tag: capitalize(schema.name) } };
    case 'geospatial':
      return { tag: 'Geospatial', value: { tag: capitalize(schema.name) } };
    case 'array':
      return { tag: 'Array', value: { tag: capitalize(schema.elementSchema) } };
    case 'map':
      return {
        tag: 'Map',
        value: {
          mapKeyName: schema.mapKeyName,
          mapValueName: schema.mapValueName,
          valueSchema: { tag: capitalize(schema.valueSchema) },
        },
      };
    case 'object':
      return {
        tag: 'Object',
        value: { fields: schema.fields.map((f) => ({ name: f.name, schema: { tag: capitalize(f.schema) } })) },
      };
    case 'enum':
      return {
        tag: 'Enum',
        value: {
          valueSchema: { tag: schema.valueSchema },
          enumValues: { tag: schema.valueSchema, value: schema.values.map((v) => ({ name: v.name, value: v.value })) },
        },
      };
  }
}

/** Convert normalized interfaces into the exact payload `add_models` (`AddModels`) accepts. */
export function dtdlModelsFromNormalized(interfaces: NormalizedInterface[]): Record<string, unknown>[] {
  return interfaces.map((iface) => ({
    interface: {
      dtmi: iface.dtmi,
      displayName: localizable(iface.displayName),
      extendsDtmis: iface.extendsDtmis,
      context: iface.context,
      comment: iface.comment,
      description: localizable(iface.description),
    },
    properties: iface.properties.map((p) => ({
      name: p.name,
      schema: schemaValueWire(p.schema),
      writable: p.writable,
      displayName: localizable(p.displayName),
      comment: p.comment,
      description: localizable(p.description),
    })),
    telemetries: iface.telemetries.map((t) => ({
      name: t.name,
      schema: schemaValueWire(t.schema),
      displayName: localizable(t.displayName),
      comment: t.comment,
      description: localizable(t.description),
    })),
    components: iface.components.map((c) => ({
      name: c.name,
      schemaDtmi: c.schemaDtmi,
      displayName: localizable(c.displayName),
      comment: c.comment,
      description: localizable(c.description),
    })),
    relationships: iface.relationships.map((r) => ({
      name: r.name,
      targetDtmi: r.targetDtmi,
      writable: r.writable,
      maxMultiplicity: r.maxMultiplicity,
      properties: [],
      displayName: localizable(r.displayName),
      comment: r.comment,
      description: localizable(r.description),
    })),
    visualAsset: null,
    ueClass: null,
  }));
}
