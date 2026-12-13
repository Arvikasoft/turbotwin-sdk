/**
 * Connection Tools - Let the agent check its own Spacetime connection status
 */

import { tool } from '@langchain/core/tools';
import { z } from 'zod';

import {
  type SpacetimeConnections,
  MODULE_NAMES,
  type ModuleName,
  ConnectionManager,
  serializeForTool,
} from '@turbotwin/sdk';

/** BigInt / Identity / Timestamp / AlgebraicValue-safe JSON serializer.
 *  Delegates to the SDK's `serializeForTool` (strict superset of the
 *  pre-slice BigInt-only replacer this helper used to inline). Same
 *  helper is now used across all agent-SDK adapter files that
 *  previously had their own local `safeJson` variants. */
const safeJson = (v: unknown): string => JSON.stringify(serializeForTool(v));
import { getAgentPresenceId, getOnlinePlayers } from '../multiplayer.js';
import type { CallerConnectionResolver } from './reducer-helpers.js';

/** Project modules an org-scoped agent never holds a connection of its own for. */
const PER_USER_MODULES: ReadonlySet<string> = new Set(['core', 'telemetry']);
const PER_USER_STATUS = {
  scope: 'per-user',
  note: "Project data is read per request with the asking user's own permissions; this agent holds no project connection of its own.",
};

/** Table count (deduped handles) + sampled row count of a connection's cache. */
function cacheStats(conn: { db?: unknown } | undefined): { tableCount: number; rowCount: number } {
  let rowCount = 0;
  let tableCount = 0;
  if (!conn?.db) return { tableCount, rowCount };
  try {
    const db = conn.db as Record<string, { iter?: () => Iterable<unknown> }>;
    // Dedupe by handle: bindings expose each table twice (camelCase accessor
    // + deprecated snake_case alias getter) resolving to the same object.
    const handles = new Set<{ iter?: () => Iterable<unknown> }>();
    const tables = Object.keys(db).filter((k) => {
      const t = db[k];
      if (typeof t?.iter !== 'function' || handles.has(t)) return false;
      handles.add(t);
      return true;
    });
    tableCount = tables.length;

    for (const tableName of tables) {
      try {
        const table = db[tableName];
        if (table?.iter) {
          rowCount += Array.from(table.iter()).length;
          if (rowCount > 0) break;
        }
      } catch {
        // Skip tables that error
      }
    }
  } catch {
    // Ignore errors
  }
  return { tableCount, rowCount };
}

export interface ConnectionToolsOptions {
  /** Project ID the agent is connected to */
  projectId?: string;
  /** ConnectionManager for status and reconnect. Optional: when absent, status is
   *  derived from the live module connections and reconnect tools report unavailable. */
  connectionManager?: ConnectionManager;
  /** Agent display name (for presence tool description) */
  agentName?: string;
  /** Module configuration (for get_project_config tool) */
  moduleConfig?: {
    stdbUri?: string;
    stdbCoreModule?: string;
    stdbTelemetryModule?: string;
    stdbMemoryModule?: string;
    stdbMultiplayerModule?: string;
  };
  /** Org-scoped agents: resolves the ASKING user's project read connections
   *  (core + telemetry), or null when not resolvable. Used to report what the
   *  user's project cache holds instead of the agent's (empty) own. */
  resolveReadConnections?: CallerConnectionResolver;
}

/**
 * Create connection status tools
 */
