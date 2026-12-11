/**
 * How a turn ends at its step limit, on the REAL LangGraph graph and the REAL
 * ResponsesChatModel; only the OpenAI client is faked, so these read the request
 * the Responses API would get.
 *
 * LangGraph's step count has an off-by-one (a graph that finishes exactly on its
 * last step still throws), and the image's LangGraph may float above the lock, so
 * both graph shapes are pinned at limits on either side of it.
 */
import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import { AIMessage, HumanMessage } from '@langchain/core/messages';
import { tool, type StructuredToolInterface } from '@langchain/core/tools';
import { z } from 'zod';

const completed = {
  type: 'response.completed',
  response: { model: 'fake', status: 'completed', usage: { input_tokens: 10, output_tokens: 2 } },
};
const textEvents = (text: string) => [{ type: 'response.output_text.delta', delta: text }, completed];
const callEvents = (name: string, id: string, narration = '') => [
  ...(narration ? [{ type: 'response.output_text.delta', delta: narration }] : []),
  { type: 'response.output_item.added', output_index: 0, item: { type: 'function_call', call_id: id, name } },
  { type: 'response.function_call_arguments.delta', output_index: 0, delta: '{}' },
  completed,
];

/** Real-time turn deadline of the two deadline tests: wide enough that the first tool rounds finish under load. */
const DEADLINE_MS = 1500;

/** Every request but the planner's. */
const requests: any[] = [];
/** What the next tool-free request does. */
let wrapUp: (options?: any) => any[] = () => textEvents('WRAPPED');
/** What a request with tools does (default: call `callTool`). `n` counts from 1. */
let withTools: (n: number) => any[] = (n) => callEvents(callTool, `c${n}`);
let callTool = 'get_thing';
let toolRuns = 0;
let onToolRun = () => {};

/** A non-streamed request gets the same events as one Responses object. */
function asResponse(events: any[]) {
  const text = events.map((e) => (e.type === 'response.output_text.delta' ? e.delta : '')).join('');
  const added = events.find((e) => e.type === 'response.output_item.added');
  return {
    model: 'fake',
    status: 'completed',
    output: [
      ...(text ? [{ type: 'message', content: [{ type: 'output_text', text }] }] : []),
      ...(added ? [{ type: 'function_call', call_id: added.item.call_id, name: added.item.name, arguments: '{}' }] : []),
    ],
    usage: { input_tokens: 10, output_tokens: 2 },
  };
}

vi.mock('openai', () => ({
  default: class FakeOpenAI {
    responses = {
      create: async (req: any, options?: any) => {
        const planner = JSON.stringify(req.input).includes('You are a tool selector');
        if (!planner) requests.push(req);
        const events = planner ? textEvents(callTool) : req.tools ? withTools(requests.length) : wrapUp(options);
        if (!req.stream) return asResponse(events);
        return (async function* () {
          yield* events;
        })();
      },
    };
  },
}));

// initialize() attaches the memory subscription (a no-op without a memory connection).
vi.mock('@turbotwin/sdk', () => ({ ensureMemorySubscription: () => false }));

import { BaseAgent, type BaseAgentConfig } from '../base-agent.js';
import { isUnfinishedReply, unfinishedTurnNote } from '../chat-subscription.js';
import type { SentenceBuffer } from '../sentence-buffer.js';

/** 1 tool builds the simple graph, 16 the selecting one (TOOL_SELECTION_THRESHOLD is 15). */
const toolsOf = (count: number): StructuredToolInterface[] => {
  const names = ['get_thing', 'call_reducer', ...Array.from({ length: 14 }, (_, i) => `other_${i}`)];
  // The simple graph binds every tool, so it needs the one this test calls.
  return (count === 1 ? [callTool] : names).map((name) =>
    tool(
      async () => {
        toolRuns++;
        onToolRun();
        return 'a result';
      },
      { name, description: name, schema: z.object({}) },
    ),
  );
};

class TestAgent extends BaseAgent {
  readonly sent: string[] = [];
  readonly edits: string[] = [];
  captureFails = false;
  constructor(
    config: BaseAgentConfig,
    private readonly toolCount: number,
  ) {
    super(config, {} as never);
  }
  protected getSystemPrompt(): string {
    return 'You are a test agent';
  }
  protected getTools(): StructuredToolInterface[] {
    return toolsOf(this.toolCount);
  }
  async start(): Promise<void> {
    this.initialize();
    (this as any).connections = { multiplayer: {} };
  }
  async stop(): Promise<void> {}

