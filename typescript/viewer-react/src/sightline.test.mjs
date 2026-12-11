// Unit tests for sightline.ts (the Sightline panel's state and line cutting).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  DEFAULT_SIGHTLINE_PREFS,
  cutLine,
  initSightline,
  isPlaying,
  parseSightlinePrefs,
  pointAtFraction,
  seekPositionMilli,
  sightlineReducer,
  stationM,
  straightDistanceM,
} from './sightline.ts';

const M_PER_DEG_LAT = (6371008.8 * Math.PI) / 180;
// Due north, two equal legs.
const LINE = [
  { lat: 0, lon: 0, elev: 100 },
  { lat: 0.001, lon: 0, elev: 100 },
  { lat: 0.002, lon: 0, elev: 110 },
];
const near = (a, b, tol = 1e-6) => assert.ok(Math.abs(a - b) <= tol, `${a} != ${b}`);

const changed = (state, extra = {}) => ({
  type: 'changed',
  msg: {
    type: 'sightlineChanged',
    armed: true,
    state,
    twinId: 'twin-1',
    propertyName: 'road',
    part: null,
    alongM: 40,
    totalM: 200,
    elevationOk: true,
    ...extra,
  },
});

test('pointAtFraction interpolates position and elevation', () => {
  const p = pointAtFraction(LINE, 0.75);
  near(p.lat, 0.0015, 1e-5);
  near(p.elev, 105, 0.1);
  assert.deepEqual(pointAtFraction(LINE, 0), LINE[0]);
  assert.equal(pointAtFraction([{ lat: 0, lon: 0, elev: null }, LINE[1]], 0.5).elev, null);
});

test('cutLine: forward and reverse from the middle, nothing left at an end', () => {
  const fwd = cutLine(LINE, 0.25, false);
  assert.equal(fwd.length, 3);
  near(fwd[0].lat, 0.0005, 1e-5);
  assert.deepEqual(fwd.slice(1), [LINE[1], LINE[2]]);
  const rev = cutLine(LINE, 0.25, true);
  assert.deepEqual(rev.slice(1), [LINE[0]]);
  // On a vertex: that vertex is the start, not repeated.
  const flat = LINE.map((v) => ({ ...v, elev: 100 }));
  const onVertex = cutLine(flat, 0.5, false);
  assert.equal(onVertex.length, 2);
  near(onVertex[0].lat, 0.001, 1e-5);
  assert.deepEqual(cutLine(LINE, 1, false), []);
  assert.deepEqual(cutLine(LINE, 0, true), []);
});

test('straightDistanceM is 3D', () => {
  near(straightDistanceM(LINE[0], { lat: 0, lon: 0, elev: 130 }), 30);
  near(straightDistanceM(LINE[0], LINE[1]), 0.001 * M_PER_DEG_LAT, 1e-3);
});

test('reducer: a viewer lock clears on the next hover or none (Escape)', () => {
  let s = sightlineReducer(initSightline(), { type: 'arm' });
  s = sightlineReducer(s, changed('locked'));
  assert.equal(s.line?.propertyName, 'road');
  assert.equal(s.startM, 40);
  s = sightlineReducer(s, changed('hover', { propertyName: 'other' }));
  assert.equal(s.line, null);
  assert.equal(s.hover?.propertyName, 'other');
  s = sightlineReducer(s, changed('locked'));
  s = sightlineReducer(s, changed('none'));
  assert.equal(s.line, null);
  assert.equal(s.hover, null);
});

test('reducer: armed false from the viewer disarms', () => {
  let s = sightlineReducer(initSightline(), { type: 'arm' });
  s = sightlineReducer(s, changed('locked'));
  s = sightlineReducer(s, changed('none', { armed: false }));
  assert.equal(s.armed, false);
  assert.equal(s.line, null);
});

