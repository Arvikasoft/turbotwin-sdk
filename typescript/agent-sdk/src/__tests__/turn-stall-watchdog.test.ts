/**
 * The turn-stall watchdog in `queryStream` (`turnStallWarnMs`).
 *
 * A turn whose graph stops producing output (a model request that never answers,
 * a tool call that never returns) used to hang without a single log line: the
 * user saw only the placeholder and nothing was counted. The watchdog only logs
 * and counts (turnStalls, never errorsCount); it never aborts the turn.
 *
 * These pin when it fires (a silent stretch, once per interval, timed from the
 * last output, one stall counted per stall, 10 lines at most), what counts as progress
 * (planner, tool and model output alike), what the line names (the last graph
 * node and any tool call it asked for), the one 'turn resumed' line that ends a
 * stall, and when it stays quiet: the caller holding a token, a disabled
 * watchdog (which is the default: an agent opts in), a finished turn.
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

import { BaseAgent, type BaseAgentConfig } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

class TestAgent extends BaseAgent {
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
}

/** One `streamMode: 'messages'` item: the message and its LangGraph metadata. */
type Chunk = [Record<string, unknown>, Record<string, unknown>];

const planner: Chunk = [{ _getType: () => 'ai', content: '["list_twins"]' }, { langgraph_node: 'select_tools' }];
const toolCall: Chunk = [
  { _getType: () => 'ai', content: '', tool_calls: [{ name: 'list_twins', args: {}, id: 'call-1' }] },
  { langgraph_node: 'agent' },
];
const toolResult: Chunk = [{ _getType: () => 'tool', content: '{}' }, { langgraph_node: 'tools' }];
const text = (content: string): Chunk => [{ _getType: () => 'ai', content }, { langgraph_node: 'agent' }];
/** One agent-node chunk whose message asks for the tools `names`, as a model that calls several at once. */
const toolCallsTo = (...names: string[]): Chunk => [
  { _getType: () => 'ai', content: '', tool_calls: names.map((name, i) => ({ name, args: {}, id: `call-${i + 1}` })) },
  { langgraph_node: 'agent' },
];

/**
 * A graph stream that emits `chunks`, each `gapMs` after it is pulled (one value
 * for all, or one per chunk), then ends, fails with `failWith`, or never answers
 * again when `hang` is set. Its `stream()` call returns at once.
 */
function graphStream(
  chunks: Chunk[],
  opts: { gapMs?: number | number[]; hang?: boolean; failWith?: Error } = {},
): AsyncIterable<Chunk> {
  return {
    [Symbol.asyncIterator]() {
      let i = 0;
      return {
        next: () =>
          new Promise<IteratorResult<Chunk>>((resolve, reject) => {
            if (i >= chunks.length) {
              if (opts.failWith) reject(opts.failWith);
              else if (!opts.hang) resolve({ done: true, value: undefined });
              return;
            }
            const gapMs = Array.isArray(opts.gapMs) ? opts.gapMs[i] : opts.gapMs;
            const value = chunks[i++];
            if (gapMs) setTimeout(() => resolve({ done: false, value }), gapMs);
            else resolve({ done: false, value });
          }),
      };
    },
  };
}

/**
 * A graph that never produces its first chunk. Real LangGraph's `stream()`
 * returns only once the graph has produced one, so a turn with no output at all
 * (the planner's or the model's first request never answers) hangs inside the
 * `stream()` call itself, not in the loop over its chunks.
 */
const NEVER_OPENS = 'never-opens';

/** What a fake graph does when the turn asks it to stream: an error makes `stream()` itself reject. */
type FakeGraph = AsyncIterable<Chunk> | typeof NEVER_OPENS | Error;

/**
 * An agent whose graph streams `stream`, with the config `over` and nothing else:
 * no model, no SpacetimeDB, no network. The SDK default for turnStallWarnMs
 * applies unless `over` sets it.
 */
