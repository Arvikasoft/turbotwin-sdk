/**
 * call_reducer routing: the "module:Reducer" qualifier must not bypass caller
 * routing or the confirm gate, and callerScopedModules 'all' routes every
 * module (incl. ones the reducer-module enum doesn't list, e.g. asset).
 */
import { describe, it, expect, vi } from 'vite-plus/test';
import { ReducerRegistry, AGENT_BLOCKED_BULK_REDUCERS } from '@turbotwin/sdk';
import { createReducerRegistryTools } from './reducer-registry.js';
import { runInAgentContext } from '../base-agent.js';

// No blocked set, so routing is observable on reducers the default list blocks.
const openRegistry = new ReducerRegistry({ blockedReducers: new Set() });

function fakeConns() {
  const mk = () => ({
    reducers: new Proxy({} as Record<string, ReturnType<typeof vi.fn>>, {
      get: (t, k: string) => (t[k] ??= vi.fn(async () => {})),
    }),
  });
  return { core: mk(), telemetry: mk(), memory: mk(), multiplayer: mk(), org: mk(), asset: mk() } as any;
}

function callReducer(connections: any, opts: Parameters<typeof createReducerRegistryTools>[1]) {
  return createReducerRegistryTools(connections, opts).find((t) => t.name === 'call_reducer')!;
}

describe('call_reducer routing', () => {
  it("'org:RecordAgentLlmUsageV3' with 'all' runs as the caller, never the agent", async () => {
    const agent = fakeConns();
    const caller = fakeConns();
    const resolve = vi.fn(async () => caller);
    const t = callReducer(agent, {
      registry: openRegistry,
      resolveCallerConnections: resolve,
      callerScopedModules: ['all'],
    });
    await t.invoke({ reducerName: 'org:RecordAgentLlmUsageV3', params: {} });
    expect(resolve).toHaveBeenCalled();
    expect(agent.org.reducers.recordAgentLlmUsageV3).not.toHaveBeenCalled();
    expect(caller.org.reducers.recordAgentLlmUsageV3).toHaveBeenCalled();
  });

  it("an asset reducer with 'all' routes to the caller", async () => {
    const agent = fakeConns();
    const caller = fakeConns();
    const resolve = vi.fn(async () => caller);
    const t = callReducer(agent, {
      registry: openRegistry,
      resolveCallerConnections: resolve,
      callerScopedModules: ['all'],
    });
    await t.invoke({ reducerName: 'BackfillRenditions', params: {} });
    expect(resolve).toHaveBeenCalled();
    expect(agent.asset.reducers.backfillRenditions).not.toHaveBeenCalled();
    expect(caller.asset.reducers.backfillRenditions).toHaveBeenCalled();
  });

  it("'core:DeleteTwin' still hits the confirm gate and executes nothing", async () => {
    const agent = fakeConns();
    const caller = fakeConns();
    const request = vi.fn(async () => 'confirm shown');
    const t = callReducer(agent, {
      registry: new ReducerRegistry(),
      resolveCallerConnections: async () => caller,
      confirmGate: { required: new Set(['DeleteTwin']), request },
    });
    expect(await t.invoke({ reducerName: 'core:DeleteTwin', params: { twinId: '1' } })).toBe('confirm shown');
    expect(request).toHaveBeenCalledOnce();
    expect(agent.core.reducers.deleteTwin).not.toHaveBeenCalled();
    expect(caller.core.reducers.deleteTwin).not.toHaveBeenCalled();
  });

  it('unqualified routing with the default set is unchanged', async () => {
    const agent = fakeConns();
    const caller = fakeConns();
    const resolve = vi.fn(async () => caller);
    const t = callReducer(agent, { registry: openRegistry, resolveCallerConnections: resolve });
    await t.invoke({ reducerName: 'AddTwin', params: {} });
    expect(caller.core.reducers.addTwin).toHaveBeenCalled();
    expect(agent.core.reducers.addTwin).not.toHaveBeenCalled();

    resolve.mockClear();
    await t.invoke({ reducerName: 'RecordAgentLlmUsageV3', params: {} });
    expect(resolve).not.toHaveBeenCalled(); // org is not caller-scoped by default
    expect(agent.org.reducers.recordAgentLlmUsageV3).toHaveBeenCalled();
  });

  it('refuses when the caller has no connection for the module', async () => {
    const agent = fakeConns();
    const { org: _drop, ...caller } = fakeConns();
    const t = callReducer(agent, {
      registry: openRegistry,
      resolveCallerConnections: async () => caller,
      callerScopedModules: ['all'],
    });
    const out = JSON.parse(await t.invoke({ reducerName: 'org:RecordAgentLlmUsageV3', params: {} }));
    expect(out.success).toBe(false);
    expect(out.error).toContain('belongs to the org module');
    expect(agent.org.reducers.recordAgentLlmUsageV3).not.toHaveBeenCalled();
  });

  // The model repeats this text to the user: an out-of-reach module is the agent's
  // limit, so it must not read as the user's missing permission or name one product.
  it('an out-of-reach asset reducer is refused as the agent limit, not the user permission', async () => {
    const { asset: _drop, ...caller } = fakeConns();
    const t = callReducer(fakeConns(), {
      registry: openRegistry,
      resolveCallerConnections: async () => caller,
      callerScopedModules: ['all'],
    });
    const out = JSON.parse(await t.invoke({ reducerName: 'BackfillRenditions', params: {} }));
    expect(out.success).toBe(false);
    expect(out.error).toContain('belongs to the asset module');
    expect(out.error).toContain('not a sign that you lack permission');
    expect(out.error).toContain('Assets page');
    expect(out.error).not.toMatch(/with your permissions|TurboTwin/);
  });
});

