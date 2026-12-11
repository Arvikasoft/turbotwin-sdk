// Unit tests for geoShape.ts: the Geospatial value <-> vertex list converter.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  describe,
  describeVertices,
  geoHighlightMessage,
  geoMenuRows,
  geoShapeLine,
  driveVertices,
  geoShapeMenuRows,
  geoShapeOf,
  groundSamplePoints,
  isClosedLine,
  partKindOf,
  partValues,
  partsOf,
  pathKey,
  storedGeoValue,
  toOverlayCoords,
  valueOf,
  verticesOf,
  withElevations,
  snappedIfUnchanged,
  resolveSnapMisses,
  snappedCount,
  batchSnapTargets,
  snappedPartsIfUnchanged,
  withPart,
  withoutPart,
} from './geoShape.ts';

const pos = (longitude, latitude, altitude = null) => ({ longitude, latitude, altitude });

test('LineString round trip: value -> vertices -> the same value', () => {
  const value = {
    tag: 'LineString',
    value: { coordinates: [pos(23.1, 65.5, 10), pos(23.2, 65.6, 12)] },
  };
  assert.deepEqual(valueOf('LineString', verticesOf(value)), value);
});

test('Point round trip, and a missing altitude stays none', () => {
  const value = { tag: 'Point', value: { coordinates: { longitude: 23.1, latitude: 65.52 } } };
  const verts = verticesOf(value);
  assert.deepEqual(verts, [{ lat: 65.52, lon: 23.1, elev: null }]);
  assert.deepEqual(valueOf('Point', verts), {
    tag: 'Point',
    value: { coordinates: pos(23.1, 65.52, null) },
  });
  assert.deepEqual(toOverlayCoords(verts), [{ latE7: 655200000, lonE7: 231000000 }]);
});

test('toOverlayCoords: integer wire units, elevMilli only with an altitude', () => {
  assert.deepEqual(toOverlayCoords([{ lat: 65.1234567, lon: -23.5, elev: 1.2345 }]), [
    { latE7: 651234567, lonE7: -235000000, elevMilli: 1235 },
  ]);
});

// A counter-clockwise unit square in lon/lat.
const ccw = [pos(0, 0, 1), pos(1, 0, 2), pos(1, 1, 3), pos(0, 1, 4)];

test('Polygon: a closed and an open stored ring read as the same open vertices', () => {
  const closed = { tag: 'Polygon', value: { rings: [{ positions: [...ccw, ccw[0]] }] } };
  const open = { tag: 'Polygon', value: { rings: [{ positions: ccw }] } };
  assert.equal(verticesOf(closed).length, 4);
  assert.deepEqual(verticesOf(closed), verticesOf(open));
  // Written back closed, so a closed ring round-trips exactly.
  assert.deepEqual(valueOf('Polygon', verticesOf(open)), closed);
  assert.equal(describe(open, 'Polygon'), 'Polygon · 4 vertices');
});

test('Polygon: a clockwise outline is written counter-clockwise', () => {
  const cw = [...ccw]
    .reverse()
    .map((p) => ({ lat: p.latitude, lon: p.longitude, elev: p.altitude }));
  const ring = valueOf('Polygon', cw).value.rings[0].positions;
  assert.equal(ring.length, 5);
  assert.deepEqual(ring[0], ring[4]);
  const area = ring.reduce((a, p, i) => {
    const q = ring[(i + 1) % ring.length];
    return a + (p.longitude * q.latitude - q.longitude * p.latitude);
  }, 0);
  assert.ok(area > 0, 'counter-clockwise');
});

test('partsOf reads all six variants', () => {
  const ring = { positions: ccw };
  const n = (value) => partsOf(value).map((part) => part.length);
  assert.deepEqual(n({ tag: 'Point', value: { coordinates: ccw[0] } }), [1]);
  assert.deepEqual(n({ tag: 'MultiPoint', value: { coordinates: ccw } }), [1, 1, 1, 1]);
  assert.deepEqual(n({ tag: 'LineString', value: { coordinates: ccw } }), [4]);
  assert.deepEqual(n({ tag: 'MultiLineString', value: { lineStrings: [ring, ring] } }), [4, 4]);
  assert.deepEqual(n({ tag: 'Polygon', value: { rings: [ring, ring] } }), [4, 4]);
  assert.deepEqual(
    n({ tag: 'MultiPolygon', value: { polygons: [{ rings: [ring] }, { rings: [ring, ring] }] } }),
    [4, 4, 4],
  );
  assert.deepEqual(partsOf(null), []);
  assert.equal(verticesOf({ tag: 'MultiPoint', value: { coordinates: ccw } }), null);
});

test('describe: the row labels', () => {
  const line = { tag: 'LineString', value: { coordinates: ccw } };
  assert.equal(describe(line, 'LineString'), 'LineString · 4 vertices');
  const loop = { tag: 'LineString', value: { coordinates: [...ccw, ccw[0]] } };
  assert.equal(describe(loop, 'LineString'), 'LineString · closed · 4 vertices');
  assert.equal(describe(null, 'Polygon'), 'Polygon · not set');
  assert.equal(
    describe(
      { tag: 'MultiPolygon', value: { polygons: [{ rings: [] }, { rings: [] }] } },
      'MultiPolygon',
    ),
    'MultiPolygon · 2 parts',
  );
  assert.equal(
    describe({ tag: 'Point', value: { coordinates: pos(23.1, 65.5234) } }, 'Point'),
    'Point · 65.52, 23.10',
  );
  assert.equal(describeVertices('LineString', 1), 'LineString · 1 vertex');
  assert.equal(describeVertices('LineString', null), 'LineString · not set');
});