function makeAgentWith(stream: FakeGraph, over?: Partial<BaseAgentConfig>): TestAgent {
  const a = new TestAgent(
    { name: 'stall-test', description: 't', enabled: true, llm: { apiKey: 'sk-test' }, ...over },
    {} as never,
  );
  (a as unknown as { connections: unknown }).connections = { multiplayer: {} };
  (a as unknown as { agent: unknown }).agent = {
    stream: () => {
      if (stream === NEVER_OPENS) return new Promise(() => {});
      return stream instanceof Error ? Promise.reject(stream) : Promise.resolve(stream);
    },
  };
  return a;
}

/**
 * The same, watched at 180 s unless `over` says otherwise: the SDK default is
 * off, so a test of the watch asks for an interval, as Turbot does.
 */
function makeAgent(stream: FakeGraph, over?: Partial<BaseAgentConfig>): TestAgent {
  return makeAgentWith(stream, { turnStallWarnMs: 180_000, ...over });
}

/** Pulls every token at once until the turn ends, and returns its reply. */
async function drain(gen: AsyncGenerator<string, string>): Promise<string> {
  let r = await gen.next();
  while (!r.done) r = await gen.next();
  return r.value;
}

let consoleError: MockInstance<typeof console.error>;
let consoleLog: MockInstance<typeof console.log>;
const stallLogs = (): string[] => consoleError.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('turn stalled'));
const resumedLogs = (): string[] => consoleLog.mock.calls.map((c) => String(c[0])).filter((m) => m.includes('turn resumed'));

beforeEach(() => {
  // Date too: the 'turn resumed' line measures the silence with Date.now().
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout', 'Date'] });
  consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  consoleLog = vi.spyOn(console, 'log').mockImplementation(() => {});
});

afterEach(() => {
  vi.useRealTimers();
  consoleError.mockRestore();
  consoleLog.mockRestore();
});

