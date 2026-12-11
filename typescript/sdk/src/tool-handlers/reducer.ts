/**
 * Framework-free reducer tool handlers — shared logic between the MCP
 * server's reducer tools and the agent SDK's reducer tools.
 *
 *   1. **No `ReducerInvoker`**. `ReducerRegistry.call` awaits the reducer
 *      and catches its error envelope itself, so the handlers need no
 *      strategy param. `ReducerRegistry.call` has no bounded wait.
 *
 *   2. **`call_reducer` is split.** The shared handler is a 3-line
 *      `registry.call + serialize`. All security / UX policy stays in
 *      the agent SDK adapter:
 *        - `routeReducer(...)` + `resolveCallerConnections()` refusal
 *          branch
 *        - `confirmGate.request(description, execute)` deferral
 *          (one-click confirm of destructive calls)
 *      These are agent-only concerns; in the SDK package they would be a
 *      foot-gun (an SDK user could set `resolveCallerConnections` from a
 *      non-agent context and invert the caller-scoping). Also exports
 *      `invokeReducerRaw` so the confirmGate's deferred `execute()` can
 *      call the raw envelope without re-implementing registry.call.
 *
 *   3. **`params`** is `z.union([z.record(z.string(), z.any()), z.string()])`:
 *      `ReducerRegistry.call` parses a JSON string itself, so a model that
 *      sends stringified JSON for `params` succeeds.
 *
 *   4. **`module` enum has all 9 modules**, the set
 *      `ReducerRegistry.loadDocs` indexes (org / simulator / connector /
 *      launcher / bugReport included).
 *
 * Adapter-only concerns:
 *   - MCP server: `textResult()` wrapping, `McpToolDef` shape.
 *   - Agent SDK: `tool()` factory, `ReducerRegistryToolsOptions`
 *     (registry / resolveCallerConnections / agentPrivilegedReducers
 *     / callerScopedModules / confirmGate), routeReducer pre-flight,
 *     confirmGate defer, legacy positional-registry overload.
 */
import { z } from 'zod';
import { ReducerRegistry } from '../reducer-registry.js';
import { serializeForTool } from '../types.js';
import type { SpacetimeConnections } from '../connection.js';

// ─────────────────────────────────────────────────────────────────────────────
// Shared serializer — BigInt / Identity / AlgebraicValue / TimestampMicros
// safe via `serializeForTool`. Pretty-printed (2-space indent): easier
// for a model to read.
// ─────────────────────────────────────────────────────────────────────────────

function safeStringify(v: unknown): string {
  return JSON.stringify(serializeForTool(v), null, 2);
}

// ─────────────────────────────────────────────────────────────────────────────
// Module enum — the full 9-module set, every module ReducerRegistry indexes.
// ─────────────────────────────────────────────────────────────────────────────

export const REDUCER_MODULE_ENUM = z.enum([
  'core',
  'telemetry',
  'memory',
  'multiplayer',
  'org',
  'simulator',
  'connector',
  'launcher',
  'bugReport',
]);

// ─────────────────────────────────────────────────────────────────────────────
// Zod schemas — `.optional().nullable()` uniformly for LangChain/OpenAI
// tool-call compat. Defaults live in the handler body (`?? 10`) NOT via
// `.default()`, because `.default()` fires only for `undefined` and
// `.nullable()` allows explicit `null` through, which would leave
// `limit` null. Same pattern as memory.ts and twin.ts.
// ─────────────────────────────────────────────────────────────────────────────

export const REDUCER_TOOL_SCHEMAS = {
  search_reducers: z.object({
    query: z.string().describe('Keywords to search for (e.g., "create twin", "telemetry stream", "update property")'),
    module: REDUCER_MODULE_ENUM.optional().nullable().describe('Filter by module'),
    limit: z.number().optional().nullable().describe('Maximum results to return (default 10)'),
  }),
  get_reducer_info: z.object({
    name: z.string().describe('Name of the reducer (e.g., "AddTwin", "CreateNewStream")'),
  }),
  call_reducer: z.object({
    reducerName: z.string().describe('Name of the reducer to call (e.g., "AddTwin")'),
    params: z
      .union([z.record(z.string(), z.any()), z.string()])
      .describe('Parameters as an object matching the reducer signature, or a JSON string'),
  }),
  list_module_reducers: z.object({
    module: REDUCER_MODULE_ENUM.describe('Module to list reducers for'),
  }),
} as const;

