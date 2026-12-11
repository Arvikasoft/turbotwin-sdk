/**
 * Unit tests for the handoff emit helper.
 */
import { describe, it, expect } from 'vite-plus/test';
import { createHandoffBundle, repairHandoffCommands, type HandoffConnectionLike } from './handoff.js';

const identity = { toHexString: () => '0xabc' };

function mockConn() {
  const calls: Record<string, unknown>[] = [];
  const conn: HandoffConnectionLike = {
    reducers: {
      createHandoffBundle: (args) => {
        calls.push(args as unknown as Record<string, unknown>);
        return Promise.resolve();
      },
    },
  };
  return { conn, calls };
}

describe('createHandoffBundle', () => {
  it('calls the reducer with object params and returns the resume line', async () => {
    const { conn, calls } = mockConn();
    const result = await createHandoffBundle(conn, {
      kind: 'twin',
      summary: 'User is building a pump hierarchy; 3 twins selected.',
      artifacts: { selectedTwins: ['pump-1'], openTask: 'link telemetry' },
      sourceSessionId: 42n,
      targetOrg: 'acme',
      targetProject: 'plant-a',
      createdBy: identity,
    });

    expect(calls).toHaveLength(1);
    const sent = calls[0];
    // Unguessable UUID (matches the module's 16-64 char [A-Za-z0-9_-] validation).
    expect(sent.bundleId).toMatch(/^[0-9a-f-]{36}$/);
    expect(sent.kind).toBe('twin');
    expect(sent.artifactsJson).toBe(JSON.stringify({ selectedTwins: ['pump-1'], openTask: 'link telemetry' }));
    expect(sent.sourceSessionId).toBe(42n);
    expect(sent.sourceThreadId).toBeUndefined();
    expect(sent.targetProject).toBe('plant-a');
    expect(sent.createdBy).toBe(identity);

    expect(result.bundleId).toBe(sent.bundleId);
    expect(result.resumeCommand).toBe(`/handoff ${result.bundleId}`);
  });

  it('defaults artifacts to {} and nulls to undefined', async () => {
    const { conn, calls } = mockConn();
    await createHandoffBundle(conn, {
      kind: 'incident',
      summary: 's',
      sourceSessionId: null,
      sourceThreadId: null,
      targetOrg: 'acme',
      targetProject: null,
      createdBy: identity,
    });
    const sent = calls[0];
    expect(sent.artifactsJson).toBe('{}');
    expect(sent.sourceSessionId).toBeUndefined();
    expect(sent.sourceThreadId).toBeUndefined();
    expect(sent.targetProject).toBeUndefined();
  });

  it('surfaces server rejection (awaitReducer, no silent failure)', async () => {
    const conn: HandoffConnectionLike = {
      reducers: {
        createHandoffBundle: () => Promise.reject(new Error('Only registered agents/services can create handoff bundles')),
      },
    };
    await expect(
      createHandoffBundle(conn, { kind: 'twin', summary: 's', targetOrg: 'acme', createdBy: identity }),
    ).rejects.toThrow(/Only registered agents/);
  });
});

describe('repairHandoffCommands', () => {
  const cmd = '/handoff 622c85fd-8ee7-43f9-9e39-ae84461d9d60';

  it('replaces a retyped id that dropped characters with the exact command', () => {
    const out = repairHandoffCommands('Run `/handoff 622c85fd-8ee7-43f9-9e39-ae84461` in Claude Code.', [cmd]);
    expect(out).toBe(`Run \`${cmd}\` in Claude Code.`);
  });

  it('leaves an exact quote alone and adds nothing', () => {
    const reply = `Run ${cmd} in Claude Code.`;
    expect(repairHandoffCommands(reply, [cmd])).toBe(reply);
  });

  it('appends the command when the reply quotes none', () => {
    expect(repairHandoffCommands('Done, see Claude Code.', [cmd])).toBe(`Done, see Claude Code.\n\n${cmd}`);
  });

  it('keeps a different bundle the reply mentions and still adds the new one', () => {
    const out = repairHandoffCommands('Your earlier one was /handoff aaaaaaaa-1111.', [cmd]);
    expect(out).toContain('/handoff aaaaaaaa-1111');
    expect(out).toContain(cmd);
  });

  it('changes nothing when no bundle was created this turn', () => {
    expect(repairHandoffCommands('/handoff 622c85fd-x', [])).toBe('/handoff 622c85fd-x');
    expect(repairHandoffCommands('hello')).toBe('hello');
  });
});
