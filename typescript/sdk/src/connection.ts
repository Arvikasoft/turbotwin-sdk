/**
 * Spacetime Connection Manager
 *
 * Manages typed connections to all Spacetime modules with auto-reconnect
 * capability using exponential backoff. Config-injectable (no env reads).
 */

import {
  CoreDbConnection,
  TelemetryDbConnection,
  MemoryDbConnection,
  MultiplayerDbConnection,
  type SpacetimeConnections,
  type AllModuleName,
  type ModuleKey,
} from './types.js';

import { tables as coreTables } from './generated/core/index.js';
import { tables as telemetryTables } from './generated/telemetry/index.js';
import { tables as memoryTables } from './generated/memory/index.js';
import { tables as multiplayerTables } from './generated/multiplayer/index.js';
import { TELEMETRY_TABLE_NAMES } from './telemetry-tables.js';
import { subscriptionQuery, subscriptionTableName, type SubscriptionTable } from './on-demand-subscription.js';

import { verifyModuleAgainstManifest } from './schemaManifestSeatbelt.js';
import type { ScopedTokenFn } from './scopedToken.js';

// Re-export types for convenience
export type { SpacetimeConnections } from './types.js';

/**
 * SDK configuration - all values are explicit, no env reads
 */
export interface SdkConfig {
  stdbUri: string;
  stdbCoreModule: string;
  stdbTelemetryModule: string;
  stdbMemoryModule: string;
  stdbMultiplayerModule: string;
  stdbToken: string;
  /**
   * Optional: mint a short-lived scoped token for the HTTP `/sql` + `/schema`
   * lanes. Unset = those lanes bear `stdbToken`. NEVER used for the WebSocket
   * credential — see `scopedToken.ts`. Single-principal hosts only: minted
   * tokens land in a process-global cache keyed by `(db, scope)`.
   */
  getScopedToken?: ScopedTokenFn;
  /**
   * Override the core module's subscription table list (default: every
   * generated core table). Lets narrow consumers — e.g. the org-wide agent's
   * per-project import-mapping listeners — avoid pulling whole twin/property
   * snapshots they never read.
   *
   * An entry is a table name or `{ table, where }`, which subscribes
   * `SELECT * FROM table WHERE where` (an own-row query such as
   * `{ table: 'presence_state', where: 'user_identity = :sender' }`). Either form is
   * subscribed again after a reconnect.
   */
  stdbCoreTables?: SubscriptionTable[];
  /**
   * Same escape hatch for the other builtins. Present for ALL of them on purpose:
   * a subscribe batch fails WHOLE, so one table the live db lacks blinds the client
   * to every table in that module — and that can happen to any module whose bindings
   * run ahead of its deployed schema, not just core. A consumer that hit it on
   * telemetry and found the hatch existed only for core would have no way out.
   */
  stdbTelemetryTables?: SubscriptionTable[];
  stdbMemoryTables?: SubscriptionTable[];
  stdbMultiplayerTables?: SubscriptionTable[];
  /**
   * Override the org module's subscription table list (default: every generated
   * org table). `[]` = subscribe to nothing, which is what a reducer-only
   * consumer wants: a service container talks to `{org}-org` purely to call
   * `service_heartbeat` / `report_service_logs`, and a full subscription only
   * exposes it to a fatal decode error the first time a pinned org binding drifts
   * from the live schema.
   */
  stdbOrgTables?: SubscriptionTable[];
  /**
   * Override the simulator / connector / launcher / asset / bug-report subscription table
   * lists (default: every generated table; `[]` = none).
   */
  stdbSimulatorTables?: SubscriptionTable[];
  stdbConnectorTables?: SubscriptionTable[];
  stdbLauncherTables?: SubscriptionTable[];
  stdbAssetTables?: SubscriptionTable[];
  stdbBugReportTables?: SubscriptionTable[];
  // Optional modules - provide module name to connect
  stdbOrgModule?: string;
  stdbSimulatorModule?: string;
  stdbConnectorModule?: string;
  stdbLauncherModule?: string;
  stdbAssetModule?: string;
  stdbBugReportModule?: string;
}

/**
 * Logger interface - consumers can provide their own logger
 */
export interface SdkLogger {
  info(msg: string, data?: unknown): void;
  warn(msg: string, data?: unknown): void;
  error(msg: string, data?: unknown): void;
}

/** Default console logger */
const defaultLogger: SdkLogger = {
  info: (msg, data) => (data ? console.log(`[SDK] ${msg}`, data) : console.log(`[SDK] ${msg}`)),
  warn: (msg, data) => (data ? console.warn(`[SDK] ${msg}`, data) : console.warn(`[SDK] ${msg}`)),
  error: (msg, data) => (data ? console.error(`[SDK] ${msg}`, data) : console.error(`[SDK] ${msg}`)),
};

// Reconnection configuration
const INITIAL_BACKOFF_MS = 1000; // 1 second
const MAX_BACKOFF_MS = 30 * 60 * 1000; // 30 minutes
/** A connection must survive this long before a disconnect resets the backoff. */
const STABLE_CONNECTION_MS = 30 * 1000;

/**
 * Backoff after a disconnect. A connection that died YOUNG is a failed
 * attempt even though the connect itself succeeded — connect-then-instant-1006
 * loops (module-level rejection in `client_connected`, e.g. a wrong-org JWT;
 * or a dying relayed token) must not reset the backoff, or the resulting
 * reconnect storm trips the gateway's rate limits and locks out every client
 * sharing the address. Only a connection that stayed up ≥
 * STABLE_CONNECTION_MS earns a reset.
 */
export function backoffAfterDisconnect(aliveMs: number | undefined, currentBackoffMs: number): number {
  if (aliveMs !== undefined && aliveMs >= STABLE_CONNECTION_MS) return INITIAL_BACKOFF_MS;
  return Math.min(Math.max(currentBackoffMs, INITIAL_BACKOFF_MS) * BACKOFF_MULTIPLIER, MAX_BACKOFF_MS);
}
const BACKOFF_MULTIPLIER = 2;
/**
 * The connect probe on the database answered 503: the database is paused, suspended
 * or bootstrapping (an RF upgrade pauses it). That ends in seconds, so the retry
 * comes after a fixed 2.5–5 s (jittered in scheduleReconnect) and does not escalate
 * the backoff. Bounded per outage, then the usual backoff takes over.
 * A 503 from /v1/identity/websocket-token is not this: that route belongs to no
 * database, and its 503 is mostly the edge's per-IP rate limit, which the
 * escalating backoff exists to relieve.
 */
const UNAVAILABLE_RETRY_MS = 5_000;
const UNAVAILABLE_MAX_RETRIES = 12;

/**
 * Module configuration for connection management
 */
interface ModuleConfig {
  name: ModuleKey;
  DbConnectionClass: any;
  moduleName: string;
  tableNames?: SubscriptionTable[];
  /** The generated `tables` refs, which tell views from tables (see {@link viewTableNames}). */
  tables?: Record<string, unknown>;
}

/**
 * Bindings for an external / customer module, injected by the consumer (the
 * generated `DbConnection` class + `tables`), so the ConnectionManager can manage
 * it (connect + reconnect + re-subscribe) like a builtin. Unlike optional modules,
 * the bindings are NOT bundled in the SDK; they are passed in by reference.
 */
export interface ExternalModuleBinding {
  /** Arbitrary key the connection is surfaced under (e.g. "external"); must not collide with a builtin/optional name. */
  name: string;
  /** The generated module's `DbConnection` class (has a static `builder()`). */
  DbConnectionClass: any;
  /** Database name to connect to. Empty/missing => registered but skipped (matches builtin empty-name handling). */
  moduleName: string;
  /**
   * Explicit table names to subscribe to. If omitted, derived from the `tables` refs' `sourceName`s.
   * Pass `tables` as well: views are told apart from tables by the refs, and without them every
   * name stays in the plain-table batch (a refused view then fails that whole batch).
   * An entry may be `{ table, where }` (see `SdkConfig.stdbCoreTables`).
   */
  tableNames?: SubscriptionTable[];
  /** The generated module's `tables` object; its refs' server-side `sourceName`s become the subscription table names when `tableNames` is omitted. */
  tables?: Record<string, unknown>;
}

/**
 * Build per-table subscription queries from binding table names.
 *
 * NEVER returns `SELECT * FROM *`. A blanket subscribe is the schema-drift
 * crash-loop: the client receives rows for tables its pinned bindings don't
 * know (warn-spam), and BSATN-misaligned rows for known tables that gained a
 * column (fatal `RangeError`). An empty/absent list therefore means "subscribe
 * to nothing" — the correct, safe default for a reducer-only consumer, since
 * reducer calls need no subscription.
 */
export function buildSubscriptionQueries(tableNames?: SubscriptionTable[]): string[] {
  if (!tableNames) return [];
  return tableNames.map(subscriptionQuery);
}

