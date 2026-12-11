/**
 * Table tools — MCP adapter over `@turbotwin/sdk`'s framework-free
 * `tool-handlers/table` layer (schemas and descriptions live there).
 *
 * The tools read through the SDK's one-off handlers (`handle*OneOff`), with
 * `cachedTables(ctx)` naming what the cache still holds:
 *   - a table subscribed whole whose subscription applied (the manager's
 *     standing set, or a table loaded on demand) is read from the cache, as the
 *     sync handlers did: the plugin UI's 5 s query_table poll costs no request;
 *   - any other table is read one-off, and counted over HTTP /sql
 *     (`userCounter`); a table that needs an exact filter is never read whole;
 *   - a view is subscribed on demand (`ctx.onDemand`) and then read from the
 *     cache: query_table and get_table_info load the one they name, search_tables
 *     the views of the modules it is given. query_table also subscribes the
 *     tables the plugin UI polls (UI_POLLED), without a wait.
 */
import type { ToolContext, McpToolDef } from './types.js';
import { ensureNeeds, isCached, warm } from './types.js';
import {
  TABLE_TOOL_SCHEMAS,
  TABLE_TOOL_DESCRIPTIONS,
  countTableOverHttp,
  discoverTables,
  findTable,
  handleListTablesOneOff,
  handleGetTableInfoOneOff,
  handleQueryTableOneOff,
  handleSearchTablesOneOff,
  isSubscriptionExcluded,
  needsExactFilter,
  readSnapshot,
  tableSourceName,
  type CachedTables,
  type OnDemandTableNeeds,
  type RowCounter,
  type ListTablesArgs,
  type GetTableInfoArgs,
  type QueryTableArgs,
  type SearchTablesArgs,
} from '@turbotwin/sdk';

/** What the cache holds now: the manager's applied whole-table subscriptions, and the tables loaded on demand. */
export function cachedTables(ctx: ToolContext): CachedTables {
  return {
    cached: (module, table) => isCached(ctx, module, table),
    isView: (module, table) => ctx.connectionManager.isView(module, table),
  };
}

/**
 * The plain tables the plugin UI reads with query_table on every 5 s tick (packages/turbotwin-claude-plugin/ui/hooks
 * edits.tsx, alerts.tsx). query_table warms them (types.ts `warm`): the first tick reads one-off, the later ones the
 * cache; one subscription per table while the UI polls, released 5 minutes after the last one. Not alert_rule: the UI
 * reads it only when an event is new, where one one-off read costs less than 5 minutes of deltas.
 */
const UI_POLLED: Record<string, ReadonlySet<string>> = {
  core: new Set(['edit_journal']),
  telemetry: new Set(['alert_event']),
};

/**
 * Row counts over HTTP /sql with a token the org module mints for that database (`getScopedToken`): the server
 * refuses a plain login token there (403) unless its user owns the database. No table has row-level rules, so the
 * minted identity counts the same rows as the user.
 *
 * The org mints none for a user without a seat in the project (an org admin, a public project) or for a database
 * outside the org. Their WebSocket does read the table, so a refused count reads it whole there and counts the rows;
 * never a table that needs an exact filter.
 * That read has no size limit (a WebSocket one-off takes no LIMIT or COUNT). It is needed only while
 * mint_db_token refuses some users who can open the database.
 */
export function userCounter(ctx: ToolContext): RowCounter {
  return async (module, table) => {
    const db = ctx.connectionManager.getModuleNames()[module];
    if (!db) return `no ${module} database`;
    try {
      return await countTableOverHttp(ctx.config, db, table);
    } catch (e) {
      if (needsExactFilter(table) || !/^HTTP 40[13]\b/.test(e instanceof Error ? e.message : String(e))) throw e;
      const snap = await readSnapshot(ctx.connections[module], { [table]: null });
      return Number((snap.db[table] as { count(): bigint } | undefined)?.count() ?? 0);
    }
  };
}

/** The module and server name of the table `tableName` names, and whether the cache holds it; null when there is none. */
export function tableRef(ctx: ToolContext, tableName: string) {
  const found = findTable(ctx.connections, tableName);
  if (!found) return null;
  const src = tableSourceName(found.table, found.actualName);
  const cache = cachedTables(ctx);
  return { module: found.module, src, cached: cache.cached(found.module, src), isView: cache.isView(found.module, src) };
}

