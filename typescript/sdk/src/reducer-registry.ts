/**
 * Reducer Registry - Searchable index of all Spacetime reducers
 *
 * Pure TypeScript class with no LangGraph dependencies.
 * Consumers wrap this in their own tool framework.
 */

import { Identity, Timestamp, TimeDuration } from 'spacetimedb';
import type { SpacetimeConnections } from './types.js';
import { moduleNotConnected } from './naming.js';

// The generated bindings are the source of truth for WHICH reducers exist and
// their typed params. The hand-curated reducer-docs JSON below is an
// optional overlay for summaries / param descriptions only — it lagged the
// bindings by ~40% (100 of 116 telemetry reducers were unreachable).
import { reducers as coreReducers } from './generated/core/index.js';
import { reducers as telemetryReducers } from './generated/telemetry/index.js';
import { reducers as memoryReducers } from './generated/memory/index.js';
import { reducers as multiplayerReducers } from './generated/multiplayer/index.js';
import { reducers as simulatorReducers } from './generated/simulator/index.js';
import { reducers as launcherReducers } from './generated/launcher/index.js';
import { reducers as connectorReducers } from './generated/connector/index.js';
import { reducers as orgReducers } from './generated/org/index.js';
import { reducers as bugReportReducers } from './generated/bugReport/index.js';
import { reducers as assetReducers } from './generated/asset/index.js';

// Import all reducer docs (stored in src/reducer-docs/)
import coreDocsData from './reducer-docs/reducerDocs.json' with { type: 'json' };
import telemetryDocsData from './reducer-docs/telemetryReducerDocs.json' with { type: 'json' };
import memoryDocsData from './reducer-docs/memoryReducerDocs.json' with { type: 'json' };
import multiplayerDocsData from './reducer-docs/multiplayerReducerDocs.json' with { type: 'json' };
import simulatorDocsData from './reducer-docs/simulatorReducerDocs.json' with { type: 'json' };
import launcherDocsData from './reducer-docs/launcherReducerDocs.json' with { type: 'json' };
import connectorDocsData from './reducer-docs/connectorReducerDocs.json' with { type: 'json' };
import orgDocsData from './reducer-docs/orgReducerDocs.json' with { type: 'json' };
import bugReportDocsData from './reducer-docs/bugReportReducerDocs.json' with { type: 'json' };
import assetDocsData from './reducer-docs/assetReducerDocs.json' with { type: 'json' };

interface ReducerDoc {
  summary: string;
  params: Record<string, { type: string; description: string } | string>;
  remarks?: string;
}

export interface ReducerEntry {
  name: string;
  module: string;
  summary: string;
  params: string[];
  paramDetails: Record<string, { type: string; description: string }>;
}

/** Runtime shape of one entry in a generated module's `reducers` accessor map. */
interface GeneratedReducerDef {
  name: string;
  accessorName: string;
  paramsType: { elements: ReadonlyArray<{ name: string; algebraicType: unknown }> };
}
type GeneratedReducers = Record<string, GeneratedReducerDef>;

/**
 * Human-readable type string for a bindings AlgebraicType, in the vocabulary
 * `coerceParamValue` understands (Identity, u64, Timestamp, Option<…>, Vec<…>).
 */
function algebraicTypeName(t: any): string {
  switch (t?.tag) {
    case 'Product': {
      const els = t.value?.elements ?? [];
      if (els.length === 1) {
        switch (els[0].name) {
          case '__identity__':
            return 'Identity';
          case '__connection_id__':
            return 'ConnectionId';
          case '__timestamp_micros_since_unix_epoch__':
            return 'Timestamp';
          case '__time_duration_micros__':
            return 'TimeDuration';
        }
      }
      return `{ ${els.map((e: any) => `${e.name}: ${algebraicTypeName(e.algebraicType)}`).join(', ')} }`;
    }
    case 'Sum': {
      const vs = t.value?.variants ?? [];
      if (vs.length === 2 && vs[0].name === 'some' && vs[1].name === 'none') {
        return `Option<${algebraicTypeName(vs[0].algebraicType)}>`;
      }
      return `enum(${vs.map((v: any) => v.name).join(' | ')})`;
    }
    case 'Array':
      return `Vec<${algebraicTypeName(t.value)}>`;
    case 'String':
      return 'String';
    case 'Bool':
      return 'bool';
    case undefined:
      return 'unknown';
    default:
      return String(t.tag).toLowerCase(); // u8 … u256, i8 … i256, f32, f64
  }
}

