/**
 * Concurrency tests for BaseAgent: one agent process serves many chat sessions
 * at once, so per-turn state must be isolated per LangGraph thread (= session).
 *
 * Two properties:
 *   1. token spend must be attributed to the turn's OWN thread even when two
 *      turns interleave across the `await boundModel.invoke()` boundary.
 *   2. the circuit-breaker counter must be per-thread, not a shared scalar.
 *
 * Unlike base-agent-llm.test.ts, we DO NOT stub @langchain/langgraph — we run the
 * REAL graph + MemorySaver so `config.configurable.thread_id` actually threads
 * into the node callbacks. Only the model is mocked, so node execution is driven
 * by a controllable `invoke`.
 */

import { describe, it, expect, vi } from 'vite-plus/test';
import { AIMessage } from '@langchain/core/messages';

// Controllable model behavior, swapped per test.
let invokeImpl: (msgs: Array<{ content: unknown }>) => Promise<unknown> = async () => new AIMessage({ content: 'ok' });

// Mock ONLY the model. bindTools returns a stable object whose invoke delegates
// to the current invokeImpl (bindTools is called once at graph-build time).
vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class MockResponsesChatModel {
    constructor(_params: Record<string, unknown>) {}
    bindTools() {
      return { invoke: (msgs: Array<{ content: unknown }>) => invokeImpl(msgs) };
    }
    invoke(msgs: Array<{ content: unknown }>) {
      return invokeImpl(msgs);
    }
  },
}));

// initialize() attaches the memory subscription (a no-op without a memory connection).
vi.mock('@turbotwin/sdk', () => ({ ensureMemorySubscription: () => false }));

import { BaseAgent, type BaseAgentConfig } from '../base-agent.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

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

function makeConfig(overrides?: Partial<BaseAgentConfig>): BaseAgentConfig {
  return {
    name: 'test-agent',
    description: 'Test',
    enabled: true,
    llm: { apiKey: 'sk-test-key' },
    ...overrides,
  };
}

function deferred<T = void>(): { promise: Promise<T>; resolve: (v: T) => void } {
  let resolve!: (v: T) => void;
  const promise = new Promise<T>((r) => {
    resolve = r;
  });
  return { promise, resolve };
}

async function drain(gen: AsyncGenerator<string, string>): Promise<void> {
  for await (const _ of gen) {
    /* consume */
  }
}

// queryStream is public but typed loosely on the base class; bind it once per
// agent instead of repeating the cast at every call site.
type QueryStream = (q: string, s: string) => AsyncGenerator<string, string>;
const queryStreamOf = (agent: BaseAgent): QueryStream =>
  (agent as never as { queryStream: QueryStream }).queryStream.bind(agent);

const sessionTokensOf = (agent: BaseAgent): Map<string, number> =>
  (agent as never as { sessionTokensSpent: Map<string, number> }).sessionTokensSpent;

const threadId = (session: string) => `test-agent-session-${session}`;

describe('BaseAgent concurrency: token attribution', () => {
  it('attributes token spend to the correct thread when two turns interleave', async () => {
    const agent = new TestAgent(makeConfig({ maxSessionTokens: 10_000_000 }), {} as never);
    await agent.start();

    const enteredA = deferred();
    const gateA = deferred();

    // Session A parks inside invoke (after the node captured its thread id);
    // session B then runs a full turn before A is released. With the old shared
    // `activeThreadId`, A would attribute its spend to B after resuming.
    invokeImpl = async (msgs) => {
      const text = JSON.stringify(msgs.map((m) => m.content));
      if (text.includes('ALPHA')) {
        enteredA.resolve();
        await gateA.promise;
        return new AIMessage({ content: 'replyA' });
      }
      return new AIMessage({ content: 'replyB' });
    };

    // A's question is much longer than B's, so the per-thread spends are distinct.
    const qs = queryStreamOf(agent);
    const drainA = drain(qs('ALPHA '.repeat(400), 'A'));
    await enteredA.promise; // A is parked mid-invoke
    await drain(qs('BRAVO', 'B')); // B completes fully while A waits
    gateA.resolve();
    await drainA; // A resumes and records its spend

    const spent = sessionTokensOf(agent);
    expect(spent.has(threadId('A'))).toBe(true);
    expect(spent.has(threadId('B'))).toBe(true);
    // A's long prompt must be billed to A (not leaked onto B).
    expect(spent.get(threadId('A'))!).toBeGreaterThan(spent.get(threadId('B'))!);
  });

  it('clears the per-turn breaker entry when a turn completes', async () => {
    const agent = new TestAgent(makeConfig({ maxSessionTokens: 10_000_000 }), {} as never);
    await agent.start();
    invokeImpl = async () => new AIMessage({ content: 'done' });

    await drain(queryStreamOf(agent)('hello', 'solo'));

    const turns = (agent as never as { turnIterations: Map<string, number> }).turnIterations;
    expect(turns.has(threadId('solo'))).toBe(false); // endTurn ran in finally
  });

  it('records spend for the tool-selecting graph path (callAgent -> runModelNode)', async () => {
    // >= TOOL_SELECTION_THRESHOLD (15) tools forces buildToolSelectingGraph, so a
    // turn flows through selectTools -> callAgent -> the shared runModelNode helper.
    class ManyToolsAgent extends TestAgent {
      protected getTools(): StructuredToolInterface[] {
        return Array.from(
          { length: 16 },
          (_, i) => ({ name: `tool_${i}`, description: `tool ${i}` }) as unknown as StructuredToolInterface,
        );
      }
    }
    const agent = new ManyToolsAgent(makeConfig({ maxSessionTokens: 10_000_000 }), {} as never);
    await agent.start();
    invokeImpl = async () => new AIMessage({ content: 'done' });

    await drain(queryStreamOf(agent)('hello', 'tools'));

    expect(sessionTokensOf(agent).has(threadId('tools'))).toBe(true);
  });
});

describe('BaseAgent concurrency: circuit breaker is per-thread', () => {
  it('counts iterations independently per thread and resets on endTurn', () => {
    const agent = new TestAgent(makeConfig({ maxToolIterationsPerTurn: 2 }), {} as never);
    const a = agent as never as {
      beginTurn: (t: string) => void;
      endTurn: (t: string) => void;
      tripBreakerIfNeeded: (t?: string) => boolean;
      turnIterations: Map<string, number>;
    };

    a.beginTurn('t1');
    a.beginTurn('t2');

    expect(a.tripBreakerIfNeeded('t1')).toBe(false); // t1 = 1
    expect(a.tripBreakerIfNeeded('t1')).toBe(false); // t1 = 2
    expect(a.tripBreakerIfNeeded('t2')).toBe(false); // t2 = 1 (independent)
    expect(a.tripBreakerIfNeeded('t1')).toBe(true); // t1 = 3 > 2 -> trips
    expect(a.tripBreakerIfNeeded('t2')).toBe(false); // t2 = 2, still under ceiling

    a.endTurn('t1');
    expect(a.turnIterations.has('t1')).toBe(false);
    expect(a.tripBreakerIfNeeded('t1')).toBe(false); // fresh count = 1
  });
});
