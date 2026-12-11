// @vitest-environment jsdom
// MoversLayer's markers (moverMarkers.ts), with Leaflet in a DOM (jsdom: no layout, so the map
// gets its size by hand). Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import L from 'leaflet';
import { MARKER_COLORS } from './makeMarkerIcon.ts';
import { MoverMarkers } from './moverMarkers.ts';

const OPTIONS = { colorOf: () => MARKER_COLORS, zIndexOffset: 1000, interactive: true };

/** Movers on a map on the page; `hits` records who took each click. */
function moversOnMap() {
  const el = document.createElement('div');
  Object.defineProperty(el, 'clientWidth', { value: 800 });
  Object.defineProperty(el, 'clientHeight', { value: 600 });
  document.body.appendChild(el);
  const map = L.map(el, { center: [59.3, 18.1], zoom: 15, zoomAnimation: false });
  const hits = [];
  map.on('click', () => hits.push('map'));
  const layer = L.layerGroup().addTo(map);
  const movers = new MoverMarkers(layer, (id) => hits.push(id));
  const markerOf = (id) =>
    layer.getLayers().find((m) => m.getElement()?.querySelector(`[data-tt-mover="${id}"]`));
  return { hits, layer, movers, markerOf };
}

const truck = (id, latitude, longitude, more = {}) => ({
  id,
  position: { latitude, longitude },
  ...more,
});
const click = (el) =>
  el.dispatchEvent(new MouseEvent('click', { bubbles: true, cancelable: true }));
const noseOf = (marker) => marker.getElement().querySelector('[data-tt-heading]');

test('a marker per mover, moved in place and gone with its id; one with no position gets none', () => {
  const { layer, movers, markerOf } = moversOnMap();
  movers.update(
    [truck('t1', 59.3, 18.1), truck('t2', 59.31, 18.1), truck('t3', NaN, 18.1)],
    OPTIONS,
  );
  assert.equal(layer.getLayers().length, 2);
  const t1 = markerOf('t1');
  const el = t1.getElement();
  let moves = 0;
  const setLatLng = t1.setLatLng.bind(t1);
  t1.setLatLng = (p) => (moves++, setLatLng(p));

  movers.update([truck('t1', 59.3, 18.1), truck('t2', 59.31, 18.1)], OPTIONS);
  assert.equal(moves, 0, 'an unchanged position is not set again');
  movers.update([truck('t1', 59.302, 18.1), truck('t2', 59.31, 18.1)], OPTIONS);
  assert.equal(moves, 1);
  assert.equal(markerOf('t1'), t1);
  assert.equal(t1.getElement(), el, 'moved in place, not drawn again');
  assert.deepEqual([t1.getLatLng().lat, t1.getLatLng().lng], [59.302, 18.1]);

  movers.update([truck('t1', 59.302, 18.1)], OPTIONS);
  assert.equal(layer.getLayers().length, 1);
  assert.equal(markerOf('t2'), undefined);
});

test('the nose turns the short way, in place, and a turn under a degree leaves it', () => {
  const { movers, markerOf } = moversOnMap();
  movers.update([truck('t1', 59.3, 18.1, { heading: 359 })], OPTIONS);
  const t1 = markerOf('t1');
  const nose = noseOf(t1);
  assert.equal(nose.style.transform, 'rotate(359deg)');
  movers.update([truck('t1', 59.3, 18.1, { heading: 1 })], OPTIONS);
  assert.equal(noseOf(t1), nose, 'turned in place, not drawn again');
  assert.equal(nose.style.transform, 'rotate(361deg)');
  movers.update([truck('t1', 59.3, 18.1, { heading: 1.5 })], OPTIONS);
  assert.equal(nose.style.transform, 'rotate(361deg)');
  movers.update([truck('t1', 59.3, 18.1, { heading: null })], OPTIONS);
  assert.equal(noseOf(t1), null, 'no heading, no nose');
});

test('above the other markers by default; switched off, a click reaches the map', () => {
  const { hits, movers, markerOf } = moversOnMap();
  movers.update([truck('t1', 59.3, 18.1, { label: 'Truck 1' })], OPTIONS);
  const t1 = markerOf('t1');
  assert.equal(t1.options.zIndexOffset, 1000);
  assert.match(t1.getTooltip().getContent(), /Truck 1/);
  click(t1.getElement());
  movers.update([truck('t1', 59.3, 18.1)], { ...OPTIONS, interactive: false });
  click(t1.getElement());
  movers.update([truck('t1', 59.3, 18.1)], { ...OPTIONS, zIndexOffset: 50 });
  click(t1.getElement());
  assert.deepEqual(hits, ['t1', 'map', 't1']);
  assert.equal(t1.options.zIndexOffset, 50);
});

