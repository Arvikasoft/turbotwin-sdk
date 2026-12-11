// Which markers a layer adds, moves and removes (markerDiff.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { diffPositions } from './markerDiff.ts';

const at = (pairs) => new Map(pairs);

test('identical entries re-sent move nothing, wherever the marker shows (#1392)', () => {
  // The layer keeps this record. A spiderfy moves the marker on screen, not the record.
  const last = new Map();
  diffPositions(last, at([['a', [59.3, 18.1]]]));
  assert.deepEqual(diffPositions(last, at([['a', [59.3, 18.1]]])), {
    added: [],
    moved: [],
    removed: [],
  });
});

test('a changed position moves that marker only', () => {
  const last = new Map();
  diffPositions(
    last,
    at([
      ['a', [1, 2]],
      ['b', [3, 4]],
    ]),
  );
  const diff = diffPositions(
    last,
    at([
      ['a', [1, 2.5]],
      ['b', [3, 4]],
    ]),
  );
  assert.deepEqual(diff, { added: [], moved: ['a'], removed: [] });
  assert.deepEqual(last.get('a'), [1, 2.5]);
});

test('new ids are added, missing ids removed, and a removed id comes back as added', () => {
  const last = new Map();
  assert.deepEqual(diffPositions(last, at([['a', [1, 2]]])), {
    added: ['a'],
    moved: [],
    removed: [],
  });
  assert.deepEqual(diffPositions(last, at([['b', [3, 4]]])), {
    added: ['b'],
    moved: [],
    removed: ['a'],
  });
  assert.equal(last.has('a'), false);
  assert.deepEqual(diffPositions(last, at([['a', [1, 2]]])).added, ['a']);
});
