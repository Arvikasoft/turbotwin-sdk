/**
 * Chat history is scoped to the ambient conversation: my_chat_messages holds
 * every user's DM with the agent, so another session id must be refused.
 */
import { describe, it, expect } from 'vite-plus/test';
import { createChatHistoryTools } from './chat-history-tools.js';
import { runInAgentContext } from '../base-agent.js';

const msg = (sessionId: bigint, content: string, at: number) => ({
  content,
  sessionId,
  senderName: 'Ada',
  senderIdentity: {},
  createdAt: BigInt(at),
});

const tools = createChatHistoryTools({
  multiplayer: {
    identity: {},
    db: { my_chat_messages: { iter: () => [msg(1n, 'mine hello', 1), msg(2n, 'other secret hello', 2)] } },
  },
} as any);
const search = tools.find((t) => t.name === 'search_chat_history')!;
const recent = tools.find((t) => t.name === 'get_recent_messages')!;
const inSession1 = <T>(fn: () => Promise<T>) => runInAgentContext({ sessionId: 1n, presenceId: null }, fn);

describe('chat history scoping', () => {
  it('with an ambient session, reads only that session and refuses another', async () => {
    const out = await inSession1(() => search.invoke({ query: 'hello' }));
    expect(out).toContain('mine hello');
    expect(out).not.toContain('secret');
    expect(await inSession1(() => search.invoke({ query: 'hello', sessionId: '2' }))).toBe(
      "I can only read this conversation's history.",
    );
    expect(await inSession1(() => recent.invoke({ sessionId: '2' }))).toBe("I can only read this conversation's history.");
    expect(await inSession1(() => recent.invoke({ sessionId: '1' }))).toContain('mine hello');
  });

  it('without ambient context, behaviour is unchanged (explicit arg, else all)', async () => {
    expect(await recent.invoke({ sessionId: '2' })).toContain('other secret hello');
    const all = await recent.invoke({});
    expect(all).toContain('mine hello');
    expect(all).toContain('other secret hello');
  });

  it('names another sender by the row senderName', async () => {
    expect(await inSession1(() => recent.invoke({}))).toContain('Ada: mine hello');
  });
});
