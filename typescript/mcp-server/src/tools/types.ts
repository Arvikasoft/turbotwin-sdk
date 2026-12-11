/**
 * Shared types and helpers for MCP tools
 */

import {
  serializeForTool,
  type SpacetimeConnections,
  type ConnectionManager,
  type ReducerRegistry,
  type TableRegistry,
  type SdkConfig,
  type OnDemandTableNeeds,
  type OnDemandTables,
  readSnapshot,
  subscriptionQuery,
  subscriptionTableName,
  TELEMETRY_TABLE_NAMES,
} from '@turbotwin/sdk';

import type { OrgInfo } from '../org-resolver.js';
export type { OrgInfo };

export interface ToolContext {
  connections: SpacetimeConnections;
  connectionManager: ConnectionManager;
  reducerRegistry: ReducerRegistry;
  tableRegistry: TableRegistry;
  config: SdkConfig;
  presenceId: bigint | null;
  orgInfo: OrgInfo | null;
  serverUri: string;
  /** The current instance's platform control-plane db, resolved at startup from
   *  creds/env — NOT the static PLATFORM_DB const, which is only the default.
   *  Tools (switch_org, platform lookups) must use this so they hit the right
   *  instance's platform. Updated on an instance hot-switch. */
  platformDb: string;
  /** Why tools cannot run right now (login needed, still connecting…); cleared by a successful sync. */
  authError?: string;
  /** The login profile this session is bound to (TT_PROFILE, else `active` at start); session.ts bind() moves it. */
  profile?: string;
  /** Login profiles one of this server's own tools uses (a stored login for that tool alone): a target selector does not offer them. */
  reservedProfiles?: string[];
  /** switch_org's orgName lookup (platform operators). Set only where operator-tools.ts loads: the source checkout. */
  orgIdByName?: (orgName: string) => Promise<{ orgId: string } | { text: string }>;
  /** Run fn after any running sync (the connect chain). */
  serialize?: <T>(fn: () => Promise<T>) => Promise<T>;
  /** Re-sync with the bound login profile, or (with a name) re-bind the session to that profile atomically.
   *  Resolves to the reason it failed, or undefined. */
  resync?: (profile?: string) => Promise<string | undefined>;
  /** Subscribes the views a tool names in `needs`, per module, on the module's current connection (index.ts). */
  onDemand?: OnDemandTables;
}

/** MCP tool definition for registration */
export interface McpToolDef {
  name: string;
  description: string;
  inputSchema: any;
  /** Views the handler reads from the cache: a one-off read never materializes a view, so these are
   *  subscribed (and kept 5 minutes idle) before the handler runs. Plain tables are read one-off instead. */
  needs?: OnDemandTableNeeds;
  /** Plain tables the plugin UI polls through this tool: subscribed on demand without a wait (see {@link warm}). */
  warm?: OnDemandTableNeeds;
  handler: (args: Record<string, unknown>) => Promise<{ content: Array<{ type: 'text'; text: string }> }>;
}

/** Helper to create a text response */
export function textResult(text: string) {
  return { content: [{ type: 'text' as const, text }] };
}

/** The manager's standing subscription holds `table` (its server name) whole on `module`'s current connection. */
export const isStanding = (ctx: ToolContext, module: string, table: string): boolean =>
  ctx.connectionManager.isTableCached(module as Parameters<ConnectionManager['isTableCached']>[0], table);

/** The cache holds `table` whole: the standing subscription, or one a tool loaded on demand. */
export const isCached = (ctx: ToolContext, module: string, table: string): boolean =>
  isStanding(ctx, module, table) || (ctx.onDemand?.active() ?? []).some((s) => s.ready && s.module === module && s.sql === subscriptionQuery(table));

/** The telemetry value tables, as `warm`: get_recent_telemetry loads them, so the plugin UI's 5 s poll reads the cache. */
export const TELEMETRY_NEEDS: OnDemandTableNeeds = { telemetry: [...TELEMETRY_TABLE_NAMES] };

