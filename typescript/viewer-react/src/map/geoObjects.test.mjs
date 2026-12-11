// The map's reading of Geospatial complex_property rows (geoObjects.ts): one
// GeoObject per value, [lat, lon] positions, a label anchor per kind.
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  GEO_HOVER_COLOR,
  GEO_SHAPE_COLORS,
  extractGeoObjects,
  geoAnchorOf,
  geoPathStyles,
  geoShapeEvents,
  geoShapeLit,
  smoothPath,
  withoutGeoPart,
} from './geoObjects.ts';
import { MARKER_SELECTION } from './markerIcons.ts';

const pos = (longitude, latitude) => ({ longitude, latitude, altitude: null });
const row = (name, geo) => ({ propertyId: 1n, name, value: { tag: 'Geospatial', value: geo } });

test('positions are [lat, lon]; the anchor is a line middle, a ring mean, else the first point', () => {
  const [line, poly, multi] = extractGeoObjects([
    row('line', {
      tag: 'LineString',
      value: { coordinates: [pos(1, 10), pos(2, 20), pos(3, 30)] },
    }),
    row('poly', {
      tag: 'Polygon',
      value: { rings: [{ positions: [pos(0, 0), pos(2, 0), pos(2, 4), pos(0, 4)] }] },
    }),
    row('multi', { tag: 'MultiPoint', value: { coordinates: [pos(5, 50), pos(6, 60)] } }),
  ]);
  assert.deepEqual(line.positions, [
    [
      [10, 1],
      [20, 2],
      [30, 3],
    ],
  ]);
  assert.deepEqual(line.centroid, [20, 2]);
  assert.deepEqual(poly.centroid, [2, 1]);
  assert.deepEqual(multi.positions, [[[50, 5]], [[60, 6]]]);
  assert.deepEqual(multi.centroid, [50, 5]);
});

test('non-geospatial rows and empty shapes', () => {
  const objs = extractGeoObjects([
    { propertyId: 2n, name: 'map', value: { tag: 'Map', value: [] } },
    row('empty', { tag: 'LineString', value: { coordinates: [] } }),
  ]);
  assert.equal(objs.length, 1);
  assert.equal(objs[0].centroid, null);
});

test('geoAnchorOf: the first shape centroid, else its first position, as lat/lng; none without one', () => {
  const [line, poly, empty] = extractGeoObjects([
    row('line', {
      tag: 'LineString',
      value: { coordinates: [pos(1, 10), pos(2, 20), pos(3, 30)] },
    }),
    row('poly', {
      tag: 'Polygon',
      value: { rings: [{ positions: [pos(0, 0), pos(2, 0), pos(2, 4), pos(0, 4)] }] },
    }),
    row('empty', { tag: 'LineString', value: { coordinates: [] } }),
  ]);
  assert.deepEqual(geoAnchorOf([line, poly]), { lat: 20, lng: 2 }, 'the first shape, its centroid');
  assert.deepEqual(geoAnchorOf([poly]), { lat: 2, lng: 1 });
  assert.deepEqual(
    geoAnchorOf([{ ...line, centroid: null }, poly]),
    { lat: 10, lng: 1 },
    'no centroid: the first position of the first shape',
  );
  assert.equal(geoAnchorOf([empty, line]), null, 'only the first shape counts');
  assert.equal(geoAnchorOf([]), null);
  assert.equal(geoAnchorOf(null), null);
  assert.equal(geoAnchorOf(undefined), null);
});

test('each position list names its part; a part edit hides that part only', () => {
  const ring = (lon) => ({ positions: [pos(lon, 0), pos(lon + 1, 0), pos(lon + 1, 1)] });
  const [polys, lines, single] = extractGeoObjects([
    row('zones', {
      tag: 'MultiPolygon',
      value: { polygons: [{ rings: [ring(0), ring(0.2)] }, { rings: [ring(5)] }] },
    }),
    row('roads', { tag: 'MultiLineString', value: { lineStrings: [ring(0), ring(1), ring(2)] } }),
    row('zone', { tag: 'Polygon', value: { rings: [ring(0), ring(0.2)] } }),
  ]);
  assert.deepEqual(polys.parts, [0, 0, 1], 'a MultiPolygon part is all its rings');
  assert.deepEqual(lines.parts, [0, 1, 2]);
  assert.deepEqual(single.parts, [0, 0], 'a single shape is part 0');
  const hidden = withoutGeoPart(polys, 0);
  assert.deepEqual(hidden.positions, [polys.positions[2]]);
  assert.deepEqual(hidden.parts, [1], 'the click on what is left still names its part');
  assert.deepEqual(withoutGeoPart(lines, 1).parts, [0, 2]);
  assert.deepEqual(withoutGeoPart(lines, 3), lines, 'a new part is not there yet: nothing hidden');
});

test('geoShapeEvents: a click opens the property, a right-click its menu at the pointer', () => {
  const calls = [];
  const events = geoShapeEvents(
    'geomultiline',
    1,
    (name, part) => calls.push(['click', name, part]),
    (name, part, x, y) => calls.push(['menu', name, part, x, y]),
  );
  let prevented = false;
  events.click();
  events.contextmenu({
    originalEvent: { preventDefault: () => (prevented = true), clientX: 12, clientY: 34 },
  });
  assert.deepEqual(calls, [
    ['click', 'geomultiline', 1],
    ['menu', 'geomultiline', 1, 12, 34],
  ]);
  assert.ok(prevented, 'the browser menu is suppressed');
  assert.deepEqual(Object.keys(geoShapeEvents('geoline', 0, undefined, () => {})), ['contextmenu']);
  assert.equal(geoShapeEvents('geoline', 0), undefined, 'no handlers, no events');
});

