/**
 * import_apply under Merge: a reused import-owned model gets its new columns
 * before the twins that write them, and the receipt lists what is really there.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createImportTools } from '../src/tools/import-tools.ts';
import { withSql } from './fake-conn.mjs';

const HOLE = 'dtmi:import:DrillHole;1';
const table = (rows, extra = {}) => ({ iter: () => rows, ...extra });

function fakeCore() {
  const calls = [];
  const landed = new Set();
  const core = withSql({
    db: {
      dtdl_interface: table([{ dtmi: HOLE }]),
      dtdl_property: table([
        {
          parentDtmi: HOLE,
          name: 'depth',
          parentRelationshipId: null,
          schema: { tag: 'Primitive', value: { tag: 'Double' } },
        },
      ]),
      dtdl_relationship: table([]),
      dtdl_inheritance_chain: table([]),
      dtdl_telemetry: table([]),
      dtdl_component: table([]),
      // dh-2 existed; what the graph reducer lands appears next to it
      digital_twin: { iter: () => [{ twinId: 'dh-2', dtmi: HOLE }, ...[...landed].map((twinId) => ({ twinId, dtmi: HOLE }))] },
      import_warning: { onInsert() {}, removeOnInsert() {} },
    },
    reducers: {
      addModelProperty: async (args) => calls.push(['addModelProperty', args]),
      importDtdlGraphFromJsonWithStringModes: async ({ graphJson, conflictModeStr }) => {
        calls.push(['graph', JSON.parse(graphJson), conflictModeStr]);
        landed.add('dh-1');
      },
      recordImportRun: async (args) => calls.push(['receipt', args]),
    },
  });
  return { core, calls };
}

test('import_apply adds a new column to a reused model first, and sends no model chunk', async () => {
  const { core, calls } = fakeCore();
  const apply = createImportTools({ connections: { core }, connectionManager: { isTableCached: () => false } }).find((t) => t.name === 'import_apply');
  const res = await apply.handler({
    name: 'survey.csv',
    content: 'hole_id,azimuth\nDH-1,90\nDH-1,91\nDH-2,45\nDH-3,10\n',
    spec: {
      version: 1,
      options: { conflictMode: 'MergeExisting' },
      entities: [
        {
          sheet: 'survey',
          target: {
            mode: 'proposeNew',
            draft: {
              '@id': HOLE,
              '@type': 'Interface',
              '@context': 'dtmi:dtdl:context;3',
              contents: [{ '@type': 'Property', name: 'azimuth', schema: 'double' }],
            },
          },
          twinId: { from: 'hole_id' },
          properties: [{ column: 'azimuth', property: 'azimuth', coerce: { type: 'double' } }],
        },
      ],
    },
  });
  assert.equal(JSON.parse(res.content[0].text).applied, true);

  assert.deepEqual(
    calls.map(([kind]) => kind),
    ['addModelProperty', 'graph', 'receipt'],
  );
  assert.equal(calls[0][1].name, 'azimuth');
  assert.deepEqual(calls[0][1].schema, { tag: 'Primitive', value: { tag: 'Double' } });
  assert.equal(calls[1][1].digitalTwinsModels, undefined);
  assert.equal(calls[1][2], 'MergeExisting');

  const receipt = calls[2][1];
  assert.deepEqual(JSON.parse(receipt.createdIdsJson), ['dh-1'], 'dh-1 once; dh-3 never landed; dh-2 existed');
  assert.equal(receipt.twinsCreated, 1);
  assert.equal(receipt.twinsUpdated, 1);
});

test('import_apply tolerates a property that landed since the model snapshot', async () => {
  const { core, calls } = fakeCore();
  core.reducers.addModelProperty = async () => {
    throw new Error("Property 'azimuth' already exists on model");
  };
  const apply = createImportTools({ connections: { core }, connectionManager: { isTableCached: () => false } }).find((t) => t.name === 'import_apply');
  const res = await apply.handler({
    name: 'survey.csv',
    content: 'hole_id,azimuth\nDH-1,90\n',
    spec: {
      version: 1,
      options: { conflictMode: 'MergeExisting' },
      entities: [
        {
          sheet: 'survey',
          target: { mode: 'existing', dtmi: HOLE },
          twinId: { from: 'hole_id' },
          properties: [{ column: 'azimuth', property: 'azimuth', coerce: { type: 'double' } }],
        },
      ],
    },
  });
  assert.equal(JSON.parse(res.content[0].text).applied, true);
  assert.equal(calls[0][0], 'graph');
});