  protected override captureOwnMessageId(): Promise<bigint | null> {
    return Promise.resolve(this.captureFails ? null : 777n);
  }
  protected override async sendChat(_p: bigint, _s: bigint, content: string): Promise<boolean> {
    this.sent.push(content);
    return true;
  }
  protected override async editChat(_id: bigint, content: string): Promise<boolean> {
    this.edits.push(content);
    return true;
  }

  /** queryStream's reply, as its tokens joined. Throws what the turn throws. */
  async ask(question: string, session = 's1'): Promise<string> {
    let reply = '';
    for await (const token of (this as any).queryStream(question, session) as AsyncGenerator<string, string>) reply += token;
    return reply;
  }
  chat(question: string): Promise<string> {
    return (this as any).streamChatReply(1n, 9n, question);
  }
  graphState(session = 's1'): Promise<any> {
    return (this as any).agent.getState({ configurable: { thread_id: `test-agent-session-${session}` } });
  }
}

async function makeAgent(toolCount: number, over?: Partial<BaseAgentConfig>): Promise<TestAgent> {
  const agent = new TestAgent(
    { name: 'test-agent', description: 'Test', enabled: true, llm: { apiKey: 'sk-test' }, ...over },
    toolCount,
  );
  await agent.start();
  return agent;
}

const toolFree = () => requests.filter((r) => !r.tools);
const SHAPES: Array<[string, number]> = [
  ['simple', 1],
  ['selecting', 16],
];

beforeEach(() => {
  requests.length = 0;
  wrapUp = () => textEvents('WRAPPED');
  withTools = (n) => callEvents(callTool, `c${n}`);
  callTool = 'get_thing';
  toolRuns = 0;
  onToolRun = () => {};
  vi.spyOn(console, 'log').mockImplementation(() => {});
  vi.spyOn(console, 'warn').mockImplementation(() => {});
  vi.spyOn(console, 'error').mockImplementation(() => {});
});
afterEach(() => {
  vi.restoreAllMocks();
});