/**
 * Default set of destructive reducers that should be blocked.
 * Consumers can override this via constructor options.
 */
export const DEFAULT_BLOCKED_REDUCERS = new Set([
  'ClearAllData',
  'ClearAllTwinData',
  'DeleteModel',
  'DeleteModelCascade',
  'DeleteModelVersion',
  'DeleteTwin',
  'DeleteTwinProperty',
  'DeleteRelationship',
  'DeleteRelationshipByTwins',
  'DeleteAllRelationshipsForTwin',
  'DeleteSystemConfig',
  'DeleteTurbotwinMetadata',
  'DeleteTwinTelemetryLink',
  'DeleteStreamByStreamName',
  'DeleteAnnotation',
  'RemoveAdminUser',
  'ForceDeleteDeployment',
  'DeleteDeployment',
  // DeleteProject is not listed: it is a procedure now, and the registry dispatches reducers only.
  'SuspendProject',
  'RemoveUserFromProject',
  'RevokeServiceToken',
  'PurgeOldLogs',
  'AssignAdminRole',
  'AssignProjectAdmin',
  'BootstrapFirstOrgAdmin',
  'AddPreapprovedEmail',
  'UpdateProjectUserRole',
  'SetWorkosConfig',
  'GetWorkosConfigInfo',
  'SetServiceToken',
  'UpdateServiceSecrets',
  'ProvisionNewServiceToken',
  'ProvisionSimulatorToken',
  'RotateServiceToken',
  'ReprovisionServiceToken',
  'DeployProject',
  'DeployProjectWithOptions',
  'ConfigureRoleSyncTimer',
  'StartRoleSyncTimer',
  'StopRoleSyncTimer',
  'StartDeploymentHealthTimer',
  'StopDeploymentHealthTimer',
  'StartContainerStatusPoll',
  'StopContainerStatusPoll',
  'ReportDeploymentStatus',
  'ReportModulePublishResult',
  'ReportServiceLogs',
  'NotifyUpdatesAvailable',
  'NotifyUpdatesCompleted',
  'ApproveModuleUpdatesClear',
  'ResyncProjectRoles',
  'UpdateUsername',
  'SelfRegister',
  'AssignUserToProject',
  'BulkAssignUsersToProject',
  'RemovePreapprovedEmail',
  'RegisterService',
  'DeregisterService',
  // Lets an agent get people's sign-ins: an admin's own click, never an agent
  // running with that admin's rights.
  'SetServiceActsForUsers',
  'ServiceHeartbeat',
  'SetAgentDbConfig',
  'RequestServiceDeployment',
  'StartDeployment',
  'StopDeployment',
  'RestartDeployment',
  'RedeployDeployment',
  'ApproveModuleUpdates',
  'RegisterImage',
  'UpdateImage',
  'DeleteImage',
  'ArchiveProject',
  'ReactivateProject',

  'Init',
  'Update',
  'ModuleUpdate',
  // One-shot post-restore normaliser: re-runs backfills and
  // rebuilds derived tables. Operator-only, like Init/Update.
  'PostRestoreNormalize',
  'BootstrapPlatformAdmin',
  'RegisterAdminService',
  'TransferAdminService',
  'SetModuleUserRole',
  'RemoveModuleUser',
  'SetProjectTenantConfig',
  'RegisterOrgAdminService',
  'SetOrgModuleUserRole',
  'RemoveOrgModuleUser',
  'SetWorkosOrgId',
  'TransferWorkosOrgId',
  'RegisterServiceIdentity',
  'RemoveServiceIdentity',
  'SetAssetScopeGrant',
  'RemoveAssetScopeGrant',
  'DropAssetScope',
  'DropProjectScope',
  'ClaimProjectScope',
  'AssignUserRole',
  'AddAdmin',

  'SyncOrgModuleState',
  'NotifyRollbackCompleted',
  'MarkImageUpdated',
  'SetServiceImageDigest',
  'ImportMovedProject',
  'RemoveMovedProject',
  'SetOrgUpdatePolicy',
  'SetOrgProjectUpdatePolicy',
  'ApproveModuleUpdate',
  'ApproveModuleUpdateClear',
  'RequestModuleRefresh',
  'ApplySingleSkippedUpdate',
  'RollbackProjectModule',
  'UpdateProjectModules',
  'SetProjectAutoUpdate',
  'SetProjectUpdatePolicy',
  // A lower retention deletes history that cannot be brought back. The clear
  // (`clear_database_history`) is a procedure, which the registry never dispatches.
  'SetProjectRetention',
  'SetOrgRetention',
  'CheckDeploymentStatus',
  'SetDeploymentPolicy',
  'SetDeploymentConfig',
  'RegisterServerModule',
  'BootstrapServerModule',
  'RevokeServerModule',
  'ForceDeleteServerModule',
  'SetServerModuleMembershipSubscription',
  'DeleteService',
  'ProvisionBuiltinAgent',

  'PurgeAgentPresences',
  'AssociateTwin',
  'DisassociateTwin',
  'DebugEmitChatAudio',
  'GrantUserToken',

  'SyncDeploymentConfig',
  'SetModuleConfig',

  'BackfillCanonicalHierarchy',
  'BackfillRenditions',

  'CompleteAssetIngestion',
  'SetIngestionJobDuration',
  'ReportIngestionProgress',
  'CompleteRender',

  'StartAlertEvaluator',
  'StopAlertEvaluator',
  'StartAlertHistoryGc',
  'StartAlertWebhookDelivery',
  'StopAlertWebhookDelivery',
  'StartChannelEngine',
  'StopChannelEngine',
  'StartRestPollLogGc',
  'ScheduleNextHandoffGc',

  // Agent memory files: only the agent's `memory` tool and the MCP's
  // `agent_memory` write them, with the scope derived from the asker. A
  // model-supplied scope here would bypass that.
  'WriteMemoryFile',
  'DeleteMemoryFile',
  'EraseUserMemory',

  'ClearAllTwinAssetLinks',
  'ClearAllModelAssetLinks',
  'ClearControlPoints',
  'PruneEditJournal',
  'DeleteApp',

  'SetAssetDispatchConfig',
  'SetAssetStorageConfig',
  'SetInfraBrokerConfig',
  'SetReportUsageConfig',
  'SetMpDispatchConfig',
  'ConfigureTelemetryConnection',
  'SetTelemetryDatabase',
  'RefreshAuthToken',
  'SetRestCredentials',
  'DeleteRestCredentials',
  'AddCorsOrigin',
  'RemoveCorsOrigin',

  'SetLlmModelWeight',
  'SetAiBudgetConfig',
  'EnsureAiBudgetConfig',
  'RecordAgentLlmUsage',
  'RecordAgentLlmUsageV2',
  'RecordAgentLlmUsageV3',
  'SetSelfServeEnabled',
  'CreateShareLink',
  'InviteProjectUserByEmail',

  // The bugReport module's (the npm build drops these lines: vite.config.ts).
  'BackfillIssueNumbersFromUrls', // bugReport
  'ReconcileBugReport', // bugReport
  'SetRepoVisibilityAllOrgs', // bugReport
  'SetBugReportRepoShared', // bugReport
  'SetGithubAppConfig', // bugReport
  'SetBugReportBrokerConfig', // bugReport
  'SetDefaultGithubConfig', // bugReport
  'SetDefaultInstallation', // bugReport
  'SetOrgInstallation', // bugReport
  'SetWebclientBaseUrl', // bugReport
  'ClearWebclientBaseUrl', // bugReport
  'SetGithubAppInstallUrl', // bugReport
  'ClearGithubAppInstallUrl', // bugReport
]);

