// Which relationship rows the map draws (relationshipEdges.ts). Run: `npm test`.
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  bundleEdges,
  bundleLanes,
  lineEnd,
  relationshipEdges,
  relationshipLineStyle,
} from './relationshipEdges.ts';
import { escapeHtml } from './markerIcons.ts';
import {
  RELATIONSHIP_DIRECTION_COLORS,
  relationshipColor,
  relationshipHue,
} from './modelColors.ts';

// Rows as the relationship table delivers them: the name column is `name`.
const rows = [
  { relationshipId: 1n, sourceTwinId: 'pump', targetTwinId: 'tank', name: 'feeds' },
  { relationshipId: 2n, sourceTwinId: 'valve', targetTwinId: 'pump', name: 'controls' },
  { relationshipId: 3n, sourceTwinId: 'a', targetTwinId: 'b', name: 'unrelated' },
];

test('edges of a shown twin carry the row id and name, both directions', () => {
  assert.deepEqual(relationshipEdges(rows, new Set(['pump'])), [
    { id: 1n, source: 'pump', target: 'tank', name: 'feeds', direction: 'outgoing' },
    { id: 2n, source: 'valve', target: 'pump', name: 'controls', direction: 'incoming' },
  ]);
});

test('a missing label value renders empty instead of throwing', () => {
  assert.equal(escapeHtml(undefined), '');
  assert.equal(escapeHtml(null), '');
});

test('a line end: the edited twin at its live position, others where they are placed, no NaN', () => {
  const placed = { pump: { lat: 1, lng: 2 }, tank: { lat: 3, lng: 4 }, bad: { lat: NaN, lng: 4 } };
  const at = (id) => placed[id] ?? null;
  // Being edited: out of the cluster group, so `placed` has no marker for it (or an old one).
  const live = { twinId: 'pump', at: { lat: 9, lng: 8 } };
  assert.deepEqual(lineEnd('pump', live, at), { lat: 9, lng: 8 });
  assert.deepEqual(
    lineEnd('pump', live, () => null),
    { lat: 9, lng: 8 },
  );
  assert.deepEqual(lineEnd('tank', live, at), { lat: 3, lng: 4 });
  assert.deepEqual(lineEnd('pump', null, at), { lat: 1, lng: 2 });
  // No position at all, or a broken one: no line rather than a throw.
  assert.equal(lineEnd('ghost', null, at), null);
  assert.equal(
    lineEnd('ghost', null, () => undefined),
    null,
  );
  assert.equal(lineEnd('bad', null, at), null);
  assert.equal(lineEnd('pump', { twinId: 'pump', at: { lat: NaN, lng: 0 } }, at), null);
});

test('the shared type filter adds every row of an enabled type, OR the per-twin set', () => {
  // Type only: every 'feeds' row, with no direction (its line takes the relationship's own colour).
  assert.deepEqual(relationshipEdges(rows, new Set(), new Set(['feeds'])), [
    { id: 1n, source: 'pump', target: 'tank', name: 'feeds' },
  ]);
  // Both: a row matched by the twin set keeps its direction and is listed once; a row matched
  // only by its type has none.
  assert.deepEqual(
    relationshipEdges(rows, new Set(['pump']), new Set(['controls', 'unrelated'])).map((e) => [
      e.id,
      e.direction,
    ]),
    [
      [1n, 'outgoing'],
      [2n, 'incoming'],
      [3n, undefined],
    ],
  );
  assert.deepEqual(relationshipEdges(rows, new Set(), new Set()), [], 'empty filter = none');
});

test('bundleEdges: both ends need a position; ends on one bubble pair draw once', () => {
  const edges = relationshipEdges(
    [
      ...rows,
      { relationshipId: 4n, sourceTwinId: 'pump2', targetTwinId: 'tank', name: 'feeds' },
      { relationshipId: 5n, sourceTwinId: 'pump', targetTwinId: 'pump2', name: 'feeds' },
    ],
    new Set(),
    new Set(['feeds', 'controls']),
  );
  // pump and pump2 sit in one cluster bubble; valve has no position.
  const placed = { pump: { lat: 1, lng: 1 }, pump2: { lat: 1, lng: 1 }, tank: { lat: 2, lng: 2 } };
  const bundles = bundleEdges(edges, null, (id) => placed[id] ?? null);
  assert.deepEqual(
    bundles.map((b) => [b.edge.id, b.edges.map((e) => e.id)]),
    [[1n, [1n, 4n]]],
    'valve->pump has no source position, pump->pump2 collapses to a point, 1 and 4 bundle',
  );
});

