/**
 * Tests that BaseAgent constructs LLMs with the correct model names and parameters.
 *
 * We mock ResponsesChatModel so no real API calls are made — we just capture the
 * constructor arguments and verify they match what the OpenAI docs require.
 *
 * There is ONE transport now, so both models are ResponsesChatModel and the
 * capture order is [main, planner]. The `reasoningEffort` assertions are the
 * important ones: 5.4 models default to `none` on the wire but 5.6 models default
 * to `medium`, so an unsent effort silently turns reasoning ON for the 5.6 pins.
 */

import { describe, it, expect, vi, beforeEach } from 'vite-plus/test';

// Capture model constructor calls, in order: [main, planner].
const modelCalls: Record<string, unknown>[] = [];

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class MockResponsesChatModel {
    constructor(params: Record<string, unknown>) {
      modelCalls.push(params);
    }
    bindTools() {
      return { invoke: vi.fn() };
    }
  },
}));

// Minimal mocks for langgraph (not under test)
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

vi.mock('@langchain/langgraph/prebuilt', () => ({
  ToolNode: class {},
  toolsCondition: () => 'end',
}));

vi.mock('@langchain/core/messages', () => ({
  HumanMessage: class {},
  SystemMessage: class {},
  AIMessage: class {},
}));

vi.mock('@turbotwin/sdk', () => ({}));

import { BaseAgent, type BaseAgentConfig } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

// Concrete subclass for testing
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

function makeConfig(overrides?: Partial<BaseAgentConfig['llm']>): BaseAgentConfig {
  return {
    name: 'test-agent',
    description: 'Test',
    enabled: true,
    llm: {
      apiKey: 'sk-test-key',
      ...overrides,
    },
  };
}

describe('BaseAgent LLM configuration', () => {
  beforeEach(() => {
    modelCalls.length = 0;
  });

  // These two pin the default models.
  it('defaults main LLM to gpt-6-luna', () => {
    new TestAgent(makeConfig(), {} as any);
    const mainLlm = modelCalls[0];
    expect(mainLlm.model).toBe('gpt-6-luna');
  });

  it('defaults planner LLM to gpt-5.4-nano', () => {
    new TestAgent(makeConfig(), {} as any);
    const plannerLlm = modelCalls[1];
    expect(plannerLlm.model).toBe('gpt-5.4-nano');
  });

  it('allows overriding the main LLM model via config', () => {
    new TestAgent(makeConfig({ model: 'gpt-5.4' }), {} as any);
    const mainLlm = modelCalls[0];
    expect(mainLlm.model).toBe('gpt-5.4');
    // Planner should still be the default regardless
    expect(modelCalls[1].model).toBe('gpt-5.4-nano');
  });

  it('sends reasoning effort EXPLICITLY as none on both models', () => {
    // Not a style preference: 5.6 defaults to `medium` server-side, and the
    // planner's 256-token budget is shared with reasoning tokens, so an
    // inherited default can return an empty tool selection.
    new TestAgent(makeConfig(), {} as any);
    expect(modelCalls[0].reasoningEffort).toBe('none');
    expect(modelCalls[1].reasoningEffort).toBe('none');
  });

  it('lets an explicit reasoningEffort through on the main model only', () => {
    new TestAgent(makeConfig({ reasoningEffort: 'medium' }), {} as any);
    expect(modelCalls[0].reasoningEffort).toBe('medium');
    expect(modelCalls[1].reasoningEffort).toBe('none');
  });

  it('passes maxOutputTokens (Responses spelling, not max_tokens)', () => {
    new TestAgent(makeConfig({ maxTokens: 8192 }), {} as any);

    const mainLlm = modelCalls[0];
    const plannerLlm = modelCalls[1];

    // Main LLM uses configured maxTokens
    expect(mainLlm.maxOutputTokens).toBe(8192);
    expect(mainLlm).not.toHaveProperty('maxTokens');

    // Planner always uses 256
    expect(plannerLlm.maxOutputTokens).toBe(256);
  });

  it('defaults maxOutputTokens to 4096 for main LLM', () => {
    new TestAgent(makeConfig(), {} as any);
    const mainLlm = modelCalls[0];
    expect(mainLlm.maxOutputTokens).toBe(4096);
  });

  it('passes temperature only when explicitly set', () => {
    // Without temperature
    new TestAgent(makeConfig(), {} as any);
    const noTemp = modelCalls[0];
    expect(noTemp).not.toHaveProperty('temperature');

    modelCalls.length = 0;

    // With temperature
    new TestAgent(makeConfig({ temperature: 0.7 }), {} as any);
    const withTemp = modelCalls[0];
    expect(withTemp.temperature).toBe(0.7);
  });

  it('does not set temperature on planner LLM', () => {
    new TestAgent(makeConfig({ temperature: 0.5 }), {} as any);
    const plannerLlm = modelCalls[1];
    expect(plannerLlm).not.toHaveProperty('temperature');
  });

  it('passes API key to both LLMs', () => {
    new TestAgent(makeConfig(), {} as any);
    expect(modelCalls[0].apiKey).toBe('sk-test-key');
    expect(modelCalls[1].apiKey).toBe('sk-test-key');
  });
});