describe.each(SHAPES)('a turn that never stops calling tools, %s graph', (_shape, toolCount) => {
  it.each([
    [7, 2],
    [8, 2],
    [9, 3],
    [40, 18],
    [50, 23],
  ])('at recursionLimit %i runs %i tool rounds, then answers with no tools and no throw', async (recursionLimit, rounds) => {
    const agent = await makeAgent(toolCount, { recursionLimit });

    await expect(agent.ask('Which pumps lack a serial?')).resolves.toBe('WRAPPED');

    expect(toolRuns).toBe(rounds);
    expect(requests).toHaveLength(rounds + 1);
    expect(toolFree()).toEqual([requests[rounds]]);
    expect(agent.getStatus().breakerTrips).toBe(1);

    const input: any[] = requests[rounds].input;
    expect(input.at(-1).role).toBe('system');
    expect(input.at(-1).content).toContain('cannot call any more tools');
    // Every call has its result, so the Responses API has nothing to refuse.
    const calls = input.filter((i) => i.type === 'function_call').map((i) => i.call_id);
    expect(calls).toHaveLength(rounds);
    expect(input.filter((i) => i.type === 'function_call_output').map((i) => i.call_id)).toEqual(calls);

    // A clean end: nothing pending, the answer in history, the instruction not.
    const state = await agent.graphState();
    expect(state.next).toEqual([]);
    expect(state.values.messages.at(-1).content).toBe('WRAPPED');
    expect(state.values.messages.some((m: any) => m._getType() === 'system')).toBe(false);
  });

  it('holds the default limit to 23 rounds, and clamps a breaker set above what the limit can reach', async () => {
    const byDefault = await makeAgent(toolCount);
    await byDefault.ask('q');
    expect(toolRuns).toBe(23);

    toolRuns = 0;
    const tooHigh = await makeAgent(toolCount, { recursionLimit: 40, maxToolIterationsPerTurn: 20 });
    await expect(tooHigh.ask('q')).resolves.toBe('WRAPPED');
    expect(toolRuns).toBe(18);

    toolRuns = 0;
    const lower = await makeAgent(toolCount, { maxToolIterationsPerTurn: 2 });
    await lower.ask('q');
    expect(toolRuns).toBe(2);
  });

  it('heals a call an earlier turn left unanswered before the tool-free request', async () => {
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    await (agent as any).agent.updateState(
      { configurable: { thread_id: 'test-agent-session-s1' } },
      {
        messages: [
          new HumanMessage('earlier'),
          new AIMessage({ content: '', tool_calls: [{ id: 'old', name: callTool, args: {}, type: 'tool_call' }] }),
        ],
      },
      'agent',
    );

    await expect(agent.ask('q')).resolves.toBe('WRAPPED');

    const outputs = toolFree()[0]
      .input.filter((i: any) => i.type === 'function_call_output')
      .map((i: any) => i.call_id);
    expect(outputs).toContain('old');
  });

  it('falls back to the note when the tool-free request fails: the question and the tools, no write', async () => {
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    wrapUp = () => {
      throw new Error('400 refused');
    };

    const reply = await agent.ask('Which pumps lack a serial?');

    expect(reply).toContain('ran out of steps');
    expect(reply).toContain('"Which pumps lack a serial?"');
    expect(reply).toContain('get thing (2 times)');
    expect(reply).not.toContain('may already be saved');
    expect(reply).not.toMatch(/please ask again|try again/i);
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(agent.getStatus().errorsCount).toBe(1);
    expect((await agent.graphState()).values.messages.at(-1).content).toBe(reply);
  });

  it('says a write may already be saved when the failed wrap-up follows one', async () => {
    callTool = 'call_reducer';
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    wrapUp = () => {
      throw new Error('400 refused');
    };
    expect(await agent.ask('Rename the pumps')).toContain('may already be saved');
  });

  it('falls back to the note when the tool-free request returns no text', async () => {
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    wrapUp = () => [completed];
    expect(await agent.ask('Which pumps lack a serial?')).toContain('ran out of steps');
  });

  it('spends nothing more when the session budget ran out during the turn', async () => {
    // Passes at turn start, and two rounds of 12 tokens each pass it.
    const agent = await makeAgent(toolCount, { recursionLimit: 7, maxSessionTokens: 20 });
    const reply = await agent.ask('Which pumps lack a serial?');
    expect(toolFree()).toEqual([]);
    expect(reply).toContain('get thing (2 times)');
  });

  it('spends nothing more when the org budget flag turned on during the turn', async () => {
    let over = false;
    onToolRun = () => (over = true);
    const agent = await makeAgent(toolCount, { recursionLimit: 7, isLlmBudgetExhausted: () => over });
    const reply = await agent.ask('Which pumps lack a serial?');
    expect(toolFree()).toEqual([]);
    expect(reply).toContain('ran out of steps');
  });
});

/** Records the sentences the agent queues; the buffer and the sentence rule stay real. */
function withFakeTts(agent: TestAgent): string[] {
  const spoken: string[] = [];
  (agent as any).agentTts = {
    awaitPlaybackSlot: async () => {},
    drainStreamTokens: (buffer: SentenceBuffer, chunk: string) => buffer.push(chunk),
    flushStreamBuffer: (buffer: SentenceBuffer) => buffer.flush(true),
    queueSentence: (_inflight: unknown, _params: unknown, sentence: string) => spoken.push(sentence),
    finishStream: async () => {},
  };
  return spoken;
}

