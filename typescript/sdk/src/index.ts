/**
 * TurboTwin SDK - Shared Spacetime client library
 *
 * Provides typed connections, reducer/table registries, and temporal query
 * helpers for building TurboTwin applications.
 */

// The Node.js typings, for every program that compiles this entry (`types` points at the
// source). The source uses Node APIs (NodeJS.Timeout, process); until the undici import was dropped the undici
// import brought these typings in, and without them this package, agent-sdk and agents
// fail `tsc` (TypeScript 7 loads no @types by default).
/// <reference types="node" />

// Polyfill Promise.withResolvers for Node.js < 22 (required by Spacetime SDK)
// The read is cast, not just the write: `types` points at this source file, so a
// bare `Promise.withResolvers` would force every consumer's tsconfig to include
// lib ES2024 or they fail to compile against us (TS2550).
if (typeof (Promise as { withResolvers?: unknown }).withResolvers !== 'function') {
  (
    Promise as unknown as {
      withResolvers: <T>() => { promise: Promise<T>; resolve: (value: T) => void; reject: (reason?: unknown) => void };
    }
  ).withResolvers = function <T>() {
    let resolve!: (value: T) => void;
    let reject!: (reason?: unknown) => void;
    const promise = new Promise<T>((res, rej) => {
      resolve = res;
      reject = rej;
    });
    return { promise, resolve, reject };
  };
}

// The SDK runs on the runtime's own global WebSocket and installs none. This import
// stays the first one, so a runtime without a WebSocket fails here with a clear message.
import './require-websocket.js';

// Connection management
export {
  ConnectionManager,
  isBudgetExceeded,
  isSubscriptionExcluded,
  telemetryTableNamesWithoutValues,
  viewTableNames,
  type SdkConfig,
  type SdkLogger,
  type ExternalModuleBinding,
} from './connection.js';

// Scoped tokens for the HTTP `/sql` + `/schema` lanes.
// Never a user connection's WebSocket credential — see `scopedToken.ts`.
export {
  mintViaOrg,
  mintViaHttp,
  resetScopedTokenCache,
  scopedTokenExpiresAt,
  type ScopedTokenFn,
  type ScopedTokenScope,
} from './scopedToken.js';

// Schema-drift detection (stale-bindings seatbelt). The ConnectionManager runs the
// manifest seatbelt on connect automatically; these are exported for direct use
// (a web client's preflight, tests, ad-hoc checks).
export {
  runOrgSchemaPreflight,
  parseSchemaV10,
  fetchLiveSchema,
  canonicalizeRemoteModuleTables,
  type PreflightResult,
  type ParsedSchema,
} from './schemaPreflight.js';
export {
  verifyModuleAgainstManifest,
  compareLiveAgainstManifest,
  getManifestModule,
  SCHEMA_MANIFEST,
  type ManifestSeatbeltResult,
  type ManifestModuleEntry,
  type SchemaManifest,
} from './schemaManifestSeatbelt.js';

// Twin display-name resolution (system_config `display_name_property` ->
// displayName -> name -> twin id). One shared rule for every TS client.
export {
  DISPLAY_NAME_PROPERTY_KEY,
  displayNameCandidates,
  buildTwinDisplayNameMap,
  resolveTwinDisplayName,
  type TwinNamesDbLike,
} from './twin-names.js';

// Reducer registry
export {
  ReducerRegistry,
  DEFAULT_BLOCKED_REDUCERS,
  AGENT_BLOCKED_BULK_REDUCERS,
  type ReducerEntry,
  type ReducerRegistryOptions,
} from './reducer-registry.js';

// Table registry
export {
  TableRegistry,
  TABLE_METADATA,
  discoverTables,
  rankSearchResults,
  findTable,
  type TableMetadata,
  type DiscoveredTable,
  type TableInfo,
  type QueryResult,
  type SearchResult,
} from './table-registry.js';