/** The bulk writers Import Studio covers (twins, relationships, models, run
 *  undo): their refusal sends the user there. */
const IMPORT_STUDIO_BULK_REDUCERS = [
  'ImportDtdlGraphFromJson',
  'ImportDtdlGraphFromJsonWithStringModes',
  'AddTwins',
  'AddTwinsComplete',
  'AddTwinsFromJson',
  'AddTwinsWithMetadata',
  'AddRelationships',
  'AddRelationshipsFromJson',
  'UndoImportRun',
  'AddModels',
  'AddModelsFromJson',
];

/**
 * Bulk writers an AGENT must not run in one call:
 * bulk twin/graph work goes through Import Studio, where a human reviews the
 * dry-run and clicks apply. Agent registries add this to their blocked set;
 * `DEFAULT_BLOCKED_REDUCERS` (and so the MCP server) stays without it, because
 * the Claude plugin skills call `AddTwinsFromJson` / `ImportDtdlGraphFromJson*`
 * on purpose.
 */
export const AGENT_BLOCKED_BULK_REDUCERS = new Set([
  ...IMPORT_STUDIO_BULK_REDUCERS,
  'ImportControlPoints',

  // Temporal restores rewrite a whole table: rows missing from `rows` are deleted.
  'RestoreComplexProperty',
  'RestoreDigitalTwin',
  'RestoreDtdlComponent',
  'RestoreDtdlExtends',
  'RestoreDtdlInterface',
  'RestoreDtdlProperty',
  'RestoreDtdlRelationship',
  'RestoreDtdlTelemetry',
  'RestorePrimitivePropertyBool',
  'RestorePrimitivePropertyByte',
  'RestorePrimitivePropertyBytes',
  'RestorePrimitivePropertyDate',
  'RestorePrimitivePropertyDateTime',
  'RestorePrimitivePropertyDecimal',
  'RestorePrimitivePropertyDouble',
  'RestorePrimitivePropertyDuration',
  'RestorePrimitivePropertyFloat',
  'RestorePrimitivePropertyInteger',
  'RestorePrimitivePropertyLong',
  'RestorePrimitivePropertyShort',
  'RestorePrimitivePropertyString',
  'RestorePrimitivePropertyTime',
  'RestorePrimitivePropertyUnsignedByte',
  'RestorePrimitivePropertyUnsignedInteger',
  'RestorePrimitivePropertyUnsignedLong',
  'RestorePrimitivePropertyUnsignedShort',
  'RestorePrimitivePropertyUuid',
  'RestoreTurbotwinMetadata',
  'RestoreTwinComponent',
  'RestoreTwinDofLink',
  'RestoreTwinPosition',
  'RestoreTwinProperty',
  'RestoreTwinRelationshipInstance',
  'RestoreTwinTelemetryLink',
]);

