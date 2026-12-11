/**
 * Memory-module tools — MCP adapter over `@turbotwin/sdk`'s framework-free
 * `tool-handlers/memory` layer:
 * `get_handoff_bundle`, and `agent_memory`, the logged-in person's view of the
 * org agents' `/memories` tree (the same tree the agents' `memory` tool runs).
 *
 * `agent_memory` acts as the person: the module shows them the org notes and
 * their own user notes, and lets them change only their own. Project notes are
 * not readable here: they come with a handoff bundle (`artifacts.memory`) and
 * change through the agent, which checks the asker's project role.
 *
 * The Zod input schemas and the descriptions live in the SDK. This file wraps
 * them in the MCP `McpToolDef` shape so tool return values arrive as
 * `{ content: [{ type: 'text', text }] }` (via `textResult`).
 */
import type { ToolContext, McpToolDef } from './types.js';
import { textResult } from './types.js';
import {
  MEMORY_TOOL_SCHEMAS,
  MEMORY_TOOL_DESCRIPTIONS,
  getHandoffBundle,
  memorySubscriptionReady,
  runMemoryCommand,
  type GetHandoffBundleArgs,
  type MemoryArea,
  type MemoryCommandArgs,
  type MemoryDir,
} from '@turbotwin/sdk';

const PROJECT_NOTES =
  'Project notes come with a handoff bundle (get_handoff_bundle, artifacts.memory) and change through Turbot, ' + "which checks the person's project role.";

/** The person's view: org notes read-only, their own notes read-write, project notes closed. */
function personAreas(hex: string): Record<MemoryDir, MemoryArea> {
  return {
    org: { scope: 'org', locked: 'Org notes are read-only here: org admins change them through Turbot.' },
    project: { scope: null, closed: ['(comes with a handoff bundle)', PROJECT_NOTES], locked: PROJECT_NOTES },
    // The module checks it too: a person writes only `user:<their own identity>`.
    user: { scope: `user:${hex}`, locked: null },
  };
}

export function createMemoryTools(ctx: ToolContext): McpToolDef[] {
  function getMemoryConn() {
    const conn = ctx.connections.memory;
    if (!conn) throw new Error('Memory module not connected. Connect to an org first.');
    return conn;
  }

  return [
    {
      name: 'get_handoff_bundle',
      description: MEMORY_TOOL_DESCRIPTIONS.get_handoff_bundle,
      inputSchema: MEMORY_TOOL_SCHEMAS.get_handoff_bundle,
      needs: { memory: ['my_handoff_bundles'] },
      handler: async (args) => textResult(await getHandoffBundle(getMemoryConn(), args as GetHandoffBundleArgs)),
    },
    {
      name: 'agent_memory',
      description: MEMORY_TOOL_DESCRIPTIONS.agent_memory,
      inputSchema: MEMORY_TOOL_SCHEMAS.agent_memory,
      handler: async (args) => {
        const conn = getMemoryConn();
        // Its own subscription: the view is left out of the default memory batch.
        if (!(await memorySubscriptionReady(conn))) return textResult('Agent memory is not available on this server yet.');
        const hex = conn.identity?.toHexString?.()?.replace(/^0x/, '').toLowerCase() ?? '';
        return textResult(await runMemoryCommand(conn, personAreas(hex), args as MemoryCommandArgs));
      },
    },
  ];
}
