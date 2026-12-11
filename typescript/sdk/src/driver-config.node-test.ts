/**
 * Unit tests for watchDriverConfig — the driver config-watch loop.
 *
 * These guard the four things that are wrong in every hand-rolled version:
 * a burst of row events must coalesce into ONE rebuild, row churn without an
 * epoch bump must not rebuild at all, a bump arriving mid-rebuild must run
 * exactly once afterwards, and stop() must actually detach the handlers.
 * Run: `npm test`.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { watchDriverConfig, type ConfigTableLike } from './service/driver-config.js';

const silent = { info: () => {}, warn: () => {}, error: () => {} };
const tick = (ms: number) => new Promise((r) => setTimeout(r, ms));

/** Minimal stand-in for a generated table handle. */
function fakeTable() {
  const inserts = new Set<() => void>();
  const deletes = new Set<() => void>();
  const table: ConfigTableLike & { fire(): void; inserts: Set<() => void>; deletes: Set<() => void> } = {
    onInsert: (cb) => {
      inserts.add(cb as () => void);
    },
    removeOnInsert: (cb) => {
      inserts.delete(cb as () => void);
    },
    onDelete: (cb) => {
      deletes.add(cb as () => void);
    },
    removeOnDelete: (cb) => {
      deletes.delete(cb as () => void);
    },
    fire: () => {
      for (const h of new Set([...inserts, ...deletes])) h();
    },
    inserts,
    deletes,
  };
  return table;
}

test('a burst of row events coalesces into one rebuild', async () => {
  const table = fakeTable();
  let epoch = 1;
  const rebuilds: number[] = [];

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => epoch,
    onRebuild: (e) => {
      rebuilds.push(e);
    },
    debounceMs: 20,
    fireImmediately: false,
    logger: silent,
  });

  epoch = 2;
  // A structural edit = delete+insert per unit. Ten events, one rebuild.
  for (let i = 0; i < 10; i++) table.fire();
  await tick(60);

  assert.deepEqual(rebuilds, [2], 'exactly one rebuild for the whole burst');
  stop();
});

test('row churn without an epoch bump does not rebuild', async () => {
  const table = fakeTable();
  const rebuilds: number[] = [];

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => 5,
    onRebuild: (e) => {
      rebuilds.push(e);
    },
    debounceMs: 10,
    logger: silent,
  });

  await tick(30);
  assert.deepEqual(rebuilds, [5], 'built once at start');

  // Live telemetry/tuning writes touch rows constantly. None of them are a
  // structural change, so none of them may tear the world down.
  for (let i = 0; i < 5; i++) table.fire();
  await tick(30);

  assert.deepEqual(rebuilds, [5], 'still just the initial build');
  stop();
});

test('an epoch bump during an in-flight rebuild runs exactly once afterwards', async () => {
  const table = fakeTable();
  let epoch = 1;
  const started: number[] = [];
  let inFlight = 0;

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => epoch,
    onRebuild: async (e) => {
      started.push(e);
      inFlight++;
      assert.equal(inFlight, 1, 'rebuilds never overlap');
      await tick(40);
      inFlight--;
    },
    debounceMs: 5,
    logger: silent,
  });

  await tick(15); // initial rebuild for epoch 1 is now running
  epoch = 2;
  table.fire();
  await tick(15);
  epoch = 3; // a second bump while still rebuilding
  table.fire();
  await tick(150);

  // Both bumps happened mid-flight; the replay re-reads the NEWEST epoch, so 2
  // is superseded rather than rebuilt for its own sake.
  assert.deepEqual(started, [1, 3], 'built 1, then once more at the latest epoch');
  stop();
});

test('a throwing onRebuild does not kill the watcher', async () => {
  const table = fakeTable();
  let epoch = 1;
  const seen: number[] = [];

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => epoch,
    onRebuild: (e) => {
      seen.push(e);
      if (e === 1) throw new Error('bad config');
    },
    debounceMs: 5,
    logger: silent,
  });

  await tick(20);
  epoch = 2;
  table.fire();
  await tick(30);

  // Server-side config exists so a bad config can be FIXED by editing it — which
  // only works if the driver is still alive to see the next epoch.
  assert.deepEqual(seen, [1, 2], 'survived the throw and rebuilt on the next bump');
  stop();
});

test('undefined epoch waits, then builds on the first readable value', async () => {
  const table = fakeTable();
  let epoch: number | undefined;
  const rebuilds: number[] = [];

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => epoch,
    onRebuild: (e) => {
      rebuilds.push(e);
    },
    debounceMs: 5,
    logger: silent,
  });

  await tick(20);
  assert.deepEqual(rebuilds, [], 'nothing to build from yet');

  epoch = 9; // config row finally arrives
  table.fire();
  await tick(30);

  assert.deepEqual(rebuilds, [9]);
  stop();
});

test('stop() detaches every handler and is idempotent', async () => {
  const table = fakeTable();
  let epoch = 1;
  const rebuilds: number[] = [];

  const stop = watchDriverConfig({
    tables: [table],
    epoch: () => epoch,
    onRebuild: (e) => {
      rebuilds.push(e);
    },
    debounceMs: 5,
    fireImmediately: false,
    logger: silent,
  });

  assert.equal(table.inserts.size, 1, 'onInsert registered');
  assert.equal(table.deletes.size, 1, 'onDelete registered');
  stop();
  // Handlers removed — a leak here is invisible for days.
  assert.equal(table.inserts.size, 0, 'onInsert handler removed');
  assert.equal(table.deletes.size, 0, 'onDelete handler removed');
  stop(); // must not throw

  epoch = 2;
  table.fire();
  await tick(20);
  assert.deepEqual(rebuilds, [], 'no rebuild after stop');
});