/**
 * Normalize a reducer name for comparison: models freely mix "DeleteAnnotation",
 * "delete_annotation", and "deleteAnnotation" for the same reducer.
 */
function normReducerName(s: string): string {
  return s.toLowerCase().replace(/_/g, '');
}

/** `create_alert_rule` → `CreateAlertRule` (the docs' / blocked-list key shape). */
function toPascalCase(snake: string): string {
  return snake
    .split('_')
    .map((w) => w.charAt(0).toUpperCase() + w.slice(1))
    .join('');
}

/**
 * Coerce an LLM-provided JSON value to the typed JS value the SDK expects
 * for a reducer parameter's bindings AlgebraicType. Bridges the JSON→typed-JS
 * boundary:
 * - Identity         ← hex string ("0xabc…" or "abc…") or bigint
 * - i64/u64/i128/u128/i256/u256 ← number or decimal string → bigint
 * - Timestamp        ← ISO date string or epoch micros (number/bigint)
 * - TimeDuration     ← millis (number/string) or micros (bigint)
 * - enum             ← bare variant name ("Static" → { tag: "Static" }) or
 *                      { tag, value } with the payload coerced
 *
 * Recurses through Option<T> (null/undefined pass through), Vec<T> (per item)
 * and struct fields. Unknown types and already-correct values pass through
 * untouched; an unknown enum variant throws, naming the valid ones, and so
 * does a struct value that is not an object or lacks a list or struct field.
 *
 * Why: writeU128/writeU256 and setBigUint64 in BinaryWriter throw cryptic
 * TypeErrors deep in BSATN when given the wrong type, and a bare variant name
 * fails as "Could not serialize sum type; unknown tag undefined". Coercing at
 * the call_reducer entry point turns LLM JSON into what the SDK contract
 * demands, and surfaces invalid input as a clear error instead of a crash four
 * layers in.
 */