// One-off reads: what a caller-scoped read tool reads, fetched per call over
// the asker's connection, never from a subscribed cache.
export {
  readSnapshot,
  readTwin,
  readDisplayNames,
  isPackedValue,
  readPropertyValues,
  readWithNames,
  viewOf,
  sqlLit,
  anyOf,
  withCalls,
  readTelemetry,
  readStreamLinks,
  readTwinList,
  readTwinsMissing,
  readJournal,
  readUndoJournal,
  readSpatialCore,
  readTransforms,
  readPathNetwork,
  type ReadPlan,
  type Snapshot,
} from './one-off-reads.js';

// A subscription that lives only while its rows are in use.
export {
  OnDemandSubscription,
  ON_DEMAND_IDLE_MS,
  ON_DEMAND_RETRY_MS,
  onDemandTables,
  type OnDemandResult,
  type OnDemandSubscriptionOptions,
  type OnDemandTableNeeds,
  type OnDemandTableResult,
  type OnDemandTables,
  type SubscriptionTable,
  subscriptionQuery,
  subscriptionTableName,
} from './on-demand-subscription.js';

// Temporal queries
export {
  executeTemporalSql,
  queryTelemetryAsOf,
  queryPropertyAsOf,
  checkTemporalAvailability,
  parseRelativeTime,
  sanitizeSqlString,
  validateNumericId,
  validateTimestamp,
  TELEMETRY_TABLE_MAP,
} from './temporal.js';

// Canonical telemetry table inventory (21 tables; single source of truth)
export {
  TELEMETRY_TABLE_NAMES,
  TABLE_TO_STREAM_TYPE,
  STREAM_TYPE_TO_TABLE,
  PRIMITIVE_TELEMETRY_TABLE_MAP,
  PRIMITIVE_TELEMETRY_TABLES,
  NUMERIC_TELEMETRY_STREAM_TYPES,
  type TelemetryTableName,
} from './telemetry-tables.js';

// The tables that hold twin property values (single source of truth)
export { PROPERTY_VALUE_TABLES } from './property-tables.js';

// Types and utilities
export {
  // Connection types
  CoreDbConnection,
  TelemetryDbConnection,
  MemoryDbConnection,
  MultiplayerDbConnection,
  OrgDbConnection,
  SimulatorDbConnection,
  // Interfaces
  type SpacetimeConnections,
  MODULE_NAMES,
  type ModuleName,
  ALL_MODULE_NAMES,
  type AllModuleName,
  type ModuleKey,
  // Spacetime type helpers
  type SpacetimeTimestamp,
  type SpacetimeIdentity,
  isTimestamp,
  isIdentity,
  isEnumType,
  timestampToISOString,
  timestampToDate,
  // Serialization
  serializeForJson,
  serializeForTool,
  rowsToJson,
  iterateTable,
  getTableRowCount,
  getModuleDb,
  // Row types
  type DigitalTwinRow,
  type TwinPropertyRow,
  type TwinRelationshipInstanceRow,
  type DtdlInterfaceRow,
  type DtdlPropertyRow,
  type DtdlRelationshipRow,
  type DtdlTelemetryRow,
  type UserRow,
  type TwinTelemetryLinkRow,
  type PrimitiveTelemetryDoubleRow,
  type PrimitiveTelemetryStringRow,
  type PrimitiveTelemetryIntegerRow,
  type PrimitiveTelemetryBoolRow,
  type PrimitiveTelemetryFloatRow,
  type PrimitiveTelemetryLongRow,
  type TwinTransformRow,
  type ComplexTelemetryRow,
  type PresenceStateRow,
  type PlayerFocusRow,
  type WebCursorStateRow,
  type MyPresenceRow,
  type HighlightStateRow,
  type AnnotationRow,
  type ChatMessageRow,
} from './types.js';

