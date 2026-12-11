// Unit tests for liveTrail.ts (the History panel's live trail, #720).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  LIVE_TRAIL_INTERVAL_SEC,
  LIVE_TRAIL_MINUTES,
  clampLiveMinutes,
  liveTrailConfigs,
} from './liveTrail.ts';

const TRUCK = { twinId: 'truck-1', streamName: 'truck-1-loc', color: [224, 112, 18] };
const DOZER = { twinId: 'dozer-2', streamName: 'dozer-2-loc', color: [120, 200, 255] };

test('all moving twins each get a live trail', () => {
  const configs = liveTrailConfigs([TRUCK, DOZER], 'all', null, 10, 0);
  assert.deepEqual(configs, [
    {
      trailId: 'truck-1-loc',
      streamName: 'truck-1-loc',
      rangeMinutes: 10,
      intervalSec: LIVE_TRAIL_INTERVAL_SEC,
      colorRgb: [224, 112, 18],
      nonce: 0,
      live: true,
    },
    {
      trailId: 'dozer-2-loc',
      streamName: 'dozer-2-loc',
      rangeMinutes: 10,
      intervalSec: LIVE_TRAIL_INTERVAL_SEC,
      colorRgb: [120, 200, 255],
      nonce: 0,
      live: true,
    },
  ]);
});

test('selected scope shows only the selected moving twin', () => {
  const configs = liveTrailConfigs([TRUCK, DOZER], 'selected', 'dozer-2', 10, 3);
  assert.deepEqual(
    configs.map((c) => [c.streamName, c.nonce]),
    [['dozer-2-loc', 3]],
  );
});

test('selected scope shows nothing without a moving twin selected', () => {
  assert.deepEqual(liveTrailConfigs([TRUCK, DOZER], 'selected', null, 10, 0), []);
  assert.deepEqual(liveTrailConfigs([TRUCK, DOZER], 'selected', 'a-building', 10, 0), []);
});

test('the window is whole minutes inside the allowed range', () => {
  assert.equal(clampLiveMinutes(10), 10);
  assert.equal(clampLiveMinutes(2.6), 3);
  assert.equal(clampLiveMinutes(0), LIVE_TRAIL_MINUTES.min);
  assert.equal(clampLiveMinutes(-5), LIVE_TRAIL_MINUTES.min);
  assert.equal(clampLiveMinutes(99999), LIVE_TRAIL_MINUTES.max);
  assert.equal(clampLiveMinutes(Number.NaN), LIVE_TRAIL_MINUTES.default);
  assert.equal(liveTrailConfigs([TRUCK], 'all', null, 0, 0)[0].rangeMinutes, 1);
});

test('defaults match the desktop app location trail', () => {
  assert.equal(LIVE_TRAIL_MINUTES.default, 10);
  assert.equal(LIVE_TRAIL_MINUTES.sliderMax, 120);
  assert.equal(LIVE_TRAIL_MINUTES.max, 1440);
  assert.equal(LIVE_TRAIL_INTERVAL_SEC, 2);
});