// EDIT-HISTORY-UNDO 2e step 1: bulk writers go to Import Studio, not call_reducer.
describe('agent bulk-writer block', () => {
  it('the default registry refuses every bulk writer and dispatches nothing', async () => {
    const agent = fakeConns();
    const t = callReducer(agent, {});
    for (const name of AGENT_BLOCKED_BULK_REDUCERS) {
      const out = JSON.parse(await t.invoke({ reducerName: name, params: {} }));
      expect(out.success, name).toBe(false);
      expect(out.error, name).toMatch(/bulk write/);
    }
    expect(agent.core.reducers.addTwins).not.toHaveBeenCalled();
    expect(agent.core.reducers.importDtdlGraphFromJson).not.toHaveBeenCalled();
  });

  it('a plain ReducerRegistry (the MCP default) does not block them', async () => {
    const agent = fakeConns();
    const t = callReducer(agent, { registry: new ReducerRegistry() });
    const out = JSON.parse(await t.invoke({ reducerName: 'AddTwins', params: { twins: [] } }));
    expect(out.success).toBe(true);
    expect(agent.core.reducers.addTwins).toHaveBeenCalled();
  });
});

// A single-row reducer looped over a list is the same bulk write with the block stepped around.
describe('per-turn write cap', () => {
  const turn = () => ({ sessionId: 1n, presenceId: null });

  it('runs 10 writes in one turn, refuses the 11th with the Import Studio text, and resets next turn', async () => {
    const agent = fakeConns();
    const t = callReducer(agent, { registry: openRegistry });
    const add = (i: number) => t.invoke({ reducerName: 'AddTwin', params: { twinId: `p-${i}` } });
    const outs = await runInAgentContext(turn(), async () => {
      const r: string[] = [];
      for (let i = 1; i <= 11; i++) r.push(await add(i));
      return r;
    });
    expect(agent.core.reducers.addTwin).toHaveBeenCalledTimes(10);
    expect(outs.slice(0, 10).every((o) => JSON.parse(o).success === true)).toBe(true);
    const last = JSON.parse(outs[10]);
    expect(last.success).toBe(false);
    expect(last.error).toMatch(/Import Studio/);
    await runInAgentContext(turn(), () => add(12));
    expect(agent.core.reducers.addTwin).toHaveBeenCalledTimes(11);
  });
});