test('reducer: a host lock survives the viewer reporting none', () => {
  const line = {
    twinId: 't',
    propertyName: 'road',
    part: 0,
    totalM: 200,
    elevationOk: true,
    fromViewer: false,
  };
  let s = sightlineReducer(initSightline(), {
    type: 'lock',
    line,
    startM: 200,
    reverse: true,
    autoplay: true,
  });
  assert.ok(s.armed && s.autoplay && s.prefs.reverse);
  s = sightlineReducer(s, changed('none'));
  assert.equal(s.line, line);
  s = sightlineReducer(s, changed('hover'));
  assert.equal(s.line, line);
  s = sightlineReducer(s, { type: 'disarm' });
  assert.equal(s.armed, false);
  assert.equal(s.line, null);
  assert.equal(s.prefs.reverse, true);
});

test('station and seek map between the line and the flown path', () => {
  let s = sightlineReducer(initSightline(), { type: 'arm' });
  s = sightlineReducer(s, changed('locked', { alongM: 50 }));
  assert.equal(stationM(s), 50);
  assert.equal(seekPositionMilli(s, 80), null);
  // Driving back toward the start of the line: 50 m of line, 52 m flown.
  s = sightlineReducer(s, { type: 'flying', flight: { id: 1, fromM: 50, toM: 0 } });
  assert.ok(isPlaying(s));
  s = sightlineReducer(s, {
    type: 'progress',
    msg: {
      type: 'pathProgress',
      alongM: 26,
      totalM: 52,
      elevM: 104,
      playing: false,
      reverse: false,
    },
  });
  assert.equal(stationM(s), 25);
  assert.equal(isPlaying(s), false);
  assert.equal(seekPositionMilli(s, 10), 41600);
  assert.equal(seekPositionMilli(s, 90), 0);
  // A seek while flying does not move the locked start; a stale end is ignored.
  s = sightlineReducer(s, { type: 'seek', m: 10 });
  assert.equal(s.startM, 50);
  s = sightlineReducer(s, { type: 'ended', id: 7 });
  assert.ok(s.flight);
  s = sightlineReducer(s, { type: 'ended', id: 1 });
  assert.equal(s.flight, null);
  assert.equal(stationM(s), 50);
  s = sightlineReducer(s, { type: 'seek', m: 500 });
  assert.equal(s.startM, 200);
});

test('picking a target ends the pick', () => {
  let s = sightlineReducer(initSightline(), { type: 'picking', on: true });
  s = sightlineReducer(s, { type: 'target', twinId: 'truck-7' });
  assert.equal(s.picking, false);
  assert.equal(s.prefs.targetTwinId, 'truck-7');
});

test('parseSightlinePrefs falls back per field', () => {
  assert.deepEqual(parseSightlinePrefs(null), DEFAULT_SIGHTLINE_PREFS);
  assert.deepEqual(parseSightlinePrefs('{not json'), DEFAULT_SIGHTLINE_PREFS);
  assert.deepEqual(
    parseSightlinePrefs('{"eyeHeightM":1.6,"speedMps":-3,"reverse":true,"targetTwinId":"t"}'),
    { ...DEFAULT_SIGHTLINE_PREFS, eyeHeightM: 1.6, reverse: true, targetTwinId: 't' },
  );
});

test('an arrival keeps the station at the end until a seek, a lock or the next drive', () => {
  let s = sightlineReducer(initSightline(), { type: 'arm' });
  s = sightlineReducer(s, changed('hover', { alongM: 120 }));
  assert.equal(s.hoverM, 120);
  s = sightlineReducer(s, changed('locked', { alongM: 50 }));
  s = sightlineReducer(s, { type: 'flying', flight: { id: 1, fromM: 50, toM: 200 } });
  s = sightlineReducer(s, { type: 'ended', id: 1, completed: true });
  assert.equal(s.endedM, 200);
  assert.equal(stationM(s), 200);
  // Play again starts a new flight from the placed start.
  s = sightlineReducer(s, { type: 'flying', flight: { id: 2, fromM: s.startM, toM: 200 } });
  assert.equal(s.endedM, null);
  assert.equal(s.flight.fromM, 50);
  // A stop (interrupted) goes back to the start.
  s = sightlineReducer(s, { type: 'ended', id: 2 });
  assert.equal(stationM(s), 50);
});
