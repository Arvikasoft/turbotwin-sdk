// Unit tests for layerCatalog.ts: the shipped catalogue list and the two
// marks of the Layers panel.
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  DEFAULT_LAYERS,
  SHIPPED_LAYERS,
  catalogRefFor,
  entryFromRow,
  notInCatalogue,
  twoGroundLayersOn,
  withShippedLayers,
} from './layerCatalog.ts';

const byRef = new Map(SHIPPED_LAYERS.map((e) => [catalogRefFor(e), e]));
const p3dt = (shown = true) => ({ kind: 'GoogleP3Dt', catalogRef: 'org:google-p3dt', shown });
const imagery = (shown = true) => ({ kind: 'Imagery', catalogRef: 'platform:esri-imagery', shown });
const worldTerrain = (shown = true) => ({
  kind: 'Tiles3D',
  catalogRef: 'platform:turbotwin-world-terrain',
  shown,
});

test('SHIPPED_LAYERS: unique ids, and every entry is credited', () => {
  const ids = SHIPPED_LAYERS.map((e) => e.layerId);
  assert.equal(new Set(ids).size, ids.length);
  for (const e of SHIPPED_LAYERS) {
    assert.equal(e.source, 'platform', e.layerId);
    for (const field of ['name', 'attribution', 'licenseNote']) {
      assert.ok(e[field].trim(), `${e.layerId}: ${field} is empty`);
    }
  }
});

test('SHIPPED_LAYERS: source URLs fit their kind and name no dev host', () => {
  for (const e of SHIPPED_LAYERS) {
    if (e.kind === 'Imagery' || e.kind === 'Terrain') {
      for (const part of ['{z}', '{x}', '{y}']) {
        assert.ok(e.sourceUrl.includes(part), `${e.layerId}: no ${part}`);
      }
    }
    if (e.kind === 'Tiles3D') {
      assert.match(e.sourceUrl, /^https:\/\/.+(tileset\.json|\.3tz)$/, e.layerId);
    }
    assert.doesNotMatch(e.sourceUrl, /dev[0-9]*\.turbotwin\.cloud/, e.layerId);
  }
});

test('SHIPPED_LAYERS: holds the built-in defaults themselves', () => {
  for (const d of DEFAULT_LAYERS) assert.ok(SHIPPED_LAYERS.includes(d), d.layerId);
});

test('withShippedLayers: a platform table row wins and keeps coversGround', () => {
  const shipped = SHIPPED_LAYERS.find((e) => e.layerId === 'turbotwin-world-terrain');
  const row = { ...shipped, kind: { tag: 'Tiles3D' }, name: 'World terrain (table)' };
  const merged = withShippedLayers([entryFromRow('platform', row), entryFromRow('org', row)]);
  assert.equal(merged.length, SHIPPED_LAYERS.length + 1);
  const mergedByRef = new Map(merged.map((e) => [catalogRefFor(e), e]));
  const entry = mergedByRef.get('platform:turbotwin-world-terrain');
  assert.equal(entry.name, 'World terrain (table)');
  assert.equal(entry.coversGround, true);
  assert.equal(twoGroundLayersOn([worldTerrain()], mergedByRef), true);
  // An org entry is another ref, even with the same layer id.
  assert.equal(mergedByRef.get('org:turbotwin-world-terrain').coversGround, undefined);
  for (const d of DEFAULT_LAYERS) assert.ok(merged.includes(d), d.layerId);
});

test('twoGroundLayersOn: two or more grounds shown together', () => {
  // No Imagery row: the built-in default imagery renders under the tiles.
  assert.equal(twoGroundLayersOn([p3dt()], byRef), true);
  assert.equal(twoGroundLayersOn([worldTerrain()], byRef), true);
  assert.equal(twoGroundLayersOn([p3dt(), imagery()], byRef), true);
  // Two layers with their own ground overlap with imagery off too.
  assert.equal(twoGroundLayersOn([p3dt(), worldTerrain()], byRef, false), true);
  assert.equal(twoGroundLayersOn([p3dt(), worldTerrain(), imagery(false)], byRef), true);
});

test('twoGroundLayersOn: one ground or none is no mark', () => {
  assert.equal(twoGroundLayersOn([], byRef), false);
  assert.equal(twoGroundLayersOn([imagery()], byRef), false);
  // The viewer hid the built-in default imagery.
  assert.equal(twoGroundLayersOn([p3dt()], byRef, false), false);
  assert.equal(twoGroundLayersOn([p3dt(), imagery(false)], byRef), false);
  assert.equal(twoGroundLayersOn([p3dt(false), imagery()], byRef), false);
  assert.equal(twoGroundLayersOn([worldTerrain(false)], byRef), false);
  // A tileset the catalogue does not mark as ground (an asset, a pasted URL).
  assert.equal(
    twoGroundLayersOn([{ kind: 'Tiles3D', catalogRef: 'asset:7', shown: true }], byRef),
    false,
  );
});

test('notInCatalogue: only the tiers whose entries are known', () => {
  assert.equal(notInCatalogue('platform:esri-imagery', byRef, false), false);
  assert.equal(notInCatalogue('platform:gone', byRef, false), true);
  assert.equal(notInCatalogue('org:gone', byRef, true), true);
  assert.equal(notInCatalogue('org:gone', byRef, false), false);
  assert.equal(notInCatalogue('asset:7', byRef, true), false);
  assert.equal(notInCatalogue('url:https://example.com/tileset.json', byRef, true), false);
});
