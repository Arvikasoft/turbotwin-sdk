// Unit tests for measureStrip.ts (the measure strip's hint and Size readout).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { measureHint, sizeReadout } from './measureStrip.ts';

const T = ' '; // the thin space between value and unit (units.ts)

const base = {
  type: 'measureChanged',
  points: [],
  segmentsM: [],
  totalM: 0,
  riseM: 0,
  slopeDeg: 0,
  closed: false,
  armed: true,
};
const size = {
  twinId: 't1',
  lengthM: 9.8,
  widthM: 4.1,
  heightM: 4.35,
  footprintM2: 40.18,
  source: 'mesh',
};

test('size mode hints: idle, pinned, pin with no box', () => {
  assert.match(measureHint(null, 'size', false, true), /^Click a twin to measure its size/);
  assert.match(measureHint({ ...base, state: 'idle' }, 'size', false, true), /^Click a twin/);
  assert.match(
    measureHint({ ...base, state: 'finished', size }, 'size', false, true),
    /^Rest pose\. Click another twin, Delete clears, Esc exits$/,
  );
  assert.match(
    measureHint({ ...base, state: 'finished' }, 'size', false, true),
    /^No 3D asset on this twin/,
  );
});

test('points mode hints are unchanged by the mode', () => {
  assert.equal(
    measureHint({ ...base, state: 'finished' }, 'points', false, true),
    'Click to start over. Delete clears. Esc exits',
  );
  assert.match(measureHint(null, 'points', false, true), /^Click the first point/);
});

test('size readout formats in the page units', () => {
  assert.equal(sizeReadout(null), null);
  assert.equal(sizeReadout({ ...base, state: 'finished' }), null);
  assert.deepEqual(sizeReadout({ ...base, state: 'finished', size }), [
    `L 9.80${T}m`,
    `W 4.10${T}m`,
    `H 4.35${T}m`,
    `Footprint 40.2${T}m²`,
  ]);
  assert.deepEqual(sizeReadout({ ...base, state: 'finished', size }, 'imperial'), [
    `L 32.15${T}ft`,
    `W 13.45${T}ft`,
    `H 14.27${T}ft`,
    `Footprint 432${T}ft²`,
  ]);
});
