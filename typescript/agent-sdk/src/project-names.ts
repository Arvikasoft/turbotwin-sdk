/**
 * Project id and name lookups with no agent-context dependency, so base-agent
 * can use them without importing project-resolver (which imports base-agent).
 */
import type { SpacetimeConnections } from '@turbotwin/sdk';

/** Extract the numeric project id from a webclient route (`/project/<id>/...`). */
export function projectIdFromRoute(route: string | null | undefined): string | null {
  if (!route) return null;
  const m = /\/project\/([^/?#]+)/.exec(route);
  return m ? m[1] : null;
}

/** Default id→projectName: `service_projects` (registered-service callers —
 *  the org-scoped built-in Turbot has no ProjectUser rows so `my_projects` is
 *  empty for it), falling back to `my_projects` (per-project agents). */
export function projectNameFromOrg(orgConnections: SpacetimeConnections, projectId: string): string | null {
  const org = orgConnections.org;
  if (!org?.db) return null;
  // The org module's VIEW rows come back as `unknown` from the generated bindings
  // (unlike multiplayer/memory views, which are fully typed), so a cast is genuinely
  // needed here. Cast to the narrow shape actually read — NOT to `any`, so the two
  // field accesses below stay type-checked.
  type ProjectLike = { id?: { toString?(): string }; projectName?: string };
  const row = (
    [...Array.from(org.db.service_projects.iter()), ...Array.from(org.db.my_projects.iter())] as ProjectLike[]
  ).find((p) => p.id?.toString?.() === projectId);
  return row?.projectName ?? null;
}