function coerceParamValue(value: unknown, t: any): unknown {
  if (value === null || value === undefined) return value;

  if (t?.tag === 'Array') {
    return Array.isArray(value) ? value.map((v) => coerceParamValue(v, t.value)) : value;
  }

  if (t?.tag === 'Sum') {
    const vs: Array<{ name: string; algebraicType: any }> = t.value.variants;
    if (vs.length === 2 && vs[0].name === 'some' && vs[1].name === 'none') {
      return coerceParamValue(value, vs[0].algebraicType);
    }
    const names = vs.map((v) => v.name).join(' | ');
    const tag = typeof value === 'string' ? value : (value as { tag?: unknown }).tag;
    if (typeof tag !== 'string') {
      throw new Error(`expected a variant name (${names}) or { tag, value }, got ${JSON.stringify(value)}`);
    }
    const variant = vs.find((v) => v.name === tag) ?? vs.find((v) => normReducerName(v.name) === normReducerName(tag));
    if (!variant) throw new Error(`unknown variant "${tag}", expected one of ${names}`);
    const at = variant.algebraicType;
    if (at?.tag === 'Product' && at.value.elements.length === 0) return { tag: variant.name };
    // { tag: "Ewma" } with no value would serialize undefined (NaN for an f64).
    if (typeof value === 'string' || (value as { value?: unknown }).value === undefined) {
      throw new Error(`variant "${variant.name}" carries a value: pass { "tag": "${variant.name}", "value": … }`);
    }
    return { tag: variant.name, value: coerceParamValue((value as { value?: unknown }).value, at) };
  }

  const type = algebraicTypeName(t);
  if (t?.tag === 'Product' && type.startsWith('{')) {
    // A struct (not Identity / Timestamp / …): coerce each field, matching keys
    // case- and underscore-insensitively and emitting the binding's field name.
    if (typeof value !== 'object' || Array.isArray(value)) {
      throw new Error(`expected an object ${type}, got ${Array.isArray(value) ? 'an array' : `a ${typeof value}`}`);
    }
    const fieldByNorm = new Map<string, { name: string; algebraicType: any }>(
      t.value.elements.map((e: { name: string }) => [normReducerName(e.name), e]),
    );
    const out: Record<string, unknown> = {};
    for (const [k, v] of Object.entries(value)) {
      const field = fieldByNorm.get(normReducerName(k));
      out[field?.name ?? k] = field ? coerceParamValue(v, field.algebraicType) : v;
    }
    // A missing list or struct field fails deep in the BSATN writer as
    // "Cannot read properties of undefined": name the field here.
    for (const e of t.value.elements as Array<{ name: string; algebraicType: any }>) {
      if (out[e.name] === undefined && ['Array', 'Product'].includes(e.algebraicType?.tag)) {
        throw new Error(`missing field "${e.name}", expected an object ${type}`);
      }
    }
    return out;
  }

  switch (type) {
    case 'Identity':
      if (value instanceof Identity) return value;
      if (typeof value === 'string') return Identity.fromString(value);
      if (typeof value === 'bigint') return new Identity(value);
      return value;

    case 'i64':
    case 'u64':
    case 'i128':
    case 'u128':
    case 'i256':
    case 'u256':
      if (typeof value === 'bigint') return value;
      if (typeof value === 'number' || typeof value === 'string') {
        try {
          return BigInt(value);
        } catch {
          return value;
        }
      }
      return value;

    case 'Timestamp':
      if (value instanceof Timestamp) return value;
      if (typeof value === 'string') {
        const ms = Date.parse(value);
        if (!Number.isNaN(ms)) return Timestamp.fromDate(new Date(ms));
        return value;
      }
      if (typeof value === 'bigint') return new Timestamp(value);
      if (typeof value === 'number') return new Timestamp(BigInt(value));
      return value;

    case 'TimeDuration':
      if (value instanceof TimeDuration) return value;
      if (typeof value === 'bigint') return new TimeDuration(value);
      if (typeof value === 'number') return TimeDuration.fromMillis(value);
      if (typeof value === 'string') {
        const n = Number(value);
        if (Number.isFinite(n)) return TimeDuration.fromMillis(n);
        return value;
      }
      return value;

    default:
      return value;
  }
}

