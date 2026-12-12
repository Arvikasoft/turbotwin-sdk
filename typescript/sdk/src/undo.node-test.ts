/**
 * undoJournalEdit is a thin two-call chain:
 * the core module's `undo_before_state` procedure reads the pre-edit state
 * server-side, and its returned payload goes verbatim to the `undo_edit`
 * reducer, except the `TwinRestore` marker, which goes to `undo_twin_deletion`. These tests pin that chain (id coercion, payload passthrough,
 * error propagation) — the before-state logic itself lives in the core
 * module, server-side.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  undoJournalEdit,
  isUndoableKind,
  undoRowRefusal,
  undoBlocker,
  undoGroupRefusal,
  type UndoCapableConnection,
} from './undo';
import { undoEdit } from './tool-handlers/twin';

const PAYLOAD = { tag: 'Location', value: { latitude: 1, longitude: 2, elevation: 3 } };

function stubConn(calls: Array<[string, unknown]>): UndoCapableConnection {
  return {
    procedures: {
      async undoBeforeState(args) {
        calls.push(['undoBeforeState', args]);
        return PAYLOAD as never;
      },
      async undoTwinDeletion(args) {
        calls.push(['undoTwinDeletion', args]);
        return 9n;
      },
      async undoEditGroup(args) {
        calls.push(['undoEditGroup', args]);
        return 'g:12';
      },
    },
    reducers: {
      async undoEdit(args) {
        calls.push(['undoEdit', args]);
      },
    },
  };
}

test('procedure result is passed verbatim to undo_edit, with a bigint edit id', async () => {
  const calls: Array<[string, unknown]> = [];
  // Journal rows have shipped editId as bigint AND as number-ish — both coerce.
  await undoJournalEdit(stubConn(calls), { editId: 7 } as never);
  assert.deepEqual(calls, [
    ['undoBeforeState', { editId: 7n }],
    ['undoEdit', { editId: 7n, before: PAYLOAD }],
  ]);
});

test('procedure failure rejects with the server message and never calls the reducer', async () => {
  const calls: Array<[string, unknown]> = [];
  const conn = stubConn(calls);
  conn.procedures.undoBeforeState = async () => {
    throw new Error('Temporal history is not available on this project');
  };
  await assert.rejects(() => undoJournalEdit(conn, { editId: 7n } as never), /Temporal history is not available/);
  assert.deepEqual(calls, []);
});

test('a TwinRestore marker restores the twin through undo_twin_deletion, never undo_edit', async () => {
  const calls: Array<[string, unknown]> = [];
  const conn = stubConn(calls);
  conn.procedures.undoBeforeState = async () => ({ tag: 'TwinRestore' }) as never;
  await undoJournalEdit(conn, { editId: 7n } as never);
  assert.deepEqual(calls, [['undoTwinDeletion', { editId: 7n }]]);
});

test('a restore refusal rejected as a bare string surfaces as an Error with that message', async () => {
  const conn = stubConn([]);
  conn.procedures.undoBeforeState = async () => ({ tag: 'TwinRestore' }) as never;
  conn.procedures.undoTwinDeletion = () => Promise.reject("Twin 'pump-1' exists again");
  await assert.rejects(undoJournalEdit(conn, { editId: 1n } as never), { name: 'Error', message: "Twin 'pump-1' exists again" });
});

test('isUndoableKind mirrors the server match arms', () => {
  for (const tag of [
    'TwinMoved',
    'TwinRotated',
    'TwinCreated',
    'TwinDeleted',
    'PropertyChanged',
    'TelemetryLinkChanged',
    'RelationshipChanged',
    'AssetBindingChanged',
    'Undo',
  ]) {
    assert.ok(isUndoableKind(tag), tag);
  }
  assert.ok(!isUndoableKind('RelationshipCreated'));
});

test('undoRowRefusal mirrors the server: twin-level wiring, bindings and relationships only', () => {
  const row = (tag: string, targetKind: string, targetIds: string[], targetDetail?: string, summary = '') =>
    ({ kind: { tag }, targetKind, targetIds, targetDetail, summary }) as never;
  assert.equal(undoRowRefusal(row('TelemetryLinkChanged', 'twin', ['t'], 'dof1')), null);
  assert.equal(undoRowRefusal(row('AssetBindingChanged', 'twin', ['t'], 'asset_binding')), null);
  assert.equal(undoRowRefusal(row('RelationshipChanged', 'twin', ['a', 'b'], 'feeds')), null);
  assert.equal(undoRowRefusal(row('RelationshipChanged', 'twin', ['a', 'c', 'b'], 'feeds', "Retargeted 'feeds'")), null);
  assert.equal(undoRowRefusal(row('PropertyChanged', 'twin', ['t'], 'speed')), null);
  assert.match(undoRowRefusal(row('TelemetryLinkChanged', 'model', ['m'], 'dof1')) ?? '', /Model-level DoF/);
  assert.match(undoRowRefusal(row('AssetBindingChanged', 'model', ['m'])) ?? '', /Model-level asset/);
  assert.match(undoRowRefusal(row('RelationshipChanged', 'project', [])) ?? '', /Cascade-rule/);
  assert.match(undoRowRefusal(row('RelationshipChanged', 'twin', ['a'], 'feeds#w')) ?? '', /property edits/);
  assert.match(undoRowRefusal(row('RelationshipChanged', 'twin', ['a'])) ?? '', /Deleting all/);
  assert.match(
    undoRowRefusal(row('RelationshipChanged', 'twin', ['a', 'b'], 'feeds', "Undo of #4: Retargeted 'feeds'")) ?? '',
    /retarget it back by hand/,
  );
});

test('a procedure failure rejected as a bare string surfaces as an Error with that message', async () => {
  // The Spacetime SDK rejects a failed procedure call with the raw string, not an Error.
  const conn: UndoCapableConnection = {
    procedures: {
      undoBeforeState: () => Promise.reject('Edits of this kind cannot be undone automatically yet.'),
      undoTwinDeletion: async () => undefined,
      undoEditGroup: async () => '',
    },
    reducers: { undoEdit: async () => {} },
  };
  await assert.rejects(undoJournalEdit(conn, { editId: 1n } as never), {
    name: 'Error',
    message: 'Edits of this kind cannot be undone automatically yet.',
  });
});

test('undoBlocker mirrors the server conflict rule: parts, project rows and cancelled-out undos', () => {
  const rows: Array<Record<string, unknown>> = [];
  const add = (tag: string, targetDetail?: string, targetKind = 'twin') => {
    const r = { editId: BigInt(rows.length + 1), kind: { tag }, targetKind, targetIds: ['t'], targetDetail };
    rows.push(r);
    return r as never;
  };
  const undo = (of: Record<string, unknown>) => {
    const u = add('Undo');
    of.undoneBy = (u as { editId: bigint }).editId;
    return u;
  };
  const blocker = (e: never) => (undoBlocker(rows as never[], e) as { editId: bigint } | null)?.editId ?? null;

  const first = add('TwinMoved');
  const second = add('TwinMoved');
  assert.equal(blocker(first), 2n, 'a later move');
  add('TwinRotated');
  add('PropertyChanged', 'comp.speed');
  assert.equal(blocker(second), null, 'a rotation and a property are other parts');

  const undone = undo(second);
  assert.equal(blocker(first), null, 'the later move was undone, so it nets out');
  const redo = undo(undone);
  assert.equal(blocker(first), (redo as { editId: bigint }).editId, 'a redo writes the location again');
  undo(redo);
  assert.equal(blocker(first), null);

  const prop = add('PropertyChanged', 'comp');
  const sub = add('PropertyChanged', 'comp.speed');
  assert.equal(blocker(prop), (sub as { editId: bigint }).editId, 'a sub-path overlaps');
  const pose = add('TwinMoved', 'metadata');
  assert.equal(blocker(sub), (pose as { editId: bigint }).editId, 'a whole-pose write is the whole twin');
  const bulk = add('BulkImport', undefined, 'project');
  assert.equal(blocker(pose), (bulk as { editId: bigint }).editId, 'a later project row blocks everything');
});

test('undoBlocker lets an import receipt pass, like the server: its chunks carry their own rows', () => {
  const row = (editId: bigint, tag: string, targetKind: string, targetDetail?: string) => ({
    editId,
    kind: { tag },
    targetKind,
    targetIds: targetKind === 'twin' ? ['t'] : [],
    targetDetail,
  });
  const blocker = (rows: never[]) => (undoBlocker(rows, rows[0]) as { editId: bigint } | null)?.editId ?? null;
  // A failed import whose first chunk rolled back leaves only its receipt.
  assert.equal(blocker([row(1n, 'TwinMoved', 'twin'), row(2n, 'BulkImport', 'project', 'run:F')] as never[]), null);
  assert.equal(blocker([row(1n, 'TwinMoved', 'twin'), row(2n, 'BulkImport', 'project')] as never[]), 2n, 'a chunk still blocks');
  assert.equal(
    blocker([row(1n, 'TwinMoved', 'twin'), row(2n, 'ProjectSettingChanged', 'project', 'run:x')] as never[]),
    2n,
    'only a BulkImport carries a run mark',
  );
});

test('undoBlocker reads the part recorded on an undo whose original left the live journal', () => {
  const row = (editId: bigint, tag: string, targetDetail?: string) => ({
    editId,
    kind: { tag },
    targetKind: 'twin',
    targetIds: ['t'],
    targetDetail,
  });
  // The first move (1) was trimmed; its undo (4) carries the part it changed.
  const rows = [row(2n, 'PropertyChanged', 'speed'), row(3n, 'TwinMoved'), row(4n, 'Undo', 'part:location')] as never[];
  const blocker = (i: number) => (undoBlocker(rows, rows[i]) as { editId: bigint } | null)?.editId ?? null;
  assert.equal(blocker(0), null, 'the speed edit stays undoable');
  assert.equal(blocker(1), 4n, 'the undo wrote the location after the second move');
  const unrecorded = [row(2n, 'PropertyChanged', 'speed'), row(4n, 'Undo')] as never[];
  assert.equal((undoBlocker(unrecorded, unrecorded[0]) as { editId: bigint } | null)?.editId, 4n, 'unrecorded: the whole twin');
});

test('undo_edit of an id below the kept journal says it is older than the kept history', async () => {
  const rows = [{ editId: 2001n, summary: 'moved' }];
  const conn = { db: { edit_journal: { iter: () => rows } } } as never;
  assert.match(await undoEdit(conn, { editId: '5' }), /^Edit #5 is older than the edit history this project keeps/);
  assert.match(await undoEdit(conn, { editId: '9999' }), /^Edit #9999 not found in the journal/);
});

test('a grouped row is undone whole through undo_edit_group, never undo_before_state or undo_edit', async () => {
  const calls: Array<[string, unknown]> = [];
  await undoJournalEdit(stubConn(calls), { editId: 8n, editGroup: 'g:7' } as never);
  assert.deepEqual(calls, [['undoEditGroup', { groupId: 'g:7' }]]);
});

test('undoBlocker checks a group member by member and never lets the group block itself', () => {
  const row = (editId: bigint, tag: string, editGroup?: string, targetDetail?: string) => ({
    editId,
    kind: { tag },
    targetKind: 'twin',
    targetIds: ['t'],
    targetDetail,
    undoneBy: undefined,
    editGroup,
  });
  const blocker = (rows: never[], i: number) => (undoBlocker(rows, rows[i]) as { editId: bigint } | null)?.editId ?? null;
  // Two moves in one group: the newer one does not block the older.
  const two = [row(1n, 'TwinMoved', 'g:1'), row(2n, 'TwinMoved', 'g:1')] as never[];
  assert.equal(blocker(two, 1), null);
  // A move between the group's move and rotation blocks, though nothing blocks the newest member.
  const between = [row(1n, 'TwinMoved', 'g:1'), row(2n, 'TwinMoved'), row(3n, 'TwinRotated', 'g:1')] as never[];
  assert.equal(blocker(between, 2), 2n);
  // A later property edit does not block a move-and-rotate group.
  const later = [
    row(1n, 'TwinMoved', 'g:1'),
    row(2n, 'TwinRotated', 'g:1'),
    row(3n, 'PropertyChanged', undefined, 'speed'),
  ] as never[];
  assert.equal(blocker(later, 0), null);
});

test('undoGroupRefusal refuses a group whose first edit left the live journal', () => {
  const rows = [{ editId: 8n, editGroup: 'g:7' }] as never[];
  assert.match(undoGroupRefusal(rows, rows[0]) ?? '', /older than the edit history/);
  const whole = [
    { editId: 7n, editGroup: 'g:7' },
    { editId: 8n, editGroup: 'g:7' },
  ] as never[];
  assert.equal(undoGroupRefusal(whole, whole[1]), null);
  assert.equal(undoGroupRefusal(rows, { editId: 9n } as never), null);
});