/**
 * Tables a database may not have yet, because a module update added them and
 * modules republish per database (an org that has not applied the update, an
 * inactive org, a deployment whose publish is held). A subscribe batch fails WHOLE
 * on one missing table, so each of these gets a batch of its own: a database
 * without it loses only that table, not the module.
 */
const OWN_BATCH_TABLES: ReadonlySet<string> = new Set(['edit_journal']);

/**
 * The views of a module's generated `tables`, by server-side `sourceName`.
 *
 * Since SpacetimeDB 2.16 a subscribe that reads a view is refused with
 * `BudgetExceeded` when the database's energy account is empty ({@link isBudgetExceeded}),
 * and a batch fails WHOLE, so a view in a batch with plain tables would blind the
 * client to those tables too. The generated bindings carry no view flag, but a view's
 * ref declares nothing a table does: no secondary index, no named constraint (a table's
 * primary key and unique columns come with a named `_key` constraint, the primary key
 * alone is synthesized without a name on every ref) and it is not an event table.
 * `view-batches.node-test.ts` pins this rule against the `#[view]` items of every module
 * source, so a codegen change that breaks it fails there, not in production (the
 * cross-check needs the module sources and skips where they are absent).
 * A plain table with no key, index or unique column would match too: that false positive is
 * intended and harmless, it only gets a batch of its own.
 */
export function viewTableNames(tables?: Record<string, unknown>): Set<string> {
  const views = new Set<string>();
  for (const [key, ref] of Object.entries(tables ?? {})) {
    const r = ref as {
      sourceName?: unknown;
      indexes?: unknown[];
      constraints?: { name?: unknown }[];
      tableDef?: { isEvent?: boolean };
    } | null;
    if (!r || r.tableDef?.isEvent || r.indexes?.length || r.constraints?.some((c) => c.name)) continue;
    views.add(typeof r.sourceName === 'string' && r.sourceName.length > 0 ? r.sourceName : key);
  }
  return views;
}

/** How a table list is split into subscribe batches: see {@link planSubscriptions}. */
export interface SubscriptionPlan {
  /** Plain tables: one batch. */
  main: SubscriptionTable[];
  /** One batch per {@link OWN_BATCH_TABLES} table. */
  own: SubscriptionTable[];
  /** One batch per view: a refused view fails only itself. */
  views: SubscriptionTable[];
}

/** Record the unfiltered `entries` in `applied` (a connection's tables whose rows are in the cache). */
function markApplied(applied: Set<string> | undefined, entries: SubscriptionTable[]): void {
  for (const e of entries) if (typeof e === 'string' || !e.where) applied?.add(subscriptionTableName(e));
}

/** Split a table list into the batches {@link subscriptionBatches} builds; `viewNames` are the list's views. */
export function planSubscriptions(tableNames?: SubscriptionTable[], viewNames?: ReadonlySet<string>): SubscriptionPlan {
  const all = tableNames ?? [];
  const isView = (t: SubscriptionTable) => viewNames?.has(subscriptionTableName(t)) === true;
  const isOwn = (t: SubscriptionTable) => OWN_BATCH_TABLES.has(subscriptionTableName(t));
  return {
    main: all.filter((t) => !isOwn(t) && !isView(t)),
    own: all.filter((t) => isOwn(t) && !isView(t)),
    views: all.filter(isView),
  };
}

/**
 * The subscribe batches for a table list: the plain tables first, then one batch per
 * {@link OWN_BATCH_TABLES} table, then one batch per view (`viewNames`, see {@link viewTableNames}).
 */
export function subscriptionBatches(tableNames?: SubscriptionTable[], viewNames?: ReadonlySet<string>): string[][] {
  const { main, own, views } = planSubscriptions(tableNames, viewNames);
  return [
    ...(main.length ? [buildSubscriptionQueries(main)] : []),
    ...[...own, ...views].map((t) => buildSubscriptionQueries([t])),
  ];
}

/**
 * Per-module tables the ConnectionManager must NOT blanket-`SELECT *` subscribe to.
 *
 * Spacetime subscriptions deliver WHOLE rows, so a table carrying large inline blobs makes
 * the initial snapshot huge → the apply is slow or repeatedly times out. Concretely:
 * MP `tts_cache.audio_bytes` (~80MB inline audio) stalled the agent's multiplayer
 * subscription ~43s on every start and was heavy enough to 502 the node on any
 * data-touching query. The ConnectionManager's consumers (agent, MCP) don't need that
 * payload. A consumer that genuinely does should subscribe explicitly (or via a
 * metadata view) rather than via the default `*`.
 *
 * NOTE: dropping `tts_cache` means the agent loses its live local cache index (the
 * reason the table is public), so cache hit/miss must be checked on-demand
 * (get_tts_download_url). Extend this set when another fat table appears.
 *
 * `my_memory_files` is excluded for isolation, not size: the agent SDK's memory tool
 * subscribes to it on its own, so a DB without the view fails only that subscription.
 * `my_asset_import_settings` likewise: an asset module published before the view
 * existed would otherwise refuse the whole asset batch.
 * `import_mapping_progress_event` too: a project core not yet republished has
 * no such table, and no default consumer reads it (Import Studio subscribes on
 * its own, filtered by requester).
 * `saved_view` likewise: a core on an older WASM (an org on a Manual update
 * policy keeps one) has no such table; the saved views panels subscribe to it
 * on their own.
 * `my_scope_peers` and `my_scope_peer_apps` likewise: an `{org}-mp` that has not
 * applied the update with the view would refuse the whole multiplayer batch, and
 * no default consumer reads them (the Unreal client subscribes to them on its own).
 * `web_app` and `web_app_domain` likewise: an `{org}-org` that has not applied the
 * update with them would refuse the whole org batch, and only the org console reads
 * them (on its own subscription).
 */
const SUBSCRIPTION_EXCLUDE: Record<string, ReadonlySet<string>> = {
  org: new Set(['web_app', 'web_app_domain']),
  core: new Set(['import_mapping_progress_event', 'saved_view']),
  multiplayer: new Set(['tts_cache', 'my_scope_peers', 'my_scope_peer_apps']),
  memory: new Set(['my_memory_files']),
  asset: new Set(['my_asset_import_settings']),
};

/** True when `table` (its server name) is left out of `module`'s default subscription on purpose (heavy, or not on every module version). */
export function isSubscriptionExcluded(module: string, table: string): boolean {
  return SUBSCRIPTION_EXCLUDE[module]?.has(table) === true;
}

/** Default subscription table list for a module, with known-heavy tables removed. */
export function defaultTableNames(moduleName: string, tables?: Record<string, unknown>): string[] | undefined {
  if (!tables) return undefined;
  const exclude = SUBSCRIPTION_EXCLUDE[moduleName];
  // NEVER Object.keys() here: regenerated bindings key tables by camelCase
  // ACCESSOR and add deprecated snake-case alias getters onto the same ref,
  // so the keys are not valid SQL table names (and each table appears twice).
  // The org module hit this on a bindings regen: the subscribe
  // batch died on `SELECT * FROM acrPushTokenEvent` and the WHOLE org
  // subscription failed + retried forever, silently blinding every
  // turbotwin-sdk consumer (agents, MCP) to org tables. Each table ref
  // carries its server-side `sourceName`; the Set collapses alias duplicates.
  const names = new Set<string>();
  for (const [key, ref] of Object.entries(tables)) {
    const src = (ref as { sourceName?: unknown } | null)?.sourceName;
    names.add(typeof src === 'string' && src.length > 0 ? src : key);
  }
  const list = [...names];
  return exclude ? list.filter((t) => !exclude.has(t)) : list;
}

/**
 * The telemetry default list without the value tables ({@link TELEMETRY_TABLE_NAMES}).
 * A value table holds one row per stream and each reading rewrites it, so a
 * subscription to it is a stream that never stops. A consumer that reads values
 * only now and then subscribes this list and takes the value tables on demand
 * (`OnDemandSubscription`, on-demand-subscription.ts).
 */
export function telemetryTableNamesWithoutValues(): string[] {
  const values = new Set<string>(TELEMETRY_TABLE_NAMES);
  return (defaultTableNames('telemetry', telemetryTables) ?? []).filter((t) => !values.has(t));
}

/**
 * Best-effort extraction of a human-readable reason from whatever the
 * spacetimedb-sdk hands us on connect / disconnect / subscription failures.
 *
 * The SDK passes raw values here, not always `Error`s: a WebSocket `ErrorEvent`
 * (from `ws.onerror`), a `CloseEvent`-derived error, a rejected token-exchange
 * `fetch`, or an `ErrorContext` wrapper. `String(x)` on those yields the useless
 * `[object Object]` that was masking real causes in agent logs (e.g. a 401 from
 * the `POST /v1/identity/websocket-token` exchange, or a WS close `code=1006`).
 * Dig the message / status / close-code out of the common shapes, recursively,
 * falling back to bounded JSON so the real failure is always visible.
 */