/**
 * The view `tableName` names, as `needs` (ensureNeeds skips one the standing subscription holds).
 * A view loaded on demand stays in `needs`: ensure() answers at once and keeps it from going idle while it is read.
 */
export function viewNeeds(ctx: ToolContext, tableName: string): OnDemandTableNeeds | undefined {
  const t = tableRef(ctx, tableName);
  return t?.isView ? { [t.module]: [t.src] } : undefined;
}

/** The table the plugin UI polls that `tableName` names ({@link UI_POLLED}), as `warm`. */
function polledTable(ctx: ToolContext, tableName: string): OnDemandTableNeeds | undefined {
  const t = tableRef(ctx, tableName);
  return t && UI_POLLED[t.module]?.has(t.src) ? { [t.module]: [t.src] } : undefined;
}

/**
 * Every view of `modules`, as `needs`; never one the default
 * subscription leaves out on purpose (heavy, or not on every module version): query_table reads it.
 */
function moduleViewNeeds(ctx: ToolContext, modules: string[]): OnDemandTableNeeds {
  const cache = cachedTables(ctx);
  const needs: Record<string, string[]> = {};
  for (const t of discoverTables(ctx.connections)) {
    if (!modules.includes(t.module)) continue;
    const src = tableSourceName((ctx.connections[t.module] as { db?: Record<string, unknown> }).db?.[t.name], t.name);
    if (cache.isView(t.module, src) && !isSubscriptionExcluded(t.module, src)) (needs[t.module] ??= []).push(src);
  }
  return needs;
}

/** The answer, with a "not loaded" note before it when one is given. */
const answer = (note: string | undefined, text: string) => ({
  content: [...(note ? [{ type: 'text' as const, text: note }] : []), { type: 'text' as const, text }],
});

export function createTableTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'list_tables',
      // Not the shared TABLE_TOOL_DESCRIPTIONS string: the Turbot agent keeps the shared wording, which its tool-choice tests graded.
      description:
        'List all available tables of the connected SpacetimeDB modules with their fields and descriptions. Dynamically discovers tables from the live connection. A table this session does not hold has `rowCount: null` and a `rowCountNote`; get_table_info counts one table.',
      inputSchema: TABLE_TOOL_SCHEMAS.list_tables,
      handler: async (args) => answer(undefined, await handleListTablesOneOff(ctx.connections, args as ListTablesArgs, userCounter(ctx), cachedTables(ctx))),
    },
    {
      name: 'get_table_info',
      description: TABLE_TOOL_DESCRIPTIONS.get_table_info,
      inputSchema: TABLE_TOOL_SCHEMAS.get_table_info,
      handler: async (args) => {
        const a = args as GetTableInfoArgs;
        const note = await ensureNeeds(ctx, viewNeeds(ctx, a.tableName));
        return answer(note, await handleGetTableInfoOneOff(ctx.connections, a, userCounter(ctx), cachedTables(ctx)));
      },
    },
    {
      name: 'query_table',
      description:
        'Read rows from a SpacetimeDB table. READ-ONLY — it never creates, updates, or deletes anything, so it cannot fulfil a request to add or change data (use call_reducer for that). Can list all rows or filter by a specific field (or multiple AND filters), project selected fields, sort, and paginate. Returns serialized rows with BigInt/Timestamp/Identity values converted to strings.',
      inputSchema: TABLE_TOOL_SCHEMAS.query_table,
      handler: async (args) => {
        const a = args as QueryTableArgs;
        warm(ctx, polledTable(ctx, a.tableName));
        const note = await ensureNeeds(ctx, viewNeeds(ctx, a.tableName));
        return answer(note, await handleQueryTableOneOff(ctx.connections, a, userCounter(ctx), cachedTables(ctx)));
      },
    },
    {
      name: 'search_tables',
      description:
        'Full-text search across the tables of the connected SpacetimeDB modules. Searches string fields for the given query and returns matching tables with sample rows; tables it does not search are listed in `skipped`.',
      inputSchema: TABLE_TOOL_SCHEMAS.search_tables,
      handler: async (args) => {
        const a = args as SearchTablesArgs;
        // Views only when a module is named: every view of every module would subscribe dozens.
        const note = a.modules?.length ? await ensureNeeds(ctx, moduleViewNeeds(ctx, a.modules)) : undefined;
        return answer(note, await handleSearchTablesOneOff(ctx.connections, a, userCounter(ctx), cachedTables(ctx)));
      },
    },
  ];
}