test('geoMenuRows: one row per property; lines, polygons and the Multi* kinds draw, disabled rows last', () => {
  const drawn = [];
  const rows = geoMenuRows(
    [
      { propertyName: 'geopoint', kind: 'Point', vertexCount: null },
      { propertyName: 'geoline', kind: 'LineString', vertexCount: 5 },
      { propertyName: 'geopoly', kind: 'Polygon', vertexCount: null },
      { propertyName: 'geomultipoly', kind: 'MultiPolygon', vertexCount: null, partCount: 2 },
      { propertyName: 'geomultiline', kind: 'MultiLineString', vertexCount: null },
    ],
    (p, kind, mode) => drawn.push([p.propertyName, kind, mode]),
  );
  // One row per property, the greyed rows last.
  assert.deepEqual(
    rows.map((r) => [r.label, r.meta, r.verb, !!r.disabled]),
    [
      ['geoline', 'LineString · 5 vertices', 'Redraw', false],
      ['geopoly', 'Polygon · not set', 'Draw', false],
      ['geomultipoly', 'MultiPolygon · 2 parts', 'Add', false],
      ['geomultiline', 'MultiLineString · not set', 'Add', false],
      ['geopoint', 'Point · not set, edit in the details panel', 'Pick', true],
    ],
  );
  rows[1].run();
  rows[0].run();
  rows[2].run();
  rows[3].run();
  assert.deepEqual(
    drawn,
    [
      ['geopoly', 'polygon', 'new'],
      ['geoline', 'line', 'new'],
      ['geomultipoly', 'polygon', 'new'],
      ['geomultiline', 'line', 'new'],
    ],
    'a Multi* row adds a part of its part kind',
  );
});

test('geoMenuRows: a filled property with its vertices edits in place, one row only', () => {
  const armed = [];
  const line = {
    propertyName: 'geoline',
    kind: 'LineString',
    vertexCount: 2,
    vertices: [
      { lat: 65.5, lon: 23.1, elev: 12 },
      { lat: 65.6, lon: 23.2, elev: 13 },
    ],
  };
  const rows = geoMenuRows([line], (p, kind, mode) => armed.push([p.propertyName, kind, mode]));
  assert.deepEqual(
    rows.map((r) => [r.label, r.meta, r.verb, !!r.disabled]),
    [['geoline', 'LineString · 2 vertices', 'Edit', false]],
  );
  rows[0].run();
  assert.deepEqual(armed, [['geoline', 'line', 'edit']]);
});

test('geoMenuRows: below protocol 13 the one row redraws and says why', () => {
  const armed = [];
  const poly = {
    propertyName: 'geopoly',
    kind: 'Polygon',
    vertexCount: 3,
    vertices: [
      { lat: 0, lon: 0 },
      { lat: 0, lon: 1 },
      { lat: 1, lon: 1 },
    ],
  };
  const rows = geoMenuRows([poly], (p, kind, mode) => armed.push(mode), false);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].verb, 'Redraw');
  assert.equal(!!rows[0].disabled, false);
  assert.equal(rows[0].meta, 'Polygon · 3 vertices · Viewer too old to edit in place');
  rows[0].run();
  assert.deepEqual(armed, ['new']);
});

test('geoMenuRows: with onPick a Point row picks, and says where the point is', () => {
  const picked = [];
  const rows = geoMenuRows(
    [
      { propertyName: 'pump', kind: 'Point', vertexCount: null },
      {
        propertyName: 'gate',
        kind: 'Point',
        vertexCount: 1,
        vertices: [{ lat: 65.5234, lon: 23.1, elev: 3 }],
      },
      { propertyName: 'geomultipoint', kind: 'MultiPoint', vertexCount: null, partCount: 1 },
    ],
    () => {},
    true,
    (p) => picked.push(p.propertyName),
  );
  assert.deepEqual(
    rows.map((r) => [r.label, r.meta, r.verb, !!r.disabled]),
    [
      ['pump', 'Point · not set', 'Pick', false],
      ['gate', 'Point · 65.52, 23.10', 'Pick', false],
      ['geomultipoint', 'MultiPoint · 1 part', 'Pick', false],
    ],
  );
  rows[0].run();
  rows[1].run();
  rows[2].run();
  assert.deepEqual(picked, ['pump', 'gate', 'geomultipoint'], 'a MultiPoint row picks a new point');
  const without = geoMenuRows(
    [{ propertyName: 'geomultipoint', kind: 'MultiPoint', vertexCount: null }],
    () => {},
  );
  assert.deepEqual(
    without.map((r) => [r.meta, r.verb, !!r.disabled]),
    [['MultiPoint · not set, edit in the details panel', 'Pick', true]],
    'without onPick it is listed disabled, as a Point is',
  );
});

