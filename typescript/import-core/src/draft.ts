/**
 * Deterministic DTDL interface drafting for greenfield imports: on a blank
 * project (or an unmatched sheet) the canvas/agent can generate a model from
 * the profiled columns — no AI required. Locked #8 still applies: drafts
 * render as an explicit "will create model" card the human accepts.
 */
import type { ColumnProfile, InferredType } from './spec';
import type { ModelInfo } from './transform';

/** DTDL content names must match [A-Za-z][A-Za-z0-9_]* (≤64 chars). */
export function propertyNameForColumn(column: string): string {
  let name = column
    .trim()
    .replace(/[^A-Za-z0-9_]+/g, '_')
    .replace(/_{2,}/g, '_')
    .replace(/^_+|_+$/g, '');
  if (!/^[A-Za-z]/.test(name)) name = `p_${name}`;
  return name.slice(0, 64) || 'property';
}

export function dtdlSchemaForInferredType(t: InferredType): string {
  switch (t) {
    case 'number':
    case 'latlon':
      return 'double';
    case 'boolean':
      return 'boolean';
    case 'datetime':
      return 'dateTime';
    default:
      return 'string'; // enum values vary per export — model as string
  }
}

function pascalCase(s: string): string {
  const p = s
    .split(/[^A-Za-z0-9]+/)
    .filter(Boolean)
    .map((w) => w.charAt(0).toUpperCase() + w.slice(1))
    .join('');
  return /^[A-Za-z]/.test(p) ? p : `Model${p}`;
}

export interface DraftModelOptions {
  sheetName: string;
  columns: ColumnProfile[];
  /** default `dtmi:import:<PascalCase(sheetName)>;1` */
  dtmi?: string;
  /** columns to leave out (e.g. lat/lon that map to geo, the id column) */
  excludeColumns?: string[];
}

/**
 * Draft a DTDL v3 interface from profiled columns. Always includes a
 * `displayName` string property and a `contains` relationship so the draft
 * can act as a hierarchy parent without editing.
 */
export function draftModelFromSheet(opts: DraftModelOptions): Record<string, unknown> {
  const dtmi = opts.dtmi ?? `dtmi:import:${pascalCase(opts.sheetName)};1`;
  const exclude = new Set(opts.excludeColumns ?? []);
  const seen = new Set<string>(['displayName']);
  const contents: Record<string, unknown>[] = [{ '@type': 'Property', name: 'displayName', schema: 'string' }];
  for (const col of opts.columns) {
    if (exclude.has(col.name)) continue;
    const name = propertyNameForColumn(col.name);
    if (seen.has(name)) continue; // sanitization collisions — first column wins
    seen.add(name);
    contents.push({ '@type': 'Property', name, schema: dtdlSchemaForInferredType(col.inferredType) });
  }
  contents.push({ '@type': 'Relationship', name: 'contains' });
  return {
    '@id': dtmi,
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;3',
    displayName: pascalCase(opts.sheetName),
    contents,
  };
}

interface ModelTable<Row> {
  iter(): Iterable<Row>;
}

/** The subscribed core tables a project's models are read from (a core connection's `db`). */
export interface ModelTables {
  dtdl_interface: ModelTable<{ dtmi: string }>;
  dtdl_property: ModelTable<{
    name: string;
    parentDtmi: string;
    parentRelationshipId?: unknown;
    schema: { tag: string; value?: unknown };
  }>;
  dtdl_relationship: ModelTable<{ id: unknown; name: string; parentDtmi: string; targetDtmi?: string }>;
  dtdl_inheritance_chain: ModelTable<{ childDtmi: string; ancestorDtmi: string }>;
  dtdl_telemetry: ModelTable<{ name: string; parentDtmi: string }>;
  dtdl_component: ModelTable<{ name: string; parentDtmi: string }>;
}

const lcFirst = (s: string) => s.charAt(0).toLowerCase() + s.slice(1);

/** A project's live models as the validator reads them: each one with what it inherits. */
export function modelInfosFromTables(db: ModelTables): ModelInfo[] {
  const props = [...db.dtdl_property.iter()];
  const rels = [...db.dtdl_relationship.iter()];
  const chain = [...db.dtdl_inheritance_chain.iter()];
  const telemetryAndComponents = [...db.dtdl_telemetry.iter(), ...db.dtdl_component.iter()];
  const relNames = new Map(rels.map((r) => [r.id, r.name]));
  return [...db.dtdl_interface.iter()].map((i) => {
    // include inherited content: self + every ancestor on the chain
    const ancestors = chain
      .filter((c) => c.childDtmi === i.dtmi && c.ancestorDtmi !== i.dtmi)
      .map((c) => c.ancestorDtmi);
    const lineage = new Set([i.dtmi, ...ancestors]);
    return {
      dtmi: i.dtmi,
      properties: props
        .filter((p) => lineage.has(p.parentDtmi) && p.parentRelationshipId == null)
        .map((p) => ({
          name: p.name,
          type: lcFirst(p.schema.tag === 'Primitive' ? (p.schema.value as { tag: string }).tag : p.schema.tag),
        })),
      relationships: rels
        .filter((r) => lineage.has(r.parentDtmi))
        .map((r) => ({ name: r.name, targetDtmi: r.targetDtmi })),
      // the chain as the core reads it: a name an ancestor defines survives a re-sent model
      extends: ancestors,
      otherContent: [
        ...telemetryAndComponents.filter((c) => c.parentDtmi === i.dtmi).map((c) => c.name),
        ...props
          .filter((p) => p.parentRelationshipId != null && p.parentDtmi === i.dtmi)
          .map((p) => `${relNames.get(p.parentRelationshipId)}.${p.name}`),
      ],
    };
  });
}

/** Read a proposeNew draft back into the ModelInfo shape the canvas/validator uses. */
export function modelInfoFromDraft(draft: Record<string, unknown>): ModelInfo | null {
  const dtmi = draft['@id'];
  if (typeof dtmi !== 'string' || !dtmi) return null;
  const contents = Array.isArray(draft.contents) ? (draft.contents as Record<string, unknown>[]) : [];
  const properties: ModelInfo['properties'] = [];
  const relationships: ModelInfo['relationships'] = [];
  for (const c of contents) {
    if (!c || typeof c !== 'object' || typeof c.name !== 'string') continue;
    const type = Array.isArray(c['@type']) ? c['@type'][0] : c['@type'];
    if (type === 'Property') {
      properties.push({ name: c.name, type: typeof c.schema === 'string' ? c.schema : undefined });
    } else if (type === 'Relationship') {
      relationships.push({ name: c.name, targetDtmi: typeof c.target === 'string' ? c.target : undefined });
    }
  }
  // `extends` is a dtmi or an array of them — carried so validation knows an
  // inherited property is not a missing one (transform.modelDefines).
  const ext = draft.extends;
  const extendsList = (Array.isArray(ext) ? ext : [ext]).filter(
    (e): e is string => typeof e === 'string' && e.length > 0,
  );
  return {
    dtmi,
    properties,
    relationships,
    ...(extendsList.length > 0 ? { extends: extendsList } : {}),
  };
}
