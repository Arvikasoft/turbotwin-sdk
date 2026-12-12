/**
 * `streamChatReply`'s delivery contract — placeholder first, incremental edits,
 * final edit lands.
 *
 * This method had no test of any kind despite being how every agent's chat reply
 * reaches a user. The gap was not academic: a consumer's onboarding agent stopped
 * calling it, hand-rolled an accumulate-then-send loop, and shipped several
 * seconds of dead air followed by the whole answer at once. Nothing failed —
 * both paths produce the same final message, so only the DELIVERY differs, and
 * nothing was asserting on delivery.
 *
 * These pin the three observable properties a consumer depends on, so a future
 * refactor that quietly collapses streaming into a single send fails here.
 */
import { describe, it, expect, vi, beforeEach, afterEach, type MockInstance } from 'vite-plus/test';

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

import { BaseAgent, getCurrentAgentContext, type BaseAgentConfig } from '../base-agent.js';
import { isUnfinishedReply } from '../chat-subscription.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

const PRESENCE = 1n;
const SESSION = 42n;
const MESSAGE_ID = 777n;

/** Stubs the chat primitives and the token source — no Spacetime, no network. */
class StreamingTestAgent extends BaseAgent {
  readonly sent: string[] = [];
  readonly edits: string[] = [];
  tokens: string[] = [];
  /** Set to make the token stream throw before its first token. */
  streamError: Error | null = null;
  /** Set to play a placeholder echo that never arrives (the non-streaming fallback). */
  captureFails = false;