test('geoMenuRows: a Multi* with parts is one row that opens its parts, Add last; removes on parts and set values', () => {
  const armed = [];
  const removed = [];
  const props = [
    { propertyName: 'geopoint', kind: 'Point', vertexCount: null },
    {
      propertyName: 'geomultiline',
      kind: 'MultiLineString',
      vertexCount: null,
      partCount: 2,
      parts: [
        [
          { lat: 0, lon: 0 },
          { lat: 0, lon: 1 },
        ],
        [
          { lat: 1, lon: 0 },
          { lat: 1, lon: 1 },
          { lat: 1, lon: 2 },
        ],
      ],
    },
    {
      propertyName: 'geoline',
      kind: 'LineString',
      vertexCount: 2,
      vertices: [
        { lat: 2, lon: 0 },
        { lat: 2, lon: 1 },
      ],
    },
    {
      propertyName: 'pumps',
      kind: 'MultiPoint',
      vertexCount: null,
      partCount: 1,
      parts: [[{ lat: 65.5234, lon: 23.1 }]],
    },
    { propertyName: 'geomultipoly', kind: 'MultiPolygon', vertexCount: null },
    { propertyName: 'gate', kind: 'Point', vertexCount: 1, vertices: [{ lat: 1, lon: 2 }] },
  ];
  const rows = geoMenuRows(
    props,
    (p, kind, mode) =>
      armed.push([p.propertyName, kind, mode, p.partCount, p.vertices?.length ?? 0]),
    true,
    (p) => armed.push([p.propertyName, 'pick', p.partCount]),
    {
      onRemovePart: (p, part) => removed.push([p.propertyName, part]),
      onDeleteValue: (p) => removed.push([p.propertyName]),
    },
  );
  // One top-level row per property; a Multi* with parts opens its parts.
  assert.deepEqual(
    rows.map((r) => [r.label, r.meta, r.verb, r.remove?.label, r.caption]),
    [
      ['geopoint', 'Point · not set', 'Pick', undefined, undefined],
      ['geomultiline', 'MultiLineString · 2 parts', undefined, undefined, 'geomultiline · 2 parts'],
      ['geoline', 'LineString · 2 vertices', 'Edit', 'Delete value', undefined],
      ['pumps', 'MultiPoint · 1 part', undefined, undefined, 'pumps · 1 part'],
      ['geomultipoly', 'MultiPolygon · not set', 'Add', undefined, undefined],
      ['gate', 'Point · 1.00, 2.00', 'Pick', 'Delete value', undefined],
    ],
    'one row per property, in property order; an unset Multi* is its flat Add row',
  );
  assert.deepEqual(
    rows.map((r) => r.items?.map((i) => [i.label, i.meta, i.verb, i.remove?.label])),
    [
      undefined,
      [
        ['part 1', 'LineString · 2 vertices', 'Edit', 'Remove part 1'],
        ['part 2', 'LineString · 3 vertices', 'Edit', 'Remove part 2'],
        ['Add part', 'MultiLineString · 2 parts', 'Add', undefined],
      ],
      undefined,
      [
        ['point 1', 'Point · 65.52, 23.10', 'Pick', 'Remove point 1'],
        ['Pick new point', 'MultiPoint · 1 part', 'Pick', undefined],
      ],
      undefined,
      undefined,
    ],
    'the parts in part order, the Add row last',
  );
  // A row with items opens them; the menu runs its leaves.
  const leaves = rows.flatMap((r) => r.items ?? [r]);
  for (const r of [rows, ...rows.map((r) => r.items ?? [])]) {
    assert.equal(new Set(r.map((i) => i.key)).size, r.length, 'unique keys per level');
  }
  leaves.forEach((r) => r.run());
  assert.deepEqual(armed, [
    ['geopoint', 'pick', undefined],
    ['geomultiline', 'line', 'edit', 0, 2],
    ['geomultiline', 'line', 'edit', 1, 3],
    ['geomultiline', 'line', 'new', 2, 0],
    ['geoline', 'line', 'edit', undefined, 2],
    ['pumps', 'pick', 0],
    ['pumps', 'pick', 1],
    ['geomultipoly', 'polygon', 'new', undefined, 0],
    ['gate', 'pick', undefined],
  ]);
  leaves.forEach((r) => r.remove?.run());
  assert.deepEqual(removed, [
    ['geomultiline', 0],
    ['geomultiline', 1],
    ['geoline'],
    ['pumps', 0],
    ['gate'],
  ]);
});

test('geoMenuRows: without the remove callbacks no row has a remove, and a greyed property stays last', () => {
  const props = [
    { propertyName: 'gate', kind: 'Point', vertexCount: 1, vertices: [{ lat: 1, lon: 2 }] },
    {
      propertyName: 'geomultiline',
      kind: 'MultiLineString',
      vertexCount: null,
      partCount: 1,
      parts: [
        [
          { lat: 0, lon: 0 },
          { lat: 0, lon: 1 },
        ],
      ],
    },
    { propertyName: 'geopoly', kind: 'Polygon', vertexCount: null },
  ];
  const rows = geoMenuRows(props, () => {});
  assert.deepEqual(
    rows.map((r) => [r.label, r.verb, !!r.disabled, 'remove' in r]),
    [
      ['geomultiline', undefined, false, false],
      ['geopoly', 'Draw', false, false],
      ['gate', 'Pick', true, false],
    ],
  );
  assert.deepEqual(
    rows[0].items.map((r) => [r.label, r.verb, 'remove' in r]),
    [
      ['part 1', 'Edit', false],
      ['Add part', 'Add', false],
    ],
    'no remove on a part without onRemovePart',
  );
  const withDelete = geoMenuRows(props, () => {}, true, undefined, { onDeleteValue: () => {} });
  assert.equal(
    withDelete.find((r) => r.label === 'gate').remove,
    undefined,
    'a greyed row offers no delete',
  );
  assert.equal(
    withDelete.find((r) => r.label === 'geopoly').remove,
    undefined,
    'an unset value has nothing to delete',
  );
});

test('geoMenuRows: hovering a row lights its property, a part row its part, an Add row nothing', () => {
  const line = [
    { lat: 0, lon: 0 },
    { lat: 0, lon: 1 },
  ];
  const props = [
    { propertyName: 'geoline', kind: 'LineString', vertexCount: 2, vertices: line },
    { propertyName: 'gate', kind: 'Point', vertexCount: null },
    {
      propertyName: 'geomultiline',
      kind: 'MultiLineString',
      vertexCount: null,
      partCount: 2,
      parts: [line, line],
    },
    { propertyName: 'zones', kind: 'MultiPolygon', vertexCount: null },
  ];
  const lit = [];
  const onHover = (p, part, on) => lit.push([p.propertyName, part, on]);
  const rows = geoMenuRows(
    props,
    () => {},
    true,
    () => {},
    { onHover },
  );
  const by = (label) => rows.find((r) => r.label === label);
  by('geoline').hover(true);
  by('geoline').hover(false);
  by('gate').hover(true);
  by('geomultiline').hover(true);
  const multi = by('geomultiline').items;
  multi[1].hover(true);
  assert.deepEqual(lit, [
    ['geoline', null, true],
    ['geoline', null, false],
    ['gate', null, true],
    ['geomultiline', null, true],
    ['geomultiline', 1, true],
  ]);
  assert.equal(multi.at(-1).label, 'Add part');
  assert.equal(multi.at(-1).hover, undefined, 'the Add row stands for nothing');
  assert.equal(by('zones').hover, undefined, 'an unset Multi* is its Add row');
  const plain = geoMenuRows(
    props,
    () => {},
    true,
    () => {},
  );
  assert.ok(
    plain.flatMap((r) => [r, ...(r.items ?? [])]).every((r) => r.hover === undefined),
    'without onHover no row hovers',
  );
});

