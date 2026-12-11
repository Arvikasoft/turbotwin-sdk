// Unit tests for pendingTwinPoints (pendingTwinPoints.ts): the draft positions
// ViewerPage sends with `pendingTwins` so a draft dropped on a map shows in 3D.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { pendingTwinPoints } from './pendingTwinPoints.ts';

test('only drafts with a position, in integer wire units', () => {
  const pending = [
    {
      localId: 'draft-0',
      dtmi: 'dtmi:x;1',
      name: 'Pump',
      twinId: 'Pump',
      at: { lat: 67.2545162, lon: -156.7470089, elev: 879 },
    },
    { localId: 'draft-1', dtmi: 'dtmi:x;1', name: 'Pump', twinId: 'Pump-2' },
  ];
  assert.deepEqual(pendingTwinPoints(pending), [
    { id: 'draft-0', latE7: 672545162, lonE7: -1567470089, elevMilli: 879000 },
  ]);
});

test('no positions: an empty list (the message then carries no `at`)', () => {
  assert.deepEqual(pendingTwinPoints([]), []);
});
