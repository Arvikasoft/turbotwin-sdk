import { describe, test, expect, vi, beforeEach, afterEach } from 'vite-plus/test';

vi.mock('../multiplayer.js', async (importOriginal) => ({
  ...(await importOriginal<typeof import('../multiplayer.js')>()),
  leaveMultiplayer: vi.fn(),
  stopHeartbeat: vi.fn(),
  joinMultiplayer: vi.fn(async () => 7n),
  getOnlinePlayers: vi.fn(() => []),
}));

// start() builds its own ConnectionManager; this one hands out the fake
// connections and keeps the reconnect handler for the test to fire.
const cm = vi.hoisted(() => ({
  connections: null as unknown,
  onReconnect: null as null | ((moduleName: string) => Promise<void>),
}));
vi.mock('@turbotwin/sdk', async (importOriginal) => ({
  ...(await importOriginal<typeof import('@turbotwin/sdk')>()),
  ConnectionManager: class {
    onReconnect(h: (moduleName: string) => Promise<void>) {
      cm.onReconnect = h;
    }
    registerExternalModule() {}
    async connect() {
      return cm.connections;
    }
    disconnect() {}
    // No module_deployment in the cache: start() opens the configured telemetry.
    isTableCached() {
      return false;
    }
    async switchModules() {}
  },
}));
vi.mock('../health-server.js', () => ({
  HealthServer: class {
    start() {}
    async stop() {}
  },
}));

import { AgentRunner } from '../agent-runner.js';
import { joinMultiplayer, leaveMultiplayer } from '../multiplayer.js';

/**
 * Regression: replies were lost when an agent was redeployed.
 *
 * A replacement reuses the service identity, so it shares the old instance's
 * presence row. The new instance looked only for OTHER presence ids, so it never
 * waited and both answered for a while. The old one, on SIGTERM, cut its turns
 * off after 3 s and called leave_session on the shared row, which marked the new
 * instance offline too.
 */

type FakeId = { hex: string; isEqual(o: FakeId): boolean; toHexString(): string };
const id = (hex: string): FakeId => ({ hex, isEqual: (o) => o?.hex === hex, toHexString: () => hex });

const ME = id('service-identity');
const NAME = 'Test Agent';

function makeRunner() {
  const runner = new AgentRunner({
    stdbUri: 'ws://localhost:3000',
    stdbToken: 'test',
    serviceName: NAME,
    modules: { core: 'c', telemetry: 't', org: 'o', multiplayer: 'm' },
  } as never);
  return runner as unknown as {
    register: AgentRunner['register'];
    config: { projectId?: string };
    start(): Promise<void>;
    connections: unknown;
    agents: unknown[];
    runtime: Record<string, () => unknown>;
    _connectionManager: unknown;
    waitForSingleInstance(): Promise<void>;
    stop(): Promise<void>;
  };
}

/** Our presence row as the predecessor left it, with the sockets in `clients`. */
function withPresence(runner: ReturnType<typeof makeRunner>, clients: Array<{ presenceId: bigint; connectionId: FakeId }>) {
  runner.connections = fakeConnections(clients);
}

function fakeConnections(clients: Array<{ presenceId: bigint; connectionId: FakeId }>) {
  const handlers = { onInsert: () => {}, onUpdate: () => {}, removeOnInsert: () => {}, removeOnUpdate: () => {} };
  return {
    multiplayer: {
      identity: ME,
      connectionId: id('new-socket'),
      db: {
        presence_state: {
          ...handlers,
          iter: () => [
            { presenceId: 7n, userIdentity: ME, displayName: NAME, isConnected: true, actorType: { tag: 'Agent' } },
          ],
        },
        presence_client: { ...handlers, iter: () => clients },
      },
    },
  };
}

