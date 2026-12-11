/**
 * The MappingSpec v1 — the single contract between all Import Studio surfaces
 * (webclient canvas, MCP tools, Turbot RPC). Zod-defined so producers (AI,
 * human, template) are validated at the boundary.
 *
 * Locked decision: the MappingSpec is the ONLY contract between surfaces —
 * its JSON Schema is exported for AI structured outputs, MCP resources, and
 * template storage, and it is versioned (`version: 1`).
 */
import { z } from 'zod';

// ============================================================================
// Source profile (what analysis produces; what the AI sees)
// ============================================================================

/**
 * Built-in kinds get autocompletion; any registered adapter kind is valid
 * (`string & {}` keeps the literal hints without closing the union — the
 * adapter registry in adapters.ts is the actual authority).
 */
export type SourceKind = 'csv' | 'tsv' | 'xlsx' | 'json' | 'jsonl' | 'ifc' | 'geojson' | 'parquet' | (string & {});

export type InferredType = 'string' | 'number' | 'boolean' | 'datetime' | 'enum' | 'latlon';

export interface ColumnProfile {
  name: string;
  inferredType: InferredType;
  nonNullRatio: number;
  uniqueRatio: number;
  samples: string[];
  enumValues: string[] | null;
}

export interface SheetProfile {
  name: string;
  /** Always 'twins': the profile does not guess other sheet roles, such as a sheet of relationship rows. */
  roleGuess: 'twins';
  rowCount: number;
  columns: ColumnProfile[];
}

export interface SourceProfile {
  kind: SourceKind;
  name: string;
  /** sha256(kind + normalized sheet/column names) — the template key */
  fingerprint: string;
  rowCountEstimate: number;
  sheets: SheetProfile[];
}

// ============================================================================
// MappingSpec v1
// ============================================================================

export const ProvenanceSchema = z.enum(['ai', 'human', 'template']);

const edgeMeta = {
  confidence: z.number().min(0).max(1).optional(),
  provenance: ProvenanceSchema.default('human'),
  rationale: z.string().optional(),
};

export const CoerceTypeSchema = z.enum(['string', 'double', 'float', 'integer', 'long', 'boolean', 'datetime', 'date']);
export type CoerceType = z.infer<typeof CoerceTypeSchema>;

export const PropertyMappingSchema = z.object({
  column: z.string(),
  property: z.string(),
  coerce: z
    .object({
      type: CoerceTypeSchema,
      /** value conversion at import time, e.g. { from: "degF", to: "degC" } */
      unit: z.object({ from: z.string(), to: z.string() }).optional(),
    })
    .optional(),
  ...edgeMeta,
});
export type PropertyMapping = z.infer<typeof PropertyMappingSchema>;

export const RelationshipMappingSchema = z.object({
  name: z.string(),
  /** 'in': other end is the relationship source (e.g. Site contains this twin); 'out': this twin is the source */
  direction: z.enum(['in', 'out']),
  otherEnd: z.object({
    fromColumn: z.string(),
    /** 'twinId' (default): slugify the cell value into the other end's twin id */
    resolve: z.literal('twinId').optional(),
    /**
     * Strip the value's last delimiter-separated segment BEFORE resolving —
     * hierarchical codes (SAP FLOCs '7002.01.02', WBS, paths) where the parent
     * id is the code minus its tail. A value with no delimiter is a root: no
     * relationship, no warning. May reference the entity's own twin-id column.
     */
    parentDelimiter: z.string().min(1).optional(),
    /**
     * Wrap the (possibly parent-stripped) value into the other end's twin id,
     * '{value}' placeholder — e.g. 'area.AREA_{value}' to hang rows on EXISTING
     * project twins whose ids aren't the raw cell value. The templated id is
     * used verbatim (no slugify — existing ids are case-sensitive).
     */
    template: z.string().optional(),
    /** look up the row in another sheet by key column; the other end is that row's twin */
    crossSheet: z.object({ sheet: z.string(), keyColumn: z.string() }).optional(),
  }),
  ...edgeMeta,
});
export type RelationshipMapping = z.infer<typeof RelationshipMappingSchema>;

const columnOrConst = z.union([
  z.object({ column: z.string(), template: z.string().optional() }),
  z.object({ const: z.string() }),
]);

