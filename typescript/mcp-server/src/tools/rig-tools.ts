/**
 * Rig binding tools — MCP adapter over `@turbotwin/sdk`'s
 * `tool-handlers/rig` layer: list, set, and clear model-level
 * `model_dof_link` animation bindings.
 *
 * Same shape as twin-tools.ts: bodies + schemas + descriptions live in
 * the SDK; connection resolution stays per-call so `switch_org` /
 * `switch_project` still work.
 */
import type { ToolContext, McpToolDef } from './types.js';
import { textResult } from './types.js';
import {
  readSnapshot,
  sqlLit,
  viewOf,
  RIG_TOOL_SCHEMAS,
  RIG_TOOL_DESCRIPTIONS,
  listModelDofLinks,
  setModelDofLink,
  clearModelDofLink,
  type RigCoreConnectionLike,
  type ListModelDofLinksArgs,
  type SetModelDofLinkArgs,
  type ClearModelDofLinkArgs,
} from '@turbotwin/sdk';

export function createRigTools(ctx: ToolContext): McpToolDef[] {
  const requireCore = (): RigCoreConnectionLike => {
    const c = ctx.connections.core as unknown as RigCoreConnectionLike | undefined;
    if (!c) throw new Error('Core module not connected');
    return c;
  };

  return [
    {
      name: 'list_model_dof_links',
      description: RIG_TOOL_DESCRIPTIONS.list_model_dof_links,
      inputSchema: RIG_TOOL_SCHEMAS.list_model_dof_links,
      handler: async (args) => {
        const a = args as ListModelDofLinksArgs;
        const core = await viewOf(requireCore(), true, (c) => readSnapshot(c, { model_dof_link: a.dtmi ? `dtmi = ${sqlLit(a.dtmi)}` : null }));
        return textResult(await listModelDofLinks(core, a));
      },
    },
    {
      name: 'set_model_dof_link',
      description: RIG_TOOL_DESCRIPTIONS.set_model_dof_link,
      inputSchema: RIG_TOOL_SCHEMAS.set_model_dof_link,
      handler: async (args) => textResult(await setModelDofLink(requireCore(), args as SetModelDofLinkArgs)),
    },
    {
      name: 'clear_model_dof_link',
      description: RIG_TOOL_DESCRIPTIONS.clear_model_dof_link,
      inputSchema: RIG_TOOL_SCHEMAS.clear_model_dof_link,
      handler: async (args) => textResult(await clearModelDofLink(requireCore(), args as ClearModelDofLinkArgs)),
    },
  ];
}