/**
 * The cache holds every telemetry value table: read the latest readings there (the plugin UI polls them every 5 s).
 * All or nothing: a telemetry database that lacks one value table (a module not yet updated) reads all 21 one-off
 * on every call while the other 20 stay subscribed. That costs time only until the module update adds the table.
 */
export const telemetryCached = (ctx: ToolContext): boolean => TELEMETRY_TABLE_NAMES.every((t) => isCached(ctx, 'telemetry', t));

/** `needs` of the connected modules, without the tables the standing subscription holds. */
function neededNow(ctx: ToolContext, needs: OnDemandTableNeeds): OnDemandTableNeeds {
  const conns = ctx.connections as unknown as Record<string, unknown> | undefined;
  return Object.fromEntries(
    Object.entries(needs).flatMap(([m, es]) => (conns?.[m] ? [[m, (es ?? []).filter((e) => !isStanding(ctx, m, subscriptionTableName(e)))]] : [])),
  );
}

const notLoadedNote = (what: string) => `Note: not loaded: ${what}. This answer may miss those rows; it does not mean there are none. Retry in a few seconds.`;

/**
 * Make `needs` readable in the cache. Returns a note naming each view that did not load,
 * or undefined when all did. A module with no connection is skipped: the handler says so.
 * A view the standing subscription holds is not subscribed again (that doubles the server's view work).
 */
export async function ensureNeeds(ctx: ToolContext, needs: OnDemandTableNeeds | undefined): Promise<string | undefined> {
  if (!needs || !ctx.onDemand) return undefined;
  const missed = (await ctx.onDemand.ensure(neededNow(ctx, needs))).filter((r) => r.result !== 'ready');
  if (missed.length === 0) return undefined;
  return notLoadedNote(missed.map((r) => `${r.module} ${r.table} (${r.result === 'timeout' ? 'still loading' : 'could not be subscribed'})`).join(', '));
}

/**
 * Start the on-demand subscriptions of plain tables the handler reads from the cache once they apply, and
 * one-off until then: never a wait, never a note (the one-off answer is complete). A poll every 5 s
 * then costs no read after the first.
 */
export function warm(ctx: ToolContext, tables: OnDemandTableNeeds | undefined): void {
  if (tables && ctx.onDemand) void ctx.onDemand.ensure(neededNow(ctx, tables), { timeoutMs: 0 });
}

/** The `needs` tables whose rows are not in the current cache: neither standing nor loaded on demand. */
function unloaded(ctx: ToolContext, needs: OnDemandTableNeeds): string[] {
  const ready = new Set((ctx.onDemand?.active() ?? []).filter((s) => s.ready).map((s) => `${s.module} ${s.table}`));
  return Object.entries(neededNow(ctx, needs)).flatMap(([m, es]) => (es ?? []).map((e) => `${m} ${subscriptionTableName(e)}`).filter((k) => !ready.has(k)));
}

/** One table's rows matching `where` (null = every row), read one-off on `conn`; undefined when the module has no such table. */
export async function readTable(conn: unknown, table: string, where: string | null): Promise<{ iter(): IterableIterator<any> } | undefined> {
  return (await readSnapshot(conn, { [table]: where })).db[table] as { iter(): IterableIterator<any> } | undefined;
}

/**
 * Run a tool: its views first (`needs`), then the handler. A view that did not load puts a note
 * before the answer, or before the error the handler throws; so does a view a reconnect dropped
 * while the handler ran (it read the new connection's cache, still empty).
 */
export async function runTool(ctx: ToolContext, tool: McpToolDef, args: Record<string, unknown>): ReturnType<McpToolDef['handler']> {
  warm(ctx, tool.warm);
  let note = await ensureNeeds(ctx, tool.needs);
  let result: Awaited<ReturnType<McpToolDef['handler']>>;
  try {
    result = await tool.handler(args);
  } catch (e) {
    if (note) throw new Error(`${note} ${e instanceof Error ? e.message : String(e)}`, { cause: e });
    throw e;
  }
  if (!note && tool.needs && ctx.onDemand) {
    const dropped = unloaded(ctx, tool.needs);
    if (dropped.length) note = notLoadedNote(`${dropped.join(', ')} (the connection changed while the tool ran)`);
  }
  return note ? { ...result, content: [{ type: 'text', text: note }, ...result.content] } : result;
}

