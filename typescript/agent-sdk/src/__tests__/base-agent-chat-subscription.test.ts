/**
 * `BaseAgent.subscribeToChatMessages` / `captureOwnMessageId` / `chatContentMatches`
 * as a subclass sees them: the overridable protected methods, the agent context
 * the handler runs in, and the error path. The filtering and matching logic itself
 * is tested in chat-subscription.test.ts.
 */
import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class {
    bindTools() {
      return { invoke: vi.fn() };
    }
  },
}));

vi.mock('@langchain/langgraph', () => {
  const AnnotationFn = Object.assign((_opts: unknown) => ({}), { Root: (_spec: unknown) => ({ spec: {}, State: {} }) });
  return {
    StateGraph: class {
      addNode() {
        return this;
      }
      addEdge() {
        return this;
      }
      addConditionalEdges() {
        return this;
      }
      compile() {
        return {};
      }
    },
    MessagesAnnotation: { spec: {}, State: {} },
    Annotation: AnnotationFn,
    MemorySaver: class {},
    START: 'start',
    END: 'end',
  };
});
vi.mock('@langchain/langgraph/prebuilt', () => ({ ToolNode: class {}, toolsCondition: () => 'end' }));
vi.mock('@langchain/core/messages', () => ({
  HumanMessage: class {},
  SystemMessage: class {},
  AIMessage: class {},
}));
vi.mock('@turbotwin/sdk', () => ({}));
vi.mock('../tools/memory-tools.js', () => ({ autoRecallContext: () => null }));

import { BaseAgent, getCurrentAgentContext, type AgentCallContext, type BaseAgentConfig } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

type Handler = (ctx: unknown, msg: any) => void;

const sender = (id: string) => ({ id, isEqual: (o: any) => o?.id === id });

/** `rows` is the cache that `iter()` returns: what the subscription applied before start. */
function fakeMultiplayer(rows: any[] = []) {
  const handlers = new Set<Handler>();
  const multiplayer: any = {
    identity: sender('me'),
    db: {
      my_chat_messages: {
        onInsert: (h: Handler) => {
          handlers.add(h);
        },
        removeOnInsert: (h: Handler) => {
          handlers.delete(h);
        },
        iter: () => rows,
      },
    },
    reducers: { editChatMessage: vi.fn() },
  };
  const emit = (msg: any) => {
    for (const h of [...handlers]) h(undefined, msg);
  };
  return { multiplayer, emit, handlers, rows };
}

class ChatAgent extends BaseAgent {
  readonly received: Array<{ sessionId: bigint; content: string; raw: unknown; ctx: AgentCallContext | undefined }> = [];
  /** Set to make onChatMessage reject. */
  failWith: Error | null = null;
  /** Content matcher override, to prove captureOwnMessageId goes through the method. */
  matcher: ((sent: string, echoed: string) => boolean) | null = null;