/**
 * Key-source signal (no behaviour change): every
 * `onLlmUsage` delta gains a `keySource`, stamped from the caller-declared
 * `LLMConfig.llmKeySource` — never inferred. These exercise `trackLlmUsage` +
 * `drainLlmUsage` directly (both private; accessed the same way
 * base-agent-concurrency.test.ts reaches `beginTurn`/`endTurn`), so they don't
 * need a real turn/graph run.
 */
describe('BaseAgent onLlmUsage keySource stamping', () => {
  // Minimal shape `trackLlmUsage` reads off a model response.
  function fakeResponse(inputTokens: number, outputTokens: number, model: string) {
    return {
      usage_metadata: { input_tokens: inputTokens, output_tokens: outputTokens },
      response_metadata: { model_name: model },
    };
  }

  type Delta = {
    model: string;
    inputTokens: number;
    outputTokens: number;
    keySource: 'platform' | 'byok';
  };

  function makeAgentCapturingUsage(llmOverrides?: Partial<BaseAgentConfig['llm']>): {
    agent: TestAgent;
    captured: Delta[];
  } {
    const captured: Delta[] = [];
    const agent = new TestAgent(
      {
        name: 'test-agent',
        description: 'Test',
        enabled: true,
        llm: { apiKey: 'sk-test-key', ...llmOverrides },
        onLlmUsage: (delta) => captured.push(delta as Delta),
      },
      {} as any,
    );
    return { agent, captured };
  }

  it('defaults keySource to "platform" when llmKeySource is unset', () => {
    const { agent, captured } = makeAgentCapturingUsage();
    (agent as any).trackLlmUsage(fakeResponse(10, 5, 'gpt-5.4-mini'), 'gpt-5.4-mini');
    (agent as any).drainLlmUsage();

    expect(captured).toHaveLength(1);
    expect(captured[0].keySource).toBe('platform');
  });

  it('sets keySource "byok" when llm.llmKeySource is "byok"', () => {
    const { agent, captured } = makeAgentCapturingUsage({ llmKeySource: 'byok' });
    (agent as any).trackLlmUsage(fakeResponse(10, 5, 'gpt-5.4-mini'), 'gpt-5.4-mini');
    (agent as any).drainLlmUsage();

    expect(captured).toHaveLength(1);
    expect(captured[0].keySource).toBe('byok');
  });

  it('tags EVERY per-model bucket with the same agent-level keySource', () => {
    // Key source is a property of which apiKey the agent was constructed
    // with, not of any one model it happens to call — so a turn that fires
    // the main model AND the planner model must tag both deltas identically.
    const { agent, captured } = makeAgentCapturingUsage({ llmKeySource: 'byok' });
    (agent as any).trackLlmUsage(fakeResponse(10, 5, 'gpt-5.4-mini'), 'gpt-5.4-mini');
    (agent as any).trackLlmUsage(fakeResponse(3, 2, 'gpt-5.4-nano'), 'gpt-5.4-nano');
    (agent as any).drainLlmUsage();

    expect(captured).toHaveLength(2);
    expect(captured.every((d) => d.keySource === 'byok')).toBe(true);
  });
});

/**
 * Bring-your-own key: a BYOK
 * agent's usage never draws the org's included AI credits pool, so an
 * exhausted pool must not throttle it — the old behavior told a BYOK org to
 * "add your own OpenAI key", advice it had already taken.
 */
describe('BaseAgent AI credits gate vs key source', () => {
  function makeAgent(llmKeySource?: 'platform' | 'byok') {
    return new TestAgent(
      {
        name: 'test-agent',
        description: 'Test',
        enabled: true,
        llm: { apiKey: 'sk-test-key', llmKeySource },
        isLlmBudgetExhausted: () => true, // org pool is exhausted
      },
      {} as any,
    );
  }

  it('platform-keyed agent IS throttled when the pool is exhausted', () => {
    expect((makeAgent('platform') as any).llmBudgetExhausted()).toBe(true);
    expect((makeAgent(undefined) as any).llmBudgetExhausted()).toBe(true);
  });

  it('byok agent skips the exhausted gate entirely', () => {
    expect((makeAgent('byok') as any).llmBudgetExhausted()).toBe(false);
  });
});