function formatConnectionError(error: unknown, depth = 0): string {
  if (error == null) return 'unknown error';
  if (typeof error === 'string') return error;
  if (depth > 4) return String(error);

  if (error instanceof Error) {
    // fetch()/network failures wrap the underlying socket error in `.cause`.
    const cause = (error as { cause?: unknown }).cause;
    const causeMsg = cause && cause !== error ? ` (cause: ${formatConnectionError(cause, depth + 1)})` : '';
    return `${error.message}${causeMsg}`;
  }

  if (typeof error === 'object') {
    const e = error as Record<string, unknown>;
    const parts: string[] = [];

    // ErrorContext wraps the real error under `.event`; ErrorEvent under `.error`.
    const nested = e.event ?? e.error;
    if (nested && nested !== error) {
      const inner = formatConnectionError(nested, depth + 1);
      if (inner && inner !== 'unknown error') parts.push(inner);
    }
    if (parts.length === 0 && typeof e.message === 'string' && e.message) {
      parts.push(e.message);
    }
    // CloseEvent-style fields surface the WS close code (e.g. 1006).
    if (typeof e.code === 'number') parts.push(`code=${e.code}`);
    if (typeof e.reason === 'string' && e.reason) parts.push(`reason=${e.reason}`);
    if (parts.length) return parts.join(' ');

    // Last resort: JSON. Guard circular refs + BigInt so we never throw here,
    // and cap length so a huge object can't flood the log.
    try {
      const json = JSON.stringify(error, (_k, v) => (typeof v === 'bigint' ? v.toString() : v));
      if (json && json !== '{}') return json.length > 500 ? `${json.slice(0, 500)}…` : json;
    } catch {
      /* circular / non-serializable — fall through to String() */
    }
  }

  return String(error);
}

/**
 * True when a subscribe or SQL error is the server's refusal of a view read because the
 * database's energy account is empty. A view that cannot run is `ViewOutcome::BudgetExceeded`
 * (`stdb/crates/core/src/host/module_host.rs`), which `into_materialized_tx` turns into
 * `ViewCallError::InternalError("View execution exceeded its budget")`; the client gets the
 * `Display` of that error, "The module instance encountered a fatal error: View execution
 * exceeded its budget" (`stdb/crates/engine/src/error.rs`, `ViewError::InternalError`), as the
 * message of the subscription error (plus ", executing: `<sql>`" on a SQL error). Takes the raw
 * value the spacetimedb-sdk hands to `onError` or a SQL error, as {@link formatConnectionError} does.
 */
export function isBudgetExceeded(err: unknown): boolean {
  return /view execution exceeded its budget/i.test(formatConnectionError(err));
}

/**
 * Why a socket closed before the server admitted it: the HTTP status of the same gate, and
 * for a 403 the module's refusal. `undefined` when the probe itself failed. A failed upgrade
 * and a `client_connected` refusal both reach the WebSocket as a bare 1006, with no status
 * and no reason. HTTP `/call` runs the same `client_connected` first and answers 403 with the
 * module's own message ("Connection rejected: JWT org_id … != expected …"); a database that is
 * paused or bootstrapping answers 503. The probe names no reducer, so an admitted login gets
 * 404 and nothing runs (the module log gets one "no such reducer" line).
 */