// Framework-free tool handlers — shared between mcp-server and
// turbotwin-agent-sdk. Each tool is exposed as a
// plain async function plus its Zod schema and description; consumers wrap
// them in their own tool-registration shape (MCP `McpToolDef` vs.
// LangChain `tool()`).
export {
  type MemoryConnectionLike,
  type ReducerInvoker,
  directReducerInvoker,
  MEMORY_TOOL_SCHEMAS,
  MEMORY_TOOL_DESCRIPTIONS,
  type MemoryToolName,
  getHandoffBundle,
  type GetHandoffBundleArgs,
  type MemoryFilesConnectionLike,
  type MemoryDir,
  MEMORY_DIRS,
  type MemoryArea,
  validateMemoryScope,
  validateMemoryPath,
  ensureMemorySubscription,
  memorySubscriptionReady,
  readMemoryFiles,
  type MemoryCommandArgs,
  type MemoryCommandOptions,
  runMemoryCommand,
} from './tool-handlers/memory.js';

export {
  type TwinCoreConnectionLike,
  type TwinTelemetryConnectionLike,
  TWIN_TOOL_SCHEMAS,
  TWIN_TOOL_DESCRIPTIONS,
  type TwinToolName,
  getTwinInfo,
  listTwins,
  searchTwins,
  getRecentTelemetry,
  listTelemetryStreams,
  findTelemetryStreams,
  type TelemetryStreamInfo,
  findTwinPropertyValue,
  type TwinPropertyValue,
  updateTwinProperty,
  listEdits,
  undoEdit,
  findTwinsMissing,
  type TwinsMissingCoreConnectionLike,
  type FindTwinsMissingArgs,
  undoLastTurn,
  type TurnModulePart,
  AGENT_UNDO_TOOL_SCHEMAS,
  AGENT_UNDO_TOOL_DESCRIPTIONS,
  HISTORY_PAGE_POINTER,
  type GetTwinInfoArgs,
  type ListTwinsArgs,
  type SearchTwinsArgs,
  type GetRecentTelemetryArgs,
  type ListTelemetryStreamsArgs,
  type UpdateTwinPropertyArgs,
  type ListEditsArgs,
  type UndoEditArgs,
} from './tool-handlers/twin.js';

export {
  COLLECTED_ROWS_TOOL_SCHEMAS,
  COLLECTED_ROWS_TOOL_DESCRIPTIONS,
  queryCollectedRows,
  type QueryCollectedRowsArgs,
} from './tool-handlers/collected-rows.js';

export {
  type SpatialCoreConnectionLike,
  type SpatialTelemetryConnectionLike,
  type SpatialMultiplayerConnectionLike,
  type SpatialSources,
  type CameraView,
  SPATIAL_TOOL_SCHEMAS,
  SPATIAL_TOOL_DESCRIPTIONS,
  SPATIAL_TOOL_DESCRIPTIONS_LIVE_ONLY,
  type SpatialToolName,
  findTwinsIn,
  whatsInMyView,
  frustumOffAxisDeg,
  findPath,
  findPathTool,
  type FindTwinsInArgs,
  type WhatsInMyViewArgs,
  type FindPathArgs,
  type PathLine,
  type PathPoint,
  type PathEnd,
  type PathSegment,
  type FindPathOptions,
  type FindPathResult,
} from './tool-handlers/spatial.js';
export { haversineMeters } from './geo/haversine.js';

export {
  type RigCoreConnectionLike,
  RIG_TOOL_SCHEMAS,
  RIG_TOOL_DESCRIPTIONS,
  type RigToolName,
  listModelDofLinks,
  setModelDofLink,
  clearModelDofLink,
  type ListModelDofLinksArgs,
  type SetModelDofLinkArgs,
  type ClearModelDofLinkArgs,
} from './tool-handlers/rig.js';

export {
  REDUCER_MODULE_ENUM,
  REDUCER_TOOL_SCHEMAS,
  REDUCER_TOOL_DESCRIPTIONS,
  type ReducerToolName,
  handleSearchReducers,
  handleGetReducerInfo,
  handleCallReducer,
  invokeReducerRaw,
  handleListModuleReducers,
  type SearchReducersArgs,
  type GetReducerInfoArgs,
  type CallReducerArgs,
  type ListModuleReducersArgs,
  type CallReducerEnvelope,
} from './tool-handlers/reducer.js';

