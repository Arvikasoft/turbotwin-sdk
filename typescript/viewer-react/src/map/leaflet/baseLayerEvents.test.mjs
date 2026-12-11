// @vitest-environment jsdom
// What `BaseLayerProvider` (baseLayer.tsx) listens to: Leaflet's base-layer control, built as
// `TurboTwinMap` builds it (one base layer per `TILE_LAYERS` entry, named by its label), fires
// `baselayerchange` with that name both for a click in the control and for a base layer added by
// code, which is how react-leaflet switches to a new `layer`. The provider reads the name back with
// `tileLayerByLabel`. Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import L from 'leaflet';
import { TILE_LAYERS, tileLayerByLabel } from '../tileLayers.ts';

function mapWithSwitcher(shown) {
  const el = document.createElement('div');
  Object.defineProperty(el, 'clientWidth', { value: 400 });
  Object.defineProperty(el, 'clientHeight', { value: 300 });
  document.body.appendChild(el);
  const map = L.map(el, { center: [59.65, 12.58], zoom: 15, zoomAnimation: false });
  const control = L.control.layers().addTo(map);
  const layers = {};
  for (const l of TILE_LAYERS) {
    layers[l.id] = L.tileLayer(`https://${l.id}.test/{z}/{x}/{y}.png`);
    // react-leaflet's BaseLayer adds a checked layer to the map first, then names it in the control.
    if (l.id === shown) map.addLayer(layers[l.id]);
    control.addBaseLayer(layers[l.id], l.label);
  }
  const picks = [];
  map.on('baselayerchange', (e) => picks.push(tileLayerByLabel(e.name)?.id));
  return { map, el, layers, picks };
}

test('a click in the switcher names the base layer picked', () => {
  const { map, el, picks } = mapWithSwitcher('satellite');
  assert.deepEqual(picks, [], 'nothing on mount');
  const input = [...el.querySelectorAll('.leaflet-control-layers-base label')]
    .find((label) => label.textContent.trim() === 'Street')
    .querySelector('input');
  input.click();
  assert.deepEqual(picks, ['street']);
  map.remove();
});

test('a base layer switched by code is named too, as react-leaflet switches to a new layer', () => {
  const { map, layers, picks } = mapWithSwitcher('satellite');
  map.removeLayer(layers.satellite);
  map.addLayer(layers.terrain);
  assert.deepEqual(picks, ['terrain']);
  map.remove();
});
