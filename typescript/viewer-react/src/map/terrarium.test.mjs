// Unit tests for terrarium.ts: Terrarium decode, bilinear sampling, tile math
// and the fail-soft fetch path.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  terrariumHeight,
  bilinear,
  decodeTerrarium,
  sampleTile,
  tileAt,
  sampleTerrainHeight,
} from './terrarium.ts';

test('terrariumHeight decodes known pixels', () => {
  assert.equal(terrariumHeight(128, 0, 0), 0); // sea level
  assert.equal(terrariumHeight(128, 100, 128), 100.5);
  assert.equal(terrariumHeight(127, 255, 0), -1);
  assert.equal(terrariumHeight(0, 0, 0), -32768);
});

test('decodeTerrarium reads RGB and ignores alpha', () => {
  const rgba = new Uint8ClampedArray([
    128, 0, 0, 255, 128, 1, 0, 0, 128, 2, 0, 9, 128, 3, 128, 255,
  ]);
  assert.deepEqual([...decodeTerrarium(rgba, 2).heights], [0, 1, 2, 3.5]);
});

test('bilinear blends the four corners', () => {
  assert.equal(bilinear(0, 10, 20, 30, 0, 0), 0);
  assert.equal(bilinear(0, 10, 20, 30, 1, 0), 10);
  assert.equal(bilinear(0, 10, 20, 30, 0, 1), 20);
  assert.equal(bilinear(0, 10, 20, 30, 1, 1), 30);
  assert.equal(bilinear(0, 10, 20, 30, 0.5, 0.5), 15);
  assert.equal(bilinear(0, 10, 20, 30, 0.25, 0), 2.5);
});

test('sampleTile interpolates between pixel centres and clamps at the edge', () => {
  // 2x2 tile: [0, 10; 20, 30]. Pixel centres sit at u/v = 0.25 and 0.75.
  const tile = { size: 2, heights: new Float32Array([0, 10, 20, 30]) };
  assert.equal(sampleTile(tile, 0.25, 0.25), 0);
  assert.equal(sampleTile(tile, 0.75, 0.75), 30);
  assert.equal(sampleTile(tile, 0.5, 0.5), 15);
  assert.equal(sampleTile(tile, 0, 0), 0); // outside the centres: clamped, no NaN
  assert.equal(sampleTile(tile, 1, 1), 30);
});

test('tileAt matches the slippy scheme', () => {
  assert.deepEqual(tileAt(0, 0, 1), { x: 1, y: 1, u: 0, v: 0 });
  const t = tileAt(59.33, 18.06, 15); // Stockholm
  assert.equal(t.x, 18027);
  assert.equal(t.y, 9636);
  assert.ok(t.u >= 0 && t.u < 1 && t.v >= 0 && t.v < 1);
});

test('sampleTerrainHeight is null for a bad point or a failed fetch, and retries a failed tile', async () => {
  const source = { template: 'https://dem.test/{z}/{x}/{y}.png', zoom: 1 };
  const realFetch = globalThis.fetch;
  const urls = [];
  globalThis.fetch = async (url) => {
    urls.push(url);
    throw new Error('offline');
  };
  try {
    assert.equal(await sampleTerrainHeight(source, Number.NaN, 0), null);
    assert.deepEqual(urls, []); // no request for a point that is not a number
    assert.equal(await sampleTerrainHeight(source, 0, 0), null);
    assert.equal(await sampleTerrainHeight(source, 0, 0), null);
    // The failed tile left the cache, so the second call fetched it again.
    assert.deepEqual(urls, ['https://dem.test/1/1/1.png', 'https://dem.test/1/1/1.png']);
  } finally {
    globalThis.fetch = realFetch;
  }
});
