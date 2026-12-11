/**
 * The streaming path's only automated check.
 *
 * `_streamResponseChunks` is LOAD-BEARING and fails SILENTLY: LangGraph's
 * `streamMode: 'messages'` reroutes `.invoke()` through it, so if it stops
 * emitting per-token chunks the chat reply still renders (as one big blob) and
 * only TTS degrades — every sentence collapses into one. Nothing else in the
 * suite would go red. A live-API smoke check exists apart from this; CI needs a
 * stubbed one.
 *
 * Deliberately runs the REAL @langchain/langgraph v1 graph + the REAL
 * ResponsesChatModel — only the OpenAI HTTP client is faked. That also pins the
 * `typeof message.content === 'string'` filter in queryStream: if v1 ever hands
 * back content BLOCKS instead of a string, this goes red instead of shipping a
 * chat that streams the literal "..." placeholder forever.
 */
import { describe, it, expect, vi, beforeAll, beforeEach, afterEach, type MockInstance } from 'vite-plus/test';

const DELTAS = ['Hello there. ', 'Second sentence. ', 'Third one.'];

const streamEvents = () => [
  ...DELTAS.map((delta) => ({ type: 'response.output_text.delta', delta })),
  {
    type: 'response.completed',
    response: {
      model: 'gpt-5.6-luna-2026-07-30',
      status: 'completed',
      usage: {
        input_tokens: 100,
        output_tokens: 9,
        input_tokens_details: { cached_tokens: 40 },
        output_tokens_details: { reasoning_tokens: 0 },
      },
    },
  },
];

const requests: any[] = [];
/** The request options (create's second argument) of each request, in step with `requests`. */
const requestOptions: any[] = [];

/**
 * How the fake client answers the next streamed requests, oldest first; with
 * nothing queued it streams DELTAS. An entry gets the request options and
 * returns the events to stream, or a promise of them that the test settles
 * later (a request that never answers). An event that is a promise streams
 * once it settles (a body that stalls).
 */
const streamPlan: Array<(options: any) => any[] | Promise<any[]>> = [];

vi.mock('openai', () => ({
  default: class FakeOpenAI {
    responses = {
      create: async (req: any, options?: any) => {
        requests.push(req);
        requestOptions.push(options);
        if (!req.stream) {
          return {
            model: 'gpt-5.6-luna-2026-07-30',
            status: 'completed',
            output: [{ type: 'message', content: [{ type: 'output_text', text: DELTAS.join('') }] }],
            usage: { input_tokens: 100, output_tokens: 9 },
          };
        }
        const events = await (streamPlan.shift()?.(options) ?? streamEvents());
        return (async function* () {
          for (const e of events) yield e;
        })();
      },
    };
  },
}));

// initialize() attaches the memory subscription (a no-op without a memory connection).
vi.mock('@turbotwin/sdk', () => ({ ensureMemorySubscription: () => false }));

import { ResponsesChatModel } from '../responses-model.js';
import { BaseAgent, type BaseAgentConfig } from '../base-agent.js';
import { isUnfinishedReply } from '../chat-subscription.js';
import { tool, type StructuredToolInterface } from '@langchain/core/tools';
import { z } from 'zod';