  protected getSystemPrompt(): string {
    return 'test';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start(): Promise<void> {}
  async stop(): Promise<void> {}

  protected async onChatMessage(sessionId: bigint, content: string, raw: unknown): Promise<void> {
    this.received.push({ sessionId, content, raw, ctx: getCurrentAgentContext() });
    if (this.failWith) throw this.failWith;
  }
  protected chatContentMatches(sent: string, echoed: string): boolean {
    return this.matcher ? this.matcher(sent, echoed) : super.chatContentMatches(sent, echoed);
  }

  setRunning(v: boolean) {
    this.running = v;
  }
  subscribe() {
    return this.subscribeToChatMessages();
  }
  capture(sessionId: bigint, matchContent?: string, timeoutMs?: number) {
    return this.captureOwnMessageId(sessionId, matchContent, timeoutMs);
  }
}

function makeAgent(multiplayer?: unknown): ChatAgent {
  const cfg: BaseAgentConfig = {
    name: 'chat-test',
    description: 'test',
    enabled: true,
    llm: { apiKey: 'sk-test' },
  };
  const a = new ChatAgent(cfg, {} as never);
  (a as unknown as { connections: unknown }).connections = multiplayer ? { multiplayer } : {};
  return a;
}

const userMsg = (over: Record<string, unknown> = {}) => ({
  sessionId: 5n,
  content: 'hello',
  senderActorType: { tag: 'User' },
  senderIdentity: sender('u1'),
  ...over,
});

describe('BaseAgent.subscribeToChatMessages', () => {
  beforeEach(() => {
    vi.spyOn(console, 'log').mockImplementation(() => {});
    vi.spyOn(console, 'warn').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.restoreAllMocks();
  });

  it('returns null when there is no multiplayer connection', () => {
    expect(makeAgent().subscribe()).toBeNull();
  });

  it('hands a user message to onChatMessage inside an agent context that carries the sender and send time', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    a.subscribe();
    const msg = userMsg({ createdAt: { microsSinceUnixEpoch: 1234n } });
    emit(msg);
    expect(a.received).toHaveLength(1);
    expect(a.received[0].sessionId).toBe(5n);
    expect(a.received[0].content).toBe('hello');
    expect(a.received[0].raw).toBe(msg);
    expect(a.received[0].ctx?.sessionId).toBe(5n);
    expect(a.received[0].ctx?.presenceId).toBeNull();
    expect(a.received[0].ctx?.senderIdentity).toBe(msg.senderIdentity);
    expect(a.received[0].ctx?.triggerAt).toBe(1234n);
  });

  it('drops messages until the agent is running', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.subscribe();
    emit(userMsg());
    expect(a.received).toHaveLength(0);
    a.setRunning(true);
    emit(userMsg());
    expect(a.received).toHaveLength(1);
  });

  it('takes no new message once a shutdown drain has begun', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    a.subscribe();
    await a.drain(0);
    // Left for the next instance's start pass, which answers what it missed.
    emit(userMsg());
    expect(a.received).toHaveLength(0);
  });

  it("does not hand over its own or another agent's messages", () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    a.subscribe();
    emit(userMsg({ senderIdentity: sender('me') }));
    emit(userMsg({ senderActorType: { tag: 'Agent' } }));
    expect(a.received).toHaveLength(0);
  });

  it('records an error when onChatMessage rejects, and keeps listening', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    const recordError = vi.fn();
    (a as unknown as { recordError: unknown }).recordError = recordError;
    a.setRunning(true);
    a.subscribe();
    const boom = new Error('boom');
    a.failWith = boom;
    emit(userMsg());
    await vi.waitFor(() => expect(recordError).toHaveBeenCalledWith(boom));
    a.failWith = null;
    emit(userMsg({ content: 'again' }));
    expect(a.received.map((r) => r.content)).toEqual(['hello', 'again']);
  });

  it('the returned cleanup stops delivery', () => {
    const { multiplayer, emit, handlers } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    const unsubscribe = a.subscribe()!;
    expect(handlers.size).toBe(1);
    unsubscribe();
    expect(handlers.size).toBe(0);
    emit(userMsg());
    expect(a.received).toHaveLength(0);
  });
});

