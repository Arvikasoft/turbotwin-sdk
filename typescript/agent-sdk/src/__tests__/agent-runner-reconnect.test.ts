import { describe, test, expect } from 'vite-plus/test';
import { AgentRunner } from '../agent-runner.js';

/**
 * Regression test: reconnect restarts must not interleave.
 *
 * A code=1006 blip drops every module socket at once. ConnectionManager schedules an
 * independent reconnect per module, so the runner's onReconnect fires N times in a
 * couple of seconds. It used to restart ALL agents on EVERY module reconnect, so N
 * `stop()`→`start()` sequences interleaved on the same agent instance — and an agent
 * whose `running` guard flips after an `await` (common when start() spawns a
 * data-MCP subprocess first)
 * let two overlapping `start()`s through: duplicate subprocesses, duplicate Spacetime
 * handlers, every message answered twice.
 */

/** An agent that flips its `running` guard only AFTER an await — the vulnerable shape. */
function makeLateGuardAgent() {
  const calls = { starts: 0, stops: 0, maxConcurrentStarts: 0 };
  let running = false;
  let startsInFlight = 0;

  return {
    calls,
    agent: {
      getStatus: () => ({ name: 'late-guard-agent' }),
      waitIdle: async () => true,
      async start() {
        startsInFlight++;
        calls.maxConcurrentStarts = Math.max(calls.maxConcurrentStarts, startsInFlight);
        try {
          if (running) return; // guard checked before the await...
          await new Promise((r) => setTimeout(r, 20)); // ...e.g. await startDataMcp()
          running = true; // ...and only set after. Two callers can both get here.
          calls.starts++;
        } finally {
          startsInFlight--;
        }
      },
      async stop() {
        await new Promise((r) => setTimeout(r, 5));
        running = false;
        calls.stops++;
      },
    },
  };
}

/** Drive the private reconnect scheduler without standing up sockets/health servers. */
function makeRunner(agent: unknown) {
  const runner = new AgentRunner({
    stdbUri: 'ws://localhost:3000',
    stdbToken: 'test',
    serviceName: 'test-agent',
    modules: { core: 'c', telemetry: 't', org: 'o', multiplayer: 'm' },
  } as never);

  const internals = runner as unknown as {
    agents: unknown[];
    scheduleAgentRestart(moduleName: string): void;
    restartQueue: Promise<void>;
  };
  internals.agents = [agent];
  return internals;
}

describe('AgentRunner reconnect restart is single-flight', () => {
  test('a 6-module reconnect storm triggers ONE restart, with no overlapping start()', async () => {
    const { calls, agent } = makeLateGuardAgent();
    const runner = makeRunner(agent);

    // All six sockets come back within the collection window, as they do on a 1006 blip.
    for (const m of ['core', 'telemetry', 'org', 'multiplayer', 'memory', 'assets']) {
      runner.scheduleAgentRestart(m);
    }

    await new Promise((r) => setTimeout(r, 1_200)); // past RECONNECT_RESTART_WINDOW_MS
    await runner.restartQueue;

    // The bug: 6 restarts, and overlapping start()s slipping past the late guard.
    expect(calls.maxConcurrentStarts).toBe(1);
    expect(calls.starts).toBe(1);
    expect(calls.stops).toBe(1);
  });

  test('a reconnect arriving after the window restarts again, but still serially', async () => {
    const { calls, agent } = makeLateGuardAgent();
    const runner = makeRunner(agent);

    runner.scheduleAgentRestart('core');
    await new Promise((r) => setTimeout(r, 1_200));
    runner.scheduleAgentRestart('multiplayer'); // a later, separate blip
    await new Promise((r) => setTimeout(r, 1_200));
    await runner.restartQueue;

    expect(calls.starts).toBe(2);
    expect(calls.maxConcurrentStarts).toBe(1); // never overlapped
  });
});

// A failed attempt leaves the backoff retrying; a reset to 1 s every two missed
// heartbeats would keep the whole fleet at the websocket-token endpoint.
test('missed heartbeats replace the org connection only while the manager thinks it is up', () => {
  const runner = new AgentRunner({ stdbUri: 'ws://localhost:3000', stdbToken: 'test', serviceName: 'test-agent' } as never);
  let up = false;
  const reconnects: string[] = [];
  const internals = runner as unknown as { _connectionManager: unknown; runtime: { opts: { reconnect(): unknown } } };
  internals._connectionManager = {
    isModuleConnected: (m: string) => m === 'org' && up,
    manualReconnect: async (m: string) => reconnects.push(m),
  };
  internals.runtime.opts.reconnect();
  up = true;
  internals.runtime.opts.reconnect();
  expect(reconnects).toEqual(['org']);
});

/**
 * A multiplayer reconnect restarts the agent. Done in the middle of a chat turn, that
 * would lose the answer, so the restart pass waits for the turn to settle, up to a cap.
 */
function makeTurnAgent() {
  const events: string[] = [];
  let turn: Promise<void> | null = null;
  const agent = {
    events,
    getStatus: () => ({ name: 'turn-agent' }),
    /** Start a chat turn that settles after `ms`. */
    beginTurn(ms: number) {
      events.push('turn-start');
      turn = new Promise<void>((r) => setTimeout(r, ms)).then(() => {
        events.push('turn-end');
      });
      return turn;
    },
    async waitIdle(ms: number) {
      if (!turn) return true;
      let timer: NodeJS.Timeout | undefined;
      const cap = new Promise<false>((r) => {
        timer = setTimeout(() => r(false), ms);
      });
      try {
        return await Promise.race([turn.then(() => true as const), cap]);
      } finally {
        clearTimeout(timer);
      }
    },
    async start() {
      events.push('start');
    },
    async stop() {
      events.push('stop');
    },
  };
  return agent;
}

describe('AgentRunner reconnect restart waits for the current turn', () => {
  test('stop() does not run before an in-flight turn settles', async () => {
    const agent = makeTurnAgent();
    const runner = makeRunner(agent);
    void agent.beginTurn(1_600); // still running when the 1 s window ends
    runner.scheduleAgentRestart('multiplayer');
    await new Promise((r) => setTimeout(r, 1_200));
    await runner.restartQueue;
    expect(agent.events).toEqual(['turn-start', 'turn-end', 'stop', 'start']);
  });

  test('a hung turn does not block the restart past the cap', async () => {
    const agent = makeTurnAgent();
    const runner = makeRunner(agent);
    (runner as unknown as { restartIdleWaitMs: number }).restartIdleWaitMs = 300;
    void agent.beginTurn(5_000); // outlives the cap
    runner.scheduleAgentRestart('multiplayer');
    await new Promise((r) => setTimeout(r, 1_200));
    await runner.restartQueue;
    expect(agent.events).toEqual(['turn-start', 'stop', 'start']);
  });

  test('a turn that triggers the reconnect itself does not deadlock the restart', async () => {
    const agent = makeTurnAgent();
    const runner = makeRunner(agent);
    // The tool call inside the turn schedules the restart and returns at once; the turn
    // goes on and writes its answer.
    const turn = agent.beginTurn(1_500);
    runner.scheduleAgentRestart('multiplayer');
    await turn;
    await runner.restartQueue;
    expect(agent.events).toEqual(['turn-start', 'turn-end', 'stop', 'start']);
  });
});
