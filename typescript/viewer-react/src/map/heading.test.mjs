// How a heading glyph turns (heading.ts). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { headingRotation } from './heading.ts';

test('the first heading is the rotation, in 0-360', () => {
  assert.equal(headingRotation(undefined, 90), 90);
  assert.equal(headingRotation(undefined, -90), 270);
  assert.equal(headingRotation(undefined, 720), 0);
});

test('the glyph turns the short way across north, both ways', () => {
  assert.equal(headingRotation(359, 1), 361);
  assert.equal(headingRotation(1, 359), -1);
  assert.equal(headingRotation(361, 3), 363);
  assert.equal(headingRotation(10, 200), -160);
});

test('a turn under one degree leaves the glyph', () => {
  assert.equal(headingRotation(90, 90.5), null);
  assert.equal(headingRotation(359.8, 0.2), null);
  assert.equal(headingRotation(90, 91), 91);
});