export function createConnectionTools(connections: SpacetimeConnections, options: ConnectionToolsOptions) {
  const { connectionManager, projectId, agentName = 'Agent', moduleConfig, resolveReadConnections } = options;
  // Org-scoped (no core module configured): core/telemetry are read per request
  // as the asking user, so the agent's own missing connections are NOT a fault.
  const selected = () =>
    connectionManager?.getModuleNames() ?? {
      core: moduleConfig?.stdbCoreModule,
      telemetry: moduleConfig?.stdbTelemetryModule,
      memory: moduleConfig?.stdbMemoryModule,
      multiplayer: moduleConfig?.stdbMultiplayerModule,
    };
  const orgScoped = (names = selected()) => !(names.core || connections.core);
  const isPerUser = (m: string, names = selected()) => orgScoped(names) && !names[m] && PER_USER_MODULES.has(m);

  /** What the asking user's project caches hold (org-scoped agents only). */
  const askerProject = async (): Promise<unknown> => {
    let conns: SpacetimeConnections | string | null = null;
    try {
      conns = (await resolveReadConnections?.()) ?? null;
    } catch {
      // treated as not resolvable
    }
    if (typeof conns === 'string') return `not resolvable - ${conns}`;
    if (!conns) return 'not resolvable - the user is not on a project page (or is offline)';
    // These connections subscribe no project rows: each read tool fetches its
    // rows per call with one-off queries, so an empty cache is the norm here.
    const out: Record<string, unknown> = {};
    for (const m of PER_USER_MODULES) out[m] = { connected: !!conns[m]?.db, tables: cacheStats(conns[m]).tableCount };
    out.note = 'Project rows are read per tool call (one-off queries), not held in a cache.';
    return out;
  };

  const getConnectionStatus = tool(
    async () => {
      const managerStatus = connectionManager?.getStatus() ?? {};
      const names = selected();
      const summary = { connected: 0, disconnected: 0, allConnected: false };
      const status: Record<string, unknown> = {
        projectId,
        fullyConnected: connectionManager?.isFullyConnected() ?? null,
        autoReconnectEnabled: true,
        modules: {} as Record<string, unknown>,
        summary,
      };

      for (const moduleName of MODULE_NAMES) {
        if (isPerUser(moduleName, names)) {
          // Not counted in summary: the agent holds no project connection by design.
          (status.modules as Record<string, unknown>)[moduleName] = PER_USER_STATUS;
          continue;
        }
        const conn = connections[moduleName];
        if (!names[moduleName] && !conn) {
          (status.modules as Record<string, unknown>)[moduleName] = { configured: false, connected: false };
          continue;
        }
        const moduleStatus = managerStatus[moduleName];
        const hasDb = !!conn?.db;
        const { tableCount, rowCount } = cacheStats(conn);

        const isConnected = moduleStatus?.isConnected ?? (hasDb && tableCount > 0);
        (status.modules as Record<string, unknown>)[moduleName] = {
          connected: isConnected,
          hasDb,
          tableCount,
          sampleRowCount: rowCount,
          reconnectAttempts: moduleStatus?.reconnectAttempts ?? 0,
          nextReconnectInMs: moduleStatus?.isConnected ? null : moduleStatus?.currentBackoffMs,
        };

        if (isConnected) {
          summary.connected++;
        } else {
          summary.disconnected++;
        }
      }

      summary.allConnected = summary.connected > 0 && summary.disconnected === 0;
      if (!connectionManager) {
        status.fullyConnected = summary.allConnected;
        status.note =
          'Status derived from live module connections; no ConnectionManager is wired into this agent, so reconnect attempt/backoff details are unavailable.';
      }
      if (orgScoped(names) && resolveReadConnections) status.askerProject = await askerProject();

      return safeJson(status);
    },
    {
      name: 'get_connection_status',
      description:
        'Check the connection status to all Spacetime modules. Shows connection state, reconnect attempts, and auto-reconnect timing. Use this to verify you are connected and receiving data.',
      schema: z.object({}),
    },
  );

  const getMyPresence = tool(
    async () => {
      const presenceId = getAgentPresenceId(connections);

      if (!presenceId) {
        return safeJson({
          online: false,
          error: 'Not joined to multiplayer session',
          suggestion: `${agentName} may need to be restarted to rejoin the session`,
        });
      }

      try {
        const onlinePlayers = getOnlinePlayers(connections);
        const myPresence = onlinePlayers.find((p) => p.presenceId === presenceId);

        if (!myPresence) {
          return safeJson({
            online: false,
            presenceId: presenceId.toString(),
            projectId,
            error: 'Presence ID exists but not found in online players list',
            suggestion: `Connection may have dropped - try restarting ${agentName}`,
          });
        }

        return safeJson({
          online: true,
          presenceId: presenceId.toString(),
          projectId,
          displayName: myPresence.displayName,
          actorType: myPresence.actorType,
          isConnected: myPresence.isConnected,
          otherPlayers: onlinePlayers
            .filter((p) => p.presenceId !== presenceId)
            .map((p) => ({
              displayName: p.displayName,
              actorType: p.actorType,
              isConnected: p.isConnected,
            })),
        });
      } catch (error) {
        return safeJson({
          online: false,
          presenceId: presenceId.toString(),
          error: `Failed to check presence: ${error}`,
        });
      }
    },
    {
      name: 'get_my_presence',
      description: `Check if the agent is visible in the online players list. Use this to verify you are properly connected to the multiplayer session and other users can see you.`,
      schema: z.object({}),
    },
  );

  const verifyDataFlow = tool(
    async () => {
      const names = selected();
      const results: Record<string, unknown> = {
        dataFlowing: false,
        modules: {} as Record<string, Record<string, number>>,
      };

      const keyTables: Record<ModuleName, string[]> = {
        core: ['digital_twin', 'dtdl_interface', 'user'],
        telemetry: ['primitive_telemetry_double', 'primitive_telemetry_string'],
        memory: ['my_handoff_bundles'],
        multiplayer: ['presence_state', 'player_focus'],
      };

      let totalRows = 0;

      for (const moduleName of MODULE_NAMES) {
        if (isPerUser(moduleName, names)) {
          (results.modules as Record<string, unknown>)[moduleName] = PER_USER_STATUS;
          continue;
        }
        const tables = keyTables[moduleName];
        const conn = connections[moduleName];
        const moduleResult: Record<string, number> = {};

        if (conn?.db) {
          const db = conn.db as Record<string, { iter?: () => Iterable<unknown> }>;
          for (const tableName of tables) {
            try {
              const table = db[tableName];
              if (table?.iter) {
                const count = Array.from(table.iter()).length;
                moduleResult[tableName] = count;
                totalRows += count;
              }
            } catch {
              moduleResult[tableName] = -1;
            }
          }
        }

        (results.modules as Record<string, Record<string, number>>)[moduleName] = moduleResult;
      }

      results.dataFlowing = totalRows > 0;
      results.totalRows = totalRows;
      if (orgScoped(names) && resolveReadConnections) results.askerProject = await askerProject();

      if (!results.dataFlowing) {
        results.suggestion =
          'No data in local cache. Either nothing has been subscribed, or the connection is not receiving data.';
      }

      return safeJson(results);
    },
    {
      name: 'verify_data_flow',
      description:
        'Verify that data is flowing into the local cache by checking key tables have rows. Use this to diagnose connection issues.',
      schema: z.object({}),
    },
  );

  const getProjectConfig = tool(
    async () => {
      // Org-scoped agents (no core module) carry a "{org}-_"-shaped projectId
      // placeholder from provisioning. Echoing it as a real project has
      // repeatedly misled the model into telling users they are "in project
      // turbotwin-dev-_" — never surface it.
      const names = selected();
      const shared = orgScoped(names);
      return safeJson({
        scope: shared ? 'organization' : 'project',
        projectId: shared ? null : projectId,
        stdbUri: moduleConfig?.stdbUri,
        modules: Object.fromEntries(MODULE_NAMES.map((key) => [key, names[key]])),
        note: shared
          ? `${agentName} is an org-scoped agent, not bound to any project. This is NOT the user's project — ` +
            `for "which project is the user in", read the NUMERIC id from the Asker Live Context route ` +
            `(/project/<id>/...), then list_org_projects to name it.`
          : `These are the modules ${agentName} is configured to connect to.`,
      });
    },
    {
      name: 'get_project_config',
      description:
        "Get THIS AGENT's own connection/module configuration. This is NOT the user's current project — " +
        'to answer "what project am I (the user) in", read the user\'s route from the Asker Live Context (or get_player_context) instead.',
      schema: z.object({}),
    },
  );

  const triggerReconnect = tool(
    async ({ moduleName }: { moduleName?: string | null }) => {
      if (moduleName && isPerUser(moduleName)) {
        return safeJson({
          success: false,
          module: moduleName,
          ...PER_USER_STATUS,
          error:
            'Nothing to reconnect: there is no agent-side project connection. If project data is missing, the user should reload their project page.',
        });
      }
      if (!connectionManager) {
        return safeJson({
          success: false,
          error:
            'Manual reconnect is not available in this session: no ConnectionManager is wired into this agent. Auto-reconnect is handled by the AgentRunner if it owns the connections.',
        });
      }
      if (moduleName) {
        if (!MODULE_NAMES.includes(moduleName as ModuleName)) {
          return safeJson({
            success: false,
            error: `Invalid module name. Valid options: ${MODULE_NAMES.join(', ')}`,
          });
        }

        const success = await connectionManager.manualReconnect(moduleName as ModuleName);
        return safeJson({
          success,
          module: moduleName,
          message: success
            ? `Successfully reconnected to ${moduleName}`
            : `Failed to reconnect to ${moduleName}. Auto-reconnect will continue trying.`,
        });
      } else {
        const result = await connectionManager.manualReconnectAll();
        return safeJson({
          success: result.failed.length === 0,
          reconnected: result.success,
          failed: result.failed,
          message:
            result.failed.length === 0
              ? 'Successfully reconnected to all modules'
              : `Reconnected to ${result.success.join(', ')}. Failed: ${result.failed.join(', ')}. Auto-reconnect will continue for failed modules.`,
        });
      }
    },
    {
      name: 'trigger_reconnect',
      description:
        'Manually trigger a reconnection attempt for a specific module or all modules. Use this if you detect a connection issue and want to try reconnecting immediately instead of waiting for auto-reconnect. A multiplayer reconnect restarts the agent, and the restart waits for the current answer to finish.',
      schema: z.object({
        moduleName: z
          .string()
          .optional()
          .nullable()
          .describe(
            'Specific module to reconnect (core, telemetry, memory, multiplayer). If not provided, reconnects all modules.',
          ),
      }),
    },
  );

  const listOnlinePlayers = tool(
    async () => {
      const allOnline = getOnlinePlayers(connections);

      const players = allOnline.map((p) => ({
        displayName: p.displayName,
        actorType: p.actorType,
        presenceId: p.presenceId.toString(),
      }));

      return safeJson({
        totalOnline: allOnline.length,
        playerCount: players.filter((p) => p.actorType === 'Player').length,
        agentCount: players.filter((p) => p.actorType === 'Agent').length,
        players,
      });
    },
    {
      name: 'list_online_players',
      description: 'List all players and agents currently online in the multiplayer session.',
      schema: z.object({}),
    },
  );

  return [getConnectionStatus, getMyPresence, verifyDataFlow, getProjectConfig, triggerReconnect, listOnlinePlayers];
}