export interface ReducerRegistryOptions {
  blockedReducers?: Set<string>;
}

/**
 * Searchable registry of all Spacetime reducers.
 * Pure logic - no framework dependencies.
 */
export class ReducerRegistry {
  private registry: ReducerEntry[] = [];
  /** Bindings def per indexed entry: its accessor (`conn.reducers[<this>]`)
   *  and the param AlgebraicTypes `call` coerces from. */
  private defOf = new Map<ReducerEntry, GeneratedReducerDef>();
  private blockedReducers: Set<string>;
  /** `blockedReducers` normalized once, for the load-time filter and `call`. */
  private blockedNorm: Set<string>;

  constructor(options?: ReducerRegistryOptions) {
    this.blockedReducers = options?.blockedReducers ?? DEFAULT_BLOCKED_REDUCERS;
    this.blockedNorm = new Set([...this.blockedReducers].map(normReducerName));
    this.loadDocs();
  }

  private loadDocs(): void {
    this.addModuleReducers('core', coreReducers as GeneratedReducers, coreDocsData as any);
    this.addModuleReducers('telemetry', telemetryReducers as GeneratedReducers, telemetryDocsData as any);
    this.addModuleReducers('memory', memoryReducers as GeneratedReducers, memoryDocsData as any);
    this.addModuleReducers('multiplayer', multiplayerReducers as GeneratedReducers, multiplayerDocsData as any);
    this.addModuleReducers('simulator', simulatorReducers as GeneratedReducers, simulatorDocsData as any);
    this.addModuleReducers('launcher', launcherReducers as GeneratedReducers, launcherDocsData as any);
    this.addModuleReducers('connector', connectorReducers as GeneratedReducers, connectorDocsData as any);
    this.addModuleReducers('org', orgReducers as GeneratedReducers, orgDocsData as any);
    this.addModuleReducers('bugReport', bugReportReducers as GeneratedReducers, bugReportDocsData as any);
    this.addModuleReducers('asset', assetReducers as GeneratedReducers, assetDocsData as any);
  }

