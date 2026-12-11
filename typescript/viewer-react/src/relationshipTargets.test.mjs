// Unit tests for relationshipTargets.ts (the Create relationship wizard rules).
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  relationshipsForModel,
  relWizardOptions,
  validTargets,
  wizardClick,
} from './relationshipTargets.ts';

const table = (rows) => ({ iter: () => rows });
const chain = table([
  { childDtmi: 'Pump', ancestorDtmi: 'Asset' },
  { childDtmi: 'Truck', ancestorDtmi: 'Asset' },
]);
const twins = table([
  { twinId: 'p1', dtmi: 'Pump' },
  { twinId: 'p2', dtmi: 'Pump' },
  { twinId: 't1', dtmi: 'Truck' },
  { twinId: 'a1', dtmi: 'Asset' },
  { twinId: 's1', dtmi: 'Site' },
]);

test('relationshipsForModel: own and inherited, not unrelated', () => {
  const rels = table([
    { name: 'feeds', parentDtmi: 'Pump', targetDtmi: '' },
    { name: 'locatedIn', parentDtmi: 'Asset', targetDtmi: 'Site' },
    { name: 'contains', parentDtmi: 'Site', targetDtmi: 'Asset' },
  ]);
  assert.deepEqual(
    relationshipsForModel(rels, chain, 'Pump').map((r) => r.name),
    ['feeds', 'locatedIn'],
  );
});

test('validTargets: no constraint means every twin but the source', () => {
  assert.deepEqual([...validTargets(twins, chain, 'p1', { targetDtmi: '' })].sort(), [
    'a1',
    'p2',
    's1',
    't1',
  ]);
});

test('validTargets: exact model match', () => {
  assert.deepEqual([...validTargets(twins, chain, 'p1', { targetDtmi: 'Site' })], ['s1']);
});

test('validTargets: inherited match, source excluded', () => {
  assert.deepEqual([...validTargets(twins, chain, 'p1', { targetDtmi: 'Asset' })].sort(), [
    'a1',
    'p2',
    't1',
  ]);
});

test('relWizardOptions: either pick narrows the other list', () => {
  const rels = table([
    { name: 'feeds', parentDtmi: 'Pump', targetDtmi: 'Pump' },
    { name: 'locatedIn', parentDtmi: 'Asset', targetDtmi: 'Site' },
  ]);
  const opts = (selectedRelationship, targetTwinId) =>
    relWizardOptions(rels, chain, twins, {
      sourceTwinId: 'p1',
      sourceDtmi: 'Pump',
      selectedRelationship,
      targetTwinId,
    });
  const names = (o) => o.relationships.map((r) => r.name);
  const none = opts(null, null);
  assert.deepEqual(names(none), ['feeds', 'locatedIn']);
  assert.deepEqual(
    [...none.targets].sort(),
    ['p2', 's1'],
    'every target some relationship accepts',
  );
  assert.deepEqual([...opts({ targetDtmi: 'Site' }, null).targets], ['s1']);
  assert.deepEqual(names(opts(null, 's1')), ['locatedIn'], 'target first: only those accepting it');
  assert.deepEqual(names(opts(null, 't1')), [], 'no relationship accepts a Truck');
});

test('wizardClick: a valid twin is the pick, the rest is ignored, no wizard selects as usual', () => {
  const valid = new Set(['p2']);
  const mode = { sourceTwinId: 'p1' };
  assert.equal(wizardClick(null, valid, 'p2'), null, 'no wizard: select');
  assert.equal(wizardClick(mode, valid, 'p2'), 'pick');
  assert.equal(wizardClick(mode, valid, 't1'), 'ignore');
  assert.equal(wizardClick(mode, valid, 'p1'), 'ignore', 'own wizard: the source echo is no pick');
});

test('wizardClick: a host-run wizard ignores the source (its select echo)', () => {
  const valid = new Set(['p1', 'p2']);
  const mode = { sourceTwinId: 'p1' };
  assert.equal(wizardClick(mode, valid, 'p1', true), 'ignore');
  assert.equal(wizardClick(mode, valid, 'p2', true), 'pick');
});
