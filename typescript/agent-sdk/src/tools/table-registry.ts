/**
 * Table Registry Tools — LangChain adapter over `@turbotwin/sdk`'s
 * framework-free `tool-handlers/table` layer. Extracted per
 * (follows the memory / twin / reducer handler extractions).
 *
 * All 5 tool bodies (list / get_info / query / search / stats) +
 * schemas + descriptions live in the SDK. This file wraps them in
 * LangChain's `tool()` factory.
 *
 * Behaviour changes vs. pre-slice (all bug-fixes flagged in the
 * shared handler header):
 *
 *   - **Module enum widened from 4 to the full module set.** Pre-slice
 *     inline enum rejected `org` / `simulator` / `connector` / `launcher`
 *     at the zod boundary even though `TableRegistry` accepts them.
 *   - **`query_table` schema widened 3-param → 8-param superset.**
 *     Pre-slice hid 5 registry capabilities from LangChain agents
 *     (`filters[]`, `fields[]`, `sortBy`, `sortOrder`, `offset`).
 *     Strict-superset upgrade — LangChain callers gain access.
 *   - **`.nullable().default(N)` landmine removed.** Handler now
 *     resolves defaults with `?? 50` / `?? 10` / `?? 0` / `?? 'asc'`
 *     so explicit `null` from LangChain no longer collapses limit
 *     to 0.
 *   - **Output serializer upgraded** from BigInt-only `safeJson`
 *     to `serializeForTool`-backed pretty-print. Strict superset
 *     (now handles Identity / TimestampMicros / AlgebraicValue).
 *     Visible format change: compact → 2-space indent.
 *
 * Caller-scoped reads (`options.resolveReadConnections`): every call reads the
 * ASKING user's core + telemetry only — never the agent's own org / mp / memory
 * caches (which hold my_chat_messages, my_memory_files, admin_user, …). A miss
 * → `callerReadRefusal`. Those connections subscribe no project rows, so each
 * tool runs the SDK's one-off handler (`handle*OneOff`, tool-handlers/table.ts):
 * rows per call with one-off queries, row counts as the asker
 * (`options.countRows`: HTTP /sql `COUNT(*)`).
 * Without the option both overloads behave exactly as before.
 */

import { tool } from '@langchain/core/tools';
import {
  TableRegistry,
  countOverHttp,
  type RowCounter,
  type SpacetimeConnections,
  TABLE_TOOL_SCHEMAS,
  TABLE_TOOL_DESCRIPTIONS,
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
} from '@turbotwin/sdk';
import type { CallerConnectionResolver } from './reducer-helpers.js';
import { callerReadRefusal } from './twin-tools.js';

export { countOverHttp, type RowCounter };

/**
 * Create table registry tools for querying SpacetimeDB tables.
 *
 * Accepts either a live `SpacetimeConnections` (backward-compat —
 * the registry is constructed here and captured for the tool's
 * lifetime, so the caller MUST re-create the tool set after an
 * org switch) or an already-constructed `TableRegistry` (prefer
 * this if you manage `setConnections` externally).
 *
 * With `options.resolveReadConnections` set, the first argument is ignored
 * for reads: every call resolves the caller's project set instead.
 */
export function createTableRegistryTools(
  connectionsOrRegistry: SpacetimeConnections | TableRegistry,
  options?: {
    resolveReadConnections?: CallerConnectionResolver;
    /** Row counts on the caller lane (`countOverHttp` in production). */
    countRows?: RowCounter;
  },
) {
  const resolve = options?.resolveReadConnections;
  const staticRegistry = resolve
    ? null
    : connectionsOrRegistry instanceof TableRegistry
      ? connectionsOrRegistry
      : new TableRegistry(connectionsOrRegistry);

  /** The caller's core + telemetry (empty caches), or the refusal. */
  const callerSet = async (): Promise<SpacetimeConnections | string> => {
    const c = await resolve!();
    return c && typeof c !== 'string'
      ? ({ core: c.core, telemetry: c.telemetry } as SpacetimeConnections)
      : callerReadRefusal(c);
  };

  const listTables = tool(
    async (args) => {
      if (staticRegistry) return handleListTables(staticRegistry, args);
      const live = await callerSet();
      return typeof live === 'string' ? live : handleListTablesOneOff(live, args, options?.countRows);
    },
    {
      name: 'list_tables',
      description: TABLE_TOOL_DESCRIPTIONS.list_tables,
      schema: TABLE_TOOL_SCHEMAS.list_tables,
    },
  );

  const getTableInfo = tool(
    async (args) => {
      if (staticRegistry) return handleGetTableInfo(staticRegistry, args);
      const live = await callerSet();
      return typeof live === 'string' ? live : handleGetTableInfoOneOff(live, args, options?.countRows);
    },
    {
      name: 'get_table_info',
      description: TABLE_TOOL_DESCRIPTIONS.get_table_info,
      schema: TABLE_TOOL_SCHEMAS.get_table_info,
    },
  );

  const queryTable = tool(
    async (args) => {
      if (staticRegistry) return handleQueryTable(staticRegistry, args);
      const live = await callerSet();
      return typeof live === 'string' ? live : handleQueryTableOneOff(live, args, options?.countRows);
    },
    {
      name: 'query_table',
      description: TABLE_TOOL_DESCRIPTIONS.query_table,
      schema: TABLE_TOOL_SCHEMAS.query_table,
    },
  );

  const searchTables = tool(
    async (args) => {
      if (staticRegistry) return handleSearchTables(staticRegistry, args);
      const live = await callerSet();
      return typeof live === 'string' ? live : handleSearchTablesOneOff(live, args, options?.countRows);
    },
    {
      name: 'search_tables',
      description: TABLE_TOOL_DESCRIPTIONS.search_tables,
      schema: TABLE_TOOL_SCHEMAS.search_tables,
    },
  );

  const getTableStats = tool(
    async (args) => {
      if (staticRegistry) return handleGetTableStats(staticRegistry, args);
      const live = await callerSet();
      return typeof live === 'string' ? live : handleGetTableStatsOneOff(live, args, options?.countRows);
    },
    {
      name: 'get_table_stats',
      description: TABLE_TOOL_DESCRIPTIONS.get_table_stats,
      schema: TABLE_TOOL_SCHEMAS.get_table_stats,
    },
  );

  return [listTables, getTableInfo, queryTable, searchTables, getTableStats];
}
