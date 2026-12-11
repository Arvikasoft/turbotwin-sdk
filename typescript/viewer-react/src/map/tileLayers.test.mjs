// Unit tests for tileLayers.ts. Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { TILE_LAYERS, tileLayerByLabel, tileLayerFor } from './tileLayers.ts';

test('tileLayerFor finds each base layer by id', () => {
  for (const layer of TILE_LAYERS) assert.equal(tileLayerFor(layer.id), layer);
});

test('only Satellite is dark imagery: lines and rings over the map tiles take dark colours', () => {
  assert.deepEqual(
    TILE_LAYERS.map((l) => [l.id, l.dark]),
    [
      ['street', false],
      ['terrain', false],
      ['satellite', true],
    ],
  );
});

test('tileLayerByLabel finds a base layer by the name a base-layer control gives it', () => {
  for (const layer of TILE_LAYERS) assert.equal(tileLayerByLabel(layer.label), layer);
  assert.equal(tileLayerByLabel('street'), undefined, 'the label, not the id');
  assert.equal(tileLayerByLabel('OpenStreetMap'), undefined);
});

test('tileLayerFor falls back to Satellite for an unknown id', () => {
  assert.equal(tileLayerFor('no-such-layer').id, 'satellite');
  assert.equal(tileLayerFor('').id, 'satellite');
});
