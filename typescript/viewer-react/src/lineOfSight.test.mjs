import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { lineOfSightPath, driveDurationMillis, DEFAULT_EYE_HEIGHT_M } from './lineOfSight.ts';
import { closePath } from './geoShape.ts';

// One degree of latitude at R = 6371008.8 m.
const M_PER_DEG_LAT = (6371008.8 * Math.PI) / 180;

test('lineOfSightPath: a straight line lifts every vertex by the eye height', () => {
  const { points, lengthM } = lineOfSightPath([
    { lat: 65.5, lon: 23.1, elev: 100 },
    { lat: 65.51, lon: 23.1, elev: 100 },
  ]);
  assert.equal(DEFAULT_EYE_HEIGHT_M, 4);
  assert.deepEqual(points, [
    { latE7: 655000000, lonE7: 231000000, elevMilli: 104000 },
    { latE7: 655100000, lonE7: 231000000, elevMilli: 104000 },
  ]);
  assert.ok(Math.abs(lengthM - 0.01 * M_PER_DEG_LAT) < 1e-6 * lengthM);
});

test('lineOfSightPath: lengthM over a bend is within 1 % of a hand-computed value', () => {
  // North 0.01 deg (1111.95 m), then east 0.01 deg at lat ~0.0067 (1111.95 m), 3 m climb.
  const { points, lengthM } = lineOfSightPath(
    [
      { lat: 0, lon: 0, elev: 0 },
      { lat: 0.01, lon: 0, elev: 0 },
      { lat: 0.01, lon: 0.01, elev: 3 },
    ],
    { eyeHeightM: 2 },
  );
  assert.equal(points.length, 3);
  assert.deepEqual(
    points.map((p) => p.elevMilli),
    [2000, 2000, 5000],
  );
  const hand = 1111.95 + Math.hypot(1111.95, 3);
  assert.ok(Math.abs(lengthM - hand) / hand < 0.01, `${lengthM} vs ${hand}`);
});

test('lineOfSightPath: a closed line returns to its start once', () => {
  const ring = [
    { lat: 0, lon: 0, elev: 10 },
    { lat: 0.01, lon: 0, elev: 10 },
    { lat: 0.01, lon: 0.01, elev: 10 },
  ];
  const { points } = lineOfSightPath(closePath(ring, true));
  assert.equal(points.length, 4);
  assert.deepEqual(points[3], points[0]);
});

test('lineOfSightPath: reverse mirrors the order, same length', () => {
  const line = [
    { lat: 0, lon: 0, elev: 0 },
    { lat: 0.01, lon: 0, elev: 5 },
    { lat: 0.02, lon: 0.01, elev: 9 },
  ];
  const fwd = lineOfSightPath(line);
  const back = lineOfSightPath(line, { reverse: true });
  assert.deepEqual(back.points, [...fwd.points].reverse());
  assert.ok(Math.abs(back.lengthM - fwd.lengthM) < 1e-9);
  assert.equal(line[0].lat, 0, 'input not mutated');
});

test('lineOfSightPath: a null or missing elevation throws', () => {
  assert.throws(
    () =>
      lineOfSightPath([
        { lat: 0, lon: 0, elev: 1 },
        { lat: 0, lon: 1, elev: null },
      ]),
    /elevation/,
  );
  assert.throws(
    () =>
      lineOfSightPath([
        { lat: 0, lon: 0, elev: 1 },
        { lat: 0, lon: 1 },
      ]),
    /elevation/,
  );
});

test('lineOfSightPath: fewer than 2 vertices throws', () => {
  assert.throws(() => lineOfSightPath([{ lat: 0, lon: 0, elev: 1 }]), /2 vertices/);
  assert.throws(() => lineOfSightPath([]), /2 vertices/);
});

test('driveDurationMillis: 40 km/h with a 3 s floor', () => {
  assert.equal(driveDurationMillis(1110), 100000);
  assert.equal(driveDurationMillis(10), 3000);
  assert.equal(driveDurationMillis(0), 3000);
});
