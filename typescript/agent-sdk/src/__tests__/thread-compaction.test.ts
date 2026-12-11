/**
 * Characterization tests for background thread compaction
 * (`ThreadCompactor.maybeCompact` / `compactThread`): when a summary is produced, when it
 * is skipped, that only human and AI turns are summarized, that a thread is
 * marked in flight while it compacts, and that a failing compaction is swallowed.
 *
 * The planner model is mocked, so no API calls are made. The private members
 * are reached through the agent's `threads` with `as any`.
 */

import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import { HumanMessage, AIMessage, ToolMessage } from '@langchain/core/messages';

const plannerInvoke = vi.fn();

vi.mock('../responses-model.js', () => ({
  ResponsesChatModel: class MockResponsesChatModel {
    invoke = plannerInvoke;
    bindTools() {
      return { invoke: vi.fn() };
    }
  },
}));

vi.mock('@turbotwin/sdk', () => ({}));

import { BaseAgent } from '../base-agent.js';
import { COMPACTION_THRESHOLD } from '../message-history.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

class TestAgent extends BaseAgent {
  protected getSystemPrompt(): string {
    return 'You are a test agent';
  }
  protected getTools(): StructuredToolInterface[] {
    return [];
  }
  async start(): Promise<void> {}
  async stop(): Promise<void> {}
}

function makeAgent(): any {
  return new TestAgent(
    { name: 'test-agent', description: 'Test', enabled: true, llm: { apiKey: 'sk-test-key' } },
    {} as any,
  );
}

/** `n` alternating human/AI messages whose content is `chars` characters long. */
function conversation(n: number, chars: number): any[] {
  return Array.from({ length: n }, (_, i) => {
    const content = `${i} `.padEnd(chars, 'x');
    return i % 2 === 0 ? new HumanMessage(content) : new AIMessage(content);
  });
}

/** 10 turns of ~32k characters: about 81k tokens, just above COMPACTION_THRESHOLD. */
const overThreshold = () => conversation(10, (COMPACTION_THRESHOLD * 4) / 10 + 400);

const LONG_SUMMARY = 'A concise summary of the earlier conversation, long enough to be kept.';

/** Let the fire-and-forget promise chain in maybeCompact settle. */
const settle = () => new Promise<void>((resolve) => setTimeout(resolve, 0));

beforeEach(() => {
  plannerInvoke.mockReset();
  vi.spyOn(console, 'log').mockImplementation(() => {});
  vi.spyOn(console, 'warn').mockImplementation(() => {});
});

afterEach(() => {
  // Drop the console spies, so a test sees only the warnings it caused itself.
  vi.restoreAllMocks();
});

describe('compactThread', () => {
  // The last 6 turns are kept as they are, so a thread of 6 or fewer has nothing
  // old enough to summarize. 4 and 5 are the cases the guard matters for: without
  // it a negative slice end would still pick up a few old turns.
  it.each([4, 5, 6])('does nothing when the thread holds only %i turns', async (turns) => {
    const agent = makeAgent();
    await agent.threads.compactThread('t1', conversation(turns, 2000));
    expect(plannerInvoke).not.toHaveBeenCalled();
    expect(agent.threads.summaries.has('t1')).toBe(false);
  });

  it('skips a transcript too small to be worth summarizing', async () => {
    const agent = makeAgent();
    await agent.threads.compactThread('t1', conversation(10, 20));
    expect(plannerInvoke).not.toHaveBeenCalled();
    expect(agent.threads.summaries.has('t1')).toBe(false);
  });

  it('summarizes the turns before the last 6 and stores the summary', async () => {
    plannerInvoke.mockResolvedValue(new AIMessage(LONG_SUMMARY));
    const agent = makeAgent();
    await agent.threads.compactThread('t1', conversation(10, 400));
    expect(plannerInvoke).toHaveBeenCalledTimes(1);
    const prompt = plannerInvoke.mock.calls[0][0][0].content as string;
    // 10 turns, last 6 kept: the first 4 are summarized, the 5th is not.
    expect(prompt).toContain('User: 0 ');
    expect(prompt).toContain('Assistant: 3 ');
    expect(prompt).not.toContain('User: 4 ');
    expect(agent.threads.summaries.get('t1')).toBe(LONG_SUMMARY);
  });

  it('summarizes only human and AI turns, never tool output', async () => {
    plannerInvoke.mockResolvedValue(new AIMessage(LONG_SUMMARY));
    const agent = makeAgent();
    // The same 10 turns, with a tool result after every AI turn (15 messages).
    const messages = conversation(10, 400).flatMap((m, i) =>
      i % 2 === 1 ? [m, new ToolMessage({ content: `TOOL-OUTPUT ${i}`, tool_call_id: `call-${i}` })] : [m],
    );
    await agent.threads.compactThread('t1', messages);
    expect(plannerInvoke).toHaveBeenCalledTimes(1);
    const prompt = plannerInvoke.mock.calls[0][0][0].content as string;
    expect(prompt).not.toContain('TOOL-OUTPUT');
    // The last 6 are counted over human/AI turns only: the same first 4 are summarized.
    expect(prompt).toContain('Assistant: 3 ');
    expect(prompt).not.toContain('User: 4 ');
    expect(agent.threads.summaries.get('t1')).toBe(LONG_SUMMARY);
  });

  it('tracks the planner call usage against the planner model', async () => {
    const response = new AIMessage(LONG_SUMMARY);
    (response as any).usage_metadata = { input_tokens: 100, output_tokens: 20, total_tokens: 120 };
    plannerInvoke.mockResolvedValue(response);
    const agent = makeAgent();
    const track = vi.spyOn(agent, 'trackLlmUsage');
    await agent.threads.compactThread('t1', conversation(10, 400));
    expect(track).toHaveBeenCalledWith(response, agent.plannerModelName);
  });

  it('does not store a summary shorter than 50 characters', async () => {
    plannerInvoke.mockResolvedValue(new AIMessage('too short'));
    const agent = makeAgent();
    await agent.threads.compactThread('t1', conversation(10, 400));
    expect(agent.threads.summaries.has('t1')).toBe(false);
  });

  it('warns and stores nothing when the planner call throws', async () => {
    plannerInvoke.mockRejectedValue(new Error('boom'));
    const agent = makeAgent();
    await expect(agent.threads.compactThread('t1', conversation(10, 400))).resolves.toBeUndefined();
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('compaction LLM call failed'), expect.any(Error));
    expect(agent.threads.summaries.has('t1')).toBe(false);
  });
});

