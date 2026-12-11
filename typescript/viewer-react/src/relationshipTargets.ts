/**
 * The model rules of the "Create relationship" wizard, shared by every surface
 * that runs it (graph, 3D viewer, map). Pure: no React, no SpacetimeDB, so
 * `relationshipTargets.test.mjs` can pin them.
 *
 * Inputs are the core module's `dtdl_relationship`, `dtdl_inheritance_chain`
 * and `digital_twin` rows, typed structurally so a host passes its generated
 * table handles as they are.
 */
import type { IterableTable } from './host';

/** A `dtdl_relationship` row, the fields the wizard reads. An empty
 *  `targetDtmi` means the relationship accepts any target. */
export interface RelationshipDef {
  name: string;
  parentDtmi: string;
  targetDtmi: string;
}

export interface InheritanceRow {
  childDtmi: string;
  ancestorDtmi: string;
}

export interface TwinRow {
  twinId: string;
  dtmi: string;
}

/** Relationships the source model can start: its own plus every ancestor's. */
export function relationshipsForModel<R extends RelationshipDef>(
  rels: IterableTable<R>,
  chain: IterableTable<InheritanceRow>,
  sourceDtmi: string,
): R[] {
  const models = new Set([sourceDtmi]);
  for (const c of chain.iter()) if (c.childDtmi === sourceDtmi) models.add(c.ancestorDtmi);
  const out: R[] = [];
  for (const r of rels.iter()) if (models.has(r.parentDtmi)) out.push(r);
  return out;
}

/** Twins `rel` may point at from `sourceTwinId`: every other twin whose model is
 *  `rel.targetDtmi` or inherits from it, or every other twin when it is empty. */
export function validTargets(
  twins: IterableTable<TwinRow>,
  chain: IterableTable<InheritanceRow>,
  sourceTwinId: string,
  rel: Pick<RelationshipDef, 'targetDtmi'>,
): Set<string> {
  const target = rel.targetDtmi;
  const models = new Set([target]);
  if (target) for (const c of chain.iter()) if (c.ancestorDtmi === target) models.add(c.childDtmi);
  const out = new Set<string>();
  for (const t of twins.iter()) {
    if (t.twinId !== sourceTwinId && (!target || models.has(t.dtmi))) out.add(t.twinId);
  }
  return out;
}

/** The wizard's two option lists, each narrowed by the other's pick, so the
 *  relationship and the target can be chosen in either order. `relationships`:
 *  the source model's relationships, only those accepting the picked target's
 *  model. `targets`: the picked relationship's valid targets, or with none
 *  picked every twin some relationship accepts. */
export function relWizardOptions<R extends RelationshipDef>(
  rels: IterableTable<R>,
  chain: IterableTable<InheritanceRow>,
  twins: IterableTable<TwinRow>,
  mode: {
    sourceTwinId: string;
    sourceDtmi: string;
    selectedRelationship: Pick<RelationshipDef, 'targetDtmi'> | null;
    targetTwinId: string | null;
  },
): { relationships: R[]; targets: Set<string> } {
  const all = relationshipsForModel(rels, chain, mode.sourceDtmi);
  const targets = new Set<string>();
  for (const r of mode.selectedRelationship ? [mode.selectedRelationship] : all)
    for (const id of validTargets(twins, chain, mode.sourceTwinId, r)) targets.add(id);
  if (!mode.targetTwinId) return { relationships: all, targets };
  let dtmi = '';
  for (const t of twins.iter()) if (t.twinId === mode.targetTwinId) dtmi = t.dtmi;
  const models = new Set([dtmi]);
  for (const c of chain.iter()) if (c.childDtmi === dtmi) models.add(c.ancestorDtmi);
  return { relationships: all.filter((r) => !r.targetDtmi || models.has(r.targetDtmi)), targets };
}

/** What a twin click in a view does while a wizard runs: `pick` a valid target,
 *  `ignore` anything else, or null when no wizard runs (the view selects as
 *  usual). The same rule whether the page runs its own wizard or the host's
 *  (`ViewerPage` `relationshipWizard`), except that with `hostRuns` the source
 *  is always ignored: the scene re-selects it on every step, and its `selected`
 *  echo must not become a host selection. */
export function wizardClick(
  mode: { sourceTwinId: string } | null,
  valid: ReadonlySet<string>,
  twinId: string,
  hostRuns = false,
): 'pick' | 'ignore' | null {
  if (!mode) return null;
  if (hostRuns && mode.sourceTwinId === twinId) return 'ignore';
  return valid.has(twinId) ? 'pick' : 'ignore';
}