test('pathKey: the ring the viewer reports and the value stored from it are the same path', () => {
  // Clockwise, closed, as the viewer reports it: valueOf rewinds and the store reads it open.
  const reported = [
    { lat: 65.5, lon: 23.1, elev: 10 },
    { lat: 65.6, lon: 23.1, elev: 11 },
    { lat: 65.6, lon: 23.2, elev: 12 },
    { lat: 65.5, lon: 23.1, elev: 10 },
  ];
  const stored = toOverlayCoords(verticesOf(valueOf('Polygon', reported)));
  assert.equal(pathKey('polygon', toOverlayCoords(reported)), pathKey('polygon', stored));
  const moved = stored.map((c, i) => (i === 1 ? { ...c, latE7: c.latE7 + 1 } : c));
  assert.notEqual(
    pathKey('polygon', stored),
    pathKey('polygon', moved),
    'a moved vertex is a new path',
  );
  const heights = stored.map((c) => ({ ...c, elevMilli: 0 }));
  assert.equal(pathKey('polygon', stored), pathKey('polygon', heights), 'heights are left out');
  const lineCoords = toOverlayCoords(reported.slice(0, 3));
  assert.notEqual(
    pathKey('line', lineCoords),
    pathKey('line', [...lineCoords].reverse()),
    'a line keeps its direction',
  );
  assert.notEqual(pathKey('line', lineCoords), pathKey('polygon', lineCoords));
});

test('closed LineString: opened for editing, written back closed with the exact first position', () => {
  const tri = [pos(0, 0, 1), pos(1, 0, 2), pos(1, 1, 3)];
  // The closing position may differ from the first in altitude: lat/lon decide.
  const value = { tag: 'LineString', value: { coordinates: [...tri, pos(0, 0, 9)] } };
  assert.ok(isClosedLine(value));
  const verts = verticesOf(value);
  assert.equal(verts.length, 3, 'one vertex per distinct position');
  assert.deepEqual(valueOf('LineString', verts, { closed: true }), {
    tag: 'LineString',
    value: { coordinates: [...tri, tri[0]] },
  });
  assert.deepEqual(valueOf('LineString', verts), {
    tag: 'LineString',
    value: { coordinates: tri },
  });
});

test('closed LineString: A, B, A is an out and back line, not closed', () => {
  const value = { tag: 'LineString', value: { coordinates: [pos(0, 0), pos(1, 1), pos(0, 0)] } };
  assert.equal(isClosedLine(value), false);
  assert.equal(verticesOf(value).length, 3);
  assert.equal(describe(value, 'LineString'), 'LineString · 3 vertices');
  assert.equal(
    isClosedLine({ tag: 'Polygon', value: { rings: [{ positions: [...ccw, ccw[0]] }] } }),
    false,
  );
});

// ── Multi* parts: each part is a single shape, written back into the whole value ──

const v = (lat, lon, elev = null) => ({ lat, lon, elev });
const vertsOf = (value) => partValues(value).map(verticesOf);

test('partKindOf: the single-shape kind of a Multi* part, null for the rest', () => {
  assert.equal(partKindOf('MultiPoint'), 'Point');
  assert.equal(partKindOf('MultiLineString'), 'LineString');
  assert.equal(partKindOf('MultiPolygon'), 'Polygon');
  assert.equal(partKindOf('Polygon'), null);
  assert.equal(partKindOf('Point'), null);
});

test('every Multi* variant through append, replace and remove round-trips to the same parts', () => {
  const cases = [
    ['MultiPoint', [[v(65.1, 23.1, 1)], [v(65.2, 23.2)], [v(65.3, 23.3, 3)]]],
    [
      'MultiLineString',
      [
        [v(65.1, 23.1, 1), v(65.2, 23.2, 2)],
        [v(65.3, 23.3), v(65.4, 23.4), v(65.5, 23.5)],
        [v(66, 24), v(66.1, 24.1)],
      ],
    ],
    [
      'MultiPolygon',
      [
        [v(0, 0, 1), v(0, 1, 2), v(1, 1, 3)],
        [v(2, 2), v(2, 3), v(3, 3), v(3, 2)],
        [v(5, 5), v(5, 6), v(6, 6)],
      ],
    ],
  ];
  for (const [kind, [a, b, c]] of cases) {
    // Append from nothing, one part at a time (index = the part count).
    let value = withPart(null, kind, 0, a);
    value = withPart(value, kind, 1, b);
    assert.equal(value.tag, kind);
    assert.deepEqual(vertsOf(value), [a, b], `${kind}: appended`);
    assert.equal(describe(value, kind), `${kind} · 2 parts`);
    // Replace keeps the others; the stored form reads back as the same vertices.
    value = withPart(value, kind, 0, c);
    assert.deepEqual(vertsOf(value), [c, b], `${kind}: replaced`);
    assert.deepEqual(
      withPart(value, kind, 1, b),
      value,
      `${kind}: rewriting a part as read changes nothing`,
    );
    // Remove.
    assert.deepEqual(vertsOf(withoutPart(value, kind, 0)), [b], `${kind}: removed`);
    assert.deepEqual(withoutPart(value, kind, 5), value, `${kind}: no such part, no change`);
    assert.equal(describe(withoutPart(value, kind, 0), kind), `${kind} · 1 part`);
  }
});

test('withPart: a MultiPoint part is one vertex, a polygon part a closed counter-clockwise ring', () => {
  const points = withPart(null, 'MultiPoint', 0, [v(65.5, 23.1, 4), v(1, 1)]);
  assert.deepEqual(points, { tag: 'MultiPoint', value: { coordinates: [pos(23.1, 65.5, 4)] } });
  // A clockwise triangle, open, as a scene reports it.
  const poly = withPart(null, 'MultiPolygon', 0, [v(0, 0), v(1, 1), v(0, 1)]);
  const ring = poly.value.polygons[0].rings[0].positions;
  assert.equal(ring.length, 4, 'closed');
  assert.deepEqual(ring[0], ring[3]);
  const area = ring.reduce((s, p, i) => {
    const q = ring[(i + 1) % ring.length];
    return s + (p.longitude * q.latitude - q.longitude * p.latitude);
  }, 0);
  assert.ok(area > 0, 'counter-clockwise');
});

