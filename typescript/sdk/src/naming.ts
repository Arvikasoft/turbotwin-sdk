/**
 * Database names of the TurboTwin module topology — the one TS copy; the
 * server modules apply the same rules.
 *
 * | Pattern | Example |
 * |---------|---------|
 * | `{org}-org`, `{org}-mp`, `{org}-assets`, `{org}-agents` | Per-org shared |
 * | `{org}-{project}-core`, `-telemetry`, `-simulator`, `-connector` | Per-project |
 *
 * `org` is the platform's `org_name` (the org registry slug the platform itself
 * formats every per-org database from), not `stdb_database_name` and not a
 * display name. Nothing here slugs: a caller that takes a display name from a
 * user slugs it at its own input boundary.
 *
 * The keys are the `SpacetimeConnections` module keys.
 *
 * A project need not have all four databases: the org module's
 * `module_deployment` rows list the ones it has (deployedOptionalModules,
 * projectIdOfDatabase).
 */
import type { SpacetimeConnections } from './types.js';

/**
 * The org's shared databases. All four are org-scoped: `memory` (`{org}-agents`)
 * and `asset` move with an org switch and stay put across project switches.
 */
export function orgModuleNames(org: string) {
  return {
    org: `${org}-org`,
    multiplayer: `${org}-mp`,
    asset: `${org}-assets`,
    memory: `${org}-agents`,
  };
}

/** One project's databases. */
export function projectModuleNames(org: string, project: string) {
  return {
    core: `${org}-${project}-core`,
    telemetry: `${org}-${project}-telemetry`,
    simulator: `${org}-${project}-simulator`,
    connector: `${org}-${project}-connector`,
  };
}

/** The fields read here of an org module `module_deployment` row. */
type DeploymentLike = {
  projectId: { toString(): string };
  moduleType: { tag: string };
  status: { tag: string };
  databaseName: string;
};

/** The org module's `module_deployment` rows. The org connection is untyped (`org?: any`): the cast keeps the reads type-checked. */
function moduleDeployments(orgConnections: SpacetimeConnections): DeploymentLike[] {
  const rows = orgConnections.org?.db?.module_deployment?.iter?.();
  return rows ? (Array.from(rows) as DeploymentLike[]) : [];
}

/**
 * The project's Active telemetry, simulator and connector databases, from the
 * org module's `module_deployment` rows. A project has a Core database only
 * until an org admin deploys the others, and a connection to a database that
 * does not exist fails the whole connect and retries for as long as it is kept.
 *
 * Active rows only: a module is left out while its update runs and after one
 * that failed, though its database still answers, because no row field says
 * that the database exists.
 */
export function deployedOptionalModules(
  orgConnections: SpacetimeConnections,
  projectId: string,
): { telemetry?: string; simulator?: string; connector?: string } {
  const out: ReturnType<typeof deployedOptionalModules> = {};
  for (const row of moduleDeployments(orgConnections)) {
    if (row.projectId.toString() !== projectId || row.status.tag !== 'Active') continue;
    if (row.moduleType.tag === 'Telemetry') out.telemetry = row.databaseName;
    if (row.moduleType.tag === 'Simulator') out.simulator = row.databaseName;
    if (row.moduleType.tag === 'Connector') out.connector = row.databaseName;
  }
  return out;
}

/**
 * The id of the project whose `module_deployment` row names `databaseName`, in
 * any status, or null when no row does: the project of its core database, say,
 * for a caller that knows the project by name only.
 */
export function projectIdOfDatabase(orgConnections: SpacetimeConnections, databaseName: string): string | null {
  return (
    moduleDeployments(orgConnections)
      .find((row) => row.databaseName === databaseName)
      ?.projectId.toString() ?? null
  );
}

/** The project modules a project may lack: it has only its Core database until an org admin deploys the others. */
const OPTIONAL_PROJECT_MODULES: ReadonlySet<string> = new Set(['telemetry', 'simulator', 'connector']);

/**
 * What a tool answers when `module` has no connection. For a module a project
 * may lack (telemetry, simulator, connector) it names both causes, so a model
 * does not report an outage for a database that was never deployed.
 */
export function moduleNotConnected(module: string): string {
  if (!OPTIONAL_PROJECT_MODULES.has(module)) return `Module "${module}" is not connected`;
  return (
    `Module "${module}" is not connected: either this project has no ${module} database ` +
    '(a new project has only its Core database, and an org admin deploys the others when they are needed), ' +
    'or its connection is down.'
  );
}
