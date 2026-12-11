/**
 * BaseAgent's tool node with `guardWriteTargets`: a write to a twin nobody named
 * never reaches its tool, on the real ToolNode. Which targets count as named is in
 * tools/write-target.test.ts.
 */
import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import { AIMessage, HumanMessage, type BaseMessage } from '@langchain/core/messages';
import { tool, type StructuredToolInterface } from '@langchain/core/tools';
import { z } from 'zod';

// initialize() attaches the memory subscription (a no-op without a memory connection).
vi.mock('@turbotwin/sdk', () => ({ ensureMemorySubscription: () => false }));

import { BaseAgent, type AskerFocus, type BaseAgentConfig } from '../base-agent.js';

const written: string[] = [];
const update = tool(
  async ({ twinId }) => {
    written.push(twinId);
    return `updated ${twinId}`;
  },
  { name: 'update_twin_property', description: 'x', schema: z.object({ twinId: z.string() }) },
);

class TestAgent extends BaseAgent {
  focus: AskerFocus | null = null;
  constructor(config: Partial<BaseAgentConfig>) {
    super({ name: 'test-agent', description: 'Test', enabled: true, llm: { apiKey: 'sk-test' }, ...config }, {} as never);
  }
  protected getSystemPrompt(): string {
    return 'test';
  }
  protected getTools(): StructuredToolInterface[] {
    return [update];
  }
  protected override askerFocus(): AskerFocus | null {
    return this.focus;
  }
  async start(): Promise<void> {}
  async stop(): Promise<void> {}
  /** One round of the tool node on a thread: the question, then a model call of these twin ids. */
  async round(question: string, ...twinIds: string[]): Promise<Array<{ id: string; text: string }>> {
    const messages: BaseMessage[] = [
      new HumanMessage(question),
      new AIMessage({
        content: '',
        tool_calls: twinIds.map((twinId, i) => ({ id: `c${i}`, name: 'update_twin_property', args: { twinId } })),
      }),
    ];
    const out = await (this as any).loggedToolNode([update])({ messages });
    return out.messages.map((m: any) => ({ id: m.tool_call_id, text: String(m.content) }));
  }
}

beforeEach(() => {
  written.length = 0;
  vi.spyOn(console, 'log').mockImplementation(() => {});
});
afterEach(() => {
  vi.restoreAllMocks();
});

describe('guardWriteTargets', () => {
  it('on by default, with no config: a write to a twin nobody named does not run, the model reads the refusal', async () => {
    const out = await new TestAgent({}).round('Set the purpose on the hole', 'dh-2001');
    expect(written).toEqual([]);
    expect(out).toEqual([
      { id: 'c0', text: expect.stringMatching(/^Not written: the user has not named or selected "dh-2001"/) },
    ]);
  });

  it('in one model call, the named write runs and the other does not, each with its own result', async () => {
    const out = await new TestAgent({}).round('Set the purpose on dh-1122', 'dh-1122', 'dh-2001');
    expect(written).toEqual(['dh-1122']);
    expect(out.map((r) => r.id).sort()).toEqual(['c0', 'c1']);
    expect(out.find((r) => r.id === 'c0')?.text).toBe('updated dh-1122');
    expect(out.find((r) => r.id === 'c1')?.text).toMatch(/^Not written/);
  });

  it.each<[string, AskerFocus]>([
    ['focused', { focusedTwinId: 'dh-2001' }],
    ['selected', { selectedTwinIdsJson: '["a","dh-2001"]' }],
  ])('a %s twin needs no name', async (_label, focus) => {
    const agent = new TestAgent({});
    agent.focus = focus;
    await agent.round('Set the purpose on this hole', 'dh-2001');
    expect(written).toEqual(['dh-2001']);
  });

  it('a presence that cannot be read only leaves the names in the chat', async () => {
    const agent = new TestAgent({});
    (agent as any).askerFocus = () => {
      throw new Error('no presence');
    };
    expect((await agent.round('the hole', 'dh-2001'))[0].text).toMatch(/^Not written/);
  });

  it('turned off: an agent on its own rules writes as before', async () => {
    await new TestAgent({ guardWriteTargets: false }).round('Nightly sync', 'dh-2001');
    expect(written).toEqual(['dh-2001']);
  });
});