test('withPart: a replaced polygon part keeps its holes; another kind or no value is no parts', () => {
  const hole = { positions: [pos(0.2, 0.2), pos(0.4, 0.2), pos(0.4, 0.4), pos(0.2, 0.2)] };
  const holed = {
    tag: 'MultiPolygon',
    value: { polygons: [{ rings: [{ positions: [...ccw, ccw[0]] }, hole] }] },
  };
  const moved = withPart(holed, 'MultiPolygon', 0, [v(0, 0), v(0, 2), v(2, 2), v(2, 0)]);
  assert.equal(moved.value.polygons[0].rings.length, 2);
  assert.deepEqual(moved.value.polygons[0].rings[1], hole);
  assert.equal(describe(holed, 'MultiPolygon'), 'MultiPolygon · 1 part');
  const line = { tag: 'LineString', value: { coordinates: [pos(0, 0), pos(1, 1)] } };
  assert.deepEqual(vertsOf(withPart(line, 'MultiLineString', 3, [v(1, 1), v(2, 2)])), [
    [v(1, 1), v(2, 2)],
  ]);
  assert.deepEqual(partValues(line), []);
  assert.throws(() => withPart(null, 'LineString', 0, []), /no parts/);
});

test('withPart: a closed part of a MultiLineString round-trips closed, the others stay open', () => {
  const open = [v(0, 0), v(1, 1)];
  const loop = [v(0, 0, 1), v(0, 1, 2), v(1, 1, 3)];
  let value = withPart(null, 'MultiLineString', 0, open);
  value = withPart(value, 'MultiLineString', 1, loop, { closed: true });
  const parts = partValues(value);
  assert.deepEqual(parts.map(isClosedLine), [false, true]);
  assert.equal(parts[1].value.coordinates.length, 4);
  assert.deepEqual(parts[1].value.coordinates[3], parts[1].value.coordinates[0]);
  assert.deepEqual(vertsOf(value), [open, loop]);
  assert.deepEqual(
    withPart(value, 'MultiLineString', 1, vertsOf(value)[1], { closed: true }),
    value,
    'rewriting the closed part as read changes nothing',
  );
});

test('storedGeoValue: the property row value, null when unset or not geospatial', () => {
  const line = { tag: 'LineString', value: { coordinates: [pos(0, 0), pos(1, 1)] } };
  const rows = [
    { twinId: 't1', name: 'label', value: { tag: 'Json', value: '{}' } },
    { twinId: 't1', name: 'geoline', value: { tag: 'Geospatial', value: line } },
  ];
  assert.equal(storedGeoValue(rows, 't1', 'geoline'), line);
  assert.equal(storedGeoValue(rows, 't1', 'label'), null);
  assert.equal(storedGeoValue(rows, 't2', 'geoline'), null);
});

test('geoShapeMenuRows: a single shape is its submenu row, then Properties', () => {
  const armed = [];
  const line = {
    propertyName: 'geoline',
    kind: 'LineString',
    vertexCount: 2,
    vertices: [
      { lat: 65.5, lon: 23.1 },
      { lat: 65.6, lon: 23.2 },
    ],
  };
  const rows = geoShapeMenuRows(line, null, {
    onDraw: (p, kind, mode) => armed.push([p.propertyName, kind, mode, p.partCount]),
    onProperties: () => armed.push('properties'),
    onRemovePart: () => armed.push('remove'),
  });
  assert.deepEqual(
    rows.map((r) => [r.key, r.label, !!r.disabled]),
    [
      ['shape', 'Edit', false],
      ['properties', 'Properties', false],
    ],
    'no part rows for a single shape',
  );
  rows.forEach((r) => r.run());
  assert.deepEqual(armed, [['geoline', 'line', 'edit', undefined], 'properties']);
  assert.equal(geoShapeLine(line, null), 'geoline · LineString · 2 vertices');
  assert.deepEqual(
    geoShapeMenuRows(line, null, { onProperties: () => {} }).map((r) => r.key),
    ['properties'],
    'a reader gets Properties only',
  );
});

test('geoShapeMenuRows: a Multi* part edits THAT part, adds a part, removes it', () => {
  const armed = [];
  const multi = {
    propertyName: 'geomultiline',
    kind: 'MultiLineString',
    vertexCount: null,
    partCount: 2,
    parts: [
      [
        { lat: 0, lon: 0 },
        { lat: 0, lon: 1 },
      ],
      [
        { lat: 1, lon: 0 },
        { lat: 1, lon: 1 },
        { lat: 1, lon: 2 },
      ],
    ],
  };
  const rows = geoShapeMenuRows(multi, 1, {
    onDraw: (p, kind, mode) => armed.push([kind, mode, p.partCount, p.vertices?.length ?? 0]),
    onRemovePart: () => armed.push('remove'),
    onProperties: () => {},
  });
  assert.deepEqual(
    rows.map((r) => [r.key, r.label]),
    [
      ['shape', 'Edit part 2'],
      ['add', 'Add part'],
      ['remove', 'Remove part 2'],
      ['properties', 'Properties'],
    ],
  );
  rows.slice(0, 3).forEach((r) => r.run());
  assert.deepEqual(
    armed,
    [['line', 'edit', 1, 3], ['line', 'new', 2, 0], 'remove'],
    'the edit targets part 1 with its vertices; Add targets the part count',
  );
  assert.equal(geoShapeLine(multi, 1), 'geomultiline · MultiLineString · part 2 · 3 vertices');

  const picked = [];
  const points = {
    propertyName: 'pumps',
    kind: 'MultiPoint',
    vertexCount: null,
    partCount: 1,
    parts: [[{ lat: 65.5234, lon: 23.1 }]],
  };
  const pointRows = geoShapeMenuRows(points, 0, {
    onDraw: () => {},
    onPick: (p) => picked.push(p.partCount),
  });
  assert.deepEqual(
    pointRows.map((r) => [r.label, r.verb]),
    [
      ['Pick point 1', 'Pick'],
      ['Pick new point', 'Pick'],
    ],
  );
  pointRows.forEach((r) => r.run());
  assert.deepEqual(picked, [0, 1], 'a MultiPoint part is a pick of that point');
  assert.equal(geoShapeLine(points, 0), 'pumps · MultiPoint · point 1 · 65.52, 23.10');
});