describe.each(SHAPES)('a failed turn in chat, %s graph', (_shape, toolCount) => {
  const failOnRequest = (n: number) => {
    const tools = withTools;
    withTools = (at) => {
      if (at === n) throw new Error('500 from the model');
      return tools(at);
    };
  };

  it('replaces partial text with the note, which names what the turn did', async () => {
    withTools = (n) => callEvents(callTool, `c${n}`, 'Let me check. ');
    failOnRequest(3);
    const agent = await makeAgent(toolCount);

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(agent.edits.at(-1)).toBe(reply);
    expect(reply).not.toContain('Let me check');
    expect(reply).toContain('an error stopped me');
    expect(reply).toContain('"Which pumps lack a serial?"');
    expect(reply).toContain('get thing (2 times)');
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(agent.getStatus().errorsCount).toBe(1);
    expect(agent.getStatus().emptyReplies).toBe(0);
  });

  it('replaces the narration with the note when the wrap-up fails', async () => {
    withTools = (n) => callEvents(callTool, `c${n}`, 'Let me check. ');
    wrapUp = () => {
      throw new Error('400 refused');
    };
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(agent.edits.at(-1)).toBe(reply);
    expect(reply).not.toContain('Let me check');
    expect(reply).toContain('ran out of steps');
    expect(isUnfinishedReply(reply)).toBe(true);
  });

  it('replaces the words of a wrap-up that dies mid-sentence with the note', async () => {
    wrapUp = () =>
      (function* () {
        yield { type: 'response.output_text.delta', delta: 'Here is what I fo' };
        throw new Error('stream cut off');
      })() as any;
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(reply).not.toContain('Here is what');
    expect(reply).toContain('ran out of steps');
    expect(isUnfinishedReply(reply)).toBe(true);
  });

  it('replaces the narration with the note when the budget stops the wrap-up', async () => {
    withTools = (n) => callEvents(callTool, `c${n}`, 'Let me check. ');
    let over = false;
    onToolRun = () => (over = true);
    const agent = await makeAgent(toolCount, { recursionLimit: 7, isLlmBudgetExhausted: () => over });

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(reply).not.toContain('Let me check');
    expect(isUnfinishedReply(reply)).toBe(true);
  });

  it('keeps the narration when the wrap-up answers', async () => {
    withTools = (n) => callEvents(callTool, `c${n}`, 'Let me check. ');
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    expect(await agent.chat('q')).toBe('Let me check. Let me check. WRAPPED');
  });

  it('speaks the note of a failed turn, not the partial sentence its stream left', async () => {
    withTools = (n) => callEvents(callTool, `c${n}`, 'Done with this. Let me check the');
    failOnRequest(2);
    const agent = await makeAgent(toolCount);
    const spoken = withFakeTts(agent);

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(spoken[0]).toBe('Done with this.');
    expect(spoken.slice(1).join(' ')).toBe(reply);
  });

  it('still speaks the tail of a turn that answered', async () => {
    withTools = () => textEvents('No serial on pump 3');
    const agent = await makeAgent(toolCount);
    const spoken = withFakeTts(agent);
    await agent.chat('q');
    expect(spoken).toEqual(['No serial on pump 3']);
  });

  it('leaves no "..." when the turn fails before any text', async () => {
    failOnRequest(1);
    const agent = await makeAgent(toolCount);

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(agent.edits).toEqual([reply]);
    expect(reply).toContain('had not run any tools');
    expect(reply).not.toContain('may already be saved');
  });

  it('sends the note on the non-streaming path instead of throwing', async () => {
    failOnRequest(2);
    const agent = await makeAgent(toolCount);
    agent.captureFails = true;

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(agent.sent).toEqual(['...', reply]);
    expect(reply).toContain('get thing (1 time)');
    expect(agent.getStatus().errorsCount).toBe(1);
  });

  it('wraps up on the non-streaming path too', async () => {
    const agent = await makeAgent(toolCount, { recursionLimit: 7 });
    agent.captureFails = true;
    await expect(agent.chat('q')).resolves.toBe('WRAPPED');
    expect(agent.sent).toEqual(['...', 'WRAPPED']);
  });

  it('gives the deadline the same specific note', async () => {
    let release = () => {};
    onToolRun = () => undefined;
    withTools = (n) => {
      if (n === 2) return [new Promise((r) => (release = () => r(completed)))];
      return callEvents(callTool, `c${n}`);
    };
    const agent = await makeAgent(toolCount, { turnDeadlineMs: DEADLINE_MS });

    const reply = await agent.chat('Which pumps lack a serial?');
    release();

    expect(reply).toContain('ran out of time');
    expect(reply).toContain('get thing (1 time)');
    expect(reply).not.toMatch(/please ask again/i);
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(agent.getStatus().turnStalls).toBe(1);
    expect(agent.getStatus().errorsCount).toBe(0);
  });

  it('counts a deadline that hits the wrap-up as a stall, not an error', async () => {
    wrapUp = (options) => [
      new Promise((_resolve, reject) => options.signal.addEventListener('abort', () => reject(new Error('Abort')))),
    ];
    const agent = await makeAgent(toolCount, { recursionLimit: 7, turnDeadlineMs: DEADLINE_MS });

    const reply = await agent.chat('Which pumps lack a serial?');

    expect(reply).toContain('ran out of time');
    expect(reply).toContain('get thing (2 times)');
    expect(agent.getStatus().turnStalls).toBe(1);
    expect(agent.getStatus().errorsCount).toBe(0);
  });
});