describe('BaseAgent.subscribeToChatMessages: missed chat at start', () => {
  beforeEach(() => {
    vi.spyOn(console, 'log').mockImplementation(() => {});
    vi.spyOn(console, 'warn').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.restoreAllMocks();
  });

  /** The start pass runs one tick after subscribe. */
  const tick = () => new Promise((r) => setTimeout(r, 0));
  const minutesAgo = (n: number) => ({ microsSinceUnixEpoch: BigInt(Date.now() - n * 60_000) * 1000n });
  const NOTE = 'I could not finish this answer. Please ask again.';

  it('answers a message that arrived before the agent started, with its send time', async () => {
    const createdAt = minutesAgo(2);
    const { multiplayer } = fakeMultiplayer([userMsg({ createdAt, messageId: 1n })]);
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    a.subscribe();
    await tick();
    expect(a.received).toHaveLength(1);
    expect(a.received[0].content).toBe('hello');
    expect(a.received[0].ctx?.triggerAt).toBe(createdAt.microsSinceUnixEpoch);
  });

  it('does nothing when the agent is not running, or when cleanup runs first', async () => {
    const { multiplayer } = fakeMultiplayer([userMsg({ createdAt: minutesAgo(2) })]);
    const stopped = makeAgent(multiplayer);
    stopped.subscribe();
    const cleanedUp = makeAgent(multiplayer);
    cleanedUp.setRunning(true);
    cleanedUp.subscribe()!();
    await tick();
    expect(stopped.received).toHaveLength(0);
    expect(cleanedUp.received).toHaveLength(0);
  });

  it('does not answer a message twice across a reconnect restart', async () => {
    const { multiplayer, emit, rows } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    const unsubscribe = a.subscribe()!;
    await tick();
    const live = userMsg({ createdAt: minutesAgo(1), messageId: 2n });
    emit(live);
    expect(a.received).toHaveLength(1);
    // Reconnect: the new cache holds the message, and the reply has not landed yet.
    unsubscribe();
    rows.push(live);
    a.subscribe();
    await tick();
    expect(a.received).toHaveLength(1);
  });

  it('replaces its own dead "..." placeholder on the first start only, and does not re-answer that question', async () => {
    const { multiplayer } = fakeMultiplayer([
      userMsg({ createdAt: minutesAgo(3), messageId: 1n }),
      userMsg({
        createdAt: minutesAgo(2),
        messageId: 77n,
        content: '...',
        senderIdentity: sender('me'),
        senderActorType: { tag: 'Agent' },
      }),
    ]);
    const a = makeAgent(multiplayer);
    a.setRunning(true);
    const unsubscribe = a.subscribe()!;
    await tick();
    await vi.waitFor(() => expect(multiplayer.reducers.editChatMessage).toHaveBeenCalledTimes(1));
    expect(multiplayer.reducers.editChatMessage).toHaveBeenCalledWith({ messageId: 77n, content: NOTE });
    expect(a.received).toHaveLength(0);
    unsubscribe();
    a.subscribe();
    await tick();
    await tick();
    expect(multiplayer.reducers.editChatMessage).toHaveBeenCalledTimes(1);
  });
});

describe('BaseAgent.captureOwnMessageId', () => {
  beforeEach(() => {
    vi.spyOn(console, 'log').mockImplementation(() => {});
    vi.spyOn(console, 'warn').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });

  it('resolves null at once when there is no multiplayer connection', async () => {
    await expect(makeAgent().capture(5n, 'x')).resolves.toBeNull();
  });

  it('captures the id of our own echoed message', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    const p = a.capture(5n, 'hello');
    emit({ sessionId: 5n, content: 'hello', senderIdentity: sender('me'), messageId: 99n });
    await expect(p).resolves.toBe(99n);
    // The default matcher prefix-matches long narration chunks on their first 64 characters.
    const long = a.capture(5n, `${'z'.repeat(64)}1`);
    emit({ sessionId: 5n, content: `${'z'.repeat(64)}2`, senderIdentity: sender('me'), messageId: 98n });
    await expect(long).resolves.toBe(98n);
  });

  it('matches content through the overridable chatContentMatches', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    a.matcher = (sent, echoed) => echoed === `${sent}!`;
    const p = a.capture(5n, 'hello');
    emit({ sessionId: 5n, content: 'hello', senderIdentity: sender('me'), messageId: 1n });
    emit({ sessionId: 5n, content: 'hello!', senderIdentity: sender('me'), messageId: 2n });
    await expect(p).resolves.toBe(2n);
  });

  it('gives up after 3000 ms by default and after the given timeout otherwise', async () => {
    vi.useFakeTimers();
    const { multiplayer } = fakeMultiplayer();
    const a = makeAgent(multiplayer);
    const settled: string[] = [];
    void a.capture(5n).then(() => settled.push('default'));
    void a.capture(5n, undefined, 100).then(() => settled.push('short'));
    await vi.advanceTimersByTimeAsync(100);
    expect(settled).toEqual(['short']);
    await vi.advanceTimersByTimeAsync(2899);
    expect(settled).toEqual(['short']);
    await vi.advanceTimersByTimeAsync(1);
    expect(settled).toEqual(['short', 'default']);
  });
});
