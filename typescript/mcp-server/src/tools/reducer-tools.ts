/**
 * Reducer tools — MCP adapter over `@turbotwin/sdk`'s framework-free
 * `tool-handlers/reducer` layer, like memory-tools and twin-tools.
 *
 * All 4 tool bodies (search / get_info / call / list_by_module) +
 * schemas + descriptions live in the SDK. This file wraps them in the
 * MCP `McpToolDef` shape so tool return values arrive as
 * `{ content: [{ type: 'text', text }] }` via `textResult`.
 *
 * Behaviour improvements vs. pre-slice (documented in the shared
 * handler header + verified by the audit workflow):
 *
 *   - `call_reducer`'s `params` schema widened from `z.record(z.any())`
 *     to `z.union([z.record(z.any()), z.string()])` — LLMs that emit
 *     stringified JSON for params no longer get a zod-boundary
 *     rejection (ReducerRegistry.call parses strings internally).
 *
 * No behaviour changes for MCP:
 *   - Module enum was already the full 9-module set here (via
 *     `MODULE_ENUM` in `types.ts`); the shared schema mirrors that.
 *   - No `ReducerInvoker` / `awaitReducer` involved — ReducerRegistry.call
 *     awaits internally, matching pre-slice behaviour.
 *   - `ctx.connections` still passed unchanged to `handleCallReducer` —
 *     no caller-scoping (only the agent SDK scopes calls to the caller).
 */
import type { ToolContext, McpToolDef } from './types.js';
import { textResult } from './types.js';
import {
  DEFAULT_BLOCKED_REDUCERS,
  REDUCER_TOOL_SCHEMAS,
  REDUCER_TOOL_DESCRIPTIONS,
  handleSearchReducers,
  handleGetReducerInfo,
  handleCallReducer,
  handleListModuleReducers,
  type SearchReducersArgs,
  type GetReducerInfoArgs,
  type CallReducerArgs,
  type ListModuleReducersArgs,
} from '@turbotwin/sdk';

/**
 * What this server's `call_reducer` refuses: the SDK default, without
 * `DeployProjectWithOptions`. `CreateProject` gives a project its Core database
 * only, so a person's own agent needs that reducer to add Telemetry, Simulator
 * or Connector. The org module refuses a caller who is not an org admin. The
 * SDK default keeps the block, so an agent on the agent SDK cannot deploy.
 */
export const MCP_BLOCKED_REDUCERS = new Set([...DEFAULT_BLOCKED_REDUCERS].filter((name) => name !== 'DeployProjectWithOptions'));

export function createReducerTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'search_reducers',
      description: REDUCER_TOOL_DESCRIPTIONS.search_reducers,
      inputSchema: REDUCER_TOOL_SCHEMAS.search_reducers,
      handler: async (args) => textResult(handleSearchReducers(ctx.reducerRegistry, args as SearchReducersArgs)),
    },
    {
      name: 'get_reducer_info',
      description: REDUCER_TOOL_DESCRIPTIONS.get_reducer_info,
      inputSchema: REDUCER_TOOL_SCHEMAS.get_reducer_info,
      handler: async (args) => textResult(handleGetReducerInfo(ctx.reducerRegistry, args as GetReducerInfoArgs)),
    },
    {
      name: 'call_reducer',
      description: REDUCER_TOOL_DESCRIPTIONS.call_reducer,
      inputSchema: REDUCER_TOOL_SCHEMAS.call_reducer,
      // MCP has no caller-relay + no confirmGate — direct pass-through.
      // Matches pre-slice `await ctx.reducerRegistry.call(ctx.connections, ...)`
      // byte-for-byte.
      handler: async (args) => textResult(await handleCallReducer(ctx.reducerRegistry, ctx.connections, args as CallReducerArgs)),
    },
    {
      name: 'list_module_reducers',
      description: REDUCER_TOOL_DESCRIPTIONS.list_module_reducers,
      inputSchema: REDUCER_TOOL_SCHEMAS.list_module_reducers,
      handler: async (args) => textResult(handleListModuleReducers(ctx.reducerRegistry, args as ListModuleReducersArgs)),
    },
  ];
}