test('geoShapeEvents: the pointer entering and leaving a shape reports its property and part', () => {
  const calls = [];
  const events = geoShapeEvents('geomultiline', 2, undefined, undefined, (...a) => calls.push(a));
  events.mouseover();
  events.mouseout();
  assert.deepEqual(calls, [
    ['geomultiline', 2, true],
    ['geomultiline', 2, false],
  ]);
});

test('geoShapeLit: a part lights that part, part null every part of the property', () => {
  assert.ok(geoShapeLit([{ propertyName: 'roads', part: 1 }], 'roads', 1));
  assert.ok(!geoShapeLit([{ propertyName: 'roads', part: 1 }], 'roads', 0), 'another part stays');
  assert.ok(
    !geoShapeLit([{ propertyName: 'roads', part: 1 }], 'zones', 1),
    'another property stays',
  );
  assert.ok(geoShapeLit([{ propertyName: 'roads', part: null }], 'roads', 0));
  assert.ok(geoShapeLit([{ propertyName: 'roads', part: null }], 'roads', 3));
  assert.ok(
    geoShapeLit([null, { propertyName: 'zones', part: 0 }], 'zones', 0),
    'any target lights it',
  );
  assert.ok(!geoShapeLit([null, undefined], 'roads', 0));
});

test('geoPathStyles: lit is the hover colour, stroke and fill, over the selection stroke', () => {
  const hover = GEO_SHAPE_COLORS.hover;
  const plain = geoPathStyles(true, '#e07012', false);
  const lit = geoPathStyles(true, '#e07012', true);
  assert.equal(plain.polygon.color, GEO_SHAPE_COLORS.selected);
  assert.equal(plain.polygon.fillColor, GEO_SHAPE_COLORS.selected, 'the fill follows the stroke');
  for (const kind of ['polygon', 'point']) {
    assert.equal(lit[kind].color, hover);
    assert.equal(lit[kind].fillColor, hover);
  }
  assert.equal(lit.line.color, hover);
  assert.equal(lit.line.interactive, false, 'the visible line leaves events to its hit buffer');
  assert.equal(lit.polygon.weight, plain.polygon.weight, 'only the colour switches');
  assert.equal(geoPathStyles(false, '#e07012', false).line.color, '#e07012');
  assert.notEqual(hover, '#e07012', 'the hover colour is clear of the shape colour');
  assert.notEqual(hover, GEO_SHAPE_COLORS.selected);
});

test('the default colours: the hover colour and the selection colour of the markers', () => {
  assert.equal(GEO_SHAPE_COLORS.hover, GEO_HOVER_COLOR);
  assert.equal(GEO_SHAPE_COLORS.selected, MARKER_SELECTION.selected);
});

test('geoPathStyles: the colours given replace the defaults, each on its own', () => {
  const colors = { selected: '#112233', hover: '#445566' };
  assert.equal(geoPathStyles(true, '#e07012', false, colors).polygon.color, '#112233');
  assert.equal(
    geoPathStyles(false, '#e07012', false, colors).polygon.color,
    '#e07012',
    'selection only',
  );
  const lit = geoPathStyles(false, '#e07012', true, colors);
  assert.equal(lit.polygon.color, '#445566');
  assert.equal(lit.point.fillColor, '#445566');
});

test('smoothPath: a short segment after a long one is not overshot (#2643)', () => {
  // A long straight, then a short turn, as in a thinned GIS line. The uniform tangent at the
  // corner was half the long leg, so the curve shot past the short segment and looped back.
  const line = smoothPath(
    [
      [0, 0],
      [0, 10],
      [0.1, 10],
      [0.2, 10],
    ],
    false,
  );
  for (const p of line.slice(8, 17))
    assert.ok(p[1] - 10 < 0.05, `overshoots past the corner: ${p}`);
});

test('smoothPath: passes through every vertex, rounds the corners, wraps a ring', () => {
  const zig = [
    [0, 0],
    [1, 1],
    [2, 0],
    [3, 1],
  ];
  const line = smoothPath(zig, false);
  assert.ok(line.length > zig.length, 'subdivided');
  for (const v of zig)
    assert.ok(
      line.some((p) => p[0] === v[0] && p[1] === v[1]),
      `keeps ${v}`,
    );
  assert.deepEqual(line.at(-1), [3, 1], 'ends on the last vertex');
  // A closed ring: smoothed as a loop (the closing duplicate is no vertex of its own) and closed
  // again, so a closed line draws all the way round.
  const ring = smoothPath(
    [
      [0, 0],
      [0, 1],
      [1, 1],
      [1, 0],
      [0, 0],
    ],
    true,
  );
  assert.deepEqual(ring[0], [0, 0]);
  assert.deepEqual(ring.at(-1), [0, 0], 'closed again');
  assert.equal(
    ring.filter(([a, b]) => a === 0 && b === 0).length,
    2,
    'the seam vertex once, plus the closing copy',
  );
  assert.ok(
    ring.some(([a, b]) => a < 0 || b < 0 || a > 1 || b > 1),
    'corners round outward',
  );
  assert.deepEqual(
    smoothPath(
      [
        [0, 0],
        [1, 1],
      ],
      false,
    ),
    [
      [0, 0],
      [1, 1],
    ],
    'a segment stays',
  );
});