describe('maybeCompact', () => {
  it('does not compact a thread under the threshold', async () => {
    const agent = makeAgent();
    agent.threads.getThreadMessages = vi.fn().mockResolvedValue(conversation(10, 400));
    const compact = vi.spyOn(agent.threads, 'compactThread');
    agent.threads.maybeCompact('t1');
    await settle();
    expect(compact).not.toHaveBeenCalled();
  });

  it('does not compact a thread that has no checkpoint', async () => {
    const agent = makeAgent();
    agent.threads.getThreadMessages = vi.fn().mockResolvedValue(null);
    const compact = vi.spyOn(agent.threads, 'compactThread');
    agent.threads.maybeCompact('t1');
    await settle();
    expect(compact).not.toHaveBeenCalled();
  });

  it('marks the thread in flight while it compacts and does not start a second run', async () => {
    let release!: (response: AIMessage) => void;
    plannerInvoke.mockReturnValue(
      new Promise<AIMessage>((resolve) => {
        release = resolve;
      }),
    );
    const agent = makeAgent();
    agent.threads.getThreadMessages = vi.fn().mockResolvedValue(overThreshold());

    agent.threads.maybeCompact('t1');
    await settle();
    expect(plannerInvoke).toHaveBeenCalledTimes(1);
    expect(agent.threads.compacting.has('t1')).toBe(true);

    // A second call while the first is still summarizing does nothing.
    agent.threads.maybeCompact('t1');
    await settle();
    expect(agent.threads.getThreadMessages).toHaveBeenCalledTimes(1);
    expect(plannerInvoke).toHaveBeenCalledTimes(1);

    release(new AIMessage(LONG_SUMMARY));
    await settle();
    expect(agent.threads.compacting.has('t1')).toBe(false);
    expect(agent.threads.summaries.get('t1')).toBe(LONG_SUMMARY);
  });

  it('clears the in-flight mark when the planner call fails', async () => {
    plannerInvoke.mockRejectedValue(new Error('boom'));
    const agent = makeAgent();
    agent.threads.getThreadMessages = vi.fn().mockResolvedValue(overThreshold());
    agent.threads.maybeCompact('t1');
    await settle();
    expect(plannerInvoke).toHaveBeenCalledTimes(1);
    expect(agent.threads.compacting.has('t1')).toBe(false);
    expect(agent.threads.summaries.has('t1')).toBe(false);
  });

  it('warns and clears the in-flight mark when compactThread itself rejects', async () => {
    const agent = makeAgent();
    agent.threads.getThreadMessages = vi.fn().mockResolvedValue(overThreshold());
    vi.spyOn(agent.threads, 'compactThread').mockRejectedValue(new Error('boom'));
    agent.threads.maybeCompact('t1');
    await settle();
    expect(console.warn).toHaveBeenCalledWith(expect.stringContaining('compaction failed'), expect.any(Error));
    expect(agent.threads.compacting.has('t1')).toBe(false);
  });
});

describe('runModelNode with a turn prompt', () => {
  it('puts the base prompt first, the summary after it at tier 2, and the tail before the question', async () => {
    const agent = makeAgent();
    agent.threads.summaries.set('t1', LONG_SUMMARY);
    // 11 turns of 52k chars: about 143k tokens, tier 2. No prompt in the stored
    // history: prepareMessages must run after the prompt is placed.
    const history = conversation(11, 52_000);
    let sent: any[] = [];
    await agent.runModelNode(
      () => ({
        invoke: async (msgs: any[]) => {
          sent = msgs;
          return new AIMessage('ok');
        },
      }),
      history,
      { configurable: { thread_id: 't1', __turnPrompt: { base: 'BASE', tail: 'TAIL', full: 'BASE\n\nTAIL' } } },
    );
    const types = sent.map((m) => m._getType());
    expect(types.filter((t) => t === 'system')).toHaveLength(2);
    expect(sent[0].content).toBe('BASE');
    expect(sent[1].content).toContain(LONG_SUMMARY);
    expect(sent.at(-2).content).toBe('TAIL');
    expect(sent.at(-1).content).toMatch(/^10 /);
  });
});
