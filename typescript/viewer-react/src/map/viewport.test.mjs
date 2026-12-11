// A selection from another view pans a map / graph only when the twin is out
// of view (viewport.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { REVEAL_MARGIN_PX, outsideView } from './viewport.ts';

test('a twin well inside the view does not pan it', () => {
  assert.equal(outsideView(400, 300, 800, 600), false);
  assert.equal(outsideView(REVEAL_MARGIN_PX, REVEAL_MARGIN_PX, 800, 600), false);
  assert.equal(outsideView(800 - REVEAL_MARGIN_PX, 600 - REVEAL_MARGIN_PX, 800, 600), false);
});

test('a twin off screen or hugging an edge pans the view', () => {
  for (const [x, y] of [
    [-50, 300],
    [900, 300],
    [400, -1],
    [400, 700],
    [REVEAL_MARGIN_PX - 1, 300],
    [400, 600 - REVEAL_MARGIN_PX + 1],
  ]) {
    assert.equal(outsideView(x, y, 800, 600), true, `${x},${y}`);
  }
});

test('an unmeasurable point counts as out of view', () => {
  assert.equal(outsideView(Number.NaN, 300, 800, 600), true);
});
