/**
 * list_edits and undo_edit take the module whose journal they read (default
 * core): each module keeps its own journal and edit ids, and a row is undone
 * by the module that wrote it.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createTwinTools } from '../src/tools/twin-tools.ts';

const row = (editId, summary) => ({
  editId,
  at: { microsSinceUnixEpoch: editId },
  kind: { tag: 'StreamChanged' },
  targetKind: 'stream',
  targetIds: [`stream:Double:${editId}`],
  actorLabel: 'aa',
  summary,
});

function conn(rows, calls, name) {
  return {
    db: { ...(rows ? { edit_journal: { iter: () => rows } } : {}) },
    // The journal is read one-off.
    async sql() {
      return { tables: [{ rows }] };
    },
    reducers: {
      async undoEdit(args) {
        calls.push([name, 'reducer', args]);
      },
    },
    procedures: {
      async undoBeforeState() {
        return { tag: 'Location', value: {} };
      },
      async undoEdit(args) {
        calls.push([name, 'procedure', args]);
        return 5n;
      },
    },
  };
}

const tools = (core, telemetry, simulator, connector) => {
  const list = createTwinTools({ connections: { core, telemetry, simulator, connector } });
  return (name, args) =>
    list
      .find((t) => t.name === name)
      .handler(args)
      .then((r) => r.content[0].text);
};

test('the module parameter is optional, core, telemetry, simulator or connector, and named in both descriptions', () => {
  const list = createTwinTools({ connections: {} });
  for (const name of ['list_edits', 'undo_edit']) {
    const t = list.find((x) => x.name === name);
    assert.match(t.description, /module telemetry/);
    assert.equal(t.inputSchema.safeParse({ editId: '1', module: 'telemetry' }).success, true);
    assert.equal(t.inputSchema.safeParse({ editId: '1' }).success, true);
    assert.match(t.description, /module simulator/);
    assert.equal(t.inputSchema.safeParse({ editId: '1', module: 'simulator' }).success, true);
    assert.match(t.description, /module connector/);
    assert.equal(t.inputSchema.safeParse({ editId: '1', module: 'connector' }).success, true);
    assert.equal(t.inputSchema.safeParse({ editId: '1', module: 'asset' }).success, false);
  }
});

test('without module the core journal answers; with telemetry the telemetry journal and its undo_edit procedure', async () => {
  const calls = [];
  const call = tools(conn([row(1n, 'core edit')], calls, 'core'), conn([row(1n, 'stream edit')], calls, 'telemetry'));
  assert.equal(JSON.parse(await call('list_edits', {})).edits[0].summary, 'core edit');
  assert.equal(JSON.parse(await call('list_edits', { module: 'telemetry' })).edits[0].summary, 'stream edit');

  assert.match(await call('undo_edit', { editId: '1', module: 'telemetry' }), /Undone edit #1: stream edit/);
  assert.deepEqual(calls, [['telemetry', 'procedure', { editId: 1n }]]);
  await call('undo_edit', { editId: '1' });
  assert.deepEqual(calls[1], ['core', 'reducer', { editId: 1n, before: { tag: 'Location', value: {} } }]);
});

test('a telemetry module without the journal table refuses; an absent one says it is not connected', async () => {
  const call = tools(conn([], [], 'core'), conn(null, [], 'telemetry'));
  assert.match(await call('list_edits', { module: 'telemetry' }), /does not record history yet/);
  assert.match(await call('undo_edit', { editId: '1', module: 'telemetry' }), /does not record history yet/);
  await assert.rejects(tools(conn([], [], 'core'), null)('list_edits', { module: 'telemetry' }), /Telemetry module not connected/);
});

test('with simulator the simulator journal and its undo_edit procedure answer; an absent one is not connected', async () => {
  const calls = [];
  const call = tools(conn([row(1n, 'core edit')], calls, 'core'), null, conn([row(2n, 'unit edit')], calls, 'simulator'));
  assert.equal(JSON.parse(await call('list_edits', { module: 'simulator' })).edits[0].summary, 'unit edit');
  assert.match(await call('undo_edit', { editId: '2', module: 'simulator' }), /Undone edit #2: unit edit/);
  assert.deepEqual(calls, [['simulator', 'procedure', { editId: 2n }]]);
  await assert.rejects(tools(conn([], [], 'core'), null, null)('list_edits', { module: 'simulator' }), /Simulator module not connected/);
});

test('with connector the connector journal and its undo_edit procedure answer; an absent one is not connected', async () => {
  const calls = [];
  const call = tools(conn([row(1n, 'core edit')], calls, 'core'), null, null, conn([row(3n, 'config edit')], calls, 'connector'));
  assert.equal(JSON.parse(await call('list_edits', { module: 'connector' })).edits[0].summary, 'config edit');
  assert.match(await call('undo_edit', { editId: '3', module: 'connector' }), /Undone edit #3: config edit/);
  assert.deepEqual(calls, [['connector', 'procedure', { editId: 3n }]]);
  await assert.rejects(tools(conn([], [], 'core'), null, null, null)('list_edits', { module: 'connector' }), /Connector module not connected/);
});
