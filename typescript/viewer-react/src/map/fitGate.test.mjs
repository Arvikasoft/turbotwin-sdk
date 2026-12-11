// The map shell fits to bounds only once its container has a real size
// (fitGate.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { shouldFit } from './fitGate.ts';

const SHOWN = { x: 800, y: 600 };
const NONE = Symbol('not fitted');

test('a shown map fits bounds it has not fitted yet', () => {
  assert.equal(shouldFit(SHOWN, 'a', NONE), true);
  assert.equal(shouldFit(SHOWN, 'b', 'a'), true);
});

test('the same bounds are not fitted twice', () => {
  assert.equal(shouldFit(SHOWN, 'a', 'a'), false);
  const key = {};
  assert.equal(shouldFit(SHOWN, key, key), false);
  assert.equal(shouldFit(SHOWN, {}, key), true, 'a new key object fits again');
});

test('a hidden or unlaid-out map holds the fit', () => {
  for (const size of [
    { x: 0, y: 0 },
    { x: 800, y: 0 },
    { x: 0, y: 600 },
    { x: NaN, y: 600 },
  ]) {
    assert.equal(shouldFit(size, 'a', NONE), false, JSON.stringify(size));
  }
});
