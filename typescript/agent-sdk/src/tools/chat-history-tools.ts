/**
 * Chat History Tools — search and retrieve past chat messages from the multiplayer module.
 *
 * Messages are available in the local cache via the my_chat_messages view subscription.
 * These tools let the agent search through conversation history without loading
 * everything into the LLM context.
 */

import { tool } from '@langchain/core/tools';
import type { StructuredToolInterface } from '@langchain/core/tools';
import { z } from 'zod';
import type { SpacetimeConnections, ChatMessageRow as ChatMessage, Identity } from '@turbotwin/sdk';
import { getCurrentAgentContext } from '../base-agent.js';

function parseTime(ts: unknown): number {
  if (!ts) return 0;
  if (typeof (ts as any).toDate === 'function') return (ts as any).toDate().getTime();
  return Number(ts) / 1000; // microseconds to ms
}

function formatMessage(msg: ChatMessage, myIdentity: Identity): string {
  const isMe = msg.senderIdentity?.isEqual?.(myIdentity) ?? false;
  const sender = isMe ? 'You' : (msg.senderName ?? 'User');
  const time = new Date(parseTime(msg.createdAt)).toLocaleTimeString();
  return `[${time}] ${sender}: ${msg.content}`;
}

/**
 * Create tools for searching and retrieving chat history.
 */
export function createChatHistoryTools(connections: SpacetimeConnections): StructuredToolInterface[] {
  const { multiplayer } = connections;
  if (!multiplayer) return [];

  const db = multiplayer.db;
  const myIdentity = multiplayer.identity;

  /**
   * Resolve which session to read history from. Security: my_chat_messages
   * holds every session the agent is in (every user's DM with it), so when an
   * ambient session exists ONLY that session is readable — another sessionId
   * from the model is refused. Without ambient context (non-chat callers) it is
   * the explicit arg, else all sessions, as before.
   */
  const OTHER_SESSION = Symbol('other-session');
  const resolveScopeSessionId = (sessionId?: string | null): string | null | typeof OTHER_SESSION => {
    const ambient = getCurrentAgentContext()?.sessionId;
    if (ambient == null) return sessionId ?? null;
    return sessionId != null && sessionId !== ambient.toString() ? OTHER_SESSION : ambient.toString();
  };
  const OTHER_SESSION_REFUSAL = "I can only read this conversation's history.";
  const SESSION_ID_DESCRIPTION =
    'Leave empty: history is limited to the current conversation (another session ID is refused)';

  const searchChatHistory = tool(
    async ({ query, sessionId, limit }) => {
      try {
        let messages: ChatMessage[] = Array.from(db.my_chat_messages.iter());

        // Scope to a single session (explicit arg, else current session).
        const scopeSessionId = resolveScopeSessionId(sessionId);
        if (scopeSessionId === OTHER_SESSION) return OTHER_SESSION_REFUSAL;
        if (scopeSessionId) {
          messages = messages.filter((m) => m.sessionId?.toString() === scopeSessionId);
        }

        // Sort by time ascending
        messages.sort((a, b) => parseTime(a.createdAt) - parseTime(b.createdAt));

        // Search by keyword
        const queryLower = query.toLowerCase();
        const matched = messages.filter((m) => (m.content ?? '').toLowerCase().includes(queryLower));

        const results = matched.slice(-(limit ?? 20));

        if (results.length === 0) {
          return `No messages found matching "${query}"${scopeSessionId ? ` in session ${scopeSessionId}` : ''}.`;
        }

        const lines = results.map((m) => formatMessage(m, myIdentity));
        return `Found ${matched.length} messages matching "${query}" (showing last ${results.length}):\n\n${lines.join('\n')}`;
      } catch (err) {
        return `Error searching chat: ${err instanceof Error ? err.message : String(err)}`;
      }
    },
    {
      name: 'search_chat_history',
      description:
        'Search past chat messages by keyword. Use this to find earlier conversations, recall what was discussed, or answer questions about prior chat context.',
      schema: z.object({
        query: z.string().describe('Search keyword or phrase to find in message content'),
        sessionId: z.string().optional().nullable().describe(SESSION_ID_DESCRIPTION),
        limit: z.number().optional().nullable().describe('Max results to return (default 20)'),
      }),
    },
  );

  const getRecentMessages = tool(
    async ({ sessionId, count }) => {
      try {
        let messages: ChatMessage[] = Array.from(db.my_chat_messages.iter());

        const scopeSessionId = resolveScopeSessionId(sessionId);
        if (scopeSessionId === OTHER_SESSION) return OTHER_SESSION_REFUSAL;
        if (scopeSessionId) {
          messages = messages.filter((m) => m.sessionId?.toString() === scopeSessionId);
        }

        messages.sort((a, b) => parseTime(a.createdAt) - parseTime(b.createdAt));

        const n = count ?? 20;
        const recent = messages.slice(-n);

        if (recent.length === 0) {
          return `No messages found${scopeSessionId ? ` in session ${scopeSessionId}` : ''}.`;
        }

        const lines = recent.map((m) => formatMessage(m, myIdentity));
        const total = messages.length;
        const header = total > n ? `Showing last ${n} of ${total} messages:\n\n` : '';
        return `${header}${lines.join('\n')}`;
      } catch (err) {
        return `Error fetching messages: ${err instanceof Error ? err.message : String(err)}`;
      }
    },
    {
      name: 'get_recent_messages',
      description:
        'Get the most recent chat messages. Use this to review conversation history, catch up on what was discussed before you joined, or get context for the current conversation.',
      schema: z.object({
        sessionId: z.string().optional().nullable().describe(SESSION_ID_DESCRIPTION),
        count: z.number().optional().nullable().describe('Number of recent messages to retrieve (default 20)'),
      }),
    },
  );

  return [searchChatHistory, getRecentMessages];
}
