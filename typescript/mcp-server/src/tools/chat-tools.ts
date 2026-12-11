/**
 * Chat tools - search, retrieve, and send chat messages via MCP
 */

import { z } from 'zod';
import { Identity, validateTimestamp, type ChatMessageRow as ChatMessage } from '@turbotwin/sdk';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, safeJson } from './types.js';

function parseTime(ts: unknown): number {
  if (!ts) return 0;
  if (typeof (ts as any).toDate === 'function') return (ts as any).toDate().getTime();
  return Number(ts) / 1000; // microseconds to ms
}

function formatMessage(msg: ChatMessage): string {
  const sender = msg.senderName ?? 'Unknown';
  const time = new Date(parseTime(msg.createdAt)).toLocaleTimeString();
  const actorType = msg.senderActorType?.tag ?? '';
  const actorSuffix = actorType && actorType !== 'Player' ? ` [${actorType}]` : '';
  return `[${time}] ${sender}${actorSuffix}: ${msg.content}`;
}

/**
 * Parse a human-readable time range into start/end ISO timestamps.
 */
function parseTimeRange(timeRange: string): { startTime: string; endTime: string } {
  const now = Date.now();
  const endTime = new Date(now).toISOString();
  const lower = timeRange.toLowerCase().trim();

  const lastMatch = lower.match(/^last\s+(\d+)\s+(second|minute|hour|day|week)s?$/);
  if (lastMatch) {
    const amount = parseInt(lastMatch[1], 10);
    const unit = lastMatch[2];
    const multipliers: Record<string, number> = {
      second: 1000,
      minute: 60 * 1000,
      hour: 60 * 60 * 1000,
      day: 24 * 60 * 60 * 1000,
      week: 7 * 24 * 60 * 60 * 1000,
    };
    const ms = now - amount * multipliers[unit];
    return { startTime: new Date(ms).toISOString(), endTime };
  }

  // Non-relative input is interpolated directly into a SQL string literal,
  // so it must be a strict ISO 8601 timestamp (throws on anything else).
  return { startTime: validateTimestamp(timeRange.trim()), endTime };
}

