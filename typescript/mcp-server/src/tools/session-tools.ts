/**
 * Session Tools - Multiplayer session management
 *
 * Ported from turbotwin-agent-sdk to MCP McpToolDef format.
 */

import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, safeJson, procedureJson } from './types.js';

export function createSessionTools(ctx: ToolContext): McpToolDef[] {
  function getMp() {
    const mp = ctx.connections.multiplayer;
    if (!mp) return null;
    return mp;
  }

  return [
    {
      name: 'create_session',
      description: 'Create a new multiplayer session with participants added atomically. Returns when the session has been created on the server.',
      inputSchema: z.object({
        projectId: z.string().describe('The project ID for this session'),
        // No `Default`: those are server-minted only (the org lobby, and one
        // room per project via join_project_chat) and `create_session` rejects
        // them.
        sessionType: z.enum(['Onboarding', 'Collaboration', 'Review']).describe('Type of session'),
        title: z.string().optional().nullable().describe('Optional session title'),
        participantIdentities: z.array(z.string()).optional().nullable().describe('Hex-encoded identities of participants to add'),
        metadataJson: z.string().optional().nullable().describe('Optional JSON metadata (e.g., tour ID)'),
      }),
      handler: async (args) => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot create session: no presence ID');

        try {
          await (mp.reducers as any).createSession({
            presenceId: ctx.presenceId,
            projectId: args.projectId as string,
            sessionType: { tag: args.sessionType as string },
            title: (args.title as string) ?? '',
            participantIdentities: (args.participantIdentities as string[]) ?? [],
            metadataJson: (args.metadataJson as string) ?? '',
          });
          return textResult(`Session created: type=${args.sessionType}, project=${args.projectId}${args.title ? `, title="${args.title}"` : ''}`);
        } catch (error) {
          return textResult(`Failed to create session: ${error}`);
        }
      },
    },

    {
      name: 'join_project_chat',
      description:
        "Join a project's chat room and read its history. The room is a per-project Default session; membership is granted by the org module after it checks your project access. Returns the room scope — find the session id with list_my_sessions, then use send_chat_message / get_recent_messages.",
      inputSchema: z.object({
        projectName: z.string().describe("The project's project_name (slug), e.g. 'my-project'"),
      }),
      handler: async (args) => {
        // The gate lives in the ORG module: `{org}-mp` cannot read project_user
        // / project.is_public, so there is deliberately no client-callable mp
        // join reducer to call here.
        const org = ctx.connections.org;
        if (!org) return textResult('Org connection not available');
        try {
          const { scope } = await procedureJson<{ scope: string }>(() => org.procedures.joinProjectSession({ projectName: args.projectName as string }));
          return textResult(`Joined the chat room for ${args.projectName} (scope ${scope}). Use list_my_sessions for its session id.`);
        } catch (error) {
          return textResult(`Failed to join project chat: ${error instanceof Error ? error.message : String(error)}`);
        }
      },
    },

    {
      name: 'enter_session',
      description: 'Enter a multiplayer session. This activates the session spatial layer. Optionally keep the default session active too.',
      inputSchema: z.object({
        sessionId: z.string().describe('The session ID to enter'),
        keepDefault: z.boolean().optional().nullable().default(false).describe('Keep default session active while in this session'),
      }),
      handler: async (args) => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot enter session: no presence ID');

        try {
          await (mp.reducers as any).enterSession({
            presenceId: ctx.presenceId,
            sessionId: BigInt(args.sessionId as string),
            keepDefault: (args.keepDefault as boolean) ?? false,
          });
          return textResult(`Entered session ${args.sessionId}${args.keepDefault ? ' (keeping default session active)' : ''}`);
        } catch (error) {
          return textResult(`Failed to enter session: ${error}`);
        }
      },
    },

    {
      name: 'leave_session',
      description:
        'Step out of a multiplayer session. You stay a member: the session and its chat history stay in list_my_sessions. To stop being a member, use quit_session.',
      inputSchema: z.object({
        sessionId: z.string().describe('The session ID to leave'),
      }),
      handler: async (args) => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot leave session: no presence ID');

        try {
          await (mp.reducers as any).leaveSessionScope({
            presenceId: ctx.presenceId,
            sessionId: BigInt(args.sessionId as string),
          });
          return textResult(`Left session ${args.sessionId}`);
        } catch (error) {
          return textResult(`Failed to leave session: ${error}`);
        }
      },
    },

    {
      name: 'quit_session',
      description:
        'Stop being a member of a multiplayer session. The session and its chat history go out of your lists; a private session needs a new invitation to come back. Not for the lobby, a project chat room, a direct message or a managed session (one with no owner). The last owner must close the session first.',
      inputSchema: z.object({
        sessionId: z.string().describe('The session ID to quit'),
      }),
      handler: async (args) => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot quit session: no presence ID');

        try {
          await (mp.reducers as any).quitSession({
            presenceId: ctx.presenceId,
            sessionId: BigInt(args.sessionId as string),
          });
          return textResult(`Quit session ${args.sessionId}`);
        } catch (error) {
          return textResult(`Failed to quit session: ${error}`);
        }
      },
    },

    {
      name: 'get_session_info',
      description: 'Get metadata and participant info for a session you can see.',
      needs: { multiplayer: ['discoverable_sessions', 'my_session_participants'] },
      inputSchema: z.object({
        sessionId: z.string().describe('The session ID to look up'),
      }),
      handler: async (args) => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');

        try {
          const db = mp.db as any;
          const sessionId = args.sessionId as string;

          // `session` / `session_participant` are private: read the
          // public `discoverable_sessions` + per-user `my_session_participants`
          // views, same as the agent-sdk sibling.
          const sessions = Array.from(db.discoverable_sessions.iter()) as any[];
          const session = sessions.find((s: any) => s.sessionId?.toString() === sessionId);
          if (!session) return textResult(`Session ${sessionId} not found among the sessions you can see`);

          const participants = (Array.from(db.my_session_participants.iter()) as any[]).filter((p: any) => p.sessionId?.toString() === sessionId);

          return textResult(
            safeJson({
              sessionId: session.sessionId?.toString(),
              scope: session.scope ?? null,
              sessionType: session.sessionType?.tag ?? 'unknown',
              title: session.title ?? null,
              status: session.status?.tag ?? 'unknown',
              participantCount: participants.length,
              participants: participants.map((p: any) => ({
                role: p.role?.tag ?? 'unknown',
                isActive: p.isActive,
              })),
            }),
          );
        } catch (error) {
          return textResult(`Failed to get session info: ${error}`);
        }
      },
    },

    {
      name: 'list_my_sessions',
      description: 'List all sessions the user participates in.',
      needs: { multiplayer: ['my_sessions', 'discoverable_sessions'] },
      inputSchema: z.object({}),
      handler: async () => {
        const mp = getMp();
        if (!mp) return textResult('Multiplayer connection not available');

        try {
          const db = mp.db as any;

          // `my_sessions` = this user's SessionParticipant rows (server-filtered).
          const participants = Array.from(db.my_sessions.iter()) as any[];

          const sessions = Array.from(db.discoverable_sessions.iter()) as any[];
          const sessionMap = new Map(sessions.map((s: any) => [s.sessionId?.toString(), s]));

          const result = participants.map((p: any) => {
            const session = sessionMap.get(p.sessionId?.toString());
            return {
              sessionId: p.sessionId?.toString(),
              role: p.role?.tag ?? 'unknown',
              isActive: p.isActive,
              sessionType: session?.sessionType?.tag ?? 'unknown',
              title: session?.title ?? null,
              status: session?.status?.tag ?? 'unknown',
              scope: session?.scope ?? null,
            };
          });

          return textResult(safeJson({ sessions: result }));
        } catch (error) {
          return textResult(`Failed to list sessions: ${error}`);
        }
      },
    },
  ];
}