test('bundleLanes: lines on one pair of points sit side by side, a lone line stays centred', () => {
  const at = { a: { lat: 1, lng: 1 }, b: { lat: 2, lng: 2 }, c: { lat: 3, lng: 3 } };
  const bundle = (from, to, name, direction) => {
    const edge = { id: 0n, source: from, target: to, name, direction };
    return { a: at[from], b: at[to], edge, edges: [edge] };
  };
  const lanes = bundleLanes([
    bundle('a', 'b', 'feeds', 'outgoing'),
    bundle('b', 'a', 'feeds', 'incoming'),
    bundle('a', 'c', 'feeds', 'outgoing'),
  ]);
  // Two on a-b: half a gap each side. b->a is drawn the other way round, so its sign flips:
  // both offsets land on opposite sides of the a-b axis, never on the same one.
  assert.deepEqual(lanes, [0.5, 0.5, 0]);

  const three = bundleLanes([
    bundle('a', 'b', 'controls', 'outgoing'),
    bundle('a', 'b', 'feeds', 'outgoing'),
    bundle('a', 'b', 'monitors', 'outgoing'),
  ]);
  assert.deepEqual(three, [-1, 0, 1]);
  // Order by name, not by arrival: a redraw with the rows reordered keeps each line in its lane.
  const reordered = bundleLanes([
    bundle('a', 'b', 'monitors', 'outgoing'),
    bundle('a', 'b', 'controls', 'outgoing'),
    bundle('a', 'b', 'feeds', 'outgoing'),
  ]);
  assert.deepEqual(reordered, [1, -1, 0]);

  // Lines shown by their type have no direction: they bundle and take lanes by name alone.
  assert.deepEqual(
    bundleLanes([bundle('a', 'b', 'monitors'), bundle('b', 'a', 'controls')]),
    [0.5, 0.5],
  );
  const typeOnly = { id: 0n, source: 'a', target: 'b', name: 'feeds' };
  const twice = bundleEdges([typeOnly, { ...typeOnly, id: 1n }], null, (id) => at[id]);
  assert.deepEqual(
    twice.map((b) => b.edges.length),
    [2],
  );
});

test('a line with a direction is orange out and teal in over any base layer', () => {
  for (const dark of [true, false]) {
    assert.deepEqual(relationshipLineStyle({ name: 'feeds', direction: 'outgoing' }, dark), {
      color: RELATIONSHIP_DIRECTION_COLORS.outgoing,
      casing: null,
    });
    assert.deepEqual(relationshipLineStyle({ name: 'feeds', direction: 'incoming' }, dark), {
      color: RELATIONSHIP_DIRECTION_COLORS.incoming,
      casing: null,
    });
  }
});

test('a line with no direction: the pale name colour over dark imagery, a darker one on a white casing over light tiles', () => {
  for (const name of ['feeds', 'contains', 'HasConnection', 'länk🔗']) {
    assert.deepEqual(relationshipLineStyle({ name }, true), {
      color: relationshipColor(name),
      casing: null,
    });
    assert.deepEqual(relationshipLineStyle({ name }, false), {
      color: `hsl(${relationshipHue(name)}, 50%, 30%)`,
      casing: '#ffffff',
    });
  }
});

// WCAG 2 contrast, as the map draws a line: an sRGB colour (8-bit channels) blended at the line's
// 0.85 opacity over what is under it.
const hslToRgb = (h, s, l) => {
  const f = (n) => {
    const k = (n + h / 30) % 12;
    const a = s * Math.min(l, 1 - l);
    return Math.round(255 * (l - a * Math.max(-1, Math.min(k - 3, 9 - k, 1))));
  };
  return [f(0), f(8), f(4)];
};
const hexToRgb = (hex) => [1, 3, 5].map((i) => parseInt(hex.slice(i, i + 2), 16));
const over = (top, under, alpha) =>
  top.map((c, i) => Math.round(alpha * c + (1 - alpha) * under[i]));
const luminance = (rgb) => {
  const [r, g, b] = rgb.map((c) => {
    const v = c / 255;
    return v <= 0.04045 ? v / 12.92 : ((v + 0.055) / 1.055) ** 2.4;
  });
  return 0.2126 * r + 0.7152 * g + 0.0722 * b;
};
const contrast = (x, y) => {
  const [a, b] = [luminance(x), luminance(y)].sort((p, q) => q - p);
  return (a + 0.05) / (b + 0.05);
};

test('over the light map tiles every hue keeps 3:1, on the street land colour and on its casing', () => {
  const land = hexToRgb('#f2efe9');
  const casing = over(hexToRgb('#ffffff'), land, 0.85);
  let worstLand = Infinity;
  let worstCasing = Infinity;
  for (let h = 0; h < 360; h++) {
    const line = hslToRgb(h, 0.5, 0.3);
    worstLand = Math.min(worstLand, contrast(over(line, land, 0.85), land));
    worstCasing = Math.min(worstCasing, contrast(over(line, casing, 0.85), casing));
  }
  assert.ok(worstLand >= 3, `on land: ${worstLand.toFixed(2)}`);
  assert.ok(worstCasing >= 3, `on its casing: ${worstCasing.toFixed(2)}`);
  // The pale colour, which the light tiles get no more: about 1.3:1 at its worst there.
  let paleWorst = Infinity;
  for (let h = 0; h < 360; h++) {
    paleWorst = Math.min(paleWorst, contrast(over(hslToRgb(h, 0.3, 0.74), land, 0.85), land));
  }
  assert.ok(paleWorst < 1.5, `pale on land: ${paleWorst.toFixed(2)}`);
});
