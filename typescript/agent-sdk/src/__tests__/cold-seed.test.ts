/**
 * Conversation state without a durable checkpointer: the cold seed from the mp
 * chat (`coldSeed`), the trigger time it needs (chat handler, streamChatReply
 * re-wrap) and the idle sweep of the agent's own MemorySaver (`endTurn`).
 */
import { describe, it, expect, vi } from 'vite-plus/test';
import { MemorySaver } from '@langchain/langgraph';

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class {
    bindTools() {
      return { invoke: vi.fn() };
    }
  },
}));
vi.mock('@turbotwin/sdk', () => ({}));

import { BaseAgent, getCurrentAgentContext, runInAgentContext, type AgentCallContext } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

class TestAgent extends BaseAgent {
  protected getSystemPrompt(): string {
    return 'test';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start(): Promise<void> {}
  async stop(): Promise<void> {}
}

const id = (hex: string) => ({ toHexString: () => hex, isEqual: (o: any) => o?.toHexString?.() === hex });
const me = id('aa');
const row = (sender: any, name: string, actor: string, content: string, at: bigint) => ({
  sessionId: 7n,
  senderIdentity: sender,
  senderName: name,
  senderActorType: { tag: actor },
  content,
  createdAt: { microsSinceUnixEpoch: at },
});

function makeAgent(rows: any[] = [], checkpointer?: any): any {
  return new TestAgent(
    { name: 'seed-agent', description: 'Test', enabled: true, llm: { apiKey: 'sk-test' }, checkpointer },
    { multiplayer: { identity: me, db: { my_chat_messages: { iter: () => rows } } } } as any,
  );
}

const inTurn = <T>(ctx: Partial<AgentCallContext>, fn: () => Promise<T>) =>
  runInAgentContext({ sessionId: 7n, presenceId: null, ...ctx }, fn);

describe('coldSeed', () => {
  it('names speakers when more than one person spoke, and caps rows and length', async () => {
    const alice = id('a1');
    const bob = id('b2');
    const rows = [
      ...Array.from({ length: 25 }, (_, i) => row(alice, 'Alice', 'Player', `a${i}`, BigInt(i))),
      row(bob, 'Bob', 'Player', 'x'.repeat(1500), 30n),
      row(me, 'Turbot', 'Agent', 'reply', 31n),
    ];
    const seed = await inTurn({ triggerAt: 100n }, () => makeAgent(rows).coldSeed('t', '7'));
    expect(seed).toHaveLength(20);
    expect(seed[0].content).toBe('Alice: a7');
    expect(seed[18].content).toBe(`Bob: ${'x'.repeat(1000)}`);
    expect(seed[19]._getType()).toBe('ai');
    expect(seed[19].content).toBe('reply');
  });

  it("keeps a swapped-out predecessor's answers as named context", async () => {
    // The session's agent was swapped to this identity (re-point, token rotation): the
    // thread is cold, and the old narrator's answer is what "those" refers to.
    const rows = [
      row(id('a1'), 'Alice', 'Player', "what's the max load of CR-7?", 1n),
      row(id('01d'), 'Narrator', 'Agent', 'CR-7 lifts 12 t.', 2n),
      row(id('a1'), 'Alice', 'Player', 'and how many of those are on site?', 3n),
    ];
    const seed: any[] = await inTurn({ triggerAt: 3n }, () => makeAgent(rows).coldSeed('t', '7'));
    expect(seed.map((m: any) => [m._getType(), m.content])).toEqual([
      ['human', "what's the max load of CR-7?"],
      ['human', 'Narrator: CR-7 lifts 12 t.'],
    ]);
  });

  it('leaves out a "..." placeholder and the unfinished-reply note: neither is an answer', async () => {
    const rows = [
      row(id('a1'), 'Alice', 'Player', 'how many trucks?', 1n),
      row(me, 'Turbot', 'Agent', '...', 2n),
      row(me, 'Turbot', 'Agent', 'I could not finish this answer. Please ask again.', 3n),
    ];
    const seed: any[] = await inTurn({ triggerAt: 9n }, () => makeAgent(rows).coldSeed('t', '7'));
    expect(seed.map((m: any) => m.content)).toEqual(['how many trucks?']);
  });

  it('is empty without a trigger time, with a checkpoint, or when the check throws', async () => {
    const rows = [row(id('a1'), 'Alice', 'Player', 'hello', 1n)];
    expect(await inTurn({}, () => makeAgent(rows).coldSeed('t', '7'))).toEqual([]);

    const saver = new MemorySaver();
    vi.spyOn(saver, 'getTuple').mockResolvedValue({} as any);
    expect(await inTurn({ triggerAt: 9n }, () => makeAgent(rows, saver).coldSeed('t', '7'))).toEqual([]);

    vi.spyOn(saver, 'getTuple').mockRejectedValue(new Error('mid-reconnect'));
    expect(await inTurn({ triggerAt: 9n }, () => makeAgent(rows, saver).coldSeed('t', '7'))).toEqual([]);

    // The same rows on an empty thread do seed.
    expect(await inTurn({ triggerAt: 9n }, () => makeAgent(rows).coldSeed('t', '7'))).toHaveLength(1);
  });
});

describe('trigger time', () => {
  it('the chat handler records the message time', async () => {
    const agent = makeAgent();
    let handler: (ctx: unknown, msg: unknown) => void = () => {};
    agent.connections.multiplayer.db.my_chat_messages.onInsert = (h: typeof handler) => {
      handler = h;
    };
    let seen: AgentCallContext | undefined;
    agent.onChatMessage = async () => {
      seen = getCurrentAgentContext();
    };
    agent.running = true;
    agent.subscribeToChatMessages();
    handler(null, { ...row(id('a1'), 'Alice', 'Player', 'hi', 42n), senderActorType: { tag: 'Player' } });
    await new Promise((r) => setTimeout(r, 0));
    expect(seen?.triggerAt).toBe(42n);
  });

  it('streamChatReply keeps it only for the session it came from', async () => {
    const agent = makeAgent();
    let seen: AgentCallContext | undefined;
    agent.streamChatReplyImpl = async () => {
      seen = getCurrentAgentContext();
      return '';
    };
    await inTurn({ triggerAt: 5n }, () => agent.streamChatReply(1n, 7n, 'q'));
    expect(seen?.triggerAt).toBe(5n);
    await inTurn({ triggerAt: 5n }, () => agent.streamChatReply(1n, 8n, 'q'));
    expect(seen?.triggerAt).toBeUndefined();
  });
});

describe('idle sweep', () => {
  const DAY = 24 * 60 * 60 * 1000;

  it('evicts idle threads of its own saver, never one in a turn or compacting', () => {
    const agent = makeAgent();
    const del = vi.spyOn(agent.checkpointer, 'deleteThread');
    const old = Date.now() - DAY - 1;
    for (const t of ['idle', 'busy', 'compacting']) agent.lastTurnAt.set(t, old);
    agent.turnIterations.set('busy', 1);
    agent.threads.compacting.add('compacting');
    agent.threads.summaries.set('idle', 'summary');
    agent.sessionTokensSpent.set('idle', 123);

    agent.endTurn('now');

    expect(del.mock.calls.map((c) => c[0])).toEqual(['idle']);
    expect(agent.threads.summaries.has('idle')).toBe(false);
    expect(agent.sessionTokensSpent.get('idle')).toBe(123);
    expect([...agent.lastTurnAt.keys()].sort()).toEqual(['busy', 'compacting', 'now']);
  });

  it('never evicts from a checkpointer it was given', () => {
    const saver = new MemorySaver();
    const del = vi.spyOn(saver, 'deleteThread');
    const agent = makeAgent([], saver);
    agent.lastTurnAt.set('idle', Date.now() - DAY - 1);
    agent.endTurn('now');
    expect(del).not.toHaveBeenCalled();
  });

  it('a failed delete only warns', async () => {
    const agent = makeAgent();
    vi.spyOn(agent.checkpointer, 'deleteThread').mockRejectedValue(new Error('boom'));
    const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
    agent.lastTurnAt.set('idle', Date.now() - DAY - 1);
    agent.endTurn('now');
    await new Promise((r) => setTimeout(r, 0));
    expect(warn).toHaveBeenCalledWith(expect.stringContaining('could not evict idle thread idle'), expect.any(Error));
    warn.mockRestore();
  });
});
