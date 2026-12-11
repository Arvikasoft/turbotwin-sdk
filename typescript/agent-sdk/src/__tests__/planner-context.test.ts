/**
 * Planner input, the planner-off switch, the current-time prompt section and the
 * exported core tool list. Mocks follow base-agent-llm.test.ts: no network, the
 * graph builder records its nodes so the select_tools node can be run directly.
 */

import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';

interface MockModel {
  params: Record<string, unknown>;
  bound: unknown[][];
  invoke: ReturnType<typeof vi.fn>;
}
const models: MockModel[] = []; // [main, planner] per agent
const nodes = new Map<string, (...args: any[]) => any>();
let recalled: string | null = null;

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class {
    params: Record<string, unknown>;
    bound: unknown[][] = [];
    invoke = vi.fn(async () => ({ content: 'tool_15' }));
    constructor(params: Record<string, unknown>) {
      this.params = params;
      models.push(this as unknown as MockModel);
    }
    bindTools(tools: unknown[]) {
      this.bound.push(tools);
      return { invoke: vi.fn() };
    }
  },
}));

vi.mock('@langchain/langgraph', () => {
  const AnnotationFn = Object.assign((_opts: unknown) => ({}), { Root: (_spec: unknown) => ({ spec: {}, State: {} }) });
  return {
    StateGraph: class {
      addNode(name: string, fn: (...args: any[]) => any) {
        nodes.set(name, fn);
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

vi.mock('@langchain/langgraph/prebuilt', () => ({
  ToolNode: class {},
  toolsCondition: () => 'end',
}));

vi.mock('@langchain/core/messages', () => ({
  HumanMessage: class {
    constructor(public content: string) {}
    _getType() {
      return 'human';
    }
  },
  AIMessage: class {
    constructor(public content: string) {}
    _getType() {
      return 'ai';
    }
  },
  SystemMessage: class {},
}));

vi.mock('@turbotwin/sdk', () => ({}));

vi.mock('../tools/memory-tool.js', () => ({
  ensureMemorySubscription: () => false,
  renderMemory: () => recalled ?? '',
}));

import { HumanMessage, AIMessage } from '@langchain/core/messages';
import { BaseAgent, DEFAULT_CORE_TOOL_NAMES, type BaseAgentConfig } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

// 16 tools: at/above TOOL_SELECTION_THRESHOLD (15), so the planner graph is the default.
const TOOLS = Array.from({ length: 16 }, (_, i) => ({
  name: `tool_${i}`,
  description: `does thing ${i}`,
})) as unknown as StructuredToolInterface[];

class TestAgent extends BaseAgent {
  protected getSystemPrompt(): string {
    return 'You are a test agent';
  }
  protected getTools(): StructuredToolInterface[] {
    return TOOLS;
  }
  async start(): Promise<void> {
    this.initialize();
  }
  async stop(): Promise<void> {}
  core(): string[] {
    return this.getCoreToolNames();
  }
  prompt(sessionId?: string): string {
    return this.getSystemPromptWithMemory(sessionId);
  }
}

function makeAgent(llm: Partial<BaseAgentConfig['llm']> = {}, connections: object = {}): TestAgent {
  const config: BaseAgentConfig = {
    name: 'test-agent',
    description: 'Test',
    enabled: true,
    llm: { apiKey: 'sk-test-dummy', ...llm },
  };
  return new TestAgent(config, connections as any);
}

describe('planner context', () => {
  beforeEach(() => {
    models.length = 0;
    nodes.clear();
    recalled = null;
  });
  afterEach(() => {
    vi.useRealTimers();
  });

  it('gives the planner the previous human message (capped at 300 chars) and keys the cache on both', async () => {
    const agent = makeAgent();
    await agent.start();
    const selectTools = nodes.get('select_tools')!;
    expect(selectTools).toBeTypeOf('function');
    const planner = models[1];

    const prev = 'What was the stream iss-momentum value? ' + 'x'.repeat(400);
    const state = (earlier: string) => ({
      messages: [new HumanMessage(earlier), new AIMessage('2822'), new HumanMessage('and an hour ago?')],
      selectedTools: [],
    });

    const out = await selectTools(state(prev));
    expect(out.selectedTools).toEqual(['tool_15']);
    const prompt = (planner.invoke.mock.calls[0][0] as { content: string }[])[0].content;
    expect(prompt).toContain(
      `User question: and an hour ago?\n(Previous user message, context only: ${prev.slice(0, 300)})`,
    );
    expect(prompt).not.toContain(prev.slice(0, 301));
    expect(prompt).toContain('get_recent_telemetry and the temporal tools');

    // Same latest message, same context: cached. Different context: a new planner call.
    await selectTools(state(prev));
    expect(planner.invoke).toHaveBeenCalledTimes(1);
    await selectTools(state('show me pump 3'));
    expect(planner.invoke).toHaveBeenCalledTimes(2);
  });

  it('toolSelection:false never invokes the planner and binds every tool', async () => {
    const agent = makeAgent({ toolSelection: false });
    await agent.start();
    const [main, planner] = models;
    expect(planner).toBeDefined(); // still built: it runs compaction too
    expect(nodes.has('select_tools')).toBe(false);
    expect(main.bound).toEqual([TOOLS]);
    expect(planner.invoke).not.toHaveBeenCalled();
  });

  it('appends the current UTC time (minute precision) as the last section', () => {
    vi.useFakeTimers();
    vi.setSystemTime(new Date('2026-09-27T21:30:17.123Z'));
    recalled = '## Memory\nMemory is empty.';
    const prompt = makeAgent({}, { memory: {} }).prompt('session-1');
    expect(prompt.startsWith('You are a test agent\n\n')).toBe(true);
    expect(prompt).toContain('## Memory\nMemory is empty.');
    expect(prompt.endsWith('\n\n## Current time (UTC)\n2026-09-27T21:30Z')).toBe(true);

    recalled = null;
    expect(makeAgent().prompt()).toBe('You are a test agent\n\n## Current time (UTC)\n2026-09-27T21:30Z');
  });

  it('exports DEFAULT_CORE_TOOL_NAMES as what getCoreToolNames() returns (a copy)', () => {
    const agent = makeAgent();
    const core = agent.core();
    expect(core).toEqual([...DEFAULT_CORE_TOOL_NAMES]);
    core.push('mutated');
    expect(DEFAULT_CORE_TOOL_NAMES).not.toContain('mutated');
    expect(Object.isFrozen(DEFAULT_CORE_TOOL_NAMES)).toBe(true);
  });

  // The cold importActual of the whole SDK takes about 5 s under a full-suite
  // load, which is the default test timeout: give it room.
  it('binds every tool the tool-result clip note names (a chain from get_twin_info / query_table)', async () => {
    const { serializeForTool } = await vi.importActual<typeof import('@turbotwin/sdk')>('@turbotwin/sdk');
    const note = String(serializeForTool(`[{"from_m":0}${',{}'.repeat(3000)}]`)).slice(4096);
    const named = note.match(/\b[a-z]+(?:_[a-z]+)+\b/g) ?? [];
    expect(named).not.toEqual([]);
    for (const name of named) expect(DEFAULT_CORE_TOOL_NAMES).toContain(name);
  }, 30_000);
});