export async function probeConnect(
  stdbUri: string,
  db: string,
  token: string,
): Promise<{ status: number; refusal?: string } | undefined> {
  try {
    const res = await fetch(`${stdbUri.replace(/^ws/, 'http')}/v1/database/${encodeURIComponent(db)}/call/__tt_connect_probe`, {
      method: 'POST',
      headers: { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' },
      body: '[]',
      signal: AbortSignal.timeout(10_000),
    });
    if (res.status !== 403) return { status: res.status };
    return { status: 403, refusal: (await res.text()).trim().slice(0, 300) || undefined };
  } catch {
    return undefined; // no status: the usual backoff
  }
}

/** Per-module status reported by {@link ConnectionManager.getStatus}. */
export interface ModuleStatus {
  isConnected: boolean;
  reconnectAttempts: number;
  currentBackoffMs: number;
  subscriptionError?: string;
  /** Views whose subscription the server refused for an empty energy account (see {@link isBudgetExceeded}), by name; they are not retried. */
  viewErrors?: Record<string, string>;
  /** Set when the module gave up permanently and will NOT reconnect. */
  fatalError?: string;
  /** Reason for the most recent disconnect, retained across the retry so a
   *  consumer can branch on it (e.g. the drifted-bindings decode message).
   *  Cleared on a successful reconnect. */
  connectionError?: string;
  /** The live database's schema differs from these bindings (see checkSchemaDrift). */
  schemaDrift?: { missingOnServer: string[]; differs: string[] };
}

/** Payload delivered to {@link ConnectionManager.onDisconnect} subscribers. */
export interface ModuleDisconnectEvent {
  moduleName: ModuleKey;
  /** Database this module was connected to. */
  databaseName: string;
  /** Formatted reason, or undefined for a clean close with none reported. */
  error?: string;
  /** True when the manager will NOT retry — regenerate bindings and redeploy. */
  fatal: boolean;
}

/**
 * Connection state tracking for each module
 */
interface ModuleState {
  connection: any;
  isConnected: boolean;
  reconnectAttempts: number;
  reconnectTimer: NodeJS.Timeout | null;
  currentBackoffMs: number;
  subscriptionError?: string;
  /** Self-heal retry for failed subscriptions (see trySubscribe). */
  subscribeRetryTimer?: NodeJS.Timeout | null;
  subscribeRetryMs?: number;
  /** Self-heal retry per view query (see subscribeView), and the view reads refused for no credits. */
  viewRetryTimers?: Map<string, NodeJS.Timeout>;
  viewErrors?: Map<string, string>;
  /** Tables subscribed whole (no WHERE) whose subscription applied on the current connection: their rows are in the cache. */
  applied?: Set<string>;
  /** When the current connection established — drives the longevity-based
   *  backoff reset (see backoffAfterDisconnect). */
  connectedAt?: number;
  /** When the module lost its last stable connection; see downForMs. */
  downSince?: number;
  /** Set when the SDK tore the connection down itself and reconnecting would be
   *  futile — today that means a drifted-shape row decode. Suppresses auto-reconnect
   *  and is surfaced through getStatus(). See the onDisconnect handler. */
  fatalError?: string;
  /** Most recent disconnect reason, kept across the retry; cleared once the
   *  module reconnects and its subscriptions apply. */
  connectionError?: string;
  /** Short 503 retries spent in this outage (UNAVAILABLE_MAX_RETRIES); reset with reconnectAttempts. */
  unavailableRetries?: number;
}

/**
 * Optional module config mapping: config key -> module name
 */
const OPTIONAL_MODULE_MAP: Array<{
  name: AllModuleName;
  configKey: keyof SdkConfig;
  /** Config key holding an explicit table list (cf. `stdbCoreTables`). */
  tablesKey: keyof SdkConfig;
}> = [
  { name: 'org', configKey: 'stdbOrgModule', tablesKey: 'stdbOrgTables' },
  { name: 'simulator', configKey: 'stdbSimulatorModule', tablesKey: 'stdbSimulatorTables' },
  { name: 'connector', configKey: 'stdbConnectorModule', tablesKey: 'stdbConnectorTables' },
  { name: 'launcher', configKey: 'stdbLauncherModule', tablesKey: 'stdbLauncherTables' },
  { name: 'asset', configKey: 'stdbAssetModule', tablesKey: 'stdbAssetTables' },
  { name: 'bugReport', configKey: 'stdbBugReportModule', tablesKey: 'stdbBugReportTables' },
];

/**
 * SDK module key → schema-manifest module key. Identity for almost all modules;
 * only the two whose manifest key differs from the SDK name are listed. External
 * modules (registerExternalModule) have no manifest entry → the seatbelt returns
 * `inconclusive` and stays silent, which is correct.
 */
const MANIFEST_KEY_OVERRIDES: Record<string, string> = {
  multiplayer: 'mp',
  bugReport: 'bugreport',
};

/**
 * Connection Manager - handles all Spacetime connections with auto-reconnect
 */
export class ConnectionManager {
  private moduleStates: Map<ModuleKey, ModuleState> = new Map();
  private connections: SpacetimeConnections | null = null;
  private isShuttingDown = false;
  private onReconnectCallbacks: Array<(moduleName: ModuleKey) => unknown> = [];
  private onDisconnectCallbacks: Array<(event: ModuleDisconnectEvent) => unknown> = [];
  private config: SdkConfig;
  private logger: SdkLogger;
  private moduleConfigs: ModuleConfig[];
  /** Names registered via registerExternalModule (customer modules, not builtin/optional). */
  private externalModuleNames: Set<string> = new Set();
  /** `${name}:${db}` already schema-checked this process — skip re-checking on reconnect storms. */
  private schemaCheckedDbs: Set<string> = new Set();
  /** Drift found per `${name}:${db}`; keyed by db, so pointing a module at another db hides it. */
  private schemaDrift: Map<string, NonNullable<ModuleStatus['schemaDrift']>> = new Map();

  constructor(config: SdkConfig, logger?: SdkLogger) {
    this.config = config;
    this.logger = logger ?? defaultLogger;
    // Always register the 4 builtin modules — even with an empty moduleName,
    // they need to live in moduleConfigs so switch_org/switch_project can
    // later assign a real database name and bring them up.
    this.moduleConfigs = [
      {
        name: 'core',
        DbConnectionClass: CoreDbConnection,
        moduleName: config.stdbCoreModule ?? '',
        tableNames: config.stdbCoreTables ?? defaultTableNames('core', coreTables),
        tables: coreTables,
      },
      {
        name: 'telemetry',
        DbConnectionClass: TelemetryDbConnection,
        moduleName: config.stdbTelemetryModule ?? '',
        tableNames: config.stdbTelemetryTables ?? defaultTableNames('telemetry', telemetryTables),
        tables: telemetryTables,
      },
      {
        name: 'memory',
        DbConnectionClass: MemoryDbConnection,
        moduleName: config.stdbMemoryModule ?? '',
        tableNames: config.stdbMemoryTables ?? defaultTableNames('memory', memoryTables),
        tables: memoryTables,
      },
      {
        name: 'multiplayer',
        DbConnectionClass: MultiplayerDbConnection,
        moduleName: config.stdbMultiplayerModule ?? '',
        tableNames: config.stdbMultiplayerTables ?? defaultTableNames('multiplayer', multiplayerTables),
        tables: multiplayerTables,
      },
    ];
  }

  /**
   * Register an external / customer module by injecting its generated bindings.
   * The module is then managed exactly like a builtin: it connects during
   * `connect()`, re-subscribes, auto-reconnects with backoff, fires reconnect
   * callbacks, and is surfaced on the `SpacetimeConnections` object as
   * `connections[name]`. The SDK stays customer-agnostic — bindings are passed
   * in, never hardcoded.
   *
   * Call before `connect()` for the normal path. If called after `connect()` has
   * already run, the module is brought up immediately and patched into the live
   * connections object.
   *
   * Returns false (and warns) if the name collides with a builtin, an optional
   * module, or an already-registered module.
   */
  registerExternalModule(binding: ExternalModuleBinding): boolean {
    const name = binding.name;
    const isBuiltin = (['core', 'telemetry', 'memory', 'multiplayer'] as string[]).includes(name);
    const isOptional = OPTIONAL_MODULE_MAP.some((m) => m.name === name);
    if (isBuiltin || isOptional || this.moduleConfigs.some((c) => c.name === name)) {
      this.logger.warn(`registerExternalModule: name "${name}" collides with an existing module — skipping`);
      return false;
    }

    const tableNames = binding.tableNames ?? defaultTableNames(name, binding.tables);
    const cfg: ModuleConfig = {
      name,
      DbConnectionClass: binding.DbConnectionClass,
      moduleName: binding.moduleName ?? '',
      tableNames,
      tables: binding.tables,
    };
    this.moduleConfigs.push(cfg);
    this.externalModuleNames.add(name);
    this.logger.info(`Registered external module: ${name} (db: ${cfg.moduleName || '<none>'})`);

    // If connect() already ran, bring this module up now and patch the live
    // connections object (the normal path registers before connect()).
    if (this.connections) {
      this.moduleStates.set(name, {
        connection: null,
        isConnected: false,
        reconnectAttempts: 0,
        reconnectTimer: null,
        currentBackoffMs: INITIAL_BACKOFF_MS,
      });
      void this.connectModule(cfg)
        .then(() => {
          const state = this.moduleStates.get(name);
          if (this.connections && state?.connection) {
            (this.connections as unknown as Record<string, unknown>)[name] = state.connection;
          }
        })
        .catch((e) => this.logger.error(`External module ${name} connect failed: ${e}`));
    }

    return true;
  }

  /**
   * Dynamically import bindings for an optional module and build its config.
   * Returns null if the bindings aren't bundled (e.g. dist build) or the
   * module exposes no DbConnection class.
   */
  private async loadOptionalModuleBindings(name: ModuleKey, moduleName: string): Promise<ModuleConfig | null> {
    try {
      // Dynamic path must be opaque to esbuild to prevent glob rewriting
      const importPath = ['./generated/', name, '/index.js'].join('');
      const bindings = await import(/* @vite-ignore */ importPath);
      if (!bindings.DbConnection) return null;
      // The table override holds on a lazy registration (switchModules) too.
      const tablesKey = OPTIONAL_MODULE_MAP.find((m) => m.name === name)?.tablesKey;
      const override = tablesKey ? (this.config[tablesKey] as SubscriptionTable[] | undefined) : undefined;
      return {
        name,
        DbConnectionClass: bindings.DbConnection,
        moduleName,
        tableNames: override ?? defaultTableNames(name, bindings.tables),
        tables: bindings.tables,
      };
    } catch {
      return null;
    }
  }

  /**
   * Ensure a module is registered (config + state). For builtin modules this
   * is a no-op (they're registered in the constructor). For optional modules,
   * this lazily loads their generated bindings so switchModules can promote
   * them from "not yet known" to "connecting".
   */
  private async ensureModuleRegistered(name: ModuleKey, moduleName: string): Promise<boolean> {
    if (this.moduleConfigs.find((c) => c.name === name)) return true;

    if (!OPTIONAL_MODULE_MAP.find((m) => m.name === name)) return false;

    const cfg = await this.loadOptionalModuleBindings(name, moduleName);
    if (!cfg) {
      this.logger.warn(`Optional module ${name} bindings not available, cannot register`);
      return false;
    }

    this.moduleConfigs.push(cfg);
    this.moduleStates.set(name, {
      connection: null,
      isConnected: false,
      reconnectAttempts: 0,
      reconnectTimer: null,
      currentBackoffMs: INITIAL_BACKOFF_MS,
    });
    this.logger.info(`Registered optional module bindings: ${name}`);
    return true;
  }

  /**
   * Register a callback to be notified when a module reconnects.
   *
   * Callbacks are fired concurrently and NOT awaited — a slow one must not hold up
   * the other modules' reconnects. An async callback's rejection is caught and logged
   * (see notifyReconnect); it will not take the process down.
   */
  onReconnect(callback: (moduleName: ModuleKey) => unknown): void {
    this.onReconnectCallbacks.push(callback);
  }

  /**
   * Register a callback fired when a module's socket drops, BEFORE the retry
   * decision. `fatal: true` means the SDK closed it deliberately and this manager
   * will NOT reconnect — today that is schema drift, whose only cure is
   * regenerating bindings and redeploying.
   *
   * Exists because the builder's own `onDisconnect` slot is claimed internally, so
   * a consumer on the managed path could not observe a disconnect at all — the
   * reason reached a log line and nothing else, leaving `isModuleConnected()`
   * polling as the only signal. Distinguishing "bindings drifted, do not retry"
   * from "network blip" needs this plus `getStatus().connectionError`.
   *
   * Same delivery contract as onReconnect: concurrent, not awaited, throws and
   * rejections caught and logged.
   */
  onDisconnect(callback: (event: ModuleDisconnectEvent) => unknown): void {
    this.onDisconnectCallbacks.push(callback);
  }

  private notifyDisconnect(event: ModuleDisconnectEvent): void {
    for (const callback of this.onDisconnectCallbacks) {
      try {
        void Promise.resolve(callback(event)).catch((e) => {
          this.logger.error(`Disconnect callback error: ${e}`);
        });
      } catch (e) {
        this.logger.error(`Disconnect callback error: ${e}`);
      }
    }
  }

  /**
   * Fire the reconnect callbacks for a module. Handles BOTH a synchronous throw and a
   * rejected promise from an `async` callback — the latter used to escape as an
   * unhandled rejection (default-fatal in Node 15+), so one failed agent restart could
   * kill the whole container.
   */
  private notifyReconnect(moduleName: ModuleKey, context: string): void {
    for (const callback of this.onReconnectCallbacks) {
      try {
        void Promise.resolve(callback(moduleName)).catch((e) => {
          this.logger.error(`Reconnect callback error${context}: ${e}`);
        });
      } catch (e) {
        this.logger.error(`Reconnect callback error${context}: ${e}`);
      }
    }
  }

  /**
   * Get the current connections object
   */
  getConnections(): SpacetimeConnections | null {
    return this.connections;
  }

  /**
   * Get the SDK config
   */
  getConfig(): SdkConfig {
    return this.config;
  }

  /**
   * Store a refreshed token of the SAME identity. A live socket keeps its session:
   * the server checks `exp` only at the handshake, and every later connect reads
   * `config.stdbToken` through the token provider. Only a module that is down
   * re-dials now, so a backoff that a dead token grew does not hold it.
   * Re-dialling every socket per refresh re-sent each subscription every few
   * minutes per client and grew the server's memory.
   * Another identity or org is a move: `switchModules` / a new manager, not this.
   */
  async updateToken(newToken: string): Promise<void> {
    if (newToken === this.config.stdbToken) return;
    this.config.stdbToken = newToken;
    for (const { name, moduleName } of this.moduleConfigs) {
      if (moduleName && !this.isModuleConnected(name)) await this.manualReconnect(name);
    }
  }

  /**
   * Check if a specific module is connected
   */
  isModuleConnected(moduleName: ModuleKey): boolean {
    return this.moduleStates.get(moduleName)?.isConnected ?? false;
  }

  /**
   * Check if all configured modules are connected. A skipped built-in (empty
   * database name) counts as not connected, so a Core-only setup returns false.
   */
  isFullyConnected(): boolean {
    for (const moduleConfig of this.moduleConfigs) {
      if (!this.moduleStates.get(moduleConfig.name)?.isConnected) return false;
    }
    return true;
  }

  private clearViewRetries(state: ModuleState): void {
    for (const timer of state.viewRetryTimers?.values() ?? []) clearTimeout(timer);
    state.viewRetryTimers?.clear();
  }

  /**
   * Subscribe to one view in a batch of its own, so a refused view blinds only itself.
   * An empty energy account refuses the read ({@link isBudgetExceeded}): that is reported as
   * an error naming the cause and not retried, since the account does not refill by waiting
   * (the next connect asks again). Any other error retries with the capped backoff of the
   * main batch, since a view that lands with the next module update must come up unaided.
   */
  private subscribeView(
    moduleConfig: ModuleConfig,
    state: ModuleState,
    conn: any,
    entry: SubscriptionTable,
    retryMs?: number,
  ): void {
    const view = subscriptionTableName(entry);
    const label = `${moduleConfig.name}: view ${view} (db=${moduleConfig.moduleName})`;
    conn
      .subscriptionBuilder()
      .onApplied(() => {
        if (state.connection !== conn) return;
        state.viewErrors?.delete(view);
        markApplied(state.applied, [entry]);
        this.logger.info(`${label} subscribed`);
      })
      .onError((...args: unknown[]) => {
        // A late event of a replaced or closed connection says nothing about the module.
        if (state.connection !== conn) return;
        const error = args.length > 1 ? args[1] : args[0];
        const errorMsg = formatConnectionError(error);
        if (isBudgetExceeded(error)) {
          const message = `view ${view} not subscribed: the database's energy account is empty (no credits)`;
          (state.viewErrors ??= new Map()).set(view, message);
          this.logger.warn(`${moduleConfig.name}: ${message} (db=${moduleConfig.moduleName}): ${errorMsg}`);
          return;
        }
        this.logger.warn(`${label} subscription onError: ${errorMsg}`);
        // Keyed by query: two filtered entries of one view each retry.
        const retryKey = subscriptionQuery(entry);
        if (this.isShuttingDown || state.viewRetryTimers?.has(retryKey)) return;
        const next = Math.min((retryMs ?? 15_000) * 2, 300_000);
        this.logger.info(`${label}: retrying in ${Math.round(next / 1000)}s`);
        const timers = (state.viewRetryTimers ??= new Map());
        timers.set(
          retryKey,
          setTimeout(() => {
            timers.delete(retryKey);
            this.subscribeView(moduleConfig, state, conn, entry, next);
          }, next),
        );
      })
      .subscribe(buildSubscriptionQueries([entry]));
  }

  /**
   * Get connection status for all configured modules
   */
  getStatus(): Record<string, ModuleStatus> {
    const status = {} as Record<string, ModuleStatus>;
    for (const moduleConfig of this.moduleConfigs) {
      const state = this.moduleStates.get(moduleConfig.name);
      const drift = this.schemaDrift.get(`${moduleConfig.name}:${moduleConfig.moduleName}`);
      status[moduleConfig.name] = {
        isConnected: state?.isConnected ?? false,
        reconnectAttempts: state?.reconnectAttempts ?? 0,
        currentBackoffMs: state?.currentBackoffMs ?? INITIAL_BACKOFF_MS,
        ...(state?.subscriptionError && { subscriptionError: state.subscriptionError }),
        ...(state?.viewErrors?.size && { viewErrors: Object.fromEntries(state.viewErrors) }),
        ...(state?.fatalError && { fatalError: state.fatalError }),
        ...(state?.connectionError && { connectionError: state.connectionError }),
        ...(drift && { schemaDrift: drift }),
      };
    }
    return status;
  }

  /** True when any module gave up permanently (see `ModuleState.fatalError`).
   *  A health route should report unhealthy on this: the process is alive and
   *  idle, which no liveness probe catches on its own. */
  hasFatalError(): boolean {
    return [...this.moduleStates.values()].some((s) => s.fatalError !== undefined);
  }

  /** How long a module has been without a stable connection (ms), 0 while it has one.
   *  A connection younger than STABLE_CONNECTION_MS does not end the outage, as for
   *  the backoff (backoffAfterDisconnect), so a connect-then-drop loop keeps counting. */
  downForMs(moduleName: ModuleKey): number {
    const state = this.moduleStates.get(moduleName);
    if (state?.downSince === undefined) return 0;
    const now = Date.now();
    if (state.isConnected && state.connectedAt !== undefined && now - state.connectedAt >= STABLE_CONNECTION_MS) return 0;
    return now - state.downSince;
  }

  /**
   * Create initial connections to all modules
   */
  async connect(): Promise<SpacetimeConnections> {
    this.logger.info('Connecting to Spacetime modules...');
    this.isShuttingDown = false;

    // Try to load optional modules that have config values set
    for (const mod of OPTIONAL_MODULE_MAP) {
      const moduleName = this.config[mod.configKey] as string | undefined;
      if (!moduleName || this.moduleConfigs.some((c) => c.name === mod.name)) continue;

      const cfg = await this.loadOptionalModuleBindings(mod.name, moduleName);
      if (cfg) {
        this.moduleConfigs.push(cfg);
        this.logger.info(`Loaded optional module bindings: ${mod.name}`);
      } else {
        this.logger.warn(`Optional module ${mod.name} configured but bindings not available, skipping`);
      }
    }

    // A second connect() keeps the module states: a new state would orphan the
    // retry timer of the old one, and two retry chains would then run.
    for (const moduleConfig of this.moduleConfigs) {
      if (this.moduleStates.has(moduleConfig.name)) continue;
      this.moduleStates.set(moduleConfig.name, {
        connection: null,
        isConnected: false,
        reconnectAttempts: 0,
        reconnectTimer: null,
        currentBackoffMs: INITIAL_BACKOFF_MS,
      });
    }

    // Connect to all modules in parallel. A connected module stays as it is; any other
    // one gets a new attempt, which replaces an attempt or a retry still pending. Like
    // manualReconnect, the new attempt starts from the initial backoff.
    const configs = [...this.moduleConfigs];
    const results = await Promise.allSettled(
      configs.map((c) => {
        const state = this.moduleStates.get(c.name)!;
        if (state.isConnected) return Promise.resolve();
        state.currentBackoffMs = INITIAL_BACKOFF_MS;
        state.reconnectAttempts = 0;
        state.unavailableRetries = 0;
        return this.reconnectModule(c);
      }),
    );

    // Set the connections object even when a module failed: its retry puts the
    // connection in later (scheduleReconnect), and getConnections() must not stay null.
    // A failed module is left out, unless a retry has already connected it. Builtins
    // always have a key (null when skipped); other modules only with a connection.
    const builtinNames = new Set<ModuleKey>(['core', 'telemetry', 'memory', 'multiplayer']);
    const connections: Record<string, unknown> = {};
    configs.forEach((c, i) => {
      const state = this.moduleStates.get(c.name)!;
      const conn = results[i].status === 'fulfilled' || state.isConnected ? state.connection : undefined;
      if (conn || builtinNames.has(c.name)) connections[c.name] = conn;
    });
    this.connections = connections as unknown as SpacetimeConnections;

    const failed = results.find((r): r is PromiseRejectedResult => r.status === 'rejected');
    if (failed) throw failed.reason;

    this.logger.info(`All Spacetime connections established (${this.moduleConfigs.length} modules)`);

    return this.connections;
  }

  /**
   * Connect to a single module with reconnection handling
   */
  private async connectModule(moduleConfig: ModuleConfig): Promise<void> {
    // Skip modules with empty/unset database names
    if (!moduleConfig.moduleName) {
      this.logger.info(`Skipping ${moduleConfig.name} module (no database name configured)`);
      return;
    }

    const state = this.moduleStates.get(moduleConfig.name)!;
    // A new attempt starts clean: a fatal close of an earlier connection must not
    // stop this attempt's retries (failAttempt), and it re-fires if the cause is still there.
    state.fatalError = undefined;

    // A pending retry timer would race this attempt (connect() called again, or
    // manualReconnect while a backoff is armed). Clearing it here means exactly
    // one attempt is ever in flight per module.
    if (state.reconnectTimer) {
      clearTimeout(state.reconnectTimer);
      state.reconnectTimer = null;
    }
    // A subscribe retry closes over an earlier connection, and while it is armed this
    // attempt's own subscribe error cannot arm one.
    if (state.subscribeRetryTimer) {
      clearTimeout(state.subscribeRetryTimer);
      state.subscribeRetryTimer = null;
    }
    this.clearViewRetries(state);
    // A stable connection this attempt replaces ends here: its close is stale and never
    // reaches onDisconnect, so without this downForMs counts from an older drop.
    if (state.connectedAt !== undefined && Date.now() - state.connectedAt >= STABLE_CONNECTION_MS) state.downSince = Date.now();
    state.connectedAt = undefined;

    return new Promise((resolve, reject) => {
      let resolved = false;
      /** The server sent this socket its identity, i.e. the module's `client_connected` admitted it. */
      let gotIdentity = false;

      // A FIRST-connect failure used to reject and stop there, while every LATER
      // failure (onDisconnect) self-heals with backoff — so one transient error
      // at boot left the module permanently dead unless the caller remembered
      // `manualReconnect`, and `connect()`'s Promise.all turned that into a
      // whole-bring-up failure. Consumers that catch and carry on then run
      // forever against a module that will never come back (a downstream report: "the
      // viewer silently falls back to the grid world"). Retry from here too; the
      // promise still rejects, so callers keep their contract.
      // This attempt's connection; unset while build() runs. Once a later attempt
      // (reconnectModule, switchModules, updateToken) or a teardown replaced it, its
      // events say nothing about the module: they must not touch the shared state.
      let connection: unknown;
      const isStale = (): boolean => connection !== undefined && connection !== state.connection;

      // The database answered 503 (see UNAVAILABLE_RETRY_MS): re-arm the retry this failure
      // armed as a short one, from the backoff this attempt started with.
      const backoffAtStart = state.currentBackoffMs;
      const retrySoon = (): void => {
        if (isStale() || this.isShuttingDown || state.fatalError !== undefined || !state.reconnectTimer) return;
        if ((state.unavailableRetries ?? 0) >= UNAVAILABLE_MAX_RETRIES) return;
        state.unavailableRetries = (state.unavailableRetries ?? 0) + 1;
        state.currentBackoffMs = backoffAtStart;
        this.scheduleReconnect(moduleConfig, UNAVAILABLE_RETRY_MS);
      };

      const failAttempt = (error: Error): void => {
        if (resolved) return;
        resolved = true;
        clearTimeout(timeout);
        if (isStale()) {
          reject(error);
          return;
        }
        state.isConnected = false;
        state.downSince ??= Date.now();
        if (!this.isShuttingDown && state.fatalError === undefined) {
          this.scheduleReconnect(moduleConfig);
          // The next failure waits longer. onDisconnect does the same (backoffAfterDisconnect).
          state.currentBackoffMs = Math.min(state.currentBackoffMs * BACKOFF_MULTIPLIER, MAX_BACKOFF_MS);
        }
        reject(error);
      };

      const timeout = setTimeout(() => {
        failAttempt(new Error(`Connection timeout for ${moduleConfig.name}`));
      }, 30000);

      // Build connection using the typed DbConnection class
      connection = (moduleConfig.DbConnectionClass as typeof CoreDbConnection)
        .builder()
        .withUri(this.config.stdbUri)
        .withDatabaseName(moduleConfig.moduleName)
        // The first connect of this connection uses the current token. Upstream npm
        // `spacetimedb` asks the provider below only after one connect succeeded, so
        // without this a customer's own upstream-built DbConnection class connects
        // anonymously, and a module that checks the caller refuses it. An
        // empty token is passed as no token: the provider then refuses the attempt.
        .withToken(this.config.stdbToken || undefined)
        // Provider so every reconnect re-reads `config.stdbToken` — `updateToken()`
        // then actually reaches sockets that are mid-backoff, instead of them
        // replaying the token that was current when the builder was constructed.
        // Refusing (throwing) fails the attempt LOCALLY: no socket, no POST to
        // /v1/identity/websocket-token. The SDK keeps its retry cadence, so the
        // attempt after `updateToken()` just succeeds.
        // Missing-token only, deliberately: this package has no JWT decoder,
        // and service tokens are long/no-expiry. Relayed USER tokens (agent
        // project-pool) expire, but are renewed via `updateToken()` and bounded
        // by the pool's idle TTL.
        .withTokenProvider(() => {
          const token = this.config.stdbToken;
          if (!token) {
            throw new Error(`No auth token for ${moduleConfig.name} — connection attempt skipped`);
          }
          return token;
        })
        .onConnect((conn, identity, _token) => {
          gotIdentity = true;
          // This connection's own set: a late callback of a replaced connection fills only its old set.
          const applied = (state.applied = new Set<string>());
          this.logger.info(`Connected to ${moduleConfig.name} as ${identity.toHexString()}`);

          // Diagnostics only (fire-and-forget): warn if the baked bindings have drifted
          // from the live module. A missing/renamed table is what makes the subscription
          // below silently never apply → the 30s "Connection timeout for X" crash-loop.
          this.checkSchemaDrift(moduleConfig);

          // Reducer-only module (no tables to subscribe): stay connected, subscribe
          // to nothing. spacetimedb's subscribe([]) THROWS ("Subscriptions must have
          // at least one query"), so this must short-circuit rather than fall through.
          if (buildSubscriptionQueries(moduleConfig.tableNames).length === 0) {
            this.logger.info(`${moduleConfig.name}: no tables subscribed (reducer-only; db=${moduleConfig.moduleName})`);
            state.isConnected = true;
            state.connectedAt = Date.now();
            state.subscriptionError = undefined;
            state.connectionError = undefined;
            if (!resolved) {
              resolved = true;
              clearTimeout(timeout);
              resolve();
            }
            return;
          }

          // Subscribe to all tables — with SELF-HEALING retry. A failed query
          // (e.g. a view that only lands with the NEXT module update because
          // boot raced a module update) is retried, so the module is not left
          // partially blind until a manual reconnect.
          const trySubscribe = () => {
            state.subscribeRetryTimer = null;
            conn
              .subscriptionBuilder()
              .onApplied(() => {
                markApplied(applied, plan.main);
                state.isConnected = true;
                // A subscribe retry that applies does not make the socket young again.
                state.connectedAt ??= Date.now();
                // Backoff/attempts deliberately NOT reset here — a connection
                // only earns that by staying up (see backoffAfterDisconnect).
                state.subscriptionError = undefined;
                state.subscribeRetryMs = undefined;
                state.connectionError = undefined;

                this.logger.info(`${moduleConfig.name} subscriptions applied`);

                if (resolved) return;
                resolved = true;
                clearTimeout(timeout);
                resolve();
              })
              .onError((...args: unknown[]) => {
                const error = args.length > 1 ? args[1] : args[0];
                const errorMsg = formatConnectionError(error);
                state.subscriptionError = errorMsg;
                this.logger.warn(`${moduleConfig.name} subscription onError (db=${moduleConfig.moduleName}): ${errorMsg}`);

                // Resolve the connect promise so the caller doesn't hang 30s.
                // WS is live; some tables failed to subscribe — caller can inspect
                // subscriptionError via getStatus() to decide how to proceed.
                if (!resolved) {
                  resolved = true;
                  state.isConnected = true;
                  state.connectedAt = Date.now();
                  clearTimeout(timeout);
                  resolve();
                }

                // Retry with capped backoff (30s → 5 min) until it applies.
                // Duplicate SELECTs from a superseded successful subscription
                // are harmless (client cache dedups by PK).
                if (!this.isShuttingDown && !state.subscribeRetryTimer) {
                  state.subscribeRetryMs = Math.min((state.subscribeRetryMs ?? 15_000) * 2, 300_000);
                  this.logger.info(
                    `${moduleConfig.name}: retrying subscriptions in ${Math.round(state.subscribeRetryMs / 1000)}s`,
                  );
                  state.subscribeRetryTimer = setTimeout(trySubscribe, state.subscribeRetryMs);
                }
              })
              .subscribe(mainBatch);
          };
          const plan = planSubscriptions(moduleConfig.tableNames, viewTableNames(moduleConfig.tables));
          const mainBatch = buildSubscriptionQueries(plan.main);
          state.viewErrors = undefined;
          if (mainBatch.length) trySubscribe();
          else if (!resolved) {
            // A module of views only: each view settles itself below, none holds the connect.
            resolved = true;
            state.isConnected = true;
            state.connectedAt = Date.now();
            clearTimeout(timeout);
            resolve();
          }
          // No retry for these: a database that gains the table later is read
          // after the next reconnect, and a module update drops the socket.
          for (const table of plan.own) {
            conn
              .subscriptionBuilder()
              .onApplied(() => {
                markApplied(applied, [table]);
              })
              .onError((...args: unknown[]) =>
                this.logger.info(
                  `${moduleConfig.name}: ${subscriptionTableName(table)} not subscribed (db=${moduleConfig.moduleName}): ${formatConnectionError(args.length > 1 ? args[1] : args[0])}`,
                ),
              )
              .subscribe(buildSubscriptionQueries([table]));
          }
          for (const view of plan.views) this.subscribeView(moduleConfig, state, conn, view);
        })
        // The spacetimedb-sdk invokes this callback with TWO args — (ctx, error).
        // The previous single-param `(error)` bound to the ErrorContext, not the
        // error, so `String(error)` logged the useless `[object Object]` and the
        // real reason (e.g. a 401 from the /v1/identity/websocket-token exchange)
        // was silently dropped. Take the second arg and format it robustly.
        .onConnectError((_ctx, error) => {
          if (resolved || isStale()) return;
          const errorMsg = formatConnectionError(error);
          this.logger.error(`${moduleConfig.name} connection error (db=${moduleConfig.moduleName}): ${errorMsg}`);
          state.connectionError = errorMsg;
          failAttempt(new Error(`Connection error for ${moduleConfig.name} (db=${moduleConfig.moduleName}): ${errorMsg}`));
        })
        .onDisconnect((_conn, error) => {
          // Its isDisconnectRequested is our own disconnect(): without this guard every
          // token refresh or org move marked the module fatal.
          if (isStale()) return;
          state.isConnected = false;
          const aliveMs = state.connectedAt !== undefined ? Date.now() - state.connectedAt : undefined;
          state.connectedAt = undefined;
          const stable = aliveMs !== undefined && aliveMs >= STABLE_CONNECTION_MS;
          state.currentBackoffMs = backoffAfterDisconnect(aliveMs, state.currentBackoffMs);
          if (stable) state.reconnectAttempts = state.unavailableRetries = 0;
          if (stable || state.downSince === undefined) state.downSince = Date.now();

          // Retain the reason: Spacetime's whole contribution on a drifted-shape decode
          // is the "generated bindings are out of date" message, and before this it
          // reached a log line and nothing else — no consumer could branch on it.
          const reason = error ? formatConnectionError(error) : undefined;
          state.connectionError = reason;

          if (reason) {
            this.logger.warn(`Disconnected from ${moduleConfig.name} (db=${moduleConfig.moduleName}): ${reason}`);
          } else {
            this.logger.info(`Disconnected from ${moduleConfig.name}`);
          }

          // Closed before the identity message: the module may have refused this login, or the
          // database answered the upgrade with 503, and the socket carries neither. Ask once per
          // failed attempt (backoff paces it).
          const db = moduleConfig.moduleName;
          const token = this.config.stdbToken;
          const refusal =
            !gotIdentity && token && !this.isShuttingDown
              ? probeConnect(this.config.stdbUri, db, token).then((probe) => {
                  if (probe?.status === 503) retrySoon();
                  const message = probe?.refusal;
                  if (!message || state.isConnected || moduleConfig.moduleName !== db) return undefined;
                  state.connectionError = `${db} refused this login: ${message}`;
                  this.logger.error(`${moduleConfig.name}: ${state.connectionError}`);
                  return state.connectionError;
                })
              : Promise.resolve(undefined);

          // A close before this attempt settled ends the attempt: reject now, not at the
          // 30 s timeout. A client_connected refusal can arrive as this close alone.
          // The retry below stays the only one: failAttempt would arm a second.
          if (!resolved) {
            resolved = true;
            clearTimeout(timeout);
            void refusal.then((refused) =>
              reject(
                new Error(
                  `Connection closed for ${moduleConfig.name} (db=${db}): ${refused ?? reason ?? 'closed before the connection was ready'}`,
                ),
              ),
            );
          }

          // The SDK asked for this close itself — today that means a row of a
          // KNOWN table failed to decode (drifted shape: the module gained or
          // changed a column after these bindings were generated). Reconnecting
          // walks straight back into the same bytes, so this must not retry:
          // without the guard the old crash-loop becomes a silent RECONNECT loop
          // that hammers the server (cf. the WS-token rate-limit storms) while
          // the process looks alive. Not string-matched on the message — we read
          // the same flag Spacetime's own ConnectionManager checks, because ours
          // builds a FRESH DbConnection per attempt and never consults it.
          //
          // Recovery is regenerate-bindings + redeploy, not a retry. The reason
          // is surfaced via getStatus().fatalError so a health route can go
          // unhealthy instead of idling silently.
          const sdkRequestedClose = Boolean((_conn as { isDisconnectRequested?: boolean } | undefined)?.isDisconnectRequested);
          const fatal = sdkRequestedClose && !this.isShuttingDown;
          if (fatal) {
            state.fatalError = reason ?? 'connection closed by the SDK (no reason reported)';
            this.logger.error(
              `${moduleConfig.name} (db=${moduleConfig.moduleName}) will NOT reconnect: ${state.fatalError}. ` +
                `Regenerate bindings against the live module and redeploy — retrying cannot fix it.`,
            );
          }

          this.notifyDisconnect({
            moduleName: moduleConfig.name,
            databaseName: moduleConfig.moduleName,
            error: reason,
            fatal,
          });
          if (fatal) return;

          // Schedule reconnection if not shutting down
          if (!this.isShuttingDown) {
            this.scheduleReconnect(moduleConfig);
          }
        })
        .build();

      state.connection = connection;
    });
  }

  /**
   * Fire-and-forget seatbelt: compare the baked schema manifest for this module against
   * the LIVE module's schema (`GET /v1/database/{db}/schema?version=10`) and log ONE clear
   * warning if the bindings have drifted. Purely diagnostic — never blocks or fails connect.
   *
   * Why this exists: a table that's been renamed/removed server-side (e.g. the multiplayer
   * private-tables migration) is still in the client's generated bindings, so the
   * subscription includes a `SELECT * FROM <gone-table>` that never applies AND never errors
   * → the connect promise hangs to the 30s timeout and the agent crash-loops with an opaque
   * "Connection timeout for multiplayer". This turns that into a named cause.
   *
   * Deduped per `(module, db)` for the process lifetime (bindings don't change mid-run).
   * switchModules points a module at a new db → new key → re-checked. A module
   * update of the SAME db while connected is not re-checked; drift shows at startup.
   */
  private checkSchemaDrift(moduleConfig: ModuleConfig): void {
    if (!moduleConfig.moduleName) return;
    const dbKey = `${moduleConfig.name}:${moduleConfig.moduleName}`;
    if (this.schemaCheckedDbs.has(dbKey)) return;
    this.schemaCheckedDbs.add(dbKey);

    // config.stdbUri is the WS endpoint (wss://… / ws://…); the schema fetch is HTTP.
    const httpUri = this.config.stdbUri.replace(/^ws/, 'http');
    const manifestKey = MANIFEST_KEY_OVERRIDES[moduleConfig.name] ?? moduleConfig.name;

    void verifyModuleAgainstManifest(httpUri, moduleConfig.moduleName, this.config.stdbToken, manifestKey)
      .then((r) => {
        if (r.inconclusive || r.compatible) return;
        const parts: string[] = [];
        if (r.missingFromLive.length) parts.push(`missing on server=[${r.missingFromLive.join(', ')}]`);
        if (r.skewedTables.length) parts.push(`schema differs=[${r.skewedTables.join(', ')}]`);
        if (!parts.length) return; // only inconclusive tables — nothing actionable
        this.schemaDrift.set(dbKey, { missingOnServer: r.missingFromLive, differs: r.skewedTables });
        this.logger.warn(
          `${moduleConfig.name} bindings are OUT OF DATE vs live db '${moduleConfig.moduleName}': ` +
            `${parts.join('; ')} — regenerate bindings / republish the module. ` +
            `A table missing on the server makes this module's subscription never apply ` +
            `(→ "Connection timeout for ${moduleConfig.name}").`,
        );
      })
      .catch(() => {
        /* diagnostics only — never disrupt the connection */
      });
  }

  /**
   * Schedule a reconnection attempt with exponential backoff
   */
  private scheduleReconnect(moduleConfig: ModuleConfig, nominalMs?: number): void {
    const state = this.moduleStates.get(moduleConfig.name)!;

    // Clear any existing timer
    if (state.reconnectTimer) {
      clearTimeout(state.reconnectTimer);
    }

    state.reconnectAttempts++;
    // Equal-jitter (50–100% of nominal): one edge event drops EVERY module
    // socket at once, and identical deterministic backoffs retry them in
    // lockstep — a synchronized herd on the rate-limited
    // /v1/identity/websocket-token endpoint.
    // Never exceeds nominal, so tests waiting ≥ nominal stay valid.
    const backoffMs = Math.round(Math.min(nominalMs ?? state.currentBackoffMs, MAX_BACKOFF_MS) * (0.5 + Math.random() * 0.5));

    this.logger.info(
      `Scheduling reconnect for ${moduleConfig.name} in ${backoffMs / 1000}s (attempt ${state.reconnectAttempts})`,
    );

    state.reconnectTimer = setTimeout(async () => {
      if (this.isShuttingDown) return;

      this.logger.info(`Attempting to reconnect to ${moduleConfig.name}...`);

      const attempt = this.reconnectModule(moduleConfig);
      // build() runs synchronously, so this is the connection of this attempt.
      const attemptConnection = state.connection;
      try {
        await attempt;

        // Update the connections object
        if (this.connections) {
          (this.connections as unknown as Record<string, unknown>)[moduleConfig.name] = state.connection;
        }

        // Notify callbacks
        this.notifyReconnect(moduleConfig.name, '');
      } catch (error) {
        this.logger.error(`Reconnect failed for ${moduleConfig.name}: ${error}`);
        this.retryIfAttemptDidNot(moduleConfig, attemptConnection);
      }
    }, backoffMs);
  }

  /**
   * After a failed attempt: arm the next retry only when the attempt did not.
   * A failed attempt arms its own retry and sets the backoff (failAttempt, onDisconnect).
   * A second retry from the caller doubled the backoff twice per failure, and it could
   * reconnect a connection that a newer attempt had already opened, or retry a fatal module.
   */
  private retryIfAttemptDidNot(moduleConfig: ModuleConfig, attemptConnection: unknown): void {
    const state = this.moduleStates.get(moduleConfig.name)!;
    if (state.reconnectTimer || state.connection !== attemptConnection) return;
    if (state.fatalError !== undefined || this.isShuttingDown) return;
    state.currentBackoffMs = Math.min(state.currentBackoffMs * BACKOFF_MULTIPLIER, MAX_BACKOFF_MS);
    this.scheduleReconnect(moduleConfig);
  }

  /**
   * Reconnect to a single module
   */
  private async reconnectModule(moduleConfig: ModuleConfig): Promise<void> {
    const state = this.moduleStates.get(moduleConfig.name)!;

    // Disconnect old connection if it exists
    if (state.connection) {
      try {
        state.connection.disconnect();
      } catch {
        // Ignore disconnect errors
      }
    }

    // Create new connection
    await this.connectModule(moduleConfig);
  }

  /**
   * Manually trigger a reconnection for a specific module
   */
  async manualReconnect(moduleName: ModuleKey): Promise<boolean> {
    const moduleConfig = this.moduleConfigs.find((c) => c.name === moduleName);
    if (!moduleConfig) {
      this.logger.error(`Unknown module: ${moduleName}`);
      return false;
    }

    const state = this.moduleStates.get(moduleName)!;

    // Clear any pending reconnect timer
    if (state.reconnectTimer) {
      clearTimeout(state.reconnectTimer);
      state.reconnectTimer = null;
    }

    // Reset backoff
    state.currentBackoffMs = INITIAL_BACKOFF_MS;
    state.reconnectAttempts = 0;
    state.unavailableRetries = 0;

    const attempt = this.reconnectModule(moduleConfig);
    const attemptConnection = state.connection;
    try {
      await attempt;

      // Update the connections object
      if (this.connections) {
        (this.connections as unknown as Record<string, unknown>)[moduleName] = state.connection;
      }

      // The old connection is gone (updateToken comes here too): listeners bound to it
      // must re-attach. A module with no database has no connection to announce.
      if (moduleConfig.moduleName) this.notifyReconnect(moduleName, ' during manualReconnect');

      return true;
    } catch (error) {
      this.logger.error(`Manual reconnect failed for ${moduleName}: ${error}`);
      this.retryIfAttemptDidNot(moduleConfig, attemptConnection);
      return false;
    }
  }

  /**
   * Manually trigger reconnection for all modules
   */
  async manualReconnectAll(): Promise<{ success: ModuleKey[]; failed: ModuleKey[] }> {
    const success: ModuleKey[] = [];
    const failed: ModuleKey[] = [];

    for (const moduleConfig of this.moduleConfigs) {
      const result = await this.manualReconnect(moduleConfig.name);
      if (result) {
        success.push(moduleConfig.name);
      } else {
        failed.push(moduleConfig.name);
      }
    }

    return { success, failed };
  }

  /**
   * Switch database names for specific modules at runtime (e.g., org/project switching).
   * Modules not in newModuleMap stay connected unchanged.
   */
  async switchModules(newModuleMap: Partial<Record<ModuleKey, string>>): Promise<void> {
    const entries = Object.entries(newModuleMap) as Array<[ModuleKey, string]>;

    for (const [moduleName, newDbName] of entries) {
      // Lazily register modules we haven't seen yet (the MCP server starts
      // with no project, so core/telemetry/simulator/connector aren't in
      // moduleConfigs until switch_project lands).
      if (!this.moduleConfigs.find((c) => c.name === moduleName) && newDbName) {
        const ok = await this.ensureModuleRegistered(moduleName, newDbName);
        if (!ok) {
          this.logger.warn(`switchModules: cannot register module "${moduleName}", skipping`);
          continue;
        }
      }

      const moduleConfig = this.moduleConfigs.find((c) => c.name === moduleName);
      if (!moduleConfig) {
        this.logger.warn(`switchModules: unknown module "${moduleName}", skipping`);
        continue;
      }

      const state = this.moduleStates.get(moduleName);
      if (!state) {
        this.logger.warn(`switchModules: no state for module "${moduleName}", skipping`);
        continue;
      }

      // Skip if already connected to the same database
      if (moduleConfig.moduleName === newDbName && state.isConnected) {
        continue;
      }

      // Clear any pending reconnect timer
      if (state.reconnectTimer) {
        clearTimeout(state.reconnectTimer);
        state.reconnectTimer = null;
      }

      // Disconnect existing connection
      if (state.connection) {
        try {
          state.connection.disconnect();
        } catch {
          // Ignore disconnect errors
        }
        state.isConnected = false;
        state.connection = null;
      }
      // The errors were the old database's; an empty name never reaches connectModule.
      state.fatalError = undefined;
      state.connectionError = undefined;
      state.downSince = undefined;
      // The closed connection keeps its client cache: never leave it exposed
      // under this module's name, or a failed switch serves the old database's
      // rows as the new one's. A successful connect below sets it again.
      if (this.connections) {
        (this.connections as unknown as Record<string, unknown>)[moduleName] = undefined;
      }

      // Update the database name
      moduleConfig.moduleName = newDbName;

      // Reset backoff
      state.currentBackoffMs = INITIAL_BACKOFF_MS;
      state.reconnectAttempts = 0;
      state.unavailableRetries = 0;

      // Empty name signals "this org has no such DB" — leave torn down.
      if (!newDbName) continue;

      // Reconnect with the new database name
      try {
        await this.connectModule(moduleConfig);

        // Update the connections object
        if (this.connections) {
          (this.connections as unknown as Record<string, unknown>)[moduleName] = state.connection;
        }

        // Notify reconnect callbacks
        this.notifyReconnect(moduleName, ' during switchModules');
      } catch (error) {
        this.logger.error(`switchModules: failed to reconnect "${moduleName}" to "${newDbName}": ${error}`);
      }
    }
  }

  /**
   * True when `table` (its server name) is subscribed whole on `module`'s current
   * connection and that subscription applied, so the cache holds all its rows
   * (a filtered entry does not count). A tool reads such a table from the cache.
   */
  isTableCached(module: ModuleKey, table: string): boolean {
    const state = this.moduleStates.get(module);
    return !!state?.isConnected && state.applied?.has(table) === true;
  }

  /** True when `table` (its server name) is a view of `module` ({@link viewTableNames}): a one-off read never materializes one. */
  isView(module: ModuleKey, table: string): boolean {
    return viewTableNames(this.moduleConfigs.find((c) => c.name === module)?.tables).has(table);
  }

  /**
   * Get a map of module name -> database name for all configured modules
   */
  getModuleNames(): Record<string, string | undefined> {
    const result: Record<string, string | undefined> = {};
    for (const moduleConfig of this.moduleConfigs) {
      result[moduleConfig.name] = moduleConfig.moduleName;
    }
    return result;
  }

  /**
   * Gracefully disconnect from all modules
   */
  disconnect(): void {
    this.isShuttingDown = true;
    this.logger.info('Disconnecting from Spacetime modules...');

    // Clear all reconnect timers
    for (const moduleConfig of this.moduleConfigs) {
      const state = this.moduleStates.get(moduleConfig.name);
      if (!state) continue;

      if (state.reconnectTimer) {
        clearTimeout(state.reconnectTimer);
        state.reconnectTimer = null;
      }

      // An armed subscribe retry keeps the Node event loop alive after shutdown,
      // so the process never exits on its own and gets SIGKILLed. Fires whenever
      // a subscription never applies — i.e. the bindings-ahead-of-live-db case.
      if (state.subscribeRetryTimer) {
        clearTimeout(state.subscribeRetryTimer);
        state.subscribeRetryTimer = null;
      }
      this.clearViewRetries(state);

      if (state.connection) {
        try {
          state.connection.disconnect();
        } catch {
          // Ignore disconnect errors
        }
      }

      state.isConnected = false;
    }
  }
}