export const EntityTargetSchema = z.discriminatedUnion('mode', [
  z.object({ mode: z.literal('existing'), dtmi: z.string() }),
  z.object({
    mode: z.literal('proposeNew'),
    /** a full DTDL interface JSON document (must carry @id) */
    draft: z.record(z.string(), z.unknown()),
    rationale: z.string().optional(),
  }),
  /**
   * Fan ONE sheet out to a model FAMILY: the routing column's value picks the
   * draft per row. Replaces N near-identical entities that differ only by a
   * `where equals` filter and their draft (the AcmePlant SAP classifier shipped
   * as 14 copy-pasted entities). Rows whose value has no draft use
   * `defaultDraft`; without one they are row-level errors, never silent drops.
   * Every draft here is augmented to cover the entity's mappings, exactly as a
   * single `proposeNew` draft is.
   */
  z.object({
    mode: z.literal('proposeNewByColumn'),
    /** usually a derivedColumn (the classifier's output) */
    column: z.string(),
    /** routing value → full DTDL interface JSON document (must carry @id) */
    drafts: z.record(z.string(), z.record(z.string(), z.unknown())),
    /** unmatched/empty routing values land here (the family's base model) */
    defaultDraft: z.record(z.string(), z.unknown()).optional(),
    rationale: z.string().optional(),
  }),
]);

/**
 * A column COMPUTED from other columns before anything else reads the sheet —
 * the declarative form of the row classifier every messy master-data drop
 * needs (SAP Object Type → system submodel, description keywords → family,
 * an area code embedded in free text).
 *
 * Scope is SPEC-level (not per-entity) on purpose: a derived column is a
 * property of the SHEET, several entities read the same one, and it exists
 * precisely to be shared — per-entity would duplicate the rule set across the
 * entities it collapses, and two entities on one sheet would each compute a
 * different value for the same row.
 *
 * Evaluation, per source column in `from` order, first hit wins:
 *   `map` (exact, on the trimmed cell) → `keywordRules` (first matching
 *   regex, CASE-INSENSITIVE) → `regexExtract` (capture group, case-SENSITIVE)
 * then `default` (or ''). Two `from` columns is how "SAP code table, else
 * description keywords" is expressed.
 *
 * Computed BEFORE `where`, so filters, twin ids, properties and relationships
 * can all reference the derived name. Declaration order matters: a later
 * derived column on the same sheet sees the earlier ones.
 */
export const DerivedColumnSchema = z.object({
  sheet: z.string(),
  /** the new column name; overwriting an existing column warns */
  name: z.string().min(1),
  from: z.union([z.string(), z.array(z.string()).min(1)]),
  map: z.record(z.string(), z.string()).optional(),
  keywordRules: z.array(z.object({ pattern: z.string(), value: z.string() })).optional(),
  regexExtract: z.object({ pattern: z.string(), group: z.number().int().min(0).default(1) }).optional(),
  /** written when nothing matched (default: empty string) */
  default: z.string().optional(),
});
export type DerivedColumn = z.infer<typeof DerivedColumnSchema>;

export const WhereClauseSchema = z.object({
  column: z.string(),
  op: z.enum(['notEmpty', 'empty', 'equals', 'notEquals', 'contains', 'notContains']),
  /** comparison operand for the binary ops; compared against String(cell).trim() */
  value: z.string().optional(),
});
export type WhereClause = z.infer<typeof WhereClauseSchema>;

/**
 * Pack the rows of a CHILD sheet (assay intervals, surveys, readings: several
 * rows per parent key) into ONE property of the parent twin, instead of one
 * twin per child row. The property is a DTDL `string` holding a JSON array of
 * row objects `{<field name>: value}`, ordered by `orderBy`. Child rows whose
 * key matches no parent row are reported as warning rows, never dropped
 * silently.
 */
export const CollectMappingSchema = z.object({
  /** the child sheet (a real sheet, or a derivedFrom name) */
  sheet: z.string(),
  /** child column holding the parent key, e.g. hole_id */
  parentKey: z.string(),
  /** the parent entity's column the key equals (default: the parent's twinId.from) */
  matchColumn: z.string().optional(),
  /** the parent twin property that receives the rows, e.g. "assays" */
  property: z.string(),
  fields: z
    .array(
      z.object({
        column: z.string(),
        /** key in each row object (default: the column name made DTDL-safe) */
        name: z.string().optional(),
        coerce: PropertyMappingSchema.shape.coerce,
      }),
    )
    .min(1),
  /** a field column to sort the rows by (default: source row order) */
  orderBy: z.string().optional(),
  /** child-row filter, as an entity's `where` */
  where: z.array(WhereClauseSchema).optional(),
  ...edgeMeta,
});
export type CollectMapping = z.infer<typeof CollectMappingSchema>;