class TestAgent extends BaseAgent {
  protected getSystemPrompt(): string {
    return 'You are a test agent';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start(): Promise<void> {
    this.initialize();
  }
  async stop(): Promise<void> {}
}

const config = (over?: Partial<BaseAgentConfig>): BaseAgentConfig => ({
  name: 'stream-agent',
  description: 'Test',
  enabled: true,
  llm: { apiKey: 'sk-test-key' },
  ...over,
});

describe('ResponsesChatModel', () => {
  it('yields one chunk per token delta (not one blob at the end)', async () => {
    const model = new ResponsesChatModel({ model: 'gpt-5.6-luna', apiKey: 'sk-test' });
    const texts: string[] = [];
    for await (const chunk of model._streamResponseChunks([], {} as any)) {
      if (chunk.text) texts.push(chunk.text);
    }
    expect(texts).toEqual(DELTAS);
  });

  // The call signal is what frees a stalled HTTP request: the OpenAI client's
  // own timeout ends once the response headers arrive.
  it('hands the call signal to the OpenAI request, streamed or not', async () => {
    const model = new ResponsesChatModel({ model: 'gpt-5.6-luna', apiKey: 'sk-test' });
    const signal = new AbortController().signal;
    requestOptions.length = 0;
    for await (const _ of model._streamResponseChunks([], { signal } as any)) {
      /* drain */
    }
    await model._generate([], { signal } as any);
    expect(requestOptions.map((o) => o?.signal)).toEqual([signal, signal]);
  });
});

describe('BaseAgent.queryStream over the real LangGraph v1 graph', () => {
  // Drop the bare-model request from the describe above so `requests` holds only
  // what BaseAgent sent.
  beforeAll(() => {
    requests.length = 0;
  });

  it('streams token deltas and returns the accumulated reply', async () => {
    const agent = new TestAgent(config(), {} as never);
    await agent.start();

    const yielded: string[] = [];
    const gen = (agent as any).queryStream('hi', '1') as AsyncGenerator<string, string>;
    let result = await gen.next();
    while (!result.done) {
      yielded.push(result.value);
      result = await gen.next();
    }

    // More than one chunk is the point — one chunk means TTS gets one "sentence".
    expect(yielded.length).toBeGreaterThan(1);
    expect(yielded.join('')).toBe(DELTAS.join(''));
    expect(result.value).toBe(DELTAS.join(''));
  });

  it('meters the model the provider SERVED, with cached input split out', async () => {
    const deltas: any[] = [];
    const agent = new TestAgent(config({ onLlmUsage: (d) => deltas.push(d) }), {} as never);
    await agent.start();

    const gen = (agent as any).queryStream('hi', '2') as AsyncGenerator<string, string>;
    for await (const _ of gen) {
      /* drain */
    }

    // The dated snapshot, NOT the alias we asked for: the org module weights
    // credits per model string, so this is what has to reach `record_agent_llm_usage`.
    // `keySource` defaults to 'platform' since `config()`
    // above never sets `llm.llmKeySource`.
    expect(deltas).toEqual([
      {
        model: 'gpt-5.6-luna-2026-07-30',
        inputTokens: 100,
        cachedInputTokens: 40,
        outputTokens: 9,
        reasoningTokens: 0,
        keySource: 'platform',
      },
    ]);
  });

  it('sends reasoning effort none and store:false on every request', () => {
    // Explicit `none` is the whole trap: 5.6 defaults to `medium` server-side.
    expect(requests.length).toBeGreaterThan(0);
    for (const req of requests) {
      expect(req.reasoning).toEqual({ effort: 'none' });
      expect(req.store).toBe(false);
      expect(req.max_output_tokens).toBe(4096);
    }
  });

  it('sends the same system items on every turn, not one more per stored turn', async () => {
    const agent = new TestAgent(config(), {} as never);
    await agent.start();
    requests.length = 0;
    for (const q of ['first', 'second']) {
      for await (const _ of (agent as any).queryStream(q, 'prompt-once') as AsyncGenerator<string, string>) {
        /* drain */
      }
    }

    const systemItems = (req: any) => req.input.filter((item: any) => item.role === 'system').length;
    expect(requests).toHaveLength(2);
    // The prompt is there at all: base first, then the dynamic tail ('## Current time').
    expect(requests[0].input[0]).toEqual({ role: 'system', content: 'You are a test agent' });
    expect(systemItems(requests[0])).toBe(2);
    expect(systemItems(requests[1])).toBe(systemItems(requests[0]));
    // The base prompt leads every request: a stable prefix for the prompt cache.
    expect(requests[1].input[0]).toEqual(requests[0].input[0]);
  });

  it('seeds a cold thread from the session chat before the trigger, once', async () => {
    const id = (hex: string) => ({ toHexString: () => hex, isEqual: (o: any) => o?.toHexString?.() === hex });
    const me = id('aa');
    const alice = id('a1');
    const row = (sender: any, actor: string, content: string, at: bigint, sessionId = 7n) => ({
      sessionId,
      senderIdentity: sender,
      senderName: 'Alice',
      senderActorType: { tag: actor },
      content,
      createdAt: { microsSinceUnixEpoch: at },
    });
    const rows = [
      row(me, 'Agent', 'earlier answer', 200n),
      row(alice, 'Player', 'earlier question', 100n),
      { ...row(id('b0'), 'Agent', 'another agent', 250n), senderName: 'Narrator' },
      row(me, 'Agent', '...', 260n),
      row(alice, 'Player', '[[confirmed:x]]', 270n),
      row(alice, 'Player', 'other session', 150n, 8n),
      row(alice, 'Player', 'now', 1000n),
    ];
    const connections = { multiplayer: { identity: me, db: { my_chat_messages: { iter: () => rows } } } };
    const agent = new TestAgent(config(), connections as never);
    await agent.start();
    requests.length = 0;
    const { runInAgentContext } = await import('../base-agent.js');
    for (const q of ['now', 'next']) {
      await runInAgentContext({ sessionId: 7n, presenceId: null, senderIdentity: alice, triggerAt: 1000n }, async () => {
        for await (const _ of (agent as any).queryStream(q, '7') as AsyncGenerator<string, string>) {
          /* drain */
        }
      });
    }

    const chat = (req: any) =>
      req.input.filter((i: any) => i.role === 'user' || i.role === 'assistant').map((i: any) => i.content);
    // Another agent's row is named context, not this agent's own reply.
    expect(chat(requests[0])).toEqual(['earlier question', 'earlier answer', 'Narrator: another agent', 'now']);
    expect(requests[0].input.find((i: any) => i.content === 'Narrator: another agent').role).toBe('user');
    // The second turn has a checkpoint: no second seed.
    expect(chat(requests[1])).toEqual([
      'earlier question',
      'earlier answer',
      'Narrator: another agent',
      'now',
      DELTAS.join(''),
      'next',
    ]);
  });
});

/** A promise the test settles when it chooses. */
function gate<T>() {
  let resolve!: (value: T) => void;
  let reject!: (reason: unknown) => void;
  const promise = new Promise<T>((res, rej) => {
    resolve = res;
    reject = rej;
  });
  return { promise, resolve, reject };
}

/** A response that only asks for the tool `name`, as a tool-calling turn starts. */
const toolCallEvents = (name: string) => [
  { type: 'response.output_item.added', output_index: 0, item: { type: 'function_call', call_id: 'call-1', name } },
  { type: 'response.function_call_arguments.delta', output_index: 0, delta: '{}' },
  {
    type: 'response.completed',
    response: { model: 'gpt-5.6-luna-2026-07-30', status: 'completed', usage: { input_tokens: 100, output_tokens: 5 } },
  },
];

/** The one tool of ToolAgent: it returns when the test settles `toolGate`. */
let toolGate = gate<string>();
const waitTool = tool(() => toolGate.promise, {
  name: 'wait_for_signal',
  description: 'Waits until the test lets it return.',
  schema: z.object({}),
});

class ToolAgent extends TestAgent {
  protected override getTools(): StructuredToolInterface[] {
    return [waitTool];
  }
}

/**
 * The stall watch leans on two LangGraph behaviours that turn-stall-watchdog.test.ts
 * can only simulate: `stream()` returns only once the graph has produced its first
 * chunk, and in messages mode a response that only asks for a tool arrives whole,
 * with its tool_calls. These run the real graph, so a LangGraph upgrade that
 * changes either one goes red here. Real timers, so the interval is short.
 */
describe('the turn-stall watchdog over the real LangGraph v1 graph', () => {
  let consoleError: MockInstance<typeof console.error>;
  let consoleLog: MockInstance<typeof console.log>;
  const stallLines = (): string[] =>
    consoleError.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('turn stalled'));
  const resumedLines = (): string[] =>
    consoleLog.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('turn resumed'));

  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
    consoleLog = vi.spyOn(console, 'log').mockImplementation(() => {});
  });

  afterEach(() => {
    streamPlan.length = 0;
    consoleError.mockRestore();
    consoleLog.mockRestore();
  });

  it('logs a turn whose first model request never answers, while stream() itself has not returned', async () => {
    const request = gate<any[]>();
    streamPlan.push(() => request.promise);
    const agent = new TestAgent(config({ turnStallWarnMs: 200 }), {} as never);
    await agent.start();

    const first = (agent as any).queryStream('hi', 'never-answers').next();
    try {
      // The request stays pending, so every line says the same: no chunk yet.
      await vi.waitFor(() => expect(stallLines().length).toBeGreaterThan(0), { timeout: 3_000, interval: 20 });
      expect(stallLines()[0]).toContain('(thread=stream-agent-session-never-answers, chunks=0, last node=none)');
    } finally {
      // The request fails, which ends the turn.
      request.reject(new Error('request released'));
      await expect(first).rejects.toThrow('request released');
    }
  });

  it('names the tool call a turn waits on, from a response that only asked for it', async () => {
    streamPlan.push(() => toolCallEvents('wait_for_signal'));
    toolGate = gate<string>();
    const agent = new ToolAgent(config({ turnStallWarnMs: 200 }), {} as never);
    await agent.start();

    const gen = (agent as any).queryStream('hi', 'tool-wait') as AsyncGenerator<string, string>;
    const turn = (async () => {
      let r = await gen.next();
      while (!r.done) r = await gen.next();
      return r.value;
    })();
    try {
      // Waits for the line that names the tool: a graph slow to answer its first
      // request may log a 'chunks=0' line first, which is not what is pinned here.
      await vi.waitFor(
        () =>
          expect(stallLines().join('\n')).toContain(
            '(thread=stream-agent-session-tool-wait, chunks=1, last node=agent (tool call: wait_for_signal))',
          ),
        { timeout: 3_000, interval: 20 },
      );
    } finally {
      // The tool returns, the model's next request streams DELTAS, and the turn ends.
      toolGate.resolve('signalled');
    }
    await expect(turn).resolves.toBe(DELTAS.join(''));
    // The tool's result is the first output after the stall. The model's next
    // request may be slow enough to stall and resume once more, so the order of
    // the lines is not pinned.
    expect(resumedLines().join('\n')).toContain(
      'without output (thread=stream-agent-session-tool-wait, next output from tools)',
    );
  });
});

