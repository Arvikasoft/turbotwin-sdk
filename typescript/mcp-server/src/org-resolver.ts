/**
 * Module database names for the MCP's org/project. The names themselves come
 * from turbotwin-sdk's naming helpers; this file only owns the MCP's input
 * boundary (project display names the model passes get slugged here), and
 * which of a project's databases the MCP opens (deployedModuleNames).
 *
 * The org prefix is ALWAYS `OrgInfo.orgName` — the platform's `org_name`, which
 * is what the platform formats every per-org database from. Startup,
 * switch_org and switch_project all name from it, unchanged: never from
 * `stdb_database_name` and never re-slugged.
 */
import { deployedOptionalModules, orgModuleNames, projectIdOfDatabase, projectModuleNames, type SpacetimeConnections } from '@turbotwin/sdk';

export interface OrgInfo {
  orgId: string;
  orgName: string;
  projectName?: string;
}

/**
 * Every module database name for an org + project. `orgName` is
 * `OrgInfo.orgName`; `projectName` may be a display name.
 */
export function resolveModuleNames(orgName: string, projectName: string) {
  // Slugify the project — callers pass display names ("Fortnite Testing"), and
  // a raw space composes a nonexistent database name that every HTTP route 400s
  // on. Idempotent for already-valid names.
  return { ...orgModuleNames(orgName), ...projectModuleNames(orgName, toOrgDbName(projectName)) };
}

/**
 * The project's module databases as resolveModuleNames names them, for the ones
 * the project has: core, and telemetry, simulator and connector only when the
 * org's `module_deployment` lists them Active for the project (the rule of
 * Turbot's project resolver). A new project has core only. '' for a module the
 * project does not have: switchModules closes it, the last project's too. The
 * project is the one the org lists the core database under; without that row
 * (the org database not connected, say), core alone.
 */
export function deployedModuleNames(orgConnections: SpacetimeConnections, orgName: string, projectName: string) {
  const { core } = resolveModuleNames(orgName, projectName);
  const projectId = projectIdOfDatabase(orgConnections, core);
  const deployed = projectId ? deployedOptionalModules(orgConnections, projectId) : {};
  return { core, telemetry: deployed.telemetry ?? '', simulator: deployed.simulator ?? '', connector: deployed.connector ?? '' };
}

/**
 * Convert a display name to its database name slug.
 * Lowercase, non-alphanumeric replaced with hyphens, trimmed.
 */
export function toOrgDbName(orgName: string): string {
  return orgName
    .toLowerCase()
    .replace(/[^a-z0-9]+/g, '-')
    .replace(/^-|-$/g, '');
}
