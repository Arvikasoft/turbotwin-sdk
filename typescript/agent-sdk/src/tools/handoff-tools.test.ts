/**
 * Unit tests for the Turbot → Claude Code handoff tool.
 */
import { describe, it, expect } from 'vite-plus/test';
import { createHandoffTools } from './handoff-tools.js';
import { runInAgentContext } from '../base-agent.js';

const askerIdentity = { toHexString: () => '0xasker' };

function fakeConnections(impl: (args: Record<string, unknown>) => Promise<void> | void) {
  const calls: Record<string, unknown>[] = [];
  const connections = {
    memory: {
      reducers: {
        createHandoffBundle: (args: Record<string, unknown>) => {
          calls.push(args);
          return impl(args);
        },
      },
    },
  } as any;
  return { connections, calls };
}

describe('createHandoffTools', () => {
  it('creates a kind="twin" bundle under the ambient asker identity and returns the resume command', async () => {
    const { connections, calls } = fakeConnections(() => Promise.resolve());
    const [handoffTool] = createHandoffTools(connections, { org: 'acme', project: 'plant-a' });

    const result = await runInAgentContext({ sessionId: 42n, presenceId: null, senderIdentity: askerIdentity }, () =>
      handoffTool.invoke({
        summary: 'User is building a pump hierarchy; 3 twins selected.',
        artifacts: { selectedTwins: ['pump-1'] },
      }),
    );

    expect(calls).toHaveLength(1);
    expect(calls[0].kind).toBe('twin');
    expect(calls[0].targetOrg).toBe('acme');
    expect(calls[0].targetProject).toBe('plant-a');
    expect(calls[0].sourceSessionId).toBe(42n);
    expect(calls[0].createdBy).toBe(askerIdentity);
    expect(calls[0].artifactsJson).toBe(JSON.stringify({ selectedTwins: ['pump-1'] }));
    expect(result).toContain('/handoff ');
    expect(result).toContain('Claude Code');
  });

  it('refuses and makes no reducer call when the asker identity cannot be resolved (no ambient context)', async () => {
    const { connections, calls } = fakeConnections(() => Promise.resolve());
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });

    const result = await handoffTool.invoke({ summary: 'no asker available in this scope' });

    expect(calls).toHaveLength(0);
    expect(result).toMatch(/not resolvable/i);
  });

  it('refuses and makes no reducer call when no agent-memory connection is configured', async () => {
    const connections = { memory: undefined } as any;
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });

    const result = await runInAgentContext({ sessionId: 1n, presenceId: null, senderIdentity: askerIdentity }, () =>
      handoffTool.invoke({ summary: 's' }),
    );

    expect(result).toMatch(/no agent-memory connection/i);
  });

  it('surfaces server rejection instead of claiming success', async () => {
    const { connections } = fakeConnections(() => Promise.reject(new Error('payload exceeds 8 KiB cap')));
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });

    const result = await runInAgentContext({ sessionId: 1n, presenceId: null, senderIdentity: askerIdentity }, () =>
      handoffTool.invoke({ summary: 's' }),
    );

    expect(result).toMatch(/Failed to create handoff bundle/);
    expect(result).toMatch(/8 KiB cap/);
  });

  it('uses the live memory connection after a reconnect swaps it', async () => {
    // When memory reconnects after the tools are built, a tool that kept the
    // dead socket would time out on every handoff.
    const stale = fakeConnections(() => new Promise<void>(() => {}));
    const live = fakeConnections(() => Promise.resolve());
    const connections = stale.connections;
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });
    connections.memory = live.connections.memory;

    const result = await runInAgentContext({ sessionId: 1n, presenceId: null, senderIdentity: askerIdentity }, () =>
      handoffTool.invoke({ summary: 'after a memory reconnect' }),
    );

    expect(stale.calls).toHaveLength(0);
    expect(live.calls).toHaveLength(1);
    expect(result).toContain('/handoff ');
  });

  it("adds the asker's visible memory notes as artifacts.memory, replacing a model-written one", async () => {
    const { connections, calls } = fakeConnections(() => Promise.resolve());
    connections.memory.db = {
      my_memory_files: { iter: () => [{ scope: 'org', path: 'glossary.md', content: 'pit = open mine' }] },
    };
    connections.memory.subscriptionBuilder = () => {
      const b: any = { onApplied: (f: () => void) => ((b.applied = f), b), onError: () => b, subscribe: () => b.applied() };
      return b;
    };
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });

    await runInAgentContext({ sessionId: 1n, presenceId: null, senderIdentity: askerIdentity }, () =>
      handoffTool.invoke({ summary: 's', artifacts: { openTask: 't', memory: 'made up' } }),
    );

    expect(JSON.parse(calls[0].artifactsJson as string)).toEqual({
      openTask: 't',
      memory: [{ scope: 'Org', path: '/memories/org/glossary.md', content: 'pit = open mine' }],
    });
  });

  it('records the exact resume command in the turn context for the reply path', async () => {
    const { connections } = fakeConnections(() => Promise.resolve());
    const [handoffTool] = createHandoffTools(connections, { org: 'acme' });
    const handoffCommands: string[] = [];

    const result = await runInAgentContext(
      { sessionId: 1n, presenceId: null, senderIdentity: askerIdentity, handoffCommands },
      () => handoffTool.invoke({ summary: 'resume the pump hierarchy' }),
    );

    expect(handoffCommands).toHaveLength(1);
    expect(handoffCommands[0]).toMatch(/^\/handoff [0-9a-f-]{36}$/);
    expect(result).toContain(handoffCommands[0]);
  });
});
