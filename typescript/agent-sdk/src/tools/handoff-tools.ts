/**
 * Turbot → Claude Code handoff tool (consumes the `createHandoffBundle`
 * emit path).
 *
 * Wraps `createHandoffBundle` as a first-class LangChain tool, kind="twin",
 * so the two-phase tool-selection planner reliably picks it when the user
 * asks to escalate — rather than the model trying (and failing) to call the
 * agent-gated `create_handoff_bundle` reducer directly, which also requires
 * an unguessable client-generated bundleId it has no way to produce.
 *
 * `createdBy` MUST be the ASKER (the ambient `senderIdentity` for the
 * CURRENT chat message), never the agent's own identity: `my_handoff_bundles`
 * is owner-gated, so a bundle created under the wrong identity is a bundle
 * nobody can see or claim. If the asker can't be resolved, the tool refuses
 * rather than guessing.
 *
 * The bundle carries the memory notes the asker can read in this turn as
 * `artifacts.memory` (`memorySnapshot`), so the resumed Claude Code session
 * keeps them. Only this chat path adds it; the turbot-review export does not.
 */
import { tool } from '@langchain/core/tools';
import { z } from 'zod';
import type { SpacetimeConnections } from '@turbotwin/sdk';
import { getCurrentAgentContext } from '../base-agent.js';
import { createHandoffBundle, type HandoffConnectionLike } from '../handoff.js';
import { memorySnapshot } from './memory-tool.js';

export interface HandoffToolsOptions {
  /** Org slug the resumed Claude Code session's MCP binds to (known to the agent's own config). */
  org: string;
  /**
   * Project name to bind the resumed session to, if this agent is pinned to
   * one. Org-wide Turbot has no single project — leave undefined and let the
   * `agent-handoff` skill / resumed session pick one.
   */
  project?: string;
  /**
   * Returns the LangGraph checkpoint thread id for the CURRENT invocation
   * (a back-link so the source conversation is pull-on-demand, not copied).
   * Omit when not cleanly reachable — `sourceThreadId` is then left unset.
   */
  getThreadId?: () => string | undefined;
}

export function createHandoffTools(connections: SpacetimeConnections, options: HandoffToolsOptions) {
  const handoffToClaudeCode = tool(
    async ({ summary, artifacts }) => {
      // Resolve per call: a memory-module reconnect swaps `connections.memory`
      // without restarting the agent, and a captured connection is a dead
      // socket whose reducer call times out ("The handoff request timed out").
      const { memory } = connections;
      if (!memory) {
        return 'Cannot create a handoff bundle: no agent-memory connection is configured for this deployment.';
      }
      const ctx = getCurrentAgentContext();
      const createdBy = ctx?.senderIdentity;
      // The view is owner-gated (my_handoff_bundles) — a bundle created for an
      // unresolved identity would be created for nobody, silently unclaimable.
      if (!createdBy?.toHexString) {
        return (
          'Cannot create a handoff bundle: the identity of the person asking is not resolvable ' +
          'in this context. Ask them to try again from a normal chat message.'
        );
      }
      if (!options.org) {
        return 'Cannot create a handoff bundle: no target org is configured for this agent.';
      }
      try {
        // `memory` is ours: a model-written one is replaced, or dropped when there are no notes.
        const notes = memorySnapshot(connections);
        const result = await createHandoffBundle(memory as unknown as HandoffConnectionLike, {
          kind: 'twin',
          summary,
          artifacts: { ...artifacts, memory: notes.length ? notes : undefined },
          sourceSessionId: ctx?.sessionId ?? null,
          sourceThreadId: options.getThreadId?.() ?? null,
          targetOrg: options.org,
          targetProject: options.project ?? null,
          createdBy,
        });
        ctx?.handoffCommands?.push(result.resumeCommand);
        return (
          `Handoff bundle created (id ${result.bundleId}). Tell the user to run this in their local ` +
          `Claude Code session inside the repo: ${result.resumeCommand} — the bundle expires after GC, ` +
          `so do not promise it stays valid indefinitely.`
        );
      } catch (error) {
        return `Failed to create handoff bundle: ${error instanceof Error ? error.message : String(error)}`;
      }
    },
    {
      name: 'handoff_to_claude_code',
      description:
        'Create a handoff bundle so the user can continue this conversation in a local Claude Code session. ' +
        'Use this whenever the user asks to "hand off", "escalate", "continue in Claude Code", "hand this over to Claude Code", ' +
        'or otherwise wants to move from this chat into deeper local work. ' +
        'Distills the CURRENT conversation and task state into a bundle Claude Code resumes from — never a raw transcript.',
      schema: z.object({
        summary: z
          .string()
          .describe(
            'A distilled handoff summary of the conversation and current task state, written in your own words. ' +
              'NEVER paste the raw chat transcript. NEVER include secrets, tokens, or credentials.',
          ),
        artifacts: z
          .record(z.string(), z.any())
          .optional()
          .nullable()
          .describe(
            'Optional structured context to carry over: selected twins/dtmis discussed, queries already run, ' +
              'the open task, and next steps. Omit if there is nothing structured worth carrying over.',
          ),
      }),
    },
  );

  return [handoffToClaudeCode];
}
