/**
 * `findPath` and the `find_path` handler: shortest path along stored lines.
 *
 * Pure unit tests, no network: a shared endpoint, a T-junction onto a segment
 * interior, a closed line joining its own start, a filter that forces a
 * detour or leaves no path, a via point, no network, malformed input, the path
 * following source vertices (no chords, 3D length), and the handler decoding
 * complex_property rows.
 *
 * Coordinates are arbitrary neutral points, not any real site.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { findPath, findPathTool, type FindPathResult, type PathLine, type SpatialSources } from './tool-handlers/spatial';
import { haversineMeters } from './geo/haversine';

const LAT = 10.0;
const LON = 20.0;

function ok(r: FindPathResult) {
  if ('error' in r) assert.fail(r.error);
  return r;
}

const h = (a: number[], b: number[]) => haversineMeters(a[1], a[0], b[1], b[0]);

// Two ways from S to T: the short narrow N, or the wide W1 + W2 over an apex.
const S: [number, number] = [LON, LAT];
const APEX: [number, number] = [LON + 0.001, LAT + 0.001];
const T: [number, number] = [LON + 0.002, LAT];
const diamond = (): PathLine[] => [
  { twinId: 'N', coords: [S, T], props: { widthM: 4 } },
  { twinId: 'W1', coords: [S, APEX], props: { widthM: 12 } },
  { twinId: 'W2', coords: [APEX, T], props: { widthM: 12 } },
];
const pt = ([lon, lat]: [number, number]) => ({ lon, lat });

test('two lines sharing an endpoint join there', () => {
  const corner: [number, number] = [LON + 0.001, LAT];
  const top: [number, number] = [LON + 0.001, LAT + 0.001];
  const r = ok(
    findPath(
      [
        { twinId: 'A', coords: [S, corner] },
        { twinId: 'B', coords: [corner, top] },
      ],
      pt(S),
      pt(top),
    ),
  );
  assert.deepEqual(r.segments, [
    { twinId: 'A', reverse: false, fromVertex: 0, toVertex: 1 },
    { twinId: 'B', reverse: false, fromVertex: 0, toVertex: 1 },
  ]);
  assert.deepEqual(r.coords, [S, corner, top]);
  assert.ok(Math.abs(r.lengthM - (h(S, corner) + h(corner, top))) < 0.1);
});

test("a line ending near another line's segment interior is a T-junction", () => {
  // B stops ~2 m north of the middle of A's only segment; no vertex of A is
  // anywhere near B, so only the segment split can join them.
  const bTop: [number, number] = [LON + 0.001, LAT + 0.001];
  const bEnd: [number, number] = [LON + 0.001, LAT + 0.00002];
  const r = ok(
    findPath(
      [
        { twinId: 'A', coords: [S, T] },
        { twinId: 'B', coords: [bTop, bEnd] },
      ],
      pt(S),
      pt(bTop),
    ),
  );
  assert.deepEqual(r.segments, [
    { twinId: 'A', reverse: false, fromVertex: 0, toVertex: 0.5 },
    { twinId: 'B', reverse: true, fromVertex: 1, toVertex: 0 },
  ]);
  const mid = [LON + 0.001, LAT];
  assert.ok(Math.abs(r.lengthM - (h(S, mid) + h(mid, bEnd) + h(bEnd, bTop))) < 0.2);
});

test('a closed line (a loop road) joins its own start; a tight bend grows no chord', () => {
  const ring: [number, number][] = [
    [LON, LAT],
    [LON + 0.001, LAT],
    [LON + 0.001, LAT + 0.001],
    [LON, LAT + 0.001],
    [LON, LAT],
  ];
  const r = ok(findPath([{ twinId: 'R', coords: ring }], { lon: LON + 0.0001, lat: LAT }, { lon: LON, lat: LAT + 0.0001 }));
  assert.deepEqual(r.segments, [
    { twinId: 'R', reverse: true, fromVertex: 0.1, toVertex: 0 },
    { twinId: 'R', reverse: true, fromVertex: 4, toVertex: 3.9 },
  ]);
  assert.ok(r.lengthM < 25, `through the shared corner, not the long way round: ${r.lengthM} m`);

  // A hairpin about 2 m across: vertices 0 and 2 are within joinRadiusM, but
  // only ~4.5 m apart along the line, so the path still runs through vertex 1.
  const m = 0.000009; // ~1 m
  const hairpin: [number, number][] = [
    [LON, LAT],
    [LON + 2 * m, LAT + m],
    [LON, LAT + 2 * m],
    [LON - 20 * m, LAT + 2 * m],
  ];
  const bend = ok(findPath([{ twinId: 'H', coords: hairpin }], pt(hairpin[0]), pt(hairpin[3])));
  assert.deepEqual(bend.coords, hairpin);
  assert.deepEqual(bend.segments, [{ twinId: 'H', reverse: false, fromVertex: 0, toVertex: 3 }]);
});

test('a filter that removes a narrow line forces a detour, or leaves no path', () => {
  const wide = (p: Record<string, unknown>) => (p.widthM as number) >= 8;
  assert.deepEqual(
    ok(findPath(diamond(), pt(S), pt(T))).segments.map((s) => s.twinId),
    ['N'],
  );
  const detour = ok(findPath(diamond(), pt(S), pt(T), { edgeFilter: wide }));
  assert.deepEqual(
    detour.segments.map((s) => s.twinId),
    ['W1', 'W2'],
  );
  assert.ok(detour.lengthM > h(S, T) * 1.3);

  // The narrow line is the only bridge between X and Y.
  const bridge: PathLine[] = [
    {
      twinId: 'X',
      coords: [
        [LON, LAT],
        [LON + 0.001, LAT],
      ],
      props: { widthM: 12 },
    },
    {
      twinId: 'N',
      coords: [
        [LON + 0.001, LAT],
        [LON + 0.002, LAT],
      ],
      props: { widthM: 4 },
    },
    {
      twinId: 'Y',
      coords: [
        [LON + 0.002, LAT],
        [LON + 0.003, LAT],
      ],
      props: { widthM: 12 },
    },
  ];
  assert.deepEqual(
    ok(findPath(bridge, 'X', 'Y')).segments.map((s) => s.twinId),
    ['N'],
  );
  const none = findPath(bridge, 'X', 'Y', { edgeFilter: wide });
  assert.ok('error' in none && /No path from line X to line Y/.test(none.error), JSON.stringify(none));
});

test('a via point steers the route onto other lines', () => {
  const r = ok(findPath(diamond(), pt(S), pt(T), { via: [pt(APEX)] }));
  assert.deepEqual(
    r.segments.map((s) => s.twinId),
    ['W1', 'W2'],
  );
  assert.deepEqual(r.coords, [S, APEX, T]);
});

test('no network, or a network that does not join, is an error, not a throw', () => {
  const empty = findPath([], pt(S), pt(T));
  assert.ok('error' in empty && /No stored lines/.test(empty.error));
  const apart = findPath(
    [
      { twinId: 'A', coords: [S, [LON + 0.001, LAT]] },
      {
        twinId: 'B',
        coords: [
          [LON, LAT + 0.01],
          [LON + 0.001, LAT + 0.01],
        ],
      },
    ],
    pt(S),
    { lon: LON, lat: LAT + 0.01 },
  );
  assert.ok('error' in apart && /No path/.test(apart.error));
  const unknown = findPath(diamond(), 'nope', pt(T));
  assert.ok('error' in unknown && /not a stored line/.test(unknown.error));
});

test('malformed lines are left out and a bad joinRadiusM falls back to 5 m, without a throw', () => {
  const corner: [number, number] = [LON + 0.001, LAT];
  const two: PathLine[] = [
    { twinId: 'A', coords: [S, corner] },
    { twinId: 'B', coords: [corner, T] },
  ];
  for (const joinRadiusM of [-1, NaN]) {
    assert.equal(ok(findPath(two, pt(S), pt(T), { joinRadiusM })).segments.length, 2, `joinRadiusM ${joinRadiusM}`);
  }
  const bad = findPath(
    [
      { twinId: 'X', coords: null as never },
      { twinId: 'Y', coords: [null as never, S] },
    ],
    pt(S),
    pt(T),
  );
  assert.ok('error' in bad && /usable coordinates/.test(bad.error), JSON.stringify(bad));
});

test('the path follows the source vertices (no chords) and measures in 3D', () => {
  const bent: [number, number, number][] = [
    [LON, LAT, 100],
    [LON + 0.001, LAT + 0.001, 130],
    [LON + 0.002, LAT, 100],
  ];
  const r = ok(findPath([{ twinId: 'L', coords: bent }], pt(S), pt(T)));
  assert.deepEqual(r.coords, bent);
  assert.deepEqual(r.segments, [{ twinId: 'L', reverse: false, fromVertex: 0, toVertex: 2 }]);
  const leg = (a: number[], b: number[]) => Math.hypot(h(a, b), b[2] - a[2]);
  assert.ok(Math.abs(r.lengthM - (leg(bent[0], bent[1]) + leg(bent[1], bent[2]))) < 0.1);
});

test('find_path handler: reads LineStrings from complex_property, filters by a twin property', async () => {
  const line = (propertyId: number, twinId: string, coords: [number, number][]) => ({
    propertyId,
    twinId,
    name: 'centerline',
    value: {
      tag: 'Geospatial',
      value: {
        tag: 'LineString',
        value: { coordinates: coords.map(([longitude, latitude]) => ({ longitude, latitude, altitude: undefined })) },
      },
    },
  });
  const conn: SpatialSources = {
    core: {
      db: {
        complex_property: {
          iter: () => [
            line(1, 'N', [S, T]),
            line(2, 'W1', [S, APEX]),
            line(3, 'W2', [APEX, T]),
            // Not lines: a multi-line (noted), a polygon and a non-geospatial value.
            {
              propertyId: 6,
              twinId: 'M',
              name: 'haul',
              value: { tag: 'Geospatial', value: { tag: 'MultiLineString', value: { lineStrings: [] } } },
            },
            { propertyId: 4, twinId: 'pit', name: 'outline', value: { tag: 'Geospatial', value: { tag: 'Polygon', value: {} } } },
            { propertyId: 5, twinId: 'N', name: 'meta', value: { tag: 'Object', value: {} } },
          ],
        },
        twin_property: {
          iter: () => [
            { twinId: 'N', name: 'widthM', propertyId: 11 },
            { twinId: 'W1', name: 'widthM', propertyId: 12 },
            { twinId: 'W2', name: 'widthM', propertyId: 13 },
            { twinId: 'W1', name: 'displayName', propertyId: 21 },
          ],
        },
        primitive_property_double: {
          iter: () => [
            { propertyId: 11, value: 4 },
            { propertyId: 12, value: 12 },
            { propertyId: 13, value: 12 },
          ],
        },
        primitive_property_string: { iter: () => [{ propertyId: 21, value: 'Ramp West' }] },
        twin_position: { iter: () => [{ twinId: 'crusher', latitude: LAT, longitude: LON, elevation: 0 }] },
      } as never,
    },
  };

  const out = JSON.parse(
    await findPathTool(conn, {
      from: { twinId: 'crusher' },
      to: { lat: T[1], lon: T[0] },
      filter: { property: 'widthM', min: 8 },
    }),
  );
  assert.deepEqual(out.twins, [{ twinId: 'W1', displayName: 'Ramp West' }, { twinId: 'W2' }]);
  // A twin can store more than one line: segments name the property.
  assert.deepEqual(
    out.segments.map((s: { property: string }) => s.property),
    ['centerline', 'centerline'],
  );
  assert.match(out.note, /1 MultiLineString value\(s\) were left out/);
  assert.equal(out.startOffsetM, 0);
  assert.equal(out.endOffsetM, 0);
  assert.ok(out.lengthM > 300);

  const direct = JSON.parse(await findPathTool(conn, { from: { twinId: 'crusher' }, to: { lat: T[1], lon: T[0] } }));
  assert.deepEqual(
    direct.twins.map((t: { twinId: string }) => t.twinId),
    ['N'],
  );

  assert.match(
    await findPathTool(conn, { from: { twinId: 'ghost' }, to: { twinId: 'W2' } }),
    /neither a stored line nor a placed twin/,
  );
});

test('find_path handler: a property filter scans twin_property once, however many line twins', async () => {
  const line = (propertyId: number, twinId: string, coords: [number, number][]) => ({
    propertyId,
    twinId,
    name: 'centerline',
    value: {
      tag: 'Geospatial',
      value: {
        tag: 'LineString',
        value: { coordinates: coords.map(([longitude, latitude]) => ({ longitude, latitude, altitude: undefined })) },
      },
    },
  });
  let scans = 0;
  const conn: SpatialSources = {
    core: {
      db: {
        complex_property: { iter: () => [line(1, 'N', [S, T]), line(2, 'W1', [S, APEX]), line(3, 'W2', [APEX, T])] },
        twin_property: {
          iter: () => {
            scans++;
            return [
              { twinId: 'N', name: 'widthM', propertyId: 11 },
              { twinId: 'W1', name: 'WidthM', propertyId: 12 },
              { twinId: 'W2', name: 'widthM', propertyId: 13 },
            ];
          },
        },
        primitive_property_double: {
          iter: () => [
            { propertyId: 11, value: 4 },
            { propertyId: 12, value: 12 },
            { propertyId: 13, value: 12 },
          ],
        },
      } as never,
    },
  };
  const ends = { from: { lat: S[1], lon: S[0] }, to: { lat: T[1], lon: T[0] } };

  await findPathTool(conn, ends);
  const withoutFilter = scans;
  scans = 0;
  const out = JSON.parse(await findPathTool(conn, { ...ends, filter: { property: 'widthM', min: 8 } }));
  // The name still matches in another case (W1 stores `WidthM`).
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['W1', 'W2'],
  );
  assert.equal(scans - withoutFilter, 1);
});