test('geoShapeMenuRows: an armed edit shows its Done row and disables the authoring rows', () => {
  const done = [];
  const rows = geoShapeMenuRows(
    { propertyName: 'geopoly', kind: 'Polygon', vertexCount: null },
    null,
    {
      onDraw: () => done.push('draw'),
      onProperties: () => done.push('properties'),
      armed: { label: 'Done editing geoline', run: () => done.push('done') },
    },
  );
  assert.deepEqual(
    rows.map((r) => [r.key, r.label, !!r.disabled, r.meta]),
    [
      ['done', 'Done editing geoline', false, undefined],
      ['shape', 'Draw', true, 'Finish the edit first'],
      ['properties', 'Properties', false, undefined],
    ],
  );
  rows[0].run();
  assert.deepEqual(done, ['done']);
});

test('geoShapeMenuRows: Delete value on a set single shape only, disabled while an edit is armed', () => {
  const done = [];
  const line = { propertyName: 'geoline', kind: 'LineString', vertexCount: 2, vertices: [] };
  const actions = { onDraw: () => {}, onDeleteValue: () => done.push('delete') };
  const rows = geoShapeMenuRows(line, null, actions);
  assert.deepEqual(
    rows.map((r) => [r.key, r.label]),
    [
      ['shape', 'Edit'],
      ['delete', 'Delete value'],
    ],
  );
  rows[1].run();
  assert.deepEqual(done, ['delete']);
  assert.deepEqual(
    geoShapeMenuRows({ ...line, vertexCount: null }, null, actions).map((r) => r.key),
    ['shape'],
    'nothing to delete on an unset value',
  );
  const multi = {
    propertyName: 'geomultiline',
    kind: 'MultiLineString',
    vertexCount: null,
    partCount: 1,
    parts: [[]],
  };
  assert.deepEqual(
    geoShapeMenuRows(multi, 0, actions).map((r) => r.key),
    ['shape', 'add'],
    'a part removes the part, not the value',
  );
  const armed = geoShapeMenuRows(line, null, {
    ...actions,
    armed: { label: 'Done', run: () => {} },
  });
  assert.deepEqual(
    armed.map((r) => [r.key, !!r.disabled]),
    [
      ['done', false],
      ['shape', true],
      ['delete', true],
    ],
  );
});

test('geoShapeOf: the property of a right-clicked shape, with the part only for Multi*', () => {
  const props = [
    { propertyName: 'geoline', kind: 'LineString', vertexCount: 2 },
    { propertyName: 'geomultiline', kind: 'MultiLineString', vertexCount: null, partCount: 2 },
  ];
  assert.deepEqual(geoShapeOf(props, 'geomultiline', 1), { property: props[1], part: 1 });
  assert.deepEqual(
    geoShapeOf(props, 'geoline', 0),
    { property: props[0], part: null },
    'the map draws a single shape as part 0',
  );
  assert.equal(geoShapeOf(props, 'gone'), null);
});

test('geoHighlightMessage: a property, one part, or the bare clear', () => {
  assert.deepEqual(geoHighlightMessage({ twinId: 't1', propertyName: 'geoline', part: null }), {
    type: 'setGeoHighlight',
    twinId: 't1',
    propertyName: 'geoline',
  });
  assert.deepEqual(geoHighlightMessage({ twinId: 't1', propertyName: 'roads' }), {
    type: 'setGeoHighlight',
    twinId: 't1',
    propertyName: 'roads',
  });
  assert.deepEqual(geoHighlightMessage({ twinId: 't1', propertyName: 'roads', part: 0 }), {
    type: 'setGeoHighlight',
    twinId: 't1',
    propertyName: 'roads',
    part: 0,
  });
  assert.deepEqual(geoHighlightMessage(null), { type: 'setGeoHighlight' });
});

test('geoShapeMenuRows: one Drive row on a line with elevations, only with onDrive', () => {
  const driven = [];
  const line = {
    propertyName: 'haulroad',
    kind: 'LineString',
    vertexCount: 3,
    vertices: [
      { lat: 65.5, lon: 23.1, elev: 300 },
      { lat: 65.6, lon: 23.2, elev: 310 },
      { lat: 65.7, lon: 23.2, elev: 320 },
    ],
    closed: true,
  };
  const onDrive = (p, part, reverse) => driven.push([p.propertyName, part, reverse]);
  const rows = geoShapeMenuRows(line, null, { onDrive, onProperties: () => {} });
  assert.deepEqual(
    rows.map((r) => [r.key, r.label, !!r.disabled, r.meta]),
    [
      ['drive', 'Drive', false, undefined],
      ['properties', 'Properties', false, undefined],
    ],
  );
  assert.deepEqual(
    rows[0].items.map((r) => [r.key, r.label]),
    [
      ['drive-start', 'From start'],
      ['drive-end', 'From end'],
    ],
    'the direction is picked in its submenu',
  );
  rows[0].items.forEach((r) => r.run());
  assert.deepEqual(driven, [
    ['haulroad', null, false],
    ['haulroad', null, true],
  ]);
  assert.equal(driveVertices(line, null).length, 4, 'a closed line drives back to its start');
  assert.deepEqual(driveVertices(line, null)[3], line.vertices[0]);

  assert.deepEqual(
    geoShapeMenuRows(line, null, { onProperties: () => {} }).map((r) => r.key),
    ['properties'],
    'no onDrive, no drive rows',
  );
  const point = { propertyName: 'p', kind: 'Point', vertexCount: 1, vertices: [line.vertices[0]] };
  const area = { ...line, propertyName: 'a', kind: 'Polygon', closed: undefined };
  for (const p of [point, area]) {
    assert.deepEqual(geoShapeMenuRows(p, null, { onDrive }), [], `${p.kind}: no drive rows`);
  }
});

test('geoShapeMenuRows: the Drive row is disabled without elevation, short, or while armed', () => {
  const run = () => {};
  const flat = {
    propertyName: 'geoline',
    kind: 'LineString',
    vertexCount: 2,
    vertices: [
      { lat: 65.5, lon: 23.1, elev: 300 },
      { lat: 65.6, lon: 23.2, elev: null },
    ],
  };
  const one = { ...flat, vertexCount: 1, vertices: [flat.vertices[0]] };
  const none = { ...flat, vertexCount: null, vertices: undefined };
  for (const p of [flat, one, none]) {
    assert.deepEqual(
      geoShapeMenuRows(p, null, { onDrive: run }).map((r) => [
        r.key,
        !!r.disabled,
        r.meta,
        r.items,
      ]),
      [['drive', true, 'No elevation on this line', undefined]],
    );
  }
  const ok = { ...flat, vertices: [flat.vertices[0], { ...flat.vertices[1], elev: 1 }] };
  const armed = geoShapeMenuRows(ok, null, { onDrive: run, armed: { label: 'Done', run } });
  assert.deepEqual(
    armed.map((r) => [r.key, !!r.disabled, r.meta]),
    [
      ['done', false, undefined],
      ['drive', true, 'Finish the edit first'],
    ],
  );
});