import { z } from 'zod';

/** Shared module enum used across tool schemas (query_temporal). Every entry must
 *  resolve through `connectionManager.getModuleNames()`, which is where
 *  temporal-tools looks the database up. */
export const MODULE_ENUM = z.enum(['core', 'telemetry', 'memory', 'multiplayer', 'org', 'asset', 'simulator', 'connector', 'launcher', 'bugReport']);

/** Common list of primitive telemetry table names — single source in the SDK,
 *  derived from its canonical table inventory (all 19 primitive types; the
 *  local copy here was stuck at 6 and hid most of them). */
export { PRIMITIVE_TELEMETRY_TABLES } from '@turbotwin/sdk';

/** How long a reducer or procedure call may wait for its reply. A call in flight
 *  when its connection closes (a server restart) never settles: the SDK keeps no
 *  pending call to reject. Without this a tool hangs until the client gives up on
 *  the whole server. */
export const CALL_TIMEOUT_MS = 30_000;

async function bounded<T>(name: string, call: () => Promise<T>): Promise<T> {
  let timer: ReturnType<typeof setTimeout> | undefined;
  const late = new Promise<never>((_, reject) => {
    timer = setTimeout(
      () =>
        reject(
          new Error(
            `${name} timed out after ${CALL_TIMEOUT_MS / 1000} s (the connection may have closed; the server may still have run it, so check before you retry a write)`,
          ),
        ),
      CALL_TIMEOUT_MS,
    );
  });
  const result = Promise.resolve().then(call);
  result.catch(() => {}); // a late rejection after the timeout is not unhandled
  try {
    return await Promise.race([result, late]);
  } finally {
    clearTimeout(timer);
  }
}

/** The reducers or procedures view of a connection, each call bounded. */
function boundView(view: object): object {
  return new Proxy(view, {
    get(t, k) {
      const f = Reflect.get(t, k);
      return typeof f === 'function' ? (...a: unknown[]) => bounded(String(k), () => f(...a)) : f;
    },
  });
}

const boundConns = new WeakSet<object>();

/**
 * The connection record, with every reducer and procedure call bounded by
 * CALL_TIMEOUT_MS. Every place that sets ctx.connections goes through this. A
 * connection is wrapped at its first read, in place (other holders of it get the
 * bound too), so a module the manager reconnects into the record later is covered.
 */
export function boundCalls(connections: SpacetimeConnections): SpacetimeConnections {
  return new Proxy(connections, {
    get(t, k) {
      const conn = Reflect.get(t, k) as any;
      if (conn && typeof conn === 'object' && !boundConns.has(conn)) {
        boundConns.add(conn);
        if (conn.reducers) conn.reducers = boundView(conn.reducers);
        if (conn.procedures) conn.procedures = boundView(conn.procedures);
      }
      return conn;
    },
  });
}

/**
 * Invoke a `t.string()` procedure whose body is a `{ success, data, error }`
 * JSON envelope and resolve with `data` (port of awaitProcedureJson). Handles
 * the double-encoded case (JSON string inside JSON) some procedures return.
 */
export async function procedureJson<TData>(call: () => Promise<string>): Promise<TData> {
  const raw = await call();
  if (typeof raw !== 'string') {
    throw new Error(`procedureJson: expected string return, got ${typeof raw}`);
  }
  let parsed: unknown = JSON.parse(raw);
  if (typeof parsed === 'string') parsed = JSON.parse(parsed);
  const envelope = parsed as { success: boolean; data?: TData; error?: string };
  if (!envelope || typeof envelope !== 'object') {
    throw new Error('procedureJson: response did not match envelope shape');
  }
  if (!envelope.success) throw new Error(envelope.error ?? 'Procedure failed');
  return envelope.data as TData;
}

/** BigInt/Identity/AlgebraicValue-safe JSON serializer (delegates to SDK) */
export function safeJson(value: unknown): string {
  return JSON.stringify(serializeForTool(value), null, 2);
}
