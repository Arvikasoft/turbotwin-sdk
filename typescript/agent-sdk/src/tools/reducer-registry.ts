/**
 * Reducer Registry Tools — LangChain adapter over `@turbotwin/sdk`'s
 * framework-free `tool-handlers/reducer` layer.
 *
 * The 4 tool handler bodies + schemas + descriptions live in the SDK.
 * This file wraps them in LangChain's `tool()` factory and, for
 * `call_reducer`, layers in the agent-SDK-only security / UX policy
 * that MUST stay per-consumer:
 *
 *   - `routeReducer(...)` + `resolveCallerConnections()` refusal branch
 *     — confused-deputy protection. Only agent-SDK has a
 *     chat-caller-vs-agent identity split; MCP always runs on
 *     `ctx.connections`. Baking this into the shared handler would
 *     create a security foot-gun (an SDK user could inadvertently set
 *     `resolveCallerConnections` from a non-agent context and invert
 *     the caller-scoping).
 *
 *   - `confirmGate.request(description, execute)` deferred one-click
 *     confirmation. Reducers in `confirmGate.required`
 *     are NOT executed on first call; instead the prepared invocation
 *     (with the already-routed connection closed over) is stashed and
 *     the human is shown a Confirm prompt. MCP has no analogue.
 *
 * Behaviour changes vs. pre-slice (all bug-fixes flagged in the shared
 * handler header):
 *
 *   - `search_reducers` / `list_module_reducers` module enum widened
 *     from 4 to the full module set (adds org / simulator / connector /
 *     launcher). Pre-slice SDK schema rejected these at the zod
 *     boundary even though `ReducerRegistry.loadDocs` indexes them.
 *   - `limit` schemas no longer use `.default(N)` (which fires only
 *     for `undefined`, not `null` — LangChain's explicit-null path
 *     used to collapse `limit` to 0). Default now lives in the
 *     handler body as `?? N`.
 *
 * Behaviour preserved verbatim:
 *   - The `ReducerRegistryToolsOptions` interface + all 5 options
 *     (registry / resolveCallerConnections / agentPrivilegedReducers /
 *     callerScopedModules / confirmGate).
 *   - The legacy positional-registry overload
 *     (`createReducerRegistryTools(connections, registry)`).
 *   - `normReducerName(s)` = `s.toLowerCase().replace(/_/g, '')` for
 *     underscore/case-insensitive confirmGate lookups.
 *   - The exact refusal string when `resolveCallerConnections` returns
 *     null and the exact confirmGate description shape.
 *   - Fallback to a fresh `ReducerRegistry` when no `registry` is passed
 *     (worth revisiting as a foot-gun in a follow-up). It
 *     also blocks the bulk writers
 *     (`AGENT_BLOCKED_BULK_REDUCERS`): bulk work goes to Import Studio.
 */

import { tool } from '@langchain/core/tools';
import {
  ReducerRegistry,
  DEFAULT_BLOCKED_REDUCERS,
  AGENT_BLOCKED_BULK_REDUCERS,
  REDUCER_TOOL_SCHEMAS,
  REDUCER_TOOL_DESCRIPTIONS,
  handleSearchReducers,
  handleGetReducerInfo,
  handleCallReducer,
  invokeReducerRaw,
  handleListModuleReducers,
  serializeForTool,
  type SpacetimeConnections,
} from '@turbotwin/sdk';
import {
  awaitReducer,
  routeReducer,
  DEFAULT_CALLER_SCOPED_MODULES,
  type CallerConnectionResolver,
} from './reducer-helpers.js';
import { getCurrentAgentContext } from '../base-agent.js';

/** BigInt / Identity / Timestamp / AlgebraicValue-safe JSON serializer
 *  for the caller-refusal envelope and confirmGate description.
 *  Delegates to the SDK's `serializeForTool` — same pattern as
 *  connection-tools.ts / multiplayer-tools.ts. Strict superset of the
 *  pre-slice BigInt-only replacer. */
const safeJson = (v: unknown): string => JSON.stringify(serializeForTool(v));

