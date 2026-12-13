/**
 * Org-scoped agents hold no core/telemetry connection of their own; the
 * connection tools must not report that as "disconnected / 0 tables" (the
 * source of the live "telemetry module has 0 loaded tables" give-up).
 */
import { describe, it, expect, vi } from 'vite-plus/test';
import type { StructuredToolInterface } from '@langchain/core/tools';
import { createConnectionTools } from './connection-tools.js';

const table = (rows: unknown[]) => ({ iter: () => rows });
const orgConnections = {
  memory: { db: { my_handoff_bundles: table([{}]) } },
  multiplayer: { db: { presence_state: table([{}]), player_focus: table([]) } },
} as any;
const orgConfig = { stdbUri: 'ws://x', stdbMemoryModule: 'o-agents', stdbMultiplayerModule: 'o-mp' };

const tools = (connections: any, extra: Record<string, unknown> = {}) => {
  const list = createConnectionTools(connections, { moduleConfig: orgConfig, ...extra });
  const by = (n: string) => list.find((t) => t.name === n)! as StructuredToolInterface;
  return {
    status: async () => JSON.parse(await by('get_connection_status').invoke({})),
    flow: async () => JSON.parse(await by('verify_data_flow').invoke({})),
    reconnect: async (moduleName: string) => JSON.parse(await by('trigger_reconnect').invoke({ moduleName })),
  };
};

describe('connection tools, org-scoped', () => {
  it('reports core/telemetry as per-user, outside the summary counts', async () => {
    const s = await tools(orgConnections).status();
    expect(s.modules.core.scope).toBe('per-user');
    expect(s.modules.telemetry.scope).toBe('per-user');
    expect(s.modules.telemetry.tableCount).toBeUndefined();
    expect(s.summary).toMatchObject({ connected: 2, disconnected: 0, allConnected: true });
    expect(s.askerProject).toBeUndefined(); // no resolver passed

    const f = await tools(orgConnections).flow();
    expect(f.modules.core.scope).toBe('per-user');
    expect(f.dataFlowing).toBe(true);
  });

  it("adds askerProject from the user's read connections", async () => {
    const resolveReadConnections = vi.fn(
      async () =>
        ({
          core: { db: { digital_twin: table([{}]) } },
          telemetry: { db: { primitive_telemetry_double: table([]) } },
        }) as any,
    );
    const s = await tools(orgConnections, { resolveReadConnections }).status();
    expect(s.askerProject).toEqual({
      core: { connected: true, tables: 1 },
      telemetry: { connected: true, tables: 1 },
      note: expect.stringContaining('read per tool call'),
    });

    // An empty cache is the norm: the read tools fetch rows per call, so no warning.
    const empty = vi.fn(async () => ({ core: { db: { a: table([]) } } }) as any);
    const f = await tools(orgConnections, { resolveReadConnections: empty }).flow();
    expect(f.askerProject).toMatchObject({ core: { connected: true }, telemetry: { connected: false } });
    expect(f.askerProject.warning).toBeUndefined();

    const none = await tools(orgConnections, { resolveReadConnections: async () => null }).status();
    expect(none.askerProject).toMatch(/^not resolvable/);
  });

  it('trigger_reconnect on core/telemetry does nothing and explains', async () => {
    const manualReconnect = vi.fn();
    const r = await tools(orgConnections, { connectionManager: { manualReconnect, getModuleNames: () => ({}) } }).reconnect(
      'telemetry',
    );
    expect(r.success).toBe(false);
    expect(r.scope).toBe('per-user');
    expect(manualReconnect).not.toHaveBeenCalled();
  });

  it('counts configured project databases that are down, but skips unconfigured ones', async () => {
    const s = JSON.parse(
      await createConnectionTools(orgConnections, {
        moduleConfig: { ...orgConfig, stdbCoreModule: 'o-p-core' },
      })
        .find((t) => t.name === 'get_connection_status')!
        .invoke({}),
    );
    expect(s.modules.core).toMatchObject({ connected: false, tableCount: 0 });
    expect(s.modules.telemetry).toMatchObject({ configured: false });
    expect(s.summary.disconnected).toBe(1);
    expect(s.fullyConnected).toBe(false);
  });

  it('reports a healthy Core-only connection even without a manager', async () => {
    const coreOnly = { core: { db: { digital_twin: table([]) } } };
    const s = await tools(coreOnly, { moduleConfig: { stdbCoreModule: 'o-p-core' } }).status();
    expect(s.summary).toEqual({ connected: 1, disconnected: 0, allConnected: true });
    expect(s.fullyConnected).toBe(true);
    expect(s.modules.memory.configured).toBe(false);
  });

  it('uses the live selection after a project switch', async () => {
    const connectionManager = {
      getModuleNames: () => ({ core: 'o-p-core', telemetry: '', multiplayer: '', memory: '' }),
      getStatus: () => ({ core: { isConnected: true } }),
      isFullyConnected: () => true,
    };
    const s = await tools({}, { connectionManager }).status();
    expect(s.summary).toEqual({ connected: 1, disconnected: 0, allConnected: true });
  });
});
