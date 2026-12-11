/**
 * rig tool-handlers: model_dof_link list/set/clear against a stub
 * connection — defaults, deploy-skew degradation, error surfacing.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { listModelDofLinks, setModelDofLink, clearModelDofLink, type RigCoreConnectionLike } from './tool-handlers/rig.js';

function stubConn(rows?: unknown[]) {
  const calls: Record<string, unknown[]> = { set: [], clear: [] };
  const conn: RigCoreConnectionLike = {
    db: rows ? { model_dof_link: { iter: () => rows as never } } : {},
    reducers: {
      setModelDofLink: async (a) => {
        calls.set.push(a);
      },
      clearModelDofLink: async (a) => {
        calls.clear.push(a);
      },
    },
  };
  return { conn, calls };
}

test('list degrades honestly when the core module predates the table', async () => {
  const { conn } = stubConn(undefined);
  const out = await listModelDofLinks(conn, {});
  assert.match(out, /predates/);
});

test('list filters by dtmi and JSON-serializes bigint linkIds', async () => {
  const row = {
    linkId: 1n,
    dtmi: 'dtmi:test:Truck;1',
    dofName: 'wheel_spin',
    sourceKind: 'telemetry',
    sourceName: 'speed_kmh',
    constantValue: 0,
    kind: 'velocity',
    inMin: 0,
    inMax: 30,
    outMin: 0,
    outMax: 2.65,
    transitionSeconds: 0,
    idleTimeoutSeconds: 5,
  };
  const { conn } = stubConn([row, { ...row, dtmi: 'dtmi:test:Other;1' }]);
  const out = await listModelDofLinks(conn, { dtmi: 'dtmi:test:Truck;1' });
  const parsed = JSON.parse(out) as Array<{ dtmi: string }>;
  assert.equal(parsed.length, 1);
  assert.equal(parsed[0].dtmi, 'dtmi:test:Truck;1');
  const none = await listModelDofLinks(conn, { dtmi: 'dtmi:test:Missing;1' });
  assert.match(none, /No model-level rig bindings/);
});

test('set fills defaults and passes them to the reducer', async () => {
  const { conn, calls } = stubConn([]);
  const out = await setModelDofLink(conn, {
    dtmi: 'dtmi:test:Truck;1',
    dofName: 'wheel_spin',
    kind: 'velocity',
    sourceKind: 'telemetry',
    sourceName: 'speed_kmh',
    inMax: 30,
    outMax: 2.65,
    idleTimeoutSeconds: 5,
  });
  assert.match(out, /Bound DoF "wheel_spin"/);
  assert.deepEqual(calls.set[0], {
    dtmi: 'dtmi:test:Truck;1',
    dofName: 'wheel_spin',
    kind: 'velocity',
    sourceKind: 'telemetry',
    sourceName: 'speed_kmh',
    constantValue: 0,
    inMin: 0,
    inMax: 30,
    outMin: 0,
    outMax: 2.65,
    transitionSeconds: 0,
    idleTimeoutSeconds: 5,
  });
});

test('set surfaces the reducer error string instead of throwing', async () => {
  const { conn } = stubConn([]);
  conn.reducers.setModelDofLink = async () => {
    throw new Error('in_min must differ from in_max');
  };
  const out = await setModelDofLink(conn, {
    dtmi: 'd',
    dofName: 'x',
    kind: 'position',
    sourceKind: 'telemetry',
    sourceName: 't',
  });
  assert.match(out, /Failed to set model rig binding: in_min must differ/);
});

test('clear calls the reducer with dtmi + dofName', async () => {
  const { conn, calls } = stubConn([]);
  const out = await clearModelDofLink(conn, { dtmi: 'd', dofName: 'wheel_spin' });
  assert.match(out, /Cleared model-level binding/);
  assert.deepEqual(calls.clear[0], { dtmi: 'd', dofName: 'wheel_spin' });
});