export const EntityMappingSchema = z.object({
  sheet: z.string(),
  /**
   * Row filter — a row must satisfy ALL clauses to import (AND). Filtered rows
   * are skipped silently (not errors): pivot-sheet junk, placeholder rows
   * ('ID-XXX'), side tables sharing a sheet. Applies to derived entities too
   * (the single derived column is filterable).
   */
  where: z.array(WhereClauseSchema).optional(),
  /**
   * Derive this entity's rows from the DISTINCT values of a column in another
   * (real) sheet — e.g. a Sites entity from the pump sheet's `Site` column,
   * one twin per distinct site. `sheet` above is then a synthetic name that
   * must not collide with a real sheet; `twinId.from`/`displayName.from`/
   * property columns refer to the single derived column. This is how a flat
   * file yields a parent hierarchy on a blank project.
   */
  derivedFrom: z.object({ sheet: z.string(), column: z.string() }).optional(),
  /**
   * A literal column added to this entity's sheet — the "every row of this
   * group hangs off THAT parent" hack (`Root: underground-fleet`), so a
   * grouping level needs no hand-built synthetic sheet: `derivedFrom` mints
   * the rows, `constantColumn` gives them their parent FK. Applied AFTER
   * `derivedFrom` materialization, before `where`. Two entities on one sheet
   * declaring the same name with different values is a spec error.
   */
  constantColumn: z.object({ name: z.string().min(1), value: z.string() }).optional(),
  target: EntityTargetSchema,
  /** deterministic twin id = idempotency key (Locked #4) */
  twinId: z.object({
    from: z.string(),
    transform: z.enum(['slugify', 'none']).default('slugify'),
  }),
  displayName: z.object({ from: z.string() }).optional(),
  properties: z.array(PropertyMappingSchema).default([]),
  relationships: z.array(RelationshipMappingSchema).default([]),
  /** child sheets packed into one property per twin (see CollectMappingSchema) */
  collect: z.array(CollectMappingSchema).default([]),
  geo: z
    .object({
      latFrom: z.string(),
      lonFrom: z.string(),
      elevationFrom: z.string().optional(),
    })
    .optional(),
  /** P1 consumers — schema-present so AI proposals round-trip; transform emits them */
  telemetryLinks: z
    .array(
      z.object({
        streamNameFrom: columnOrConst,
        telemetryPath: z.string(),
        ...edgeMeta,
      }),
    )
    .default([]),
  visualAsset: z.object({ assetPathFrom: columnOrConst }).optional(),
});
export type EntityMapping = z.infer<typeof EntityMappingSchema>;

export const MappingSpecSchema = z.object({
  version: z.literal(1),
  /** SourceProfile minus samples — informational, not used by the transform */
  source: z.object({ kind: z.string(), name: z.string(), fingerprint: z.string() }).passthrough().optional(),
  /** computed columns, applied per sheet before any entity reads it */
  derivedColumns: z.array(DerivedColumnSchema).optional(),
  entities: z.array(EntityMappingSchema).min(1),
  options: z
    .object({
      /**
       * What happens to a twin that already exists. `MergeExisting`, the
       * default, writes the incoming values and keeps the twin's other
       * properties, its position and its outgoing relationships.
       * `UpdateExisting` (Replace) leaves the twin with only this import's
       * data: properties, position, location stream and outgoing relationships
       * the import does not carry are deleted, and so are its geometry, rig and
       * mesh-section bindings. Only the string-mode reducers accept
       * `MergeExisting` (a fourth typed enum variant would be a module schema
       * change), and it is NOT a valid *config* mode — send `SkipExisting`
       * there.
       */
      conflictMode: z
        .enum(['SkipExisting', 'UpdateExisting', 'MergeExisting', 'FailOnConflict'])
        .default('MergeExisting'),
      skipInvalidRows: z.boolean().default(true),
      /** ≤ ~2 MB per reducer call (8 MB arg ceiling with headroom) */
      chunkBytes: z.number().int().positive().max(6_000_000).default(2_000_000),
    })
    .prefault({}),
  warnings: z
    .array(
      z.object({
        code: z.string(),
        column: z.string().optional(),
        message: z.string(),
        /**
         * On a question (code 'ask') whether two sheets list the same ids: those two sheets. The mapping service
         * sets it; the Import Studio withdraws the question once its dry run finds no twin both sheets write.
         */
        sheets: z.array(z.string()).optional(),
      }),
    )
    .default([]),
});
export type MappingSpec = z.infer<typeof MappingSpecSchema>;
export type MappingSpecInput = z.input<typeof MappingSpecSchema>;

/** Map a DTDL primitive schema-type name to the coerce type the transform should apply. */
export function coerceTypeForPrimitive(dtdlType: string): CoerceType {
  switch (dtdlType) {
    case 'double':
      return 'double';
    case 'float':
      return 'float';
    case 'integer':
    case 'short':
    case 'byte':
    case 'unsignedInteger':
    case 'unsignedShort':
    case 'unsignedByte':
      return 'integer';
    case 'long':
    case 'unsignedLong':
      return 'long';
    case 'boolean':
      return 'boolean';
    case 'dateTime':
      return 'datetime';
    case 'date':
      return 'date';
    default:
      // decimal, duration, time, uuid, string, bytes — pass through as string
      return 'string';
  }
}