describe('the recursion limit as a last resort', () => {
  it('still ends in the note when the limit leaves no room for the wrap-up', async () => {
    // Selecting graph at 2: planner, then the last step, on which LangGraph throws even a final reply.
    const agent = await makeAgent(16, { recursionLimit: 2 });
    await expect(agent.ask('q', 'direct')).rejects.toThrow(/recursion limit/i);

    const reply = await agent.chat('Which pumps lack a serial?');
    expect(reply).toContain('ran out of steps');
    expect(agent.edits.at(-1)).toBe(reply);
  });
});

describe('unfinishedTurnNote', () => {
  const human = (content: string) => new HumanMessage(content);
  const called = (...names: string[]) =>
    new AIMessage({
      content: '',
      tool_calls: names.map((name, i) => ({ id: `${name}${i}`, name, args: {}, type: 'tool_call' as const })),
    });

  it('clips the question and folds its whitespace', () => {
    const note = unfinishedTurnNote('error', [], `line one\n\n  ${'x'.repeat(200)}`);
    expect(note).toContain('"line one xxx');
    expect(note).toContain('x...".');
    expect(note).not.toContain('x'.repeat(120));
  });

  it('takes the question from the history when none is passed', () => {
    expect(unfinishedTurnNote('limit', [human('old'), called('a'), human('new'), called('b')])).toContain('"new"');
  });

  it('counts only this turn, most used first, and says when more were used', () => {
    const note = unfinishedTurnNote('limit', [
      human('old'),
      called('old_tool'),
      human('new'),
      called('b_tool'),
      called('a_tool', 'a_tool'),
      called('c_tool', 'd_tool', 'e_tool'),
    ]);
    expect(note).toContain('a tool (2 times), b tool (1 time), c tool (1 time), d tool (1 time) and 1 more');
    expect(note).not.toContain('old tool');
  });

  it('counts a call with no result: a write may still be running', () => {
    expect(unfinishedTurnNote('deadline', [human('q'), called('update_twin_property')])).toContain('may already be saved');
  });

  it('does not credit an earlier turn when this one failed before its first checkpoint', () => {
    const note = unfinishedTurnNote('error', [human('earlier'), called('call_reducer')], 'this one');
    expect(note).toContain('"this one"');
    expect(note).toContain('had not run any tools');
  });

  it('claims nothing about steps it cannot read', () => {
    const note = unfinishedTurnNote('error', null, 'q');
    expect(note).not.toContain('had not run any tools');
    expect(note).toContain('may already be saved');
  });

  const NARROWER = 'Ask for a narrower part of it next';
  const SAME = 'You can send the same question again';

  it.each([
    ['limit', NARROWER, SAME],
    ['deadline', NARROWER, SAME],
    ['shutdown', SAME, NARROWER],
    ['error', SAME, NARROWER],
  ] as const)('after a %s it names the retry that fits', (reason, says, doesNotSay) => {
    const note = unfinishedTurnNote(reason, [human('q'), called('list_twins')]);
    expect(note).toContain(says);
    expect(note).not.toContain(doesNotSay);
    expect(note).not.toContain('I can answer');
  });

  it.each(['call_reducer', 'update_twin_property', 'memory', 'handoff_to_claude_code', 'undo_edit', 'rename_all_pumps'])(
    'reads %s as a possible write',
    (name) => {
      expect(unfinishedTurnNote('limit', [human('q'), called(name)])).toContain('may already be saved');
    },
  );

  it.each([
    'get_twin_info',
    'list_twins',
    'search_tables',
    'query_table',
    'find_twins_in',
    'read_skill',
    'whats_in_my_view',
    'verify_data_flow',
    'fly_and_look_at',
    'look_at_twin',
    'select_twins',
    'render_view',
  ])('reads %s as no write', (name) => {
    expect(unfinishedTurnNote('limit', [human('q'), called(name)])).not.toContain('may already be saved');
  });

  it('is an unfinished reply, as the fixed note and the placeholder are', () => {
    expect(isUnfinishedReply('...')).toBe(true);
    expect(isUnfinishedReply('I could not finish this answer. Please ask again.')).toBe(true);
    expect(isUnfinishedReply(unfinishedTurnNote('shutdown', null, 'q'))).toBe(true);
    expect(isUnfinishedReply('There are 3 holes.')).toBe(false);
  });
});
