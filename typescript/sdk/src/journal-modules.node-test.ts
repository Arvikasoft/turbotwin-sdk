/**
 * Several modules keep an edit journal (core, telemetry, simulator, connector). Pins the merge and
 * its order, the routing of an undo to the module that wrote the row, the
 * refusal of a module without a journal, and telemetry's refusals.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { Timestamp } from 'spacetimedb';
import { editRowId, isUndoableKind, mergeJournals, NO_HISTORY_YET, undoBlocker, undoJournalEdit, undoRowRefusal } from './undo';
import { listEdits, undoEdit, type TwinCoreConnectionLike } from './tool-handlers/twin';

const row = (editId: bigint, atMicros: bigint, extra: object = {}) => ({
  editId,
  at: new Timestamp(atMicros),
  kind: { tag: 'StreamChanged' },
  targetKind: 'stream',
  targetIds: ['stream:Double:1'],
  summary: `edit ${editId}`,
  actorLabel: 'aa',
  undoneBy: undefined,
  ...extra,
});

test('mergeJournals orders every module newest first by time and tags each row', () => {
  const merged = mergeJournals({
    core: [row(1n, 10n), row(2n, 30n)],
    telemetry: [row(1n, 20n), row(2n, 40n)],
  });
  assert.deepEqual(
    merged.map((e) => editRowId(e)),
    ['telemetry:2', 'core:2', 'telemetry:1', 'core:1'],
  );
  // Rows of one transaction share `at`: the higher edit id is newer.
  assert.deepEqual(
    mergeJournals({ core: [row(4n, 5n), row(5n, 5n)] }).map((e) => e.editId),
    [5n, 4n],
  );
  assert.deepEqual(mergeJournals({ core: [row(1n, 1n)], telemetry: undefined }).length, 1);
});

test('a telemetry row goes to telemetry undo_edit, a core row never does', async () => {
  const calls: unknown[] = [];
  const telemetry = { procedures: { undoEdit: async (a: unknown) => (calls.push(a), 3n) } };
  await undoJournalEdit(telemetry, row(7n, 1n) as never, 'telemetry');
  assert.deepEqual(calls, [{ editId: 7n }]);
  // The same connection asked for a core undo has no core reducer.
  await assert.rejects(undoJournalEdit(telemetry as never, row(7n, 1n) as never), { message: NO_HISTORY_YET });
});

test('a module without a journal refuses: no procedure in the bindings, or none on the server', async () => {
  await assert.rejects(undoJournalEdit({} as never, row(1n, 1n) as never, 'telemetry'), { message: NO_HISTORY_YET });
  const old = { procedures: { undoEdit: () => Promise.reject('no such procedure `undo_edit`') } };
  await assert.rejects(undoJournalEdit(old, row(1n, 1n) as never, 'telemetry'), { message: NO_HISTORY_YET });
});

test('telemetry refusals mirror its undo_refusal; its other rows are undoable', () => {
  const r = (targetKind: string) => undoRowRefusal({ ...row(1n, 1n), kind: { tag: 'IntegrationChanged' }, targetKind } as never);
  assert.match(r('rest_credential') ?? '', /set the credentials again/);
  assert.match(r('rest_api_spec') ?? '', /regenerates its endpoints/);
  assert.equal(r('rest_endpoint'), null);
});

test('undoBlocker reads one module: a later edit of the same target blocks, by id within that module', () => {
  const rows = [row(1n, 1n), row(2n, 2n)] as never[];
  assert.equal((undoBlocker(rows, rows[0]) as { editId: bigint } | null)?.editId, 2n);
});

function teleConn(rows: object[] | null, calls: unknown[] = []): TwinCoreConnectionLike {
  return {
    db: {
      digital_twin: { iter: () => [], twinId: { find: () => undefined } },
      twin_property: { iter: () => [] },
      dtdl_interface: { dtmi: { find: () => undefined } },
      ...(rows ? { edit_journal: { iter: () => rows } } : {}),
    },
    reducers: { updateTwinPropertiesFromJson: async () => {} },
    procedures: { undoEdit: async (a: unknown) => (calls.push(a), 9n) },
  } as unknown as TwinCoreConnectionLike;
}

test('list_edits and undo_edit with module telemetry read and undo the telemetry journal', async () => {
  const calls: unknown[] = [];
  const conn = teleConn([row(1n, 1n), row(2n, 2n)], calls);
  const out = JSON.parse(await listEdits(conn, { module: 'telemetry' }));
  assert.deepEqual(
    out.edits.map((e: { editId: string }) => e.editId),
    ['2', '1'],
  );
  assert.match(await undoEdit(conn, { editId: '2', module: 'telemetry' }), /Undone edit #2/);
  assert.deepEqual(calls, [{ editId: 2n }]);
  assert.match(await listEdits(conn, { module: 'telemetry', from: '2026-01-01T00:00:00Z' }), /core journal only/);
});

test('list_edits and undo_edit refuse a telemetry module without the journal table', async () => {
  assert.equal(await listEdits(teleConn(null), { module: 'telemetry' }), NO_HISTORY_YET);
  assert.equal(await undoEdit(teleConn(null), { editId: '1', module: 'telemetry' }), NO_HISTORY_YET);
});

test('a simulator row goes to the simulator undo_edit, and its kinds are undoable', async () => {
  const calls: unknown[] = [];
  const simulator = { procedures: { undoEdit: async (a: unknown) => (calls.push(a), 4n) } };
  await undoJournalEdit(simulator, row(3n, 1n, { kind: { tag: 'SimUnitChanged' } }) as never, 'simulator');
  assert.deepEqual(calls, [{ editId: 3n }]);
  await assert.rejects(undoJournalEdit({} as never, row(1n, 1n) as never, 'simulator'), { message: NO_HISTORY_YET });
  for (const tag of ['SimConfigChanged', 'SimUnitChanged', 'SimTuningChanged']) assert.ok(isUndoableKind(tag), tag);
  assert.deepEqual(
    mergeJournals({ core: [row(1n, 10n)], telemetry: [row(1n, 20n)], simulator: [row(1n, 30n)] }).map((e) => editRowId(e)),
    ['simulator:1', 'telemetry:1', 'core:1'],
  );
});

test('list_edits and undo_edit with module simulator read and undo the simulator journal', async () => {
  const calls: unknown[] = [];
  const conn = teleConn([row(1n, 1n)], calls);
  assert.match(await undoEdit(conn, { editId: '1', module: 'simulator' }), /Undone edit #1/);
  assert.deepEqual(calls, [{ editId: 1n }]);
  assert.match(await listEdits(conn, { module: 'simulator', from: '2026-01-01T00:00:00Z' }), /simulator module keeps/);
  assert.equal(await listEdits(teleConn(null), { module: 'simulator' }), NO_HISTORY_YET);
});

test('a grouped telemetry or simulator row goes to that module undo_edit_group, never undo_edit', async () => {
  for (const module of ['telemetry', 'simulator', 'connector'] as const) {
    const calls: unknown[] = [];
    const conn = {
      procedures: {
        undoEdit: async (a: unknown) => (calls.push(['one', a]), 1n),
        undoEditGroup: async (a: unknown) => (calls.push(['group', a]), 'g:9'),
      },
    };
    await undoJournalEdit(conn, row(5n, 1n, { editGroup: 'g:4' }) as never, module);
    assert.deepEqual(calls, [['group', { groupId: 'g:4' }]]);
    // Bindings from before the module grouped rows cannot undo a group.
    const old = { procedures: { undoEdit: conn.procedures.undoEdit } };
    await assert.rejects(undoJournalEdit(old, row(5n, 1n, { editGroup: 'g:4' }) as never, module), { message: NO_HISTORY_YET });
  }
});

test('a connector row goes to the connector undo_edit, a config row is undoable and a credential row is refused', async () => {
  const calls: unknown[] = [];
  const conn = teleConn([row(1n, 1n, { kind: { tag: 'ConnectorChanged' }, targetKind: 'connector_config' })], calls);
  assert.match(await undoEdit(conn, { editId: '1', module: 'connector' }), /Undone edit #1/);
  assert.deepEqual(calls, [{ editId: 1n }]);
  assert.equal(await listEdits(teleConn(null), { module: 'connector' }), NO_HISTORY_YET);
  assert.ok(isUndoableKind('ConnectorChanged'));
  const config = { kind: { tag: 'ConnectorChanged' }, targetKind: 'connector_config', targetIds: ['connector_config:1'] };
  assert.equal(undoRowRefusal(config as never), null);
  assert.match(undoRowRefusal({ ...config, targetKind: 'connector_secret' } as never) ?? '', /cannot be undone on its own/);
  assert.deepEqual(
    mergeJournals({ core: [row(1n, 10n)], connector: [row(1n, 40n)] }).map((e) => editRowId(e)),
    ['connector:1', 'core:1'],
  );
});