export {
  TABLE_MODULE_ENUM,
  TABLE_TOOL_SCHEMAS,
  TABLE_TOOL_DESCRIPTIONS,
  type TableToolName,
  handleListTables,
  handleGetTableInfo,
  handleQueryTable,
  handleSearchTables,
  handleGetTableStats,
  handleListTablesOneOff,
  handleGetTableInfoOneOff,
  handleQueryTableOneOff,
  handleSearchTablesOneOff,
  handleGetTableStatsOneOff,
  queryTableResult,
  queryTableOneOff,
  needsExactFilter,
  tableSourceName,
  countOverHttp,
  countTableOverHttp,
  type CachedTables,
  type RowCounter,
  type RowCountKind,
  type ListTablesArgs,
  type GetTableInfoArgs,
  type QueryTableArgs,
  type SearchTablesArgs,
  type GetTableStatsArgs,
} from './tool-handlers/table.js';

export {
  MULTIPLAYER_TOOL_SCHEMAS,
  MULTIPLAYER_TOOL_DESCRIPTIONS,
  type MultiplayerToolName,
  handleGetPlayerContext,
  handleGetFocusedTwins,
  type GetPlayerContextArgs,
  type GetFocusedTwinsArgs,
  type GetPlayerContextInputs,
  type GetFocusedTwinsInputs,
  // NOTE: PresenceStateRow / PlayerFocusRow row-shape interfaces are
  // defined inside the tool-handlers/multiplayer.ts file structurally
  // — the names collide with existing generated types re-exported
  // above (`Infer<typeof PresenceStateSchema>` etc.), so they are
  // NOT re-exported here. Consumers pass row iterables typed as
  // `any`.

  // Multiplayer WRITE tools.
  type MultiplayerReducerConnectionLike,
  type CommandTarget,
  toCommandTarget,
  type MultiplayerElementType,
  type CmdTarget,
  MULTIPLAYER_AGENT_WRITE_SCHEMAS,
  MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS,
  type HighlightElementArgs,
  type CreateInsightArgs,
  type NavigateToTwinArgs,
  handleHighlightElement,
  handleCreateInsight,
  handleNavigateToTwin,
  handleCmdLookAtTwin,
  handleCmdOrbitTwin,
  handleCmdFlyAndLookAt,
  handleCmdFollowTwin,
  handleCmdSelectTwins,
  handleCmdStopCamera,
  // create_annotation as the asking user (HTTP /call).
  ANNOTATION_TOOL_SCHEMAS,
  ANNOTATION_TOOL_DESCRIPTIONS,
  type CreateAnnotationArgs,
  createAnnotationArgs,
  handleCreateAnnotation,

  // Presence lifecycle (register / find own row / heartbeat / leave), shared
  // by mcp-server and the agent-SDK.
  type PresenceLifecycleConnectionLike,
  type AgentPresenceIdentity,
  findOwnPresenceId,
  registerAgentPresence,
  startPresenceHeartbeat,
  leaveAgentPresence,
} from './tool-handlers/multiplayer.js';

// The tool-argument schema for a u64/u128 id: a decimal string, never a JSON number.
export { decimalIdArg } from './tool-handlers/id-arg.js';

// Per-org / per-project database names (one copy; the server modules apply the same rules),
// and which of a project's databases the org module lists as deployed.
export {
  deployedOptionalModules,
  moduleNotConnected,
  orgModuleNames,
  projectIdOfDatabase,
  projectModuleNames,
} from './naming.js';
export { isPlainFileName, PLAIN_FILE_NAME_RULE } from './file-names.js';

// Spacetime value types, re-exported so consumers get them from one place rather than
// taking a direct dependency on the vendored `spacetimedb` package. `Identity` in
// particular is needed to coerce hex strings into reducer args — an Identity field will
// NOT accept a string (BSATN encodes it as 32 bytes).
export { Identity, Timestamp, TimeDuration } from 'spacetimedb';
