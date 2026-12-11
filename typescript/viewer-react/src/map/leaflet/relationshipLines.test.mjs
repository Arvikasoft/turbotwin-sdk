// @vitest-environment jsdom
// The Leaflet layers of the relationship lines (relationshipLines.ts): what goes on the map, in what
// order. Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import L from 'leaflet';
import { RELATIONSHIP_LINE_DASH, drawRelationshipLines } from './relationshipLines.ts';

const edge = (id, name, direction) => ({ id, source: 's', target: 't', name, direction });
const line = (n, style, e = edge(BigInt(n), `rel${n}`)) => ({
  a: { lat: 59 + n / 100, lng: 12 },
  b: { lat: 59 + n / 100, lng: 12.01 },
  edge: e,
  bundled: [e],
  style,
});
const draw = (lines, events = { interactive: true }) => {
  const layer = L.layerGroup();
  drawRelationshipLines(layer, L.canvas(), lines, events);
  return layer.getLayers();
};
const isLine = (l) => l instanceof L.Polyline;
const isDot = (l) => l instanceof L.CircleMarker;

test('lines with no casing: each line, then its target dot, in the line colour', () => {
  const layers = draw([
    line(1, { color: '#e07012', casing: null }),
    line(2, { color: '#14b8a6', casing: null }),
  ]);
  assert.equal(layers.length, 4);
  assert.deepEqual(
    layers.map((l) => [isLine(l) ? 'line' : isDot(l) ? 'dot' : '?', l.options.color]),
    [
      ['line', '#e07012'],
      ['dot', '#e07012'],
      ['line', '#14b8a6'],
      ['dot', '#14b8a6'],
    ],
  );
  const [first, dot] = layers;
  assert.equal(first.options.weight, 2);
  assert.equal(first.options.opacity, 0.85);
  assert.equal(first.options.dashArray, RELATIONSHIP_LINE_DASH);
  assert.equal(dot.options.radius, 3);
  assert.equal(dot.options.weight, 3);
  assert.equal(dot.options.fillColor, '#e07012');
});

test('every casing goes first, as one dashed path per casing colour, under every line', () => {
  const dark1 = { color: 'hsl(10, 50%, 30%)', casing: '#ffffff' };
  const dark2 = { color: 'hsl(200, 50%, 30%)', casing: '#ffffff' };
  const layers = draw([
    line(1, dark1),
    line(2, { color: '#e07012', casing: null }),
    line(3, dark2),
  ]);
  // One casing path, then three lines with their dots.
  assert.equal(layers.length, 1 + 3 * 2);
  const [casing, ...rest] = layers;
  assert.ok(isLine(casing));
  assert.equal(casing.options.color, '#ffffff');
  assert.equal(casing.options.weight, 4, 'a pixel past the 2 px line on each side');
  assert.equal(casing.options.opacity, 0.85);
  assert.equal(
    casing.options.dashArray,
    RELATIONSHIP_LINE_DASH,
    'dashed as the lines are, so it lies under their dashes',
  );
  assert.equal(casing.options.interactive, false);
  // Its parts are the cased lines' own ends, in their direction (each part starts its dash again).
  assert.deepEqual(
    casing.getLatLngs().map((part) => part.map((p) => [p.lat, p.lng])),
    [
      [
        [59.01, 12],
        [59.01, 12.01],
      ],
      [
        [59.03, 12],
        [59.03, 12.01],
      ],
    ],
  );
  assert.ok(
    rest.every((l) => l.options.color !== '#ffffff' || isDot(l)),
    'no casing after the first layer',
  );
});

test("a cased line's dot keeps the dot's size in the line colour, with a 1 px rim in the casing colour", () => {
  const layers = draw([line(1, { color: 'hsl(10, 50%, 30%)', casing: '#ffffff' })]);
  const dot = layers.find(isDot);
  assert.equal(dot.options.fillColor, 'hsl(10, 50%, 30%)');
  assert.equal(dot.options.color, '#ffffff');
  assert.equal(dot.options.weight, 1);
  // The plain dot reaches 3 + 3/2 = 4.5 px; the rim covers 4.5 to 5.5 px.
  assert.equal(dot.options.radius - dot.options.weight / 2, 4.5);
  assert.equal(dot.options.radius + dot.options.weight / 2, 5.5);
  assert.equal(dot.options.interactive, false);
});

test('a line reports its first relationship on a click and every one it draws on a right-click', () => {
  const clicks = [];
  const menus = [];
  const first = edge(7n, 'feeds', 'outgoing');
  const second = edge(8n, 'feeds', 'outgoing');
  const layers = draw(
    [{ ...line(1, { color: '#e07012', casing: null }), edge: first, bundled: [first, second] }],
    {
      interactive: true,
      onEdgeClick: (source, id) => clicks.push([source, id]),
      onEdgeContextMenu: (edges, x, y) => menus.push([edges.map((e) => e.id), x, y]),
    },
  );
  const [polyline] = layers;
  assert.equal(polyline.getTooltip().getContent(), 'feeds ×2');
  polyline.fire('click');
  polyline.fire('contextmenu', {
    originalEvent: new MouseEvent('contextmenu', { clientX: 5, clientY: 6 }),
  });
  assert.deepEqual(clicks, [['s', 7n]]);
  assert.deepEqual(menus, [[[7n, 8n], 5, 6]]);
});