describe('queryStream turn-stall watchdog', () => {
  it('logs a turn whose graph never produces output, and counts it once while the line repeats', async () => {
    const a = makeAgent(NEVER_OPENS);
    void a.queryStream('q', 'hang').next();

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toEqual([
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 180s ' +
        '(thread=stall-test-session-hang, chunks=0, last node=none)',
    ]);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);

    // Still stalled: one more line per interval, with the total silent time.
    // It is the same stall, so it is still one stall.
    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(2);
    expect(stallLogs()[1]).toContain('for 360s');
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('names the graph node the turn stopped after', async () => {
    const a = makeAgent(graphStream([planner, toolCall, toolResult], { hang: true }));
    void a.queryStream('q', 'tools').next();

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).toContain('(thread=stall-test-session-tools, chunks=3, last node=tools)');
  });

  it('names the tool call a stalled turn is waiting on', async () => {
    // The agent node asked for list_twins and no result came back: a hung tool,
    // not a stalled model stream (that one names no tool call, see below).
    const a = makeAgent(graphStream([planner, toolCall], { hang: true }));
    void a.queryStream('q', 'tool-wait').next();

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).toContain(
      '(thread=stall-test-session-tool-wait, chunks=2, last node=agent (tool call: list_twins))',
    );
  });

  // Tool names are the model's output, and the stall line goes to a log that is read line by line.
  it('lists the tools a stalled turn asked for once each, as plain characters, in one line', async () => {
    const a = makeAgent(graphStream([toolCallsTo('a\nFAKE line', 'b', 'a\nFAKE line')], { hang: true }));
    void a.queryStream('q', 'names').next();

    await vi.advanceTimersByTimeAsync(180_000);
    // One stall, one line: the newline in the name did not start a second one.
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).not.toContain('\n');
    // The repeated name is listed once, and two names read as 'tool calls'.
    expect(stallLogs()[0]).toBe(
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 180s ' +
        '(thread=stall-test-session-names, chunks=1, last node=agent (tool calls: a_FAKE_line, b))',
    );
  });

  it('cuts a tool name to 64 characters and drops escape codes from it', async () => {
    const a = makeAgent(graphStream([toolCallsTo('x'.repeat(100), 'e\u001b[31mred')], { hang: true }));
    void a.queryStream('q', 'long-name').next();

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).not.toContain('\u001b');
    expect(stallLogs()[0]).toBe(
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 180s ' +
        `(thread=stall-test-session-long-name, chunks=1, last node=agent (tool calls: ${'x'.repeat(64)}, e__31mred))`,
    );
  });

  it('counts planner, tool and model output as progress, so a slow but moving turn never warns', async () => {
    // Every gap is 100 s, under the 180 s interval; the whole turn takes 400 s.
    const a = makeAgent(graphStream([planner, toolCall, toolResult, text('hello')], { gapMs: 100_000 }));
    const yielded: string[] = [];
    const turn = (async () => {
      const gen = a.queryStream('q', 'slow');
      let r = await gen.next();
      for (; !r.done; r = await gen.next()) yielded.push(r.value);
      return r.value;
    })();

    await vi.advanceTimersByTimeAsync(500_000);
    await expect(turn).resolves.toBe('hello');
    expect(yielded).toEqual(['hello']);
    expect(stallLogs()).toEqual([]);
    expect(resumedLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
    // The finished turn left no timer behind.
    expect(vi.getTimerCount()).toBe(0);
  });

  it('logs one line when a stalled turn resumes, so a slow tool reads apart from a hang', async () => {
    // The model asks for the tool at 100 s; the tool takes 200 s, past the 180 s
    // interval, and then the turn finishes.
    const a = makeAgent(graphStream([planner, toolCall, toolResult, text('done')], { gapMs: [0, 100_000, 200_000, 0] }));
    const turn = drain(a.queryStream('q', 'slow-tool'));

    await vi.advanceTimersByTimeAsync(280_000);
    expect(stallLogs()).toEqual([
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 180s ' +
        '(thread=stall-test-session-slow-tool, chunks=2, last node=agent (tool call: list_twins))',
    ]);
    expect(resumedLogs()).toEqual([]);

    // The silence is timed from the tool call, not from the start of the turn.
    await vi.advanceTimersByTimeAsync(20_000);
    await expect(turn).resolves.toBe('done');
    expect(resumedLogs()).toEqual([
      '[agent-sdk] stall-test turn resumed after 200s without output ' +
        '(thread=stall-test-session-slow-tool, next output from tools)',
    ]);
    // Still one stall: the interval was shorter than this tool takes.
    expect(stallLogs()).toHaveLength(1);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(vi.getTimerCount()).toBe(0);
  });

  it('does not count the time the caller holds a token, and watches again once it pulls', async () => {
    const a = makeAgent(graphStream([text('hi'), text(' there')], { gapMs: [0, 200_000] }));
    const gen = a.queryStream('q', 'held');
    await expect(gen.next()).resolves.toEqual({ done: false, value: 'hi' });

    // The caller is busy with 'hi' for 10 minutes before it asks for more.
    await vi.advanceTimersByTimeAsync(600_000);
    expect(stallLogs()).toEqual([]);

    // It pulls again, and the graph answers 200 s later.
    const next = gen.next();
    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).toContain('for 180s (thread=stall-test-session-held, chunks=1, last node=agent)');

    await vi.advanceTimersByTimeAsync(20_000);
    await expect(next).resolves.toEqual({ done: false, value: ' there' });
    // The silence counts from the pull, not from the token the caller held.
    expect(resumedLogs()).toEqual([
      '[agent-sdk] stall-test turn resumed after 200s without output ' +
        '(thread=stall-test-session-held, next output from agent)',
    ]);
    await expect(gen.next()).resolves.toEqual({ done: true, value: 'hi there' });
  });

  it('times each stall from the last output, so a second stall after a recovery logs 180s', async () => {
    // Silent for 200 s before the planner answers, then silent for good.
    const a = makeAgent(graphStream([planner], { gapMs: 200_000, hang: true }));
    void a.queryStream('q', 'again').next();

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).toContain('for 180s (thread=stall-test-session-again, chunks=0, last node=none)');

    // The planner answers at 200 s, and the next stall is timed from there.
    await vi.advanceTimersByTimeAsync(200_000);
    expect(resumedLogs()).toEqual([
      '[agent-sdk] stall-test turn resumed after 200s without output ' +
        '(thread=stall-test-session-again, next output from select_tools)',
    ]);
    expect(stallLogs()).toHaveLength(2);
    expect(stallLogs()[1]).toContain('for 180s (thread=stall-test-session-again, chunks=1, last node=select_tools)');
    // Two stalls, two counted.
    expect(a.getStatus().turnStalls).toBe(2);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('goes quiet after 10 lines and leaves no timer behind while the turn stays stuck', async () => {
    // A turn that never resumes, such as one a restart left behind.
    const a = makeAgent(NEVER_OPENS);
    void a.queryStream('q', 'stuck').next();

    await vi.advanceTimersByTimeAsync(1_800_000);
    expect(stallLogs()).toHaveLength(10);
    expect(stallLogs()[8]).toBe(
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 1620s ' +
        '(thread=stall-test-session-stuck, chunks=0, last node=none)',
    );
    expect(stallLogs()[9]).toBe(
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 1800s ' +
        '(thread=stall-test-session-stuck, chunks=0, last node=none); no more stall lines until the turn resumes',
    );
    // No timer is left to log again.
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(86_400_000);
    expect(stallLogs()).toHaveLength(10);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('watches again once a turn that went quiet resumes', async () => {
    // Silent for 2 hours before the planner answers, then silent for good.
    const a = makeAgent(graphStream([planner], { gapMs: 7_200_000, hang: true }));
    void a.queryStream('q', 'late').next();

    await vi.advanceTimersByTimeAsync(7_200_000);
    expect(stallLogs()).toHaveLength(10);
    expect(resumedLogs()).toEqual([
      '[agent-sdk] stall-test turn resumed after 7200s without output ' +
        '(thread=stall-test-session-late, next output from select_tools)',
    ]);

    await vi.advanceTimersByTimeAsync(180_000);
    expect(stallLogs()).toHaveLength(11);
    expect(stallLogs()[10]).toBe(
      '[agent-sdk] stall-test turn stalled: no planner, model or tool output for 180s ' +
        '(thread=stall-test-session-late, chunks=1, last node=select_tools)',
    );
    expect(a.getStatus().turnStalls).toBe(2);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('takes its interval from turnStallWarnMs', async () => {
    const a = makeAgent(NEVER_OPENS, { turnStallWarnMs: 30_000 });
    void a.queryStream('q', 'short').next();

    await vi.advanceTimersByTimeAsync(29_999);
    expect(stallLogs()).toEqual([]);
    await vi.advanceTimersByTimeAsync(1);
    expect(stallLogs()).toHaveLength(1);
    expect(stallLogs()[0]).toContain('for 30s');
  });

  // The default is off, so an agent that never heard of the watchdog (a customer's,
  // on an SDK it vendors) runs its long tool calls exactly as before: no timer, no
  // log line, no stall counted, however long a turn is silent. The turn deadline
  // (turnDeadlineMs) is off by default too, so it arms no timer here either.
  it('is off unless the agent sets turnStallWarnMs: no timer, no stall line, no error', async () => {
    const a = makeAgentWith(NEVER_OPENS);
    void a.queryStream('q', 'default-off').next();
    // Checked before any time passes, so an armed watch fails here instead of
    // logging an hour later.
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(3_600_000);
    expect(stallLogs()).toEqual([]);
    expect(resumedLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
  });

  it('stays off through a turn that produced output and then goes quiet', async () => {
    // Output re-arms a watch at every chunk, so this covers those paths too.
    const a = makeAgentWith(graphStream([planner, toolCall], { hang: true }));
    void a.queryStream('q', 'default-quiet').next();

    // Both chunks are read and the graph is silent from here on.
    await vi.advanceTimersByTimeAsync(1_000);
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(3_600_000);
    expect(stallLogs()).toEqual([]);
    expect(resumedLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
  });

  // 0 is the off switch. setTimeout runs a delay above 2147483647 ms, Infinity,
  // or one under 1 ms after 1 ms instead, so a watch armed with one of those
  // would fire nonstop on every turn: they turn it off too, and the turn deadline.
  it.each([0, Infinity, 2 ** 31, 0.5])('is off when turnStallWarnMs is %s, and so is the deadline', async (ms) => {
    const a = makeAgent(NEVER_OPENS, { turnStallWarnMs: ms, turnDeadlineMs: ms });
    void a.queryStream('q', 'off').next();
    // Checked before any time passes, so an armed watch fails here instead of
    // firing nonstop.
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(3_600_000);
    expect(stallLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
  });

  // The off values above pin the range from outside; its two ends, 1 ms and
  // 2147483647 ms (the shortest and the longest delay setTimeout honours as
  // given), pin it from inside.
  it.each([1, 2_147_483_647])('is armed when turnStallWarnMs is %s', async (turnStallWarnMs) => {
    const a = makeAgent(NEVER_OPENS, { turnStallWarnMs });
    void a.queryStream('q', 'armed').next();
    expect(vi.getTimerCount()).toBe(1);

    await vi.advanceTimersByTimeAsync(turnStallWarnMs - 1);
    expect(stallLogs()).toEqual([]);
    await vi.advanceTimersByTimeAsync(1);
    expect(stallLogs()).toHaveLength(1);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  });

  it('works where setTimeout returns a number with no unref(), as in Deno or a browser', async () => {
    const fakeSetTimeout = globalThis.setTimeout;
    vi.stubGlobal('setTimeout', (fn: () => void, ms?: number) => Number(fakeSetTimeout(fn, ms)));
    try {
      const a = makeAgent(graphStream([text('hi')]));
      const gen = a.queryStream('q', 'deno');
      await expect(gen.next()).resolves.toEqual({ done: false, value: 'hi' });
      await expect(gen.next()).resolves.toEqual({ done: true, value: 'hi' });
      expect(stallLogs()).toEqual([]);
    } finally {
      vi.unstubAllGlobals();
    }
  });

  it('unrefs every timer it arms, so a stuck turn never keeps the process alive', async () => {
    // Where setTimeout returns Node timers, as the fake one does: spy on each one's unref().
    const fakeSetTimeout = globalThis.setTimeout;
    const unrefs: MockInstance[] = [];
    vi.stubGlobal('setTimeout', (fn: () => void, ms?: number) => {
      const timer = fakeSetTimeout(fn, ms);
      unrefs.push(vi.spyOn(timer, 'unref'));
      return timer;
    });
    try {
      const a = makeAgent(NEVER_OPENS, { turnDeadlineMs: 3_600_000 });
      void a.queryStream('q', 'unref').next();

      await vi.advanceTimersByTimeAsync(360_000);
      expect(stallLogs()).toHaveLength(2);
      // The turn deadline, the watch timer armed with the turn, and the one re-armed after each stall line.
      expect(unrefs).toHaveLength(4);
      for (const unref of unrefs) expect(unref).toHaveBeenCalledTimes(1);
    } finally {
      vi.unstubAllGlobals();
    }
  });
});

// The watch is armed before stream() is awaited and re-armed at every chunk, so a
// turn that throws holds a live timer, and only queryStream's finally ends it. Left
// running, it would log 'turn stalled' (10 lines at most) and count an error for a
// turn that already failed.
describe('queryStream turn-stall watchdog on a turn that throws', () => {
  it('stops the watch when the graph stream rejects after one chunk', async () => {
    const boom = new Error('graph stream broke');
    const a = makeAgent(graphStream([text('hi')], { failWith: boom }));

    await expect(drain(a.queryStream('q', 'graph-throws'))).rejects.toBe(boom);
    // The watch was running (re-armed once the caller pulled past the token) when the stream threw.
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(3_600_000);
    expect(stallLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
  });

  it('stops the watch when stream() itself rejects', async () => {
    const boom = new Error('stream() refused');
    const a = makeAgent(boom);

    await expect(drain(a.queryStream('q', 'open-throws'))).rejects.toBe(boom);
    // The watch was armed before the await that rejected.
    expect(vi.getTimerCount()).toBe(0);

    await vi.advanceTimersByTimeAsync(3_600_000);
    expect(stallLogs()).toEqual([]);
    expect(a.getStatus().errorsCount).toBe(0);
    expect(a.getStatus().turnStalls).toBe(0);
  });
});

describe('queryStream turn deadline', () => {
  it('clears its timer once the turn ends in time', async () => {
    const a = makeAgentWith(graphStream([text('hi')]), { turnDeadlineMs: 360_000 });
    await expect(drain(a.queryStream('q', 'in-time'))).resolves.toBe('hi');
    expect(vi.getTimerCount()).toBe(0);
  });
});