/**
 * call_reducer runs per turn (one AgentCallContext per reply, as in
 * edit-provenance). Past the cap a single-row reducer is being looped over a
 * list: the same bulk write AGENT_BLOCKED_BULK_REDUCERS refuses, with the block
 * stepped around, and the turn would otherwise end at the recursion limit
 * after a partial import. No context (a direct query) = no cap.
 */
const MAX_REDUCER_CALLS_PER_TURN = 10;
const turnReducerCalls = new WeakMap<object, number>();
const TURN_CAP_REFUSAL =
  `Refused: ${MAX_REDUCER_CALLS_PER_TURN} writes in one turn is the limit, and more rows than that are a bulk write, which an agent cannot run.` +
  ' Ask the user to do it in TurboTwin: Import Studio handles bulk twins, relationships and models, with a preview they apply.' +
  ' The writes before this one stand; tell the user which ran.';

export interface ReducerRegistryToolsOptions {
  /** Reuse an existing registry (else a fresh one is built that also blocks
   *  `AGENT_BLOCKED_BULK_REDUCERS`). */
  registry?: ReducerRegistry;
  /**
   * When provided, `call_reducer` runs caller-scoped-module writes on the
   * CALLER's connection so server RBAC checks the human. If it returns
   * `null` the call is refused, never run as the agent.
   */
  resolveCallerConnections?: CallerConnectionResolver;
  /**
   * Reducers that must always run on the AGENT's connection even when a caller
   * resolver is set — the onboarding / provisioning carve-out for operations the
   * agent is legitimately empowered to perform on the user's behalf (e.g.
   * an onboarding agent calls reducers the user has no direct access to).
   * Matched case-insensitively.
   */
  agentPrivilegedReducers?: Iterable<string>;
  /**
   * Modules routed to the caller. Defaults to `core` + `telemetry`. The literal
   * `'all'` routes EVERY call to the caller — any module, qualified or not,
   * including ones the registry cannot name (unknown modules otherwise fall back
   * to the agent). Only `agentPrivilegedReducers` stay on the agent.
   */
  callerScopedModules?: Iterable<string>;
  /**
   * One-click destructive-op confirmation: reducers in
   * `required` are NOT executed on first call — `request` stashes the prepared
   * call and shows the user a deterministic Confirm prompt; the string it
   * returns is handed to the LLM. Pair with `blockedWithConfirmCarveOut` on the
   * registry's blocked set, or the deferred call will still be blocked.
   */
  confirmGate?: {
    required: ReadonlySet<string>;
    request: (description: string, execute: () => Promise<string>) => Promise<string>;
  };
}

/**
 * Create the reducer search and call tools.
 *
 * The second argument accepts either an options object or (legacy) a bare
 * `ReducerRegistry`.
 */