test('the mover colour fills the hexagon and strokes the nose; a colour change redraws, the same leaves it', () => {
  const { movers, markerOf } = moversOnMap();
  let colors = { fill: '#ff8800', stroke: '#ffffff' };
  movers.update([truck('t1', 59.3, 18.1, { heading: 90 })], { ...OPTIONS, colorOf: () => colors });
  const t1 = markerOf('t1');
  assert.match(t1.getElement().innerHTML, /#ff8800/, 'the hexagon carries the fill');
  assert.match(
    noseOf(t1).innerHTML,
    /#ffffff/,
    'the nose takes the stroke (so it reads over imagery)',
  );

  // A redraw replaces the icon's inner HTML, so the same nose element means no redraw.
  const nose = noseOf(t1);
  movers.update([truck('t1', 59.3, 18.1, { heading: 90 })], { ...OPTIONS, colorOf: () => colors });
  assert.equal(noseOf(t1), nose, 'unchanged colours leave the marker as drawn');

  colors = { fill: '#2277ee', stroke: '#101010' };
  movers.update([truck('t1', 59.3, 18.1, { heading: 90 })], { ...OPTIONS, colorOf: () => colors });
  assert.match(t1.getElement().innerHTML, /#2277ee/);
  assert.match(noseOf(t1).innerHTML, /#101010/, 'the new stroke reaches the nose');
});

test('a mover with no heading has no nose; a heading then grows one, pointing it', () => {
  const { movers, markerOf } = moversOnMap();
  movers.update([truck('t1', 59.3, 18.1)], OPTIONS);
  const t1 = markerOf('t1');
  assert.equal(noseOf(t1), null, 'no heading, no nose');
  movers.update([truck('t1', 59.3, 18.1, { heading: 45 })], OPTIONS);
  const nose = noseOf(t1);
  assert.notEqual(nose, null, 'a heading grows a nose');
  assert.equal(
    nose.style.transform,
    'rotate(45deg)',
    'the first heading points the nose straight to it',
  );
});

test('the tooltip is the label, id and model; with no label just the id; and it updates in place', () => {
  const { movers, markerOf } = moversOnMap();
  movers.update(
    [truck('t1', 59.3, 18.1, { label: 'Truck 1', modelName: 'Hauler' }), truck('t2', 59.31, 18.1)],
    OPTIONS,
  );
  const t1 = markerOf('t1');
  const t2 = markerOf('t2');
  const h1 = t1.getTooltip().getContent();
  assert.match(h1, /Truck 1/, 'the label is the heading');
  assert.match(h1, />t1</, 'the id shows under the label');
  assert.match(h1, /Hauler/, 'the model name shows');
  const h2 = t2.getTooltip().getContent();
  assert.match(h2, /t2/, 'with no label the id is the heading');
  assert.doesNotMatch(h2, /<br/, 'no label and no model: a single line');

  const tip = t1.getTooltip();
  movers.update(
    [truck('t1', 59.3, 18.1, { label: 'Renamed', modelName: 'Hauler' }), truck('t2', 59.31, 18.1)],
    OPTIONS,
  );
  assert.equal(t1.getTooltip(), tip, 'the tooltip is updated in place, not rebound');
  assert.match(t1.getTooltip().getContent(), /Renamed/);
});

test('a thumbnail fills a larger hexagon, as on a twin marker; an unsafe one is ignored', () => {
  const { movers, markerOf } = moversOnMap();
  const url = 'https://assets.example/truck.png';
  movers.update(
    [
      truck('t1', 59.3, 18.1),
      truck('t2', 59.31, 18.1, { thumbnailUrl: url, heading: 90 }),
      truck('t3', 59.32, 18.1, { thumbnailUrl: "javascript:alert('x')" }),
    ],
    OPTIONS,
  );
  const [t1, t2, t3] = ['t1', 't2', 't3'].map(markerOf);
  assert.deepEqual(
    t1.options.icon.options.iconSize,
    [26, 26],
    'plain: 16 px with room for the nose',
  );
  assert.deepEqual(
    t2.options.icon.options.iconSize,
    [40, 40],
    'thumbnail: 30 px with room for the nose',
  );
  assert.ok(t2.getElement().innerHTML.includes(url), 'the image fills the hexagon');
  assert.notEqual(noseOf(t2), null, 'a thumbnail mover keeps its nose');
  assert.ok(
    !t3.getElement().innerHTML.includes('javascript'),
    'an unsafe URL never reaches the HTML',
  );
  assert.deepEqual(t3.options.icon.options.iconSize, [26, 26]);

  // A thumbnail that arrives later redraws the marker once; the same one again leaves it.
  movers.update([truck('t1', 59.3, 18.1, { thumbnailUrl: url })], OPTIONS);
  const el = t1.getElement();
  assert.ok(el.innerHTML.includes(url));
  movers.update([truck('t1', 59.3, 18.1, { thumbnailUrl: url })], OPTIONS);
  assert.equal(t1.getElement(), el, 'an unchanged thumbnail is not set again');
});

test('the selected mover is drawn as a selected twin marker, on top; a new selection moves it', () => {
  const { movers, markerOf } = moversOnMap();
  const url = 'https://assets.example/truck.png';
  const list = [
    truck('t1', 59.3, 18.1, { heading: 90 }),
    truck('t2', 59.31, 18.1, { thumbnailUrl: url }),
  ];
  movers.update(list, { ...OPTIONS, selectedId: 't1' });
  const t1 = markerOf('t1');
  const t2 = markerOf('t2');
  const isSelected = (m) => m.getElement().querySelector('[data-tt-selected="true"]') !== null;
  assert.equal(isSelected(t1), true);
  assert.equal(isSelected(t2), false);
  assert.deepEqual(
    t1.options.icon.options.iconSize,
    [32, 32],
    'plain selected: 22 px with room for the nose; the ring overflows, so the click target stays this box',
  );
  // The nose's wrapper reaches past the box, so the nose starts past the ring and its halo.
  const noseStyle = noseOf(t1).getAttribute('style');
  const noseInset = Number(noseStyle.match(/inset:(-?[\d.]+)px/)[1]);
  assert.ok(noseInset < 0, `the nose wrapper reaches past the box: ${noseStyle}`);
  assert.ok(-t1.options.icon.options.tooltipAnchor[1] > 16, 'the tooltip opens above the ring');
  const ringOf = (m) => m.getElement().querySelector('svg');
  assert.ok(
    ringOf(t1)?.querySelector(`[stroke="${MARKER_COLORS.fill}"]`),
    'ringed in its fill colour',
  );
  assert.equal(ringOf(t1).querySelector('[stroke="#fafafa"]'), null, 'no halo by default');
  assert.equal(ringOf(t2), null, 'only the selected mover is ringed');
  assert.ok(!t1.getElement().innerHTML.includes('tt-map-pulse'), 'a steady ring: no pulse');
  assert.ok(!t1.getElement().innerHTML.includes('#FF5722'), 'in its own colours');
  assert.notEqual(noseOf(t1), null, 'the nose stays');
  assert.equal(t1.options.zIndexOffset, 100_000, 'above every marker');
  assert.equal(t2.options.zIndexOffset, 1000);

  movers.update(list, { ...OPTIONS, selectedId: 't2' });
  assert.equal(isSelected(t1), false);
  assert.equal(isSelected(t2), true);
  assert.deepEqual(
    t2.options.icon.options.iconSize,
    [50, 50],
    'thumbnail selected: 40 px with room for the nose',
  );
  assert.equal(t1.options.zIndexOffset, 1000, 'back with the others');
  assert.equal(t2.options.zIndexOffset, 100_000);

  movers.update(list, { ...OPTIONS, selectedId: null });
  assert.equal(isSelected(t2), false);
  assert.equal(t2.options.zIndexOffset, 1000);
});

test("over dark imagery the selected mover's ring gets a light halo; the others are not drawn again", () => {
  const { movers, markerOf } = moversOnMap();
  const list = [truck('t1', 59.3, 18.1, { heading: 90 }), truck('t2', 59.31, 18.1)];
  movers.update(list, { ...OPTIONS, selectedId: 't1' });
  const t1 = markerOf('t1');
  const t2 = markerOf('t2');
  const other = t2.getElement();
  const size = t1.options.icon.options.iconSize;

  movers.update(list, { ...OPTIONS, selectedId: 't1', halo: true });
  const halo = t1.getElement().querySelector('svg [stroke="#fafafa"]');
  assert.ok(halo, 'the halo');
  assert.equal(halo.getAttribute('stroke-opacity'), '0.9');
  assert.deepEqual(t1.options.icon.options.iconSize, size, 'the box made room for it already');
  assert.notEqual(noseOf(t1), null);
  assert.equal(t2.getElement(), other, 'an unselected mover has no halo to show');

  movers.update(list, { ...OPTIONS, selectedId: 't1', halo: false });
  assert.equal(t1.getElement().querySelector('svg [stroke="#fafafa"]'), null);
});
