// Unit tests for displaySummary.ts (the Display panel's section summaries).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { markersSummary, geospatialSummary, relationshipsSummary } from './displaySummary.ts';

test('markersSummary: labels and occlusion, or Off', () => {
  assert.equal(
    markersSummary({ labels: true, occlusion: 'terrain' }),
    'With labels, hidden behind terrain',
  );
  assert.equal(
    markersSummary({ labels: false, occlusion: 'all' }),
    'Icons only, hidden behind everything',
  );
  assert.equal(
    markersSummary({ labels: true, occlusion: 'none' }),
    'With labels, hidden behind nothing',
  );
  assert.equal(markersSummary({ visible: false, labels: true, occlusion: 'terrain' }), 'Off');
});

test('markersSummary: no occlusion clause where the client has none (the map)', () => {
  assert.equal(markersSummary({ labels: true }), 'With labels');
  assert.equal(markersSummary({ labels: false }), 'Icons only');
});

test('geospatialSummary: all twins and kinds, or Off', () => {
  assert.equal(geospatialSummary(true), 'All twins: Areas, Lines, Points');
  assert.equal(geospatialSummary(false), 'Off');
});

test('relationshipsSummary: all, some, none', () => {
  assert.equal(relationshipsSummary({ enabledTypes: 7, totalTypes: 7 }), 'All types');
  assert.equal(relationshipsSummary({ enabledTypes: 3, totalTypes: 7 }), '3 of 7 types');
  assert.equal(relationshipsSummary({ enabledTypes: 0, totalTypes: 7 }), 'None');
  assert.equal(relationshipsSummary({ enabledTypes: 0, totalTypes: 0 }), 'No relationships');
});

test('relationshipsSummary: per-twin filters are counted after the types', () => {
  assert.equal(
    relationshipsSummary({ enabledTypes: 0, totalTypes: 7, customTwins: 1 }),
    'None, 1 twin',
  );
  assert.equal(
    relationshipsSummary({ enabledTypes: 7, totalTypes: 7, customTwins: 2 }),
    'All types, 2 twins',
  );
});
