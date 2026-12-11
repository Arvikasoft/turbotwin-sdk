/**
 * Unit tests for ServiceRuntime — the container heartbeat + log-shipping loops.
 *
 * These guard the failure that motivated the code: a rejected reducer call must
 * NOT be able to feed itself. Run: `npm test`.
 */
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { ServiceRuntime } from './service/runtime.js';

const silent = { info: () => {}, warn: () => {}, error: () => {} };
const tick = (ms: number) => new Promise((r) => setTimeout(r, ms));

test('ships log deltas to reportServiceLogs', async () => {
  const calls: Array<{ serviceId: number; linesJson: string }> = [];
  const rt = new ServiceRuntime({
    serviceId: 7,
    getReducers: () => ({
      reportServiceLogs: async (a) => {
        calls.push(a);
      },
      serviceHeartbeat: async () => {},
    }),
    getHealth: () => ({ status: 'healthy' }),
    logger: silent,
    logIntervalMs: 10,
  });

  rt.captureLogs();
  console.log('hello from the simulator');
  rt.startLogReporting();
  await tick(50);
  await rt.stop();

  assert.ok(calls.length >= 1, 'a delta was shipped');
  assert.equal(calls[0].serviceId, 7);
  assert.match(calls[0].linesJson, /hello from the simulator/);
});

test('a rejected report disables reporting AND stops capture (no unbounded buffer)', async () => {
  // The org module rejects logs from a foreign identity. That rejection is
  // permanent — retrying forever would manufacture a new error line per cycle,
  // which is the 127GB feedback loop. Disable immediately, and stop capture so
  // the `pending` buffer nothing drains anymore can't grow without bound.
  const rt = new ServiceRuntime({
    serviceId: 7,
    getReducers: () => ({
      reportServiceLogs: async () => {
        throw new Error("Log reporting must come from the service's own identity");
      },
    }),
    getHealth: () => ({}),
    logger: silent,
    logIntervalMs: 10,
  });

  rt.captureLogs();
  const capturingWrite = process.stdout.write;
  console.log('a line to ship');
  rt.startLogReporting();
  await tick(50);

  assert.equal(rt.isLogReportingDisabled(), true, 'gave up after the identity rejection');
  assert.notEqual(process.stdout.write, capturingWrite, 'stdout restored — capture stopped');
  await rt.stop();
});

test('heartbeat sends the health payload immediately', async () => {
  const beats: Array<{ serviceId: number; healthJson: string }> = [];
  const rt = new ServiceRuntime({
    serviceId: 9,
    getReducers: () => ({
      serviceHeartbeat: async (a) => {
        beats.push(a);
      },
    }),
    getHealth: () => ({ status: 'healthy' }),
    logger: silent,
    heartbeatIntervalMs: 60_000,
  });

  rt.startHeartbeat(); // beats once immediately, then on the interval
  await tick(20);
  await rt.stop();

  assert.equal(beats.length, 1);
  assert.equal(beats[0].serviceId, 9);
  assert.deepEqual(JSON.parse(beats[0].healthJson), { status: 'healthy' });
});

test('no serviceId → both loops stay off (service still runs, reports nothing)', async () => {
  let called = false;
  const rt = new ServiceRuntime({
    getReducers: () => {
      called = true;
      return { reportServiceLogs: async () => {}, serviceHeartbeat: async () => {} };
    },
    getHealth: () => ({}),
    logger: silent,
    logIntervalMs: 10,
  });

  rt.start();
  await tick(40);
  await rt.stop();

  assert.equal(called, false, 'never even resolved the reducers');
});

test('ownsProcess: false → heartbeat only: no capture, no shipping of the process buffer, no crash handlers', async () => {
  // A dedicated runtime in the same process captures; the shared one must not
  // ship that buffer (other orgs' lines) nor stop the capture on its stop().
  const owner = new ServiceRuntime({ serviceId: 1, getReducers: () => ({}), getHealth: () => ({}), logger: silent });
  owner.captureLogs();
  const capturingWrite = process.stdout.write;
  const listeners = () => [process.listenerCount('uncaughtException'), process.listenerCount('unhandledRejection')];
  const before = listeners();

  const logs: string[] = [];
  const beats: number[] = [];
  const rt = new ServiceRuntime({
    serviceId: 7,
    ownsProcess: false,
    getReducers: () => ({
      reportServiceLogs: async (a) => {
        logs.push(a.linesJson);
      },
      serviceHeartbeat: async (a) => {
        beats.push(a.serviceId);
      },
    }),
    getHealth: () => ({}),
    logger: silent,
    logIntervalMs: 10,
  });
  rt.captureLogs();
  console.log('a line of another service');
  rt.start();
  await tick(40);
  await rt.stop();

  assert.deepEqual(logs, [], 'shipped nothing, not even the final flush');
  assert.deepEqual(beats, [7], 'the heartbeat still runs');
  assert.deepEqual(listeners(), before, 'no crash handlers');
  assert.equal(process.stdout.write, capturingWrite, "the owner's capture is untouched");
  await owner.stop();
});

// The server had closed the org socket, the client heard nothing for 13 min
// (half-open TCP), and every heartbeat in between waited for a reply that never came.
test('two heartbeats in a row without a reply force one reconnect', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  let reconnects = 0;
  const rt = new ServiceRuntime({
    serviceId: 9,
    getReducers: () => ({ serviceHeartbeat: () => new Promise(() => {}) }),
    getHealth: () => ({}),
    reconnect: () => {
      reconnects++;
    },
    logger: silent,
  });

  rt.startHeartbeat(); // beats at 0 s and 60 s, each with no reply 20 s later
  await vi.advanceTimersByTimeAsync(79_999);
  assert.equal(reconnects, 0, 'one miss is not enough');
  await vi.advanceTimersByTimeAsync(1);
  assert.equal(reconnects, 1);
  await vi.advanceTimersByTimeAsync(80_000);
  assert.equal(reconnects, 1, 'the count starts over after a reconnect');
  await rt.stop();
});

test('a rejected heartbeat is a reply, not a dead socket', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  let reconnects = 0;
  const rt = new ServiceRuntime({
    serviceId: 9,
    getReducers: () => ({
      serviceHeartbeat: async () => {
        throw new Error('Service 9 not found');
      },
    }),
    getHealth: () => ({}),
    reconnect: () => {
      reconnects++;
    },
    logger: silent,
  });

  rt.startHeartbeat();
  await vi.advanceTimersByTimeAsync(5 * 60_000);
  assert.equal(reconnects, 0);
  await rt.stop();
});

// A shutdown then disconnects the manager: a reconnect after it opens a socket nobody closes.
test('a heartbeat still waiting at stop() forces no reconnect', async ({ onTestFinished }) => {
  vi.useFakeTimers();
  onTestFinished(() => {
    vi.useRealTimers();
  });
  let reconnects = 0;
  const rt = new ServiceRuntime({
    serviceId: 9,
    getReducers: () => ({ serviceHeartbeat: () => new Promise(() => {}) }),
    getHealth: () => ({}),
    reconnect: () => {
      reconnects++;
    },
    logger: silent,
  });

  rt.startHeartbeat(); // the 0 s beat misses at 20 s; the 60 s one is still waiting at 70 s
  await vi.advanceTimersByTimeAsync(70_000);
  await rt.stop();
  await vi.advanceTimersByTimeAsync(20_000);
  assert.equal(reconnects, 0);
});
