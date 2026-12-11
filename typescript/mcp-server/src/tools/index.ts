/**
 * MCP Tools - aggregator for all tool groups
 */

import { createReducerTools } from './reducer-tools.js';
import { createTableTools } from './table-tools.js';
import { createTemporalTools } from './temporal-tools.js';
import { createConnectionTools } from './connection-tools.js';
import { createMultiplayerTools } from './multiplayer-tools.js';
import { createSessionTools } from './session-tools.js';
import { createMemoryTools } from './memory-tools.js';
import { createChatTools } from './chat-tools.js';
import { createTwinTools } from './twin-tools.js';
import { createWatchTools } from './watch-tools.js';
import { createChannelTools } from './channel-tools.js';
import { createAlertTools } from './alert-tools.js';
import { createImportTools } from './import-tools.js';
import { createAssetTools } from './asset-tools.js';
import { createRigTools } from './rig-tools.js';
import { createBugReportTools } from './bug-report-tools.js';
import { createGuideTools } from './guide-tools.js';

export type { ToolContext, McpToolDef, OrgInfo } from './types.js';
export { textResult, safeJson } from './types.js';

import type { ToolContext } from './types.js';
import type { McpToolDef } from './types.js';

/**
 * The tools that only read: tools/list marks them `readOnlyHint: true`, and a client can then run
 * them with no approval question (Codex does). A tool that is not here keeps the protocol default
 * (it can write), so a client asks: leaving a new read tool out costs a question, never safety.
 * Never add a tool that writes to a database, to a viewer, to a file or to the session's login.
 */
export const READ_ONLY_TOOLS: ReadonlySet<string> = new Set([
  ...['search_reducers', 'get_reducer_info', 'list_module_reducers'],
  ...['list_tables', 'get_table_info', 'query_table', 'search_tables', 'query_temporal'],
  ...['get_connection_status', 'find_my_viewers', 'list_my_orgs', 'get_project_config', 'list_projects', 'read_guide'],
  ...['get_player_context', 'get_focused_twins', 'list_online_players', 'get_session_info', 'list_my_sessions'],
  ...['get_handoff_bundle', 'search_chat_history', 'get_recent_messages', 'query_chat_history'],
  ...['get_twin_info', 'list_twins', 'search_twins', 'find_twins_in', 'whats_in_my_view', 'find_path', 'find_twins_missing'],
  ...['query_collected_rows', 'get_recent_telemetry', 'list_telemetry_streams', 'list_edits', 'poll_table_changes', 'watch_telemetry'],
  ...['list_computed_channels', 'list_alert_rules', 'list_alert_events', 'list_alert_targets'],
  ...['import_analyze_source', 'import_validate', 'import_list_templates', 'ingestion_status', 'list_model_dof_links'],
  // internal only (the source checkout): operator-tools.ts and log-tools.ts
  ...['list_available_orgs', 'query_logs'],
]);

export function createAllTools(ctx: ToolContext): McpToolDef[] {
  return [
    ...createReducerTools(ctx),
    ...createTableTools(ctx),
    ...createTemporalTools(ctx),
    ...createConnectionTools(ctx),
    ...createMultiplayerTools(ctx),
    ...createSessionTools(ctx),
    ...createMemoryTools(ctx),
    ...createChatTools(ctx),
    ...createTwinTools(ctx),
    ...createWatchTools(ctx),
    ...createChannelTools(ctx),
    ...createAlertTools(ctx),
    ...createImportTools(ctx),
    ...createAssetTools(ctx),
    ...createRigTools(ctx),
    ...createBugReportTools(ctx),
    ...createGuideTools(),
  ];
}
