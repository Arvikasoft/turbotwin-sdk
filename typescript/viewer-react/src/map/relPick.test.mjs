// Which markers a click can pick as a relationship target (relPick.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { relPickOf } from './relPick.ts';

const base = {
  sourceTwinId: 'pump',
  sourceDtmi: 'dtmi:x;1',
  selectedRelationship: { name: 'feeds' },
};
const valid = new Set(['tank', 'silo']);

test('no pick with no wizard open', () => {
  assert.equal(relPickOf(null, valid), null);
});

test('the target step offers the valid targets and keeps the source undimmed', () => {
  assert.deepEqual(relPickOf({ ...base, step: 'selectTarget', targetTwinId: null }, valid), {
    valid,
    keep: 'pump',
  });
});

test('after the pick only the chosen target stays highlighted', () => {
  assert.deepEqual(relPickOf({ ...base, step: 'preview', targetTwinId: 'silo' }, valid), {
    valid: new Set(['silo']),
    keep: 'pump',
  });
});