export function createChatTools(ctx: ToolContext): McpToolDef[] {
  const tools: McpToolDef[] = [];
  // A view: subscribed while the tools use it (McpToolDef.needs), never one-off.
  const needs = { multiplayer: ['my_chat_messages'] };

  // Access connections at call time (not capture time) to survive switch_org
  const getMpDb = () => {
    const mp = ctx.connections.multiplayer;
    if (!mp) throw new Error('Multiplayer module not connected');
    return mp.db as any;
  };

  tools.push({
    name: 'search_chat_history',
    description: 'Search past chat messages by keyword. Searches the my_chat_messages view.',
    needs,
    inputSchema: z.object({
      query: z.string().describe('Search keyword or phrase to find in message content'),
      sessionId: z.string().optional().describe('Filter to a specific session ID'),
      limit: z.number().optional().describe('Max results to return (default 20)'),
    }),
    handler: async (args) => {
      const { query, sessionId, limit } = args as { query: string; sessionId?: string; limit?: number };
      try {
        let messages: ChatMessage[] = Array.from(getMpDb().my_chat_messages?.iter?.() ?? []);

        if (sessionId) {
          messages = messages.filter((m) => m.sessionId?.toString() === sessionId);
        }

        messages.sort((a, b) => parseTime(a.createdAt) - parseTime(b.createdAt));

        const queryLower = query.toLowerCase();
        const matched = messages.filter((m) => (m.content ?? '').toLowerCase().includes(queryLower));

        const n = limit ?? 20;
        const results = matched.slice(-n);

        if (results.length === 0) {
          return textResult(`No messages found matching "${query}"${sessionId ? ` in session ${sessionId}` : ''}.`);
        }

        const lines = results.map((m) => formatMessage(m));
        return textResult(`Found ${matched.length} messages matching "${query}" (showing last ${results.length}):\n\n${lines.join('\n')}`);
      } catch (err) {
        return textResult(`Error searching chat: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'get_recent_messages',
    description: 'Get the N most recent chat messages from my_chat_messages, sorted by timestamp.',
    needs,
    inputSchema: z.object({
      sessionId: z.string().optional().describe('Filter to a specific session ID'),
      count: z.number().optional().describe('Number of recent messages to retrieve (default 20)'),
    }),
    handler: async (args) => {
      const { sessionId, count } = args as { sessionId?: string; count?: number };
      try {
        let messages: ChatMessage[] = Array.from(getMpDb().my_chat_messages?.iter?.() ?? []);

        if (sessionId) {
          messages = messages.filter((m) => m.sessionId?.toString() === sessionId);
        }

        messages.sort((a, b) => parseTime(a.createdAt) - parseTime(b.createdAt));

        const n = count ?? 20;
        const recent = messages.slice(-n);

        if (recent.length === 0) {
          return textResult(`No messages found${sessionId ? ` in session ${sessionId}` : ''}.`);
        }

        const lines = recent.map((m) => formatMessage(m));
        const total = messages.length;
        const header = total > n ? `Showing last ${n} of ${total} messages:\n\n` : '';
        return textResult(`${header}${lines.join('\n')}`);
      } catch (err) {
        return textResult(`Error fetching messages: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  tools.push({
    name: 'query_chat_history',
    description:
      "Query historical chat messages (time-travel). Served by the multiplayer module's chat_history procedure — scoped to sessions the caller participates in.",
    inputSchema: z.object({
      timeRange: z.string().describe('Human-readable time range (e.g., "last 24 hours", "last 7 days") or ISO timestamp for start'),
      userId: z.string().optional().describe('Filter by sender identity hex string'),
      limit: z.number().optional().describe('Maximum number of messages to return (default 50)'),
    }),
    handler: async (args) => {
      const { timeRange, userId, limit } = args as { timeRange: string; userId?: string; limit?: number };
      try {
        const { startTime, endTime } = parseTimeRange(timeRange);

        let sender: Identity | undefined;
        if (userId) {
          // Strict hex (optionally 0x-prefixed) — anything else is rejected
          // outright (fail closed).
          const hex = userId.startsWith('0x') || userId.startsWith('0X') ? userId.slice(2) : userId;
          if (!/^[0-9a-fA-F]+$/.test(hex)) {
            throw new Error(`Invalid sender identity hex string: ${userId}`);
          }
          sender = Identity.fromString(hex);
        }

        const mp = ctx.connections.multiplayer;
        if (!mp) throw new Error('Multiplayer module not connected');

        const messages = (await mp.procedures.chatHistory({
          startMicros: BigInt(Date.parse(startTime)) * 1000n,
          endMicros: BigInt(Date.parse(endTime)) * 1000n,
          sender,
          limit: limit ?? 50,
        })) as unknown as ChatMessage[];

        return textResult(
          safeJson({
            timeRange: { startTime, endTime },
            messageCount: messages.length,
            messages,
          }),
        );
      } catch (err) {
        return textResult(safeJson({ error: `Chat history query failed: ${err}` }));
      }
    },
  });

  tools.push({
    name: 'send_chat_message',
    description: 'Send a chat message to a multiplayer session.',
    inputSchema: z.object({
      sessionId: z.string().describe('The session ID to send the message to'),
      content: z.string().describe('The message content'),
    }),
    handler: async (args) => {
      const { sessionId, content } = args as { sessionId: string; content: string };
      try {
        if (!ctx.presenceId) {
          return textResult('Cannot send message: no presence ID (not joined to a session)');
        }

        await (ctx.connections.multiplayer!.reducers as any).sendChatMessage({
          sessionId: BigInt(sessionId),
          content,
          presenceId: ctx.presenceId,
        });

        return textResult(`Message sent to session ${sessionId}: "${content}"`);
      } catch (err) {
        return textResult(`Failed to send message: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
  });

  return tools;
}
