/**
 * import_undo_run on a run whose id list was cut at the size cap: the first
 * call leaves it "undoing", and the agent must already hear that some twins stay.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createImportTools } from '../src/tools/import-tools.ts';
import { withSql } from './fake-conn.mjs';

function fakeCore(row) {
  const core = withSql({
    db: { import_run: { iter: () => [row] }, import_template: { iter: () => [] } },
    reducers: {
      // one batch of the listed ids; the rest is left to the scheduler
      undoImportRun: async () => Object.assign(row, { status: 'undoing', undoDeleted: 2, undoSkipped: 0 }),
    },
  });
  return { connections: { core } };
}

const run = (truncated) => ({
  runId: 'r1',
  sourceName: 'big.csv',
  recordedAt: 0n,
  twinsCreated: 10,
  twinsUpdated: 0,
  relationships: 0,
  status: 'applied',
  undoDeleted: 0,
  undoSkipped: 0,
  createdIdsJson: JSON.stringify(['a', 'b', 'c', 'd']),
  createdIdsTruncated: truncated,
});

const tool = (ctx, name) => createImportTools(ctx).find((t) => t.name === name);

test('undo of a truncated run warns about the twins it cannot reach, while still undoing', async () => {
  const row = run(true);
  const ctx = fakeCore(row);
  const out = JSON.parse((await tool(ctx, 'import_undo_run').handler({ runId: 'r1' })).content[0].text);
  assert.equal(out.status, 'undoing');
  assert.equal(out.truncated, true);
  assert.equal(out.notReached, 6);
  assert.match(out.partial, /undone_partial/);

  const list = JSON.parse((await tool(ctx, 'import_list_templates').handler({})).content[0].text);
  assert.equal(list.recentRuns[0].notReached, 6);
});

test('undo of a complete run carries no partial warning', async () => {
  const ctx = fakeCore(run(false));
  const out = JSON.parse((await tool(ctx, 'import_undo_run').handler({ runId: 'r1' })).content[0].text);
  assert.equal(out.truncated, undefined);
  assert.equal(out.notReached, undefined);
});