  /**
   * Index every reducer the generated bindings know about; decorate with the
   * docs entry (summary + param descriptions) when one exists. Param names and
   * types come from the bindings — they are what the reducer actually accepts.
   */
  private addModuleReducers(
    moduleName: string,
    generated: GeneratedReducers,
    docs: { reducers: Record<string, ReducerDoc> },
  ): void {
    const docByNorm = new Map(Object.entries(docs.reducers).map(([n, d]) => [normReducerName(n), d]));

    for (const def of Object.values(generated)) {
      const name = toPascalCase(def.name);
      // Blocked reducers are never callable, so never index (or serve) their
      // docs. A consumer that carves one back out of `blockedReducers` gets its
      // entry back, since the set is fixed before `loadDocs` runs.
      if (this.blockedNorm.has(normReducerName(name))) continue;

      const doc = docByNorm.get(normReducerName(name));
      const docParamByNorm = new Map(Object.entries(doc?.params ?? {}).map(([k, v]) => [normReducerName(k), v]));

      const paramDetails: Record<string, { type: string; description: string }> = {};
      const params: string[] = [];
      for (const el of def.paramsType.elements) {
        params.push(el.name);
        const pInfo = docParamByNorm.get(normReducerName(el.name));
        const derived = algebraicTypeName(el.algebraicType);
        paramDetails[el.name] = {
          // A docs type name hides what the model needs to build the value: the
          // variant list of an enum ("CascadeDirection") and the fields of a
          // struct ("LocalizableString"). Such a type stays derived.
          type: (!/enum\(|\{/.test(derived) && typeof pInfo === 'object' && pInfo.type) || derived,
          description: typeof pInfo === 'object' ? pInfo.description || '' : pInfo ? String(pInfo) : '',
        };
      }

      const entry: ReducerEntry = { name, module: moduleName, summary: doc?.summary || '', params, paramDetails };
      this.registry.push(entry);
      this.defOf.set(entry, def);
    }
  }

  /** Total number of registered reducers */
  get count(): number {
    return this.registry.length;
  }

  /**
   * Search reducers by keyword in name or description
   */
  search(query: string, module?: string, limit = 10): ReducerEntry[] {
    const queryLower = query.toLowerCase();
    const words = queryLower.split(/\s+/);

    let results = this.registry.filter((r) => {
      if (module && r.module !== module) return false;
      const text = `${r.name} ${r.summary}`.toLowerCase();
      return words.every((w) => text.includes(w));
    });

    // Sort by relevance (name match > summary match)
    results.sort((a, b) => {
      const aNameMatch = a.name.toLowerCase().includes(queryLower) ? 1 : 0;
      const bNameMatch = b.name.toLowerCase().includes(queryLower) ? 1 : 0;
      return bNameMatch - aNameMatch;
    });

    return results.slice(0, limit);
  }

  /**
   * Get full details for a specific reducer
   */
  getDetails(name: string): ReducerEntry | null {
    const wanted = normReducerName(name);
    return this.registry.find((r) => r.name === name || normReducerName(r.name) === wanted) || null;
  }

  /**
   * List all reducers in a module, grouped by category
   */
  listByModule(module: string): { totalReducers: number; categories: Record<string, string[]> } {
    const reducers = this.registry.filter((r) => r.module === module);

    const categories: Record<string, string[]> = {};
    for (const r of reducers) {
      let category = 'Other';
      if (r.name.includes('Twin')) category = 'Twins';
      else if (r.name.includes('Model') || r.name.includes('Dtdl')) category = 'Models';
      else if (r.name.includes('Property')) category = 'Properties';
      else if (r.name.includes('Relationship')) category = 'Relationships';
      else if (r.name.includes('Stream') || r.name.includes('Telemetry')) category = 'Telemetry';
      else if (r.name.includes('User') || r.name.includes('Role')) category = 'Auth';
      else if (r.name.includes('Memory')) category = 'Memory';
      else if (r.name.includes('Session') || r.name.includes('Player')) category = 'Session';
      else if (r.name.includes('Cursor') || r.name.includes('Focus')) category = 'Presence';
      else if (r.name.includes('Project')) category = 'Projects';
      else if (r.name.includes('Deployment') || r.name.includes('Deploy')) category = 'Deployments';
      else if (r.name.includes('Service') || r.name.includes('Token')) category = 'Services';
      else if (r.name.includes('Invitation') || r.name.includes('Invite')) category = 'Invitations';

      if (!categories[category]) categories[category] = [];
      categories[category].push(r.name);
    }

    return { totalReducers: reducers.length, categories };
  }

  /**
   * Call a reducer dynamically by name.
   * Returns { success, reducer?, module?, error? }
   */
  async call(
    connections: SpacetimeConnections,
    reducerName: string,
    params: Record<string, unknown> | string,
  ): Promise<{ success: boolean; reducer?: string; module?: string; error?: string }> {
    // Optional "module:ReducerName" qualifier disambiguates names that exist in
    // more than one module (e.g. heartbeat in both connector and multiplayer).
    // Reducer names are identifiers, so ':' is unambiguous.
    let moduleHint: string | undefined;
    let bareName = reducerName;
    const sep = reducerName.indexOf(':');
    if (sep > 0) {
      moduleHint = reducerName.slice(0, sep);
      bareName = reducerName.slice(sep + 1);
    }

    // Check blocked list (underscore/case-insensitive, matching getDetails)
    const wantedNorm = normReducerName(bareName);
    if (this.blockedNorm.has(wantedNorm)) {
      // "Destructive" would be the wrong reason for AddTwins: say where bulk work goes.
      const isIn = (names: Iterable<string>) => [...names].some((r) => normReducerName(r) === wantedNorm);
      if (!isIn(AGENT_BLOCKED_BULK_REDUCERS)) {
        return { success: false, error: `Reducer "${bareName}" is blocked for safety. Destructive operations are not allowed.` };
      }
      return {
        success: false,
        error:
          `Reducer "${bareName}" is a bulk write, which an agent cannot run.` +
          (isIn(IMPORT_STUDIO_BULK_REDUCERS)
            ? ' Ask the user to do it in TurboTwin: Import Studio handles bulk twins, relationships and models, with a preview they apply.'
            : ''),
      };
    }

    // All entries matching the (normalized) name, optionally narrowed by module.
    let matches = this.registry.filter((r) => r.name === bareName || normReducerName(r.name) === wantedNorm);
    if (moduleHint) matches = matches.filter((r) => r.module === moduleHint);
    if (matches.length === 0) {
      return { success: false, error: `Reducer "${reducerName}" not found` };
    }
    // Ambiguous across modules and not disambiguated → refuse rather than
    // silently dispatch to whichever module loaded first.
    const candidateModules = [...new Set(matches.map((r) => r.module))];
    if (candidateModules.length > 1) {
      return {
        success: false,
        error: `Reducer "${bareName}" is ambiguous across modules: ${candidateModules.join(', ')}. Call it as "<module>:${bareName}" (e.g. "${candidateModules[0]}:${bareName}").`,
      };
    }
    const reducer = matches[0];

    // Parse params if string
    let parsedParams = params;
    if (typeof params === 'string') {
      try {
        parsedParams = JSON.parse(params);
      } catch {
        return { success: false, error: 'Invalid JSON in params' };
      }
    }

    // Get the right connection
    const conn = (connections as any)[reducer.module];
    if (!conn) {
      return { success: false, error: moduleNotConnected(reducer.module) };
    }

    const def = this.defOf.get(reducer)!;

    // Coerce LLM-provided JSON values to the typed JS values the SDK expects
    // (hex strings → Identity, decimal strings/numbers → bigint, variant names
    // → { tag }, etc.), from the bindings' AlgebraicType — never from the
    // display string, which the docs overlay may replace with a bare type name.
    let coercedParams: Record<string, unknown> = parsedParams as Record<string, unknown>;
    if (parsedParams && typeof parsedParams === 'object') {
      // Models mix snake_case and camelCase param names while the generated
      // bindings use camelCase — normalize for the TYPE lookup, and emit
      // camelCase keys for the reducer call. Without this a camelCase param
      // (annotationId) missed its u64 type and reached the binding as a JS
      // number → "Cannot convert 1 to a BigInt".
      const typeByNorm = new Map(def.paramsType.elements.map((el) => [normReducerName(el.name), el.algebraicType]));
      const toCamelKey = (s: string) => s.replace(/_([a-z0-9])/g, (_m, c: string) => c.toUpperCase());
      coercedParams = {};
      for (const [name, value] of Object.entries(parsedParams as Record<string, unknown>)) {
        const paramType = typeByNorm.get(normReducerName(name));
        try {
          coercedParams[toCamelKey(name)] = paramType ? coerceParamValue(value, paramType) : value;
        } catch (e) {
          return {
            success: false,
            error: `Invalid "${name}" for ${reducer.name}: ${e instanceof Error ? e.message : String(e)}`,
          };
        }
      }
      // A string param the caller left out is sent as "". SpacetimeDB 2.10's BSATN writer
      // did that by itself (TextEncoder encodes undefined as ""); 2.11's writer
      // throws "Cannot read properties of undefined (reading 'length')". Models
      // often skip a string such as `description`, whose reducers treat "" as
      // "keep the current value".
      for (const el of def.paramsType.elements) {
        const key = toCamelKey(el.name);
        if (coercedParams[key] === undefined && (el.algebraicType as { tag?: string }).tag === 'String') {
          coercedParams[key] = '';
        }
      }
    }

    // Dispatch on the bindings' own accessor name (recorded at index time), not
    // on a re-derivation of the caller's string — `getDetails` is underscore-
    // and case-tolerant, so "add_twin" / "AddTwin" / "addTwin" all land here
    // and all must reach `conn.reducers.addTwin`.
    const methodName = def.accessorName;
    try {
      if (typeof conn.reducers[methodName] !== 'function') {
        return { success: false, error: `Reducer method ${methodName} not found on ${reducer.module} connection` };
      }

      await conn.reducers[methodName](coercedParams);
      return { success: true, reducer: reducerName, module: reducer.module };
    } catch (error) {
      return { success: false, error: String(error) };
    }
  }
}