test('geoShapeMenuRows: Drive on a MultiLineString targets the selected part', () => {
  const driven = [];
  const multi = {
    propertyName: 'geomultiline',
    kind: 'MultiLineString',
    vertexCount: null,
    partCount: 2,
    parts: [
      [
        { lat: 0, lon: 0, elev: null },
        { lat: 0, lon: 1, elev: null },
      ],
      [
        { lat: 1, lon: 0, elev: 5 },
        { lat: 1, lon: 1, elev: 6 },
        { lat: 1, lon: 2, elev: 7 },
      ],
    ],
  };
  const onDrive = (p, part, reverse) => driven.push([part, reverse]);
  const rows = geoShapeMenuRows(multi, 1, { onDrive });
  assert.deepEqual(
    rows.map((r) => [r.key, !!r.disabled]),
    [['drive', false]],
  );
  rows[0].items.forEach((r) => r.run());
  assert.deepEqual(driven, [
    [1, false],
    [1, true],
  ]);
  assert.deepEqual(driveVertices(multi, 1), multi.parts[1], 'only that part');
  assert.ok(geoShapeMenuRows(multi, 0, { onDrive })[0].disabled, 'part 1 has no elevation');
  assert.ok(
    !geoShapeMenuRows(multi, null, { onDrive }).some((r) => r.key.startsWith('drive')),
    'no part, no drive rows',
  );
});

test('groundSamplePoints / withElevations: a single line takes a height per vertex', () => {
  const line = {
    tag: 'LineString',
    value: { coordinates: [pos(23.1, 65.5), pos(23.2, 65.6, 99)] },
  };
  assert.deepEqual(groundSamplePoints(line, 'LineString', null), [
    { lat: 65.5, lon: 23.1 },
    { lat: 65.6, lon: 23.2 },
  ]);
  assert.deepEqual(withElevations(line, 'LineString', null, [10, 12]), {
    tag: 'LineString',
    value: { coordinates: [pos(23.1, 65.5, 10), pos(23.2, 65.6, 12)] },
  });
  assert.throws(() => withElevations(line, 'LineString', null, [10]), /1 heights for 2 points/);
  assert.equal(groundSamplePoints(line, 'Polygon', null), null, 'another kind: nothing to snap');
});

test('snappedIfUnchanged: writes the fresh value, or nothing when the shape moved meanwhile', () => {
  const line = {
    tag: 'LineString',
    value: { coordinates: [pos(23.1, 65.5), pos(23.2, 65.6)] },
  };
  const sampled = groundSamplePoints(line, 'LineString', null);
  assert.deepEqual(snappedIfUnchanged(line, 'LineString', null, sampled, [10, 12]), {
    tag: 'LineString',
    value: { coordinates: [pos(23.1, 65.5, 10), pos(23.2, 65.6, 12)] },
  });
  const moved = { tag: 'LineString', value: { coordinates: [pos(23.1, 65.5), pos(23.3, 65.6)] } };
  const longer = {
    tag: 'LineString',
    value: { coordinates: [...line.value.coordinates, pos(23.4, 65.7)] },
  };
  for (const fresh of [moved, longer, null]) {
    assert.equal(snappedIfUnchanged(fresh, 'LineString', null, sampled, [10, 12]), null);
  }
});

test('groundSamplePoints / withElevations: a closed ring samples its closing vertex once', () => {
  const ring = { tag: 'Polygon', value: { rings: [{ positions: [...ccw, ccw[0]] }] } };
  const points = groundSamplePoints(ring, 'Polygon', null);
  assert.equal(points.length, 4, 'the closing copy is not sampled');
  const snapped = withElevations(ring, 'Polygon', null, [5, 6, 7, 8]);
  assert.deepEqual(
    snapped.value.rings[0].positions.map((p) => p.altitude),
    [5, 6, 7, 8, 5],
    'the closing vertex takes the height of the first',
  );
});

test('groundSamplePoints / withElevations: a Multi* part alone, the other parts untouched', () => {
  const multi = {
    tag: 'MultiLineString',
    value: {
      lineStrings: [
        { positions: [pos(0, 0, 1), pos(0, 1, 1)] },
        { positions: [pos(1, 0), pos(1, 1), pos(1, 2)] },
      ],
    },
  };
  assert.deepEqual(groundSamplePoints(multi, 'MultiLineString', 1), [
    { lat: 0, lon: 1 },
    { lat: 1, lon: 1 },
    { lat: 2, lon: 1 },
  ]);
  assert.equal(groundSamplePoints(multi, 'MultiLineString', null), null, 'no part: nothing');
  assert.equal(groundSamplePoints(multi, 'MultiLineString', 2), null, 'no such part');
  assert.deepEqual(withElevations(multi, 'MultiLineString', 1, [3, 4, 5]), {
    tag: 'MultiLineString',
    value: {
      lineStrings: [
        { positions: [pos(0, 0, 1), pos(0, 1, 1)] },
        { positions: [pos(1, 0, 3), pos(1, 1, 4), pos(1, 2, 5)] },
      ],
    },
  });
});

test('groundSamplePoints / withElevations: a Point', () => {
  const point = { tag: 'Point', value: { coordinates: pos(23.1, 65.52) } };
  assert.deepEqual(groundSamplePoints(point, 'Point', null), [{ lat: 65.52, lon: 23.1 }]);
  assert.deepEqual(withElevations(point, 'Point', null, [42]), {
    tag: 'Point',
    value: { coordinates: pos(23.1, 65.52, 42) },
  });
});