  protected getSystemPrompt(): string {
    return 'test';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start(): Promise<void> {
    this.initialize();
  }
  async stop(): Promise<void> {}

  protected captureOwnMessageId(): Promise<bigint | null> {
    return Promise.resolve(this.captureFails ? null : MESSAGE_ID);
  }
  protected async sendChat(_p: bigint, _s: bigint, content: string): Promise<boolean> {
    this.sent.push(content);
    return true;
  }
  protected async editChat(_id: bigint, content: string): Promise<boolean> {
    this.edits.push(content);
    return true;
  }
  /** Set to play a tool that created a bundle this turn (it pushes to the context). */
  handoffCommand: string | null = null;
  /** Set to hold the stream before its first token until the promise settles. */
  gate: Promise<void> | null = null;
  async *queryStream(): AsyncGenerator<string, string> {
    if (this.handoffCommand) getCurrentAgentContext()?.handoffCommands?.push(this.handoffCommand);
    if (this.gate) await this.gate;
    if (this.streamError) throw this.streamError;
    for (const t of this.tokens) {
      yield t;
      // Clear the throttle window so each token produces an edit.
      await new Promise((r) => setTimeout(r, 1));
    }
    return this.tokens.join('');
  }

  run(options?: { throttleMs?: number; placeholder?: string }): Promise<string> {
    return (
      this as unknown as {
        streamChatReply: (p: bigint, s: bigint, q: string, o?: unknown) => Promise<string>;
      }
    ).streamChatReply(PRESENCE, SESSION, 'question', options);
  }
}

function makeAgent(over?: Partial<BaseAgentConfig>): StreamingTestAgent {
  const cfg: BaseAgentConfig = {
    name: 'stream-test',
    description: 'test',
    enabled: true,
    llm: { apiKey: 'sk-test' },
    ...over,
  };
  const a = new StreamingTestAgent(cfg, {} as never);
  (a as unknown as { connections: unknown }).connections = { multiplayer: {} };
  return a;
}

describe('streamChatReply delivery contract', () => {
  it('posts the "..." placeholder BEFORE any token arrives', async () => {
    const a = makeAgent();
    let release!: () => void;
    a.gate = new Promise((r) => (release = r));
    a.tokens = ['hi'];
    const turn = a.run({ throttleMs: 0 });
    await new Promise((r) => setTimeout(r, 5));
    // The receipt is the whole point: the user sees acknowledgement immediately,
    // not after the model has finished thinking. The stream is still held here.
    expect(a.sent).toEqual(['...']);
    expect(a.edits).toEqual([]);
    release();
    await turn;
  });

  it('honours a custom placeholder', async () => {
    const a = makeAgent();
    a.tokens = ['hi'];
    await a.run({ throttleMs: 0, placeholder: 'thinking…' });
    expect(a.sent[0]).toBe('thinking…');
  });

  it('edits INCREMENTALLY as tokens arrive, rather than once at the end', async () => {
    const a = makeAgent();
    a.tokens = ['ab', 'cd', 'ef'];
    await a.run({ throttleMs: 0 });
    // More than one edit is the property that distinguishes streaming from an
    // accumulate-then-send loop — the exact regression this file exists for.
    expect(a.edits.length).toBeGreaterThan(1);
    // ...and each edit is a growing prefix of the final answer.
    for (let i = 1; i < a.edits.length; i++) {
      expect(a.edits[i].startsWith(a.edits[i - 1])).toBe(true);
    }
  });

  it('lands a final edit containing the complete response, and returns it', async () => {
    const a = makeAgent();
    a.tokens = ['ab', 'cd', 'ef'];
    const reply = await a.run({ throttleMs: 0 });
    expect(a.edits[a.edits.length - 1]).toBe('abcdef');
    expect(reply).toBe('abcdef');
  });

  it('sends exactly one chat message — the placeholder it then edits', async () => {
    const a = makeAgent();
    a.tokens = ['ab', 'cd'];
    await a.run({ throttleMs: 0 });
    expect(a.sent).toHaveLength(1);
  });
});

describe('callReducer on a dropped socket', () => {
  it('returns false instead of hanging when the reducer never answers', async () => {
    // The Spacetime SDK neither answers nor rejects a reducer call whose socket
    // closes. An unbounded await here (placeholder, edits, reply) wedged the
    // chat turn and every later message queued behind it in that session.
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    try {
      const a = makeAgent();
      const call = (
        a as unknown as {
          callReducer: (label: string, fn: () => Promise<void>) => Promise<boolean>;
        }
      ).callReducer('sendAgentChatMessage', () => new Promise<void>(() => {}));
      await vi.advanceTimersByTimeAsync(15_000);
      await expect(call).resolves.toBe(false);
    } finally {
      vi.useRealTimers();
    }
  });

  it('the final edit quotes a handoff command exactly, even when the model retyped it short', async () => {
    const a = makeAgent();
    a.handoffCommand = '/handoff 622c85fd-8ee7-43f9-9e39-ae84461d9d60';
    a.tokens = ['Run ', '/handoff 622c85fd-8ee7-43f9-9e39-ae84461', ' in Claude Code.'];
    const reply = await a.run({ throttleMs: 0 });
    expect(a.edits[a.edits.length - 1]).toBe('Run /handoff 622c85fd-8ee7-43f9-9e39-ae84461d9d60 in Claude Code.');
    expect(reply).toBe(a.edits[a.edits.length - 1]);
  });
});

describe('a turn that ends with no reply text', () => {
  // Nothing replaces the placeholder, so "..." is the user's whole answer, or
  // only whitespace does, which leaves a blank message. Neither may be silent:
  // each logs an error and counts in emptyReplies, not in errorsCount (a chat user can
  // cause one, and errorsCount drives the health label).
  let consoleError: MockInstance<typeof console.error>;
  const turnEndLogs = (): string[] =>
    consoleError.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('streamChatReply: turn ended'));

  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  });
  afterEach(() => {
    consoleError.mockRestore();
  });

  it('logs an error and counts it when the stream yields no text', async () => {
    const a = makeAgent();
    a.tokens = [];
    await a.run({ throttleMs: 0 });
    expect(a.edits).toEqual([]);
    expect(turnEndLogs()).toEqual([
      expect.stringContaining('turn ended with no reply text, so the placeholder stays (session=42, msg=777)'),
    ]);
    expect(a.getStatus().emptyReplies).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('does not count a turn that replied', async () => {
    const a = makeAgent();
    a.tokens = ['hi'];
    await a.run({ throttleMs: 0 });
    expect(turnEndLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().emptyReplies).toBe(0);
  });

  it('counts a failed stream once, as the streaming error, and edits the note in', async () => {
    const a = makeAgent();
    a.streamError = new Error('stream broke');
    const reply = await a.run({ throttleMs: 0 });
    expect(a.edits).toEqual([reply]);
    expect(reply).toContain('an error stopped me while working on "question"');
    expect(turnEndLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(1);
    expect(a.getStatus().emptyReplies).toBe(0);
  });

  it('logs the same when the non-streaming fallback gets an empty reply', async () => {
    const a = makeAgent();
    a.captureFails = true;
    (a as unknown as { agent: unknown }).agent = { invoke: async () => ({ messages: [{ content: '' }] }) };
    await a.run({ throttleMs: 0 });
    expect(a.sent).toEqual(['...']);
    expect(turnEndLogs()).toEqual([
      expect.stringContaining('turn ended with no reply text, so the placeholder stays (session=42, msg=none)'),
    ]);
    expect(a.getStatus().emptyReplies).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('logs an error and counts it when the reply is only whitespace, which is still edited in', async () => {
    const a = makeAgent();
    a.tokens = [' ', '\n'];
    await a.run({ throttleMs: 0 });
    // The edits are unchanged: the multiplayer module accepts a blank message.
    expect(a.edits[a.edits.length - 1]).toBe(' \n');
    expect(turnEndLogs()).toEqual([
      expect.stringContaining('turn ended with a reply of only whitespace (session=42, msg=777)'),
    ]);
    expect(a.getStatus().emptyReplies).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('logs the same when the non-streaming fallback gets a reply of only whitespace', async () => {
    const a = makeAgent();
    a.captureFails = true;
    (a as unknown as { agent: unknown }).agent = { invoke: async () => ({ messages: [{ content: ' ' }] }) };
    await a.run({ throttleMs: 0 });
    expect(a.sent).toEqual(['...', ' ']);
    expect(turnEndLogs()).toEqual([
      expect.stringContaining('turn ended with a reply of only whitespace (session=42, msg=none)'),
    ]);
    expect(a.getStatus().emptyReplies).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });
});

describe('the turn deadline on the non-streaming fallback', () => {
  let consoleError: MockInstance<typeof console.error>;
  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  });
  afterEach(() => {
    consoleError.mockRestore();
  });

  // The placeholder's id is unknown on this path, so the note is a second message,
  // as a fallback answer is. Without the deadline this turn never ends.
  it('aborts a hung invoke and sends the unfinished-reply note', async () => {
    const a = makeAgent({ turnDeadlineMs: 50 });
    a.captureFails = true;
    // As LangGraph does: a run fails once its signal aborts, whatever its nodes are waiting on.
    (a as unknown as { agent: unknown }).agent = {
      invoke: (_input: unknown, cfg: { signal: AbortSignal }) =>
        new Promise((_resolve, reject) =>
          cfg.signal.addEventListener('abort', () => reject(new Error('Abort')), { once: true }),
        ),
    };
    const reply = await a.run({ throttleMs: 0 });
    expect(reply).toContain('I ran out of time while working on "question"');
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(a.sent).toEqual(['...', reply]);
    expect(consoleError.mock.calls.map((c) => String(c[0]))).toEqual([
      '[agent-sdk] stream-test turn aborted at the deadline after 0.05s (thread=stream-test-session-42)',
    ]);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().emptyReplies).toBe(0);
  }, 2_000);

  it('sends the note for a fallback turn that failed for another reason, and counts the error', async () => {
    const a = makeAgent({ turnDeadlineMs: 60_000 });
    a.captureFails = true;
    (a as unknown as { agent: unknown }).agent = { invoke: async () => Promise.reject(new Error('model refused')) };
    const reply = await a.run({ throttleMs: 0 });
    expect(reply).toContain('an error stopped me while working on "question"');
    expect(a.sent).toEqual(['...', reply]);
    expect(a.getStatus().turnStalls).toBe(0);
    expect(a.getStatus().errorsCount).toBe(1);
  });
});

describe('drain at shutdown', () => {
  // On a redeploy the old instance gets SIGTERM while it may be mid-answer. It
  // used to exit after 3 s, leaving "..." or a half-streamed answer behind.
  let consoleError: MockInstance<typeof console.error>;
  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  });
  afterEach(() => {
    consoleError.mockRestore();
  });

  const tick = () => new Promise((r) => setTimeout(r, 5));

  it('waits for the turn in flight, so its final edit lands first', async () => {
    const a = makeAgent();
    let release!: () => void;
    a.gate = new Promise((r) => (release = r));
    a.tokens = ['done'];
    const turn = a.run({ throttleMs: 0 });
    await tick();

    let drained = false;
    const drain = a.drain(10_000).then(() => (drained = true));
    await tick();
    expect(drained).toBe(false);

    release();
    await drain;
    await expect(turn).resolves.toBe('done');
    expect(a.edits[a.edits.length - 1]).toBe('done');
  });

  it('leaves a turn that has not started yet for the next instance', async () => {
    const a = makeAgent();
    a.tokens = ['late'];
    await a.drain(10_000);
    await expect(a.run({ throttleMs: 0 })).resolves.toBe('');
    // No placeholder: the next instance's start pass answers this message.
    expect(a.sent).toEqual([]);
  });

  it('aborts a turn that outlives the drain and edits a note about the restart over it', async () => {
    const a = makeAgent(); // turnDeadlineMs 0: no deadline of its own
    // The real queryStream, on a graph that, as LangGraph does, fails once its signal aborts.
    (a as unknown as { queryStream: unknown }).queryStream = BaseAgent.prototype.queryStream;
    (a as unknown as { agent: unknown }).agent = {
      stream: (_input: unknown, cfg: { signal: AbortSignal }) =>
        Promise.resolve({
          [Symbol.asyncIterator]: () => ({
            next: () =>
              new Promise((_resolve, reject) =>
                cfg.signal.addEventListener('abort', () => reject(new Error('Abort')), { once: true }),
              ),
          }),
        }),
    };
    const turn = a.run({ throttleMs: 0 });
    await tick();

    await a.drain(20);
    const reply = await turn;
    expect(reply).toContain('I was restarted while working on "question"');
    expect(a.edits).toEqual([reply]);
    expect(consoleError.mock.calls.map((c) => String(c[0]))).toContain(
      '[agent-sdk] stream-test turn aborted for shutdown (thread=stream-test-session-42)',
    );
    // A shutdown is not a stalled turn.
    expect(a.getStatus().turnStalls).toBe(0);
  });
});