export const REDUCER_TOOL_DESCRIPTIONS = {
  search_reducers:
    'Search for SpacetimeDB reducers (write operations) by keyword. Use this to find the right reducer for creating twins, updating properties, managing telemetry streams, etc. Returns reducer names, modules, summaries, and parameter lists.',
  get_reducer_info:
    "Look up a reducer's parameter names, types, and descriptions. Use after search_reducers. LOOKUP ONLY — this does NOT perform the operation. Once you have the parameters you must still call call_reducer to actually execute it.",
  call_reducer:
    'Execute a SpacetimeDB reducer. This is the ONLY way to create, update, or delete anything — a request to add/create/update/delete is NOT fulfilled until this runs, and querying a table afterwards is not a substitute for running it. Discover the reducer and its parameters with search_reducers and get_reducer_info first, then call this to perform the write.',
  list_module_reducers:
    'List all reducers in a SpacetimeDB module, grouped by category (Twins, Models, Properties, Relationships, Telemetry, Auth, etc). Use this to explore what operations are available.',
} as const;

export type ReducerToolName = keyof typeof REDUCER_TOOL_DESCRIPTIONS;

// ─────────────────────────────────────────────────────────────────────────────
// Arg types
// ─────────────────────────────────────────────────────────────────────────────

export type SearchReducersArgs = z.infer<typeof REDUCER_TOOL_SCHEMAS.search_reducers>;
export type GetReducerInfoArgs = z.infer<typeof REDUCER_TOOL_SCHEMAS.get_reducer_info>;
export type CallReducerArgs = z.infer<typeof REDUCER_TOOL_SCHEMAS.call_reducer>;
export type ListModuleReducersArgs = z.infer<typeof REDUCER_TOOL_SCHEMAS.list_module_reducers>;

/** Envelope returned by `ReducerRegistry.call`. Surfaced here for adapters
 *  (specifically agent-SDK's confirmGate deferred `execute()`) that want to
 *  format the envelope themselves. */
export type CallReducerEnvelope = Awaited<ReturnType<ReducerRegistry['call']>>;

// ─────────────────────────────────────────────────────────────────────────────
// Handlers
// ─────────────────────────────────────────────────────────────────────────────

/** search_reducers — read-only. */
export function handleSearchReducers(registry: ReducerRegistry, args: SearchReducersArgs): string {
  const { query, module, limit } = args;
  const results = registry.search(query, module ?? undefined, limit ?? 10);
  if (results.length === 0) {
    return `No reducers found matching "${query}". Try different keywords or browse by module using list_module_reducers.`;
  }
  return safeStringify({
    count: results.length,
    reducers: results.map((r) => ({
      name: r.name,
      module: r.module,
      summary: r.summary,
      params: r.params,
    })),
  });
}

/** get_reducer_info — read-only. */
export function handleGetReducerInfo(registry: ReducerRegistry, args: GetReducerInfoArgs): string {
  const { name } = args;
  const reducer = registry.getDetails(name);
  if (!reducer) {
    return `Reducer "${name}" not found. Use search_reducers to find available reducers.`;
  }
  return safeStringify({
    name: reducer.name,
    module: reducer.module,
    summary: reducer.summary,
    parameters: reducer.paramDetails,
  });
}

/**
 * call_reducer — write. Thin `registry.call + serialize` wrapper.
 *
 * The MCP adapter calls this directly with `ctx.connections`. The agent-SDK
 * adapter runs its `routeReducer` + optional `confirmGate` pre-flight FIRST,
 * then either calls this handler (for direct execution) or defers via
 * `confirmGate.request(description, () => invokeReducerRaw(...) then stringify)`.
 * The pre-flight policy machinery (caller-scoped routing, resolver refusal,
 * confirm gate) stays adapter-side because it is agent-SDK-only.
 */
export async function handleCallReducer(
  registry: ReducerRegistry,
  connections: SpacetimeConnections,
  args: CallReducerArgs,
): Promise<string> {
  const envelope = await invokeReducerRaw(registry, connections, args);
  return safeStringify(envelope);
}

/** Raw envelope form of `handleCallReducer` — same call, no serialization.
 *  Exposed for agent-SDK's confirmGate deferred `execute()` which needs to
 *  bind the (already-routed) connection into the closure and stringify at
 *  the deferred callsite. */
export async function invokeReducerRaw(
  registry: ReducerRegistry,
  connections: SpacetimeConnections,
  args: CallReducerArgs,
): Promise<CallReducerEnvelope> {
  const { reducerName, params } = args;
  return registry.call(connections, reducerName, params);
}

/** list_module_reducers — read-only. */
export function handleListModuleReducers(registry: ReducerRegistry, args: ListModuleReducersArgs): string {
  const { module } = args;
  const result = registry.listByModule(module);
  return safeStringify({ module, ...result });
}