describe('the new instance waits for its predecessor', () => {
  beforeEach(() => {
    vi.useFakeTimers();
  });
  afterEach(() => {
    vi.useRealTimers();
  });

  /** Resolves `wait` as far as `ms` of fake time lets it; true once it ended. */
  async function settledAfter(wait: Promise<void>, ms: number): Promise<boolean> {
    let done = false;
    void wait.then(() => (done = true));
    await vi.advanceTimersByTimeAsync(ms);
    return done;
  }

  test('keeps waiting while our presence row has another socket open, and goes on within one poll after it closes', async () => {
    const runner = makeRunner();
    const clients = [{ presenceId: 7n, connectionId: id('old-socket') }];
    withPresence(runner, clients);

    const wait = runner.waitForSingleInstance();
    expect(await settledAfter(wait, 60_000)).toBe(false);

    clients.length = 0; // the old instance finished its drain and closed its socket
    expect(await settledAfter(wait, 2_000)).toBe(true);
  });

  test('does not wait for our own socket', async () => {
    const runner = makeRunner();
    withPresence(runner, [{ presenceId: 7n, connectionId: id('new-socket') }]);
    expect(await settledAfter(runner.waitForSingleInstance(), 0)).toBe(true);
  });

  // presence_client rows are deleted by client_disconnected, or by the stale sweep
  // when that never ran (a server restart). Should neither happen, the row stays.
  test('a client row that never goes away ends the wait at the 150 s cap', async () => {
    const runner = makeRunner();
    withPresence(runner, [{ presenceId: 7n, connectionId: id('stale-socket') }]);

    const wait = runner.waitForSingleInstance();
    expect(await settledAfter(wait, 148_000)).toBe(false);
    expect(await settledAfter(wait, 2_000)).toBe(true);
  });
});

describe('a multiplayer reconnect while we wait for the predecessor', () => {
  beforeEach(() => {
    vi.useFakeTimers();
  });
  afterEach(() => {
    vi.useRealTimers();
    process.removeAllListeners('SIGTERM');
    process.removeAllListeners('SIGINT');
  });

  test('neither joins nor starts the agents before the old socket closes', async () => {
    const clients = [{ presenceId: 7n, connectionId: id('old-socket') }];
    cm.connections = fakeConnections(clients);
    const runner = makeRunner();
    runner.config.projectId = 'p';
    const noop = () => {};
    runner.runtime = { captureLogs: noop, startLogReporting: noop, startHeartbeat: noop, installCrashHandlers: noop };
    const agent = {
      startEarly: vi.fn(async () => {}),
      start: vi.fn(async () => {}),
      stop: vi.fn(async () => {}),
      getStatus: () => ({ name: 'a' }),
      useTelemetryValuesOnDemand: vi.fn(),
    };
    runner.register(() => agent as never);

    const started = runner.start();
    await vi.advanceTimersByTimeAsync(4_000); // waiting: the old socket is open
    await cm.onReconnect!('multiplayer'); // a 1006 blip
    await vi.advanceTimersByTimeAsync(4_000); // past the restart window

    expect(joinMultiplayer).not.toHaveBeenCalled();
    expect(agent.start).not.toHaveBeenCalled();

    clients.length = 0; // the old instance closed its socket
    await vi.advanceTimersByTimeAsync(2_000);
    await started;

    expect(joinMultiplayer).toHaveBeenCalledTimes(1);
    expect(agent.start).toHaveBeenCalledTimes(1);
  });
});

describe('AgentRunner.stop', () => {
  test('drains the agents before teardown, and never calls leave_session on the shared row', async () => {
    const runner = makeRunner();
    const order: string[] = [];
    runner.connections = { multiplayer: {} };
    runner.agents = [
      {
        getStatus: () => ({ name: 'a' }),
        drain: async (ms: number) => {
          expect(ms).toBe(120_000);
          await new Promise((r) => setTimeout(r, 20));
          order.push('drain');
        },
        stop: async () => {
          order.push('agent.stop');
        },
      },
    ];
    runner.runtime = {
      stop: async () => {
        order.push('runtime.stop');
      },
    };
    runner._connectionManager = { disconnect: () => order.push('disconnect') };

    await runner.stop();

    expect(order).toEqual(['drain', 'runtime.stop', 'agent.stop', 'disconnect']);
    expect(leaveMultiplayer).not.toHaveBeenCalled();
  });
});

describe('a refused heartbeat during the drain', () => {
  test('does not register the socket again once stop() has begun', async () => {
    const runner = makeRunner();
    runner.connections = fakeConnections([]);
    runner.config.projectId = 'p';
    vi.mocked(joinMultiplayer).mockClear();
    await (runner as unknown as { joinMultiplayerSession(): Promise<bigint | null> }).joinMultiplayerSession();
    const canReregister = vi.mocked(joinMultiplayer).mock.calls[0][1].canReregister!;
    expect(canReregister()).toBe(true);

    // The heartbeat keeps running through the drain. A re-register there would be a new
    // socket on the shared presence, and the replacement would yield to it.
    let duringDrain: boolean | undefined;
    runner.agents = [
      { getStatus: () => ({ name: 'a' }), drain: async () => void (duringDrain = canReregister()), stop: async () => {} },
    ];
    runner.runtime = { stop: async () => {} };
    runner._connectionManager = { disconnect: () => {} };
    await runner.stop();
    expect(duringDrain).toBe(false);
  });
});
