// @vitest-environment jsdom
// The heading nose (headingNose.ts) on a twin marker's icon (makeMarkerIcon) and turned in place on a
// marker on a map. MoversLayer's own nose tests are in moverMarkers.test.mjs. Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import L from 'leaflet';
import { MARKER_COLORS, makeMarkerIcon } from './makeMarkerIcon.ts';
import { headingNoseHtml, noseHeading, turnHeadingNose } from './headingNose.ts';

const TWIN = { twinId: 'truck-1', locationMode: 'Dynamic' };
const htmlOf = (icon) => icon.options.html;

test('only a finite heading gets a nose', () => {
  assert.equal(noseHeading(90), 90);
  assert.equal(noseHeading(0), 0);
  assert.equal(noseHeading(null), null);
  assert.equal(noseHeading(undefined), null);
  assert.equal(noseHeading(NaN), null);
});

test('a twin marker with a nose rotation draws the nose in its stroke colour, outside the marker; without one, none', () => {
  const plain = htmlOf(makeMarkerIcon(TWIN, MARKER_COLORS));
  assert.ok(!plain.includes('data-tt-heading'));

  const html = htmlOf(makeMarkerIcon(TWIN, MARKER_COLORS, { noseRotation: 135 }));
  assert.ok(html.includes('data-tt-heading'));
  assert.ok(html.includes('rotate(135deg)'));
  assert.ok(html.includes('inset:-5px'), 'the wrapper reaches just past the marker');
  assert.ok(html.includes(`border-bottom:5px solid ${MARKER_COLORS.stroke}`));
  // The icon keeps its size and anchor: the nose only overflows it.
  const icon = makeMarkerIcon(TWIN, MARKER_COLORS, { noseRotation: 135 });
  assert.deepEqual(icon.options.iconSize, makeMarkerIcon(TWIN, MARKER_COLORS).options.iconSize);
});

test('the nose turns in place on a marker on the map; off the map there is nothing to turn', () => {
  const el = document.createElement('div');
  Object.defineProperty(el, 'clientWidth', { value: 800 });
  Object.defineProperty(el, 'clientHeight', { value: 600 });
  document.body.appendChild(el);
  const map = L.map(el, { center: [59.3, 18.1], zoom: 15, zoomAnimation: false });

  const off = L.marker([59.3, 18.1], {
    icon: makeMarkerIcon(TWIN, MARKER_COLORS, { noseRotation: 10 }),
  });
  assert.equal(turnHeadingNose(off, 20), false);

  const marker = L.marker([59.3, 18.1], {
    icon: makeMarkerIcon(TWIN, MARKER_COLORS, { noseRotation: 10 }),
  }).addTo(map);
  const before = marker.getElement();
  assert.equal(turnHeadingNose(marker, 370), true);
  assert.equal(marker.getElement(), before, 'not drawn again');
  assert.equal(before.querySelector('[data-tt-heading]').style.transform, 'rotate(370deg)');

  const noNose = L.marker([59.3, 18.1], { icon: makeMarkerIcon(TWIN, MARKER_COLORS) }).addTo(map);
  assert.equal(turnHeadingNose(noNose, 20), false);
  map.remove();
});

test('the nose HTML takes no clicks, so the marker under it does', () => {
  assert.ok(headingNoseHtml(0, '#000').includes('pointer-events:none'));
});