/** A stream event that never arrives: it fails only once `signal` aborts, as a stalled body does. */
const untilAborted = (signal?: AbortSignal) =>
  new Promise((_resolve, reject) =>
    signal?.addEventListener('abort', () => reject(new Error('request aborted')), { once: true }),
  );

/** An agent whose chat primitives are stubbed, so streamChatReply runs over the real graph. */
class ChatAgent extends TestAgent {
  readonly edits: string[] = [];
  protected override captureOwnMessageId(): Promise<bigint | null> {
    return Promise.resolve(777n);
  }
  protected override async sendChat(): Promise<boolean> {
    return true;
  }
  protected override async editChat(_id: bigint, content: string): Promise<boolean> {
    this.edits.push(content);
    return true;
  }
  reply(question: string): Promise<string> {
    return (this as any).streamChatReply(1n, 9n, question);
  }
}

/**
 * The turn deadline (`turnDeadlineMs`) over the real graph: LangGraph settles a
 * turn whose signal aborts even while a model request hangs, and the signal
 * reaches the OpenAI request. Without the deadline these turns never settle, so
 * each waits a capped time for the outcome. Real timers, so the deadline is short.
 */
describe('the turn deadline over the real LangGraph v1 graph', () => {
  let consoleError: MockInstance<typeof console.error>;
  const deadlineLines = (): string[] =>
    consoleError.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('turn aborted at the deadline'));

  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  });

  afterEach(() => {
    streamPlan.length = 0;
    consoleError.mockRestore();
  });

  // With the stall watch on, it has already counted this hang: the deadline does not count it again.
  it.each([
    ['no stall watch', { turnDeadlineMs: 200 }],
    ['a stall watch that already counted it', { turnStallWarnMs: 100, turnDeadlineMs: 300 }],
  ])('aborts a turn whose model stream stalls after its headers, and counts it once, with %s', async (_, over) => {
    streamPlan.push((options) => [untilAborted(options?.signal)]);
    const agent = new TestAgent(config(over), {} as never);
    await agent.start();
    requestOptions.length = 0;

    let outcome: unknown = 'pending';
    (async () => {
      for await (const _ of (agent as any).queryStream('hi', 'stalls') as AsyncGenerator<string, string>) {
        /* drain */
      }
    })().then(
      () => (outcome = 'answered'),
      (err) => (outcome = err),
    );
    await vi.waitFor(() => expect(outcome).toBeInstanceOf(Error), { timeout: 3_000, interval: 20 });

    expect(String(outcome)).toContain(`turn aborted at the deadline after ${over.turnDeadlineMs / 1000}s`);
    expect(deadlineLines()).toEqual([
      `[agent-sdk] stream-agent turn aborted at the deadline after ${over.turnDeadlineMs / 1000}s ` +
        '(thread=stream-agent-session-stalls)',
    ]);
    // The HTTP request is aborted too, not left to hang on its socket.
    expect(requestOptions[0]?.signal?.aborted).toBe(true);
    expect(agent.getStatus().turnStalls).toBe(1);
    expect(agent.getStatus().errorsCount).toBe(0);
  });

  it('edits the unfinished-reply note over a stalled chat reply, and the next turn on the thread answers', async () => {
    // Some text streams first: the note replaces it, so every reader counts the turn as unanswered.
    streamPlan.push((options) => [{ type: 'response.output_text.delta', delta: 'Partial ' }, untilAborted(options?.signal)]);
    const agent = new ChatAgent(config({ turnDeadlineMs: 300 }), {} as never);
    await agent.start();

    let outcome: unknown = 'pending';
    void agent.reply('hi').then((reply) => (outcome = reply));
    await vi.waitFor(() => expect(outcome).not.toBe('pending'), { timeout: 3_000, interval: 20 });

    expect(isUnfinishedReply(outcome as string)).toBe(true);
    expect(outcome).toContain('I ran out of time while working on "hi"');
    expect(outcome).not.toContain('Partial');
    expect(agent.edits.at(-1)).toBe(outcome);
    // A deadline abort is a stall, not an agent error, and not an empty reply.
    expect(agent.getStatus().turnStalls).toBe(1);
    expect(agent.getStatus().errorsCount).toBe(0);
    expect(agent.getStatus().emptyReplies).toBe(0);

    // The session's next message: the aborted turn left the thread usable.
    await expect(agent.reply('again')).resolves.toBe(DELTAS.join(''));
    expect(agent.edits.at(-1)).toBe(DELTAS.join(''));
  });
});
