// The collected-property marker and row parser (collected.ts). Run: npm test
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { COLLECTED_ROWS_MARKER, collectedSheetOf, isCollectedRowsDescription, parseCollectedRows } from './index';

test('the marker matches only a description that starts with it', () => {
  assert.ok(isCollectedRowsDescription(`${COLLECTED_ROWS_MARKER}'Assays': {from_m: double}`));
  assert.ok(!isCollectedRowsDescription('Rows: JSON array of rows from sheet x'));
  assert.ok(!isCollectedRowsDescription(''));
  assert.ok(!isCollectedRowsDescription(undefined));
  assert.ok(!isCollectedRowsDescription(null));
});

test('parseCollectedRows reads the rows and the union of their keys in first-seen order', () => {
  const parsed = parseCollectedRows('[{"from_m":0,"au":1.2},{"from_m":1,"note":"x"},{}]');
  assert.deepEqual(parsed?.fields, ['from_m', 'au', 'note']);
  assert.equal(parsed?.rows.length, 3);
  assert.deepEqual(parseCollectedRows('[]'), { rows: [], fields: [] });
});

test('parseCollectedRows refuses anything that is not a JSON array of objects', () => {
  for (const bad of ['', '[{"a":1}', '{"a":1}', '"rows"', 'null', '[1,2]', '[null]', '[[1]]', '[{"a":1},"x"]']) {
    assert.equal(parseCollectedRows(bad), null, bad);
  }
});

test('collectedSheetOf reads the sheet name back out of the description', () => {
  assert.equal(
    collectedSheetOf(`${COLLECTED_ROWS_MARKER}'Assays 2024': {from_m: double} ordered by from_m`),
    'Assays 2024',
  );
  assert.equal(collectedSheetOf('Assay intervals'), null);
  assert.equal(collectedSheetOf(undefined), null);
});
