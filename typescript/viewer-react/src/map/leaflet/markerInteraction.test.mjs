// @vitest-environment jsdom
// Clicks on a marker that a layer switches off and on (markerInteraction.ts), with Leaflet and its
// cluster plugin in a DOM (jsdom: no layout, so the map gets its size by hand).
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import L from 'leaflet';
import 'leaflet.markercluster';
import { setMarkerInteractive } from './markerInteraction.ts';

const AT = [59.3, 18.1];

/** A map on the page, 800 × 600, without animations; `hits` records who took each click. */
function mapWithHits() {
  const el = document.createElement('div');
  Object.defineProperty(el, 'clientWidth', { value: 800 });
  Object.defineProperty(el, 'clientHeight', { value: 600 });
  document.body.appendChild(el);
  const map = L.map(el, {
    center: AT,
    zoom: 15,
    maxZoom: 19,
    zoomAnimation: false,
    fadeAnimation: false,
    markerZoomAnimation: false,
  });
  const hits = [];
  map.on('click', () => hits.push('map'));
  const marker = (name) => L.marker(AT, { icon: L.divIcon() }).on('click', () => hits.push(name));
  return { map, hits, marker };
}

const click = (el) =>
  el.dispatchEvent(new MouseEvent('click', { bubbles: true, cancelable: true }));

test('off, a click on the marker reaches the map; on again, the marker takes it', () => {
  const { map, hits, marker } = mapWithHits();
  const m = marker('marker').addTo(map);
  click(m.getElement());
  setMarkerInteractive(m, false);
  assert.equal(m.getElement().classList.contains('leaflet-interactive'), false);
  click(m.getElement());
  setMarkerInteractive(m, true);
  assert.equal(m.getElement().classList.contains('leaflet-interactive'), true);
  click(m.getElement());
  assert.deepEqual(hits, ['marker', 'map', 'marker']);
});

test('off closes an open tooltip, and the marker stays drawn on its layer', () => {
  const { map, marker } = mapWithHits();
  const m = marker('marker').bindTooltip('A truck').addTo(map);
  const el = m.getElement();
  m.openTooltip();
  setMarkerInteractive(m, false);
  assert.equal(m.isTooltipOpen(), false);
  assert.equal(m.getElement(), el);
  assert.equal(map.hasLayer(m), true);
});

test('a marker switched off inside a cluster comes out of it without clicks', () => {
  const { map, hits, marker } = mapWithHits();
  const group = L.markerClusterGroup().addTo(map);
  const a = marker('a');
  const b = marker('b');
  group.addLayers([a, b]);
  assert.equal(a.getElement(), undefined, 'two markers on one spot cluster');
  setMarkerInteractive(a, false);
  setMarkerInteractive(b, false);
  setMarkerInteractive(b, true);
  group.getVisibleParent(a).spiderfy();
  click(a.getElement());
  click(b.getElement());
  assert.deepEqual(hits, ['map', 'b']);
});
