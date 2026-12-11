/**
 * The turn deadline (`turnDeadlineMs`) over the awaits that run BEFORE the model
 * stream (`proveProject`, `openCallerMemory`, `coldSeed`). They used to ignore the
 * turn's signal, so a turn stuck in one (a reconnect that never answers) never
 * ended and posted no unfinished-reply note. The hung step is faked here by a
 * `proveProject` that never settles; the graph is never reached.
 */
import { describe, it, expect, vi, beforeEach, afterEach, type MockInstance } from 'vite-plus/test';

vi.mock('../tools/memory-tool.js', () => ({
  proveProject: () => new Promise<void>(() => {}),
  openCallerMemory: async () => {},
  ensureMemorySubscription: async () => {},
  renderMemory: () => '',
}));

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

import { BaseAgent } from '../base-agent.js';
import { isUnfinishedReply } from '../chat-subscription.js';
import type { StructuredToolInterface } from '@langchain/core/tools';

class HungStepAgent extends BaseAgent {
  readonly sent: string[] = [];
  readonly edits: string[] = [];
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
    return Promise.resolve(this.captureFails ? null : 777n);
  }
  protected async sendChat(_p: bigint, _s: bigint, content: string): Promise<boolean> {
    this.sent.push(content);
    return true;
  }
  protected async editChat(_id: bigint, content: string): Promise<boolean> {
    this.edits.push(content);
    return true;
  }
  run(): Promise<string> {
    return (this as any).streamChatReply(1n, 42n, 'question', { throttleMs: 0 });
  }
}

function makeAgent(captureFails: boolean): HungStepAgent {
  const a = new HungStepAgent(
    { name: 'pre-stream', description: 't', enabled: true, llm: { apiKey: 'sk-test' }, turnDeadlineMs: 50 },
    {} as never,
  );
  a.captureFails = captureFails;
  (a as any).connections = { multiplayer: {} };
  // Reached only if the hung step is skipped: the turn then fails the assertions instead of hanging.
  (a as any).agent = {
    stream: async () => (async function* () {})(),
    invoke: async () => ({ messages: [{ content: 'answered' }] }),
    getState: async () => ({ values: { messages: [] } }),
  };
  (a as any).coldSeed = async () => [];
  return a;
}

describe('the turn deadline over a hung step before the model stream', () => {
  let consoleError: MockInstance<typeof console.error>;
  beforeEach(() => {
    consoleError = vi.spyOn(console, 'error').mockImplementation(() => {});
  });
  afterEach(() => {
    consoleError.mockRestore();
  });
  const lines = (): string[] => consoleError.mock.calls.map((c) => String(c[0]));

  it('ends a streamed turn at the deadline with the unfinished-reply note, logged and counted once', async () => {
    const a = makeAgent(false);
    const reply = await a.run();
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(reply).toContain('I ran out of time while working on "question"');
    expect(a.edits.at(-1)).toBe(reply);
    expect(lines()).toEqual([
      '[agent-sdk] pre-stream turn aborted at the deadline after 0.05s (thread=pre-stream-session-42)',
    ]);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  }, 2_000);

  it('ends a fallback (invoke) turn the same way', async () => {
    const a = makeAgent(true);
    const reply = await a.run();
    expect(isUnfinishedReply(reply)).toBe(true);
    expect(a.sent).toEqual(['...', reply]);
    expect(lines()).toEqual([
      '[agent-sdk] pre-stream turn aborted at the deadline after 0.05s (thread=pre-stream-session-42)',
    ]);
    expect(a.getStatus().turnStalls).toBe(1);
    expect(a.getStatus().errorsCount).toBe(0);
  }, 2_000);
});
