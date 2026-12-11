// Unit tests for trace.ts: the segment colours, the waypoint indices and the arrows.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { traceArrows, traceSegmentColor, traceWaypointIndices } from './trace.ts';

test('traceSegmentColor runs from blue at the oldest to green at the newest', () => {
  assert.equal(traceSegmentColor(0, 5), 'rgb(33, 150, 243)');
  assert.equal(traceSegmentColor(4, 5), 'rgb(76, 175, 80)');
  assert.equal(traceSegmentColor(2, 5), 'rgb(55, 163, 162)'); // halfway, rounded per channel
});

test('traceSegmentColor does not divide by zero for a path of one point', () => {
  assert.equal(traceSegmentColor(0, 1), 'rgb(33, 150, 243)');
  assert.equal(traceSegmentColor(0, 0), 'rgb(33, 150, 243)');
});

// The filter the waypoint markers were first drawn with, kept as the oracle.
const waypointFilter = (total) =>
  total > 10
    ? Array.from({ length: total }, (_, idx) => idx).filter(
        (idx) => idx > 0 && idx < total - 1 && idx % Math.ceil(total / 10) === 0,
      )
    : [];

test('traceWaypointIndices matches the filter it replaced, for every path length up to 60', () => {
  for (let total = 0; total <= 60; total++) {
    assert.deepEqual(traceWaypointIndices(total), waypointFilter(total), `${total} points`);
  }
  // Literal anchors that show the oracle itself is right: empty for ten points or
  // fewer, spaced by a tenth above.
  assert.deepEqual(traceWaypointIndices(0), []);
  assert.deepEqual(traceWaypointIndices(10), []);
  assert.deepEqual(traceWaypointIndices(11), [2, 4, 6, 8]);
  assert.deepEqual(traceWaypointIndices(25), [3, 6, 9, 12, 15, 18, 21]);
});

const near = (actual, expected, what) =>
  assert.ok(Math.abs(actual - expected) < 0.01, `${what}: ${actual}, not ${expected}`);
const p = (latitude, longitude) => ({ latitude, longitude });

test('traceArrows points each segment the way it runs, clockwise from up', () => {
  const rotations = (points) => traceArrows(points).map((a) => Math.round(a.rotation));
  assert.deepEqual(rotations([p(0, 0), p(1, 0), p(1, 1), p(0, 1), p(0, 0)]), [0, 90, 180, 270]);
  // Away from the equator a degree of latitude is longer on the map than one of longitude.
  near(traceArrows([p(60, 0), p(61, 1)])[0].rotation, 26.21, 'one up, one right at 60°');
});

test('traceArrows puts an arrow in the middle of its segment as the map draws it', () => {
  const [east] = traceArrows([p(0, 10), p(0, 11)]);
  near(east.latitude, 0, 'latitude');
  near(east.longitude, 10.5, 'longitude');
  // Halfway between the equator and 80° on the map is near 57°, not 40°.
  near(traceArrows([p(0, 0), p(80, 0)])[0].latitude, 57.05, 'latitude');
});

test('traceArrows skips a segment of no length and keeps the segment numbers', () => {
  assert.deepEqual(
    traceArrows([p(0, 0), p(0, 0), p(0, 1)]).map((a) => a.index),
    [1],
  );
  assert.deepEqual(traceArrows([p(0, 0)]), []);
  assert.deepEqual(traceArrows([]), []);
});