export function createReducerRegistryTools(
  connections: SpacetimeConnections,
  optionsOrRegistry?: ReducerRegistryToolsOptions | ReducerRegistry,
) {
  const options: ReducerRegistryToolsOptions =
    optionsOrRegistry instanceof ReducerRegistry ? { registry: optionsOrRegistry } : (optionsOrRegistry ?? {});
  const reducerRegistry =
    options.registry ??
    new ReducerRegistry({
      blockedReducers: new Set([...DEFAULT_BLOCKED_REDUCERS, ...AGENT_BLOCKED_BULK_REDUCERS]),
    });
  const resolveCallerConnections = options.resolveCallerConnections;
  const agentPrivileged = new Set([...(options.agentPrivilegedReducers ?? [])].map((r) => r.toLowerCase()));
  const callerScopedModules = options.callerScopedModules
    ? new Set(options.callerScopedModules)
    : DEFAULT_CALLER_SCOPED_MODULES;
  const confirmGate = options.confirmGate;
  // Underscore/case-insensitive (models mix DeleteAnnotation / delete_annotation).
  const normReducerName = (s: string): string => s.toLowerCase().replace(/_/g, '');
  const confirmRequired = new Set([...(confirmGate?.required ?? [])].map(normReducerName));

  const searchReducersTool = tool(async (args) => handleSearchReducers(reducerRegistry, args), {
    name: 'search_reducers',
    description: REDUCER_TOOL_DESCRIPTIONS.search_reducers,
    schema: REDUCER_TOOL_SCHEMAS.search_reducers,
  });

  const getReducerInfo = tool(async (args) => handleGetReducerInfo(reducerRegistry, args), {
    name: 'get_reducer_info',
    description: REDUCER_TOOL_DESCRIPTIONS.get_reducer_info,
    schema: REDUCER_TOOL_SCHEMAS.get_reducer_info,
  });

  const callReducer = tool(
    async ({ reducerName, params }) => {
      const turn = getCurrentAgentContext();
      if (turn) {
        const n = (turnReducerCalls.get(turn) ?? 0) + 1;
        turnReducerCalls.set(turn, n);
        if (n > MAX_REDUCER_CALLS_PER_TURN) return safeJson({ success: false, error: TURN_CAP_REFUSAL });
      }
      // The registry accepts a "module:Reducer" qualifier; routing, the
      // privileged carve-out and the confirm gate must all see the BARE name,
      // or the qualifier bypasses them (getDetails('org:X') is null → agent).
      const sep = reducerName.indexOf(':');
      const bare = sep > 0 ? reducerName.slice(sep + 1) : reducerName;
      const module = sep > 0 ? reducerName.slice(0, sep) : reducerRegistry.getDetails(bare)?.module;
      // Route caller-scoped-module writes to the CALLER's connection
      // so server RBAC checks the human, not the agent's privileged token. The
      // agent-privileged allowlist (onboarding) and mp/memory stay on the agent.
      const route = routeReducer({
        // 'all' → every module (incl. unknown) is caller-scoped.
        module: callerScopedModules.has('all') ? 'all' : module,
        reducerName: bare,
        hasResolver: !!resolveCallerConnections,
        agentPrivileged,
        callerScopedModules,
      });
      let conns = connections;
      if (route === 'caller') {
        const caller = await resolveCallerConnections!();
        if (!caller || typeof caller === 'string') {
          return safeJson({
            success: false,
            error: caller
              ? `Refused: I could not run this as you: ${caller} No changes were made.`
              : 'Refused: I could not verify your permissions to run this (are you still connected?). No changes were made.',
          });
        }
        if (module && !caller[module]) {
          return safeJson({
            success: false,
            error: `I can only run this as you, on the project you have open. This reducer belongs to the ${module} module, which I cannot reach on your behalf, so no changes were made. That is my limit, not a sign that you lack permission: do it yourself in the web app (the Assets page for the asset library; the org admin pages for members, tokens, deployments and billing).`,
          });
        }
        conns = caller;
      }
      // Destructive ops behind the confirm gate: stash the prepared call
      // (connection already routed) and show the user a one-click prompt —
      // the LLM never executes these directly. boundConns preserves the
      // routing decision inside the deferred closure so the caller resolver
      // can't return null after the user clicked Confirm and produce a
      // silent no-op.
      if (confirmGate && confirmRequired.has(normReducerName(bare))) {
        const boundConns = conns;
        const description = `${reducerName}(${typeof params === 'string' ? params : safeJson(params)})`;
        return confirmGate.request(description, async () => {
          const envelope = await awaitReducer(
            () => invokeReducerRaw(reducerRegistry, boundConns, { reducerName, params }),
            reducerName,
          );
          return safeJson(envelope);
        });
      }
      // Bounded: a call on a dropped socket is never answered.
      return awaitReducer(() => handleCallReducer(reducerRegistry, conns, { reducerName, params }), reducerName).catch(
        (err: unknown) => safeJson({ success: false, error: err instanceof Error ? err.message : String(err) }),
      );
    },
    {
      name: 'call_reducer',
      description: REDUCER_TOOL_DESCRIPTIONS.call_reducer,
      schema: REDUCER_TOOL_SCHEMAS.call_reducer,
    },
  );

  const listModuleReducers = tool(async (args) => handleListModuleReducers(reducerRegistry, args), {
    name: 'list_module_reducers',
    description: REDUCER_TOOL_DESCRIPTIONS.list_module_reducers,
    schema: REDUCER_TOOL_SCHEMAS.list_module_reducers,
  });

  return [searchReducersTool, getReducerInfo, callReducer, listModuleReducers];
}