test('geoShapeMenuRows: Snap to ground after the Edit rows, disabled while an edit is armed', () => {
  const snapped = [];
  const line = { propertyName: 'geoline', kind: 'LineString', vertexCount: 2, vertices: [] };
  const actions = {
    onDraw: () => {},
    onSnapToGround: () => snapped.push('snap'),
    onProperties: () => {},
  };
  const rows = geoShapeMenuRows(line, null, actions);
  assert.deepEqual(
    rows.map((r) => [r.key, r.label]),
    [
      ['shape', 'Edit'],
      ['snap', 'Snap to ground'],
      ['properties', 'Properties'],
    ],
  );
  rows[1].run();
  assert.deepEqual(snapped, ['snap']);
  const busy = geoShapeMenuRows(line, null, {
    ...actions,
    armed: { label: 'Done', run: () => {} },
  });
  assert.deepEqual(
    [busy[2].key, busy[2].disabled, busy[2].meta],
    ['snap', true, 'Finish the edit first'],
  );
  const off = geoShapeMenuRows(line, null, { ...actions, snapToGroundDisabled: 'No terrain' });
  assert.deepEqual([off[1].key, off[1].disabled, off[1].meta], ['snap', true, 'No terrain']);
});

test('resolveSnapMisses: fill blends by distance along the line, keep leaves each miss as it is', () => {
  // Evenly spaced on one parallel, so distance along is proportional to longitude.
  const line = {
    tag: 'LineString',
    value: {
      coordinates: [pos(23.0, 65.5, 1), pos(23.1, 65.5, 2), pos(23.2, 65.5, 3), pos(23.4, 65.5)],
    },
  };
  const elevs = [10, null, 40, null];
  const fill = resolveSnapMisses(line, 'LineString', null, elevs, 'fill');
  assert.equal(fill[0], 10);
  assert.ok(Math.abs(fill[1] - 25) < 0.01, `halfway between 10 and 40, got ${fill[1]}`);
  assert.equal(fill[3], 40, 'past the last snapped point: its height');
  assert.deepEqual(
    resolveSnapMisses(line, 'LineString', null, elevs, 'keep'),
    [10, 2, 40, null],
    'a miss with no height stays without one (drawn on the ground)',
  );
  const kept = withElevations(line, 'LineString', null, [10, 2, 40, null]);
  assert.deepEqual(
    kept.value.coordinates.map((p) => p.altitude),
    [10, 2, 40, null],
    'a null height is stored as none',
  );
  assert.deepEqual(
    resolveSnapMisses(line, 'LineString', null, [10, null, 40, 50], 'keep'),
    [10, 2, 40, 50],
  );
  assert.equal(resolveSnapMisses(line, 'LineString', null, [null, null, null, null], 'fill'), null);
});

test('resolveSnapMisses: a ring fills around its closing edge; each ring needs a hit of its own', () => {
  const sq = [pos(23.0, 65.5), pos(23.1, 65.5), pos(23.1, 65.55), pos(23.0, 65.55)];
  const poly = { tag: 'Polygon', value: { rings: [{ positions: [...sq, sq[0]] }] } };
  // Only vertex 1 and 2 hit: 0 and 3 lie between 2 and 1 going round through the closing edge.
  const fill = resolveSnapMisses(poly, 'Polygon', null, [null, 10, 20, null], 'fill');
  assert.ok(
    fill[3] > 10 && fill[3] < 20 && fill[0] > 10 && fill[0] < fill[3],
    JSON.stringify(fill),
  );
  const two = { tag: 'Polygon', value: { rings: [{ positions: sq }, { positions: sq }] } };
  assert.equal(
    resolveSnapMisses(two, 'Polygon', null, [1, 2, 3, 4, null, null, null, null], 'fill'),
    null,
  );
});

test('snappedCount: the whole count, or hits of the total', () => {
  assert.equal(snappedCount([1, 2, 3]), '3');
  assert.equal(snappedCount([1, null, 3]), '2 of 3');
});

test('batchSnapTargets: every stored geo value of the twins, parts listed, others skipped', () => {
  const line = { tag: 'LineString', value: { coordinates: [pos(23.1, 65.5), pos(23.2, 65.6)] } };
  const multi = {
    tag: 'MultiLineString',
    value: {
      lineStrings: [{ positions: line.value.coordinates }, { positions: line.value.coordinates }],
    },
  };
  const geo = (v) => ({ tag: 'Geospatial', value: v });
  const rows = [
    { twinId: 'b', name: 'route', value: geo(multi) },
    { twinId: 'a', name: 'centre', value: geo(line) },
    { twinId: 'a', name: 'spec', value: { tag: 'Object', value: {} } },
    { twinId: 'c', name: 'route', value: geo(line) },
    {
      twinId: 'a',
      name: 'empty',
      value: geo({ tag: 'MultiLineString', value: { lineStrings: [] } }),
    },
  ];
  assert.deepEqual(batchSnapTargets(rows, ['a', 'b']), [
    { twinId: 'a', propertyName: 'centre', kind: 'LineString', parts: [null] },
    { twinId: 'b', propertyName: 'route', kind: 'MultiLineString', parts: [0, 1] },
  ]);
  assert.deepEqual(
    batchSnapTargets(rows, ['a', 'b', 'c'], 'route').map((t) => t.twinId),
    ['b', 'c'],
  );
});

test('snappedPartsIfUnchanged: heights for each listed part in one value, or null when one moved', () => {
  const ps = [pos(23.1, 65.5), pos(23.2, 65.6)];
  const multi = {
    tag: 'MultiLineString',
    value: { lineStrings: [{ positions: ps }, { positions: ps }] },
  };
  const sampled = groundSamplePoints(multi, 'MultiLineString', 0);
  const v = snappedPartsIfUnchanged(multi, 'MultiLineString', [
    { part: 0, sampled, heights: [1, 2] },
    { part: 1, sampled, heights: [3, 4] },
  ]);
  assert.deepEqual(
    v.value.lineStrings.map((l) => l.positions.map((p) => p.altitude)),
    [
      [1, 2],
      [3, 4],
    ],
  );
  const moved = [pos(23.1, 65.5), pos(23.3, 65.6)];
  assert.equal(
    snappedPartsIfUnchanged(multi, 'MultiLineString', [
      {
        part: 1,
        sampled: groundSamplePoints(
          { tag: 'LineString', value: { coordinates: moved } },
          'LineString',
          null,
        ),
        heights: [3, 4],
      },
    ]),
    null,
  );
});
