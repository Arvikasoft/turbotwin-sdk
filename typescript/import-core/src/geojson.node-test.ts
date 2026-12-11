/**
 * GeoJSON adapter test — a small synthetic FeatureCollection exercising every
 * v1 simplification documented in geojson.ts's header: 2- and 3-coordinate
 * Points, a Polygon (centroid, not exact), a feature with `id`, one with a
 * missing property, one nested-object property, and a geometry-less feature.
 * Mirrors ifc.node-test.ts's shape (no external fixture file needed — small
 * enough to build inline, like formats.node-test.ts's ROWS).
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';

import {
  geoJsonSourceFromValue,
  looksLikeGeoJsonRoot,
  MappingSpecSchema,
  parseGeoJson,
  parseSource,
  parseSourceAsync,
  profileSource,
  transformSource,
  type MappingSpecInput,
  type ValidationContext,
} from './index';
import { genTwoSheetJson } from './testdata';

const TEST_DTMI = 'dtmi:test:Site;1';

// ── Fixture ──────────────────────────────────────────────────────────────
// Alpha: id present, 2-coord Point, full properties.
// Beta:  no id, 3-coord Point (elevation), missing `category`.
// Gamma: Polygon (closed square ring incl. repeated closing vertex),
//        nested-object `meta` property.
// Delta: no geometry at all.
const FEATURE_COLLECTION = {
  type: 'FeatureCollection',
  features: [
    {
      type: 'Feature',
      id: 'f-1',
      properties: { name: 'Alpha', category: 'sensor' },
      geometry: { type: 'Point', coordinates: [18.06, 59.33] },
    },
    {
      type: 'Feature',
      properties: { name: 'Beta' },
      geometry: { type: 'Point', coordinates: [18.07, 59.34, 12.5] },
    },
    {
      type: 'Feature',
      properties: {
        name: 'Gamma',
        category: 'zone',
        meta: { unit: 'm', tags: ['a', 'b'] },
      },
      geometry: {
        type: 'Polygon',
        coordinates: [
          [
            [0, 0],
            [0, 4],
            [4, 4],
            [4, 0],
            [0, 0],
          ],
        ],
      },
    },
    {
      type: 'Feature',
      properties: { name: 'Delta', category: 'sensor' },
      geometry: null,
    },
  ],
};

function rowByName(rows: Record<string, unknown>[], name: string): Record<string, unknown> {
  const row = rows.find((r) => r.name === name);
  assert.ok(row, `row '${name}' not found`);
  return row!;
}

test('parses a FeatureCollection into one virtual sheet: columns, id, missing property, nested object, no-geometry', () => {
  const source = parseSource({ name: 'sites.geojson', data: JSON.stringify(FEATURE_COLLECTION) });
  assert.equal(source.kind, 'geojson');
  assert.equal(source.sheets.length, 1);
  const sheet = source.sheets[0];
  assert.equal(sheet.name, 'sites');
  assert.equal(sheet.rows.length, 4);
  assert.deepEqual(sheet.columns, [
    'id',
    'name',
    'category',
    'meta',
    'longitude',
    'latitude',
    'elevation',
    'geometryType',
  ]);

  const alpha = rowByName(sheet.rows, 'Alpha');
  assert.equal(alpha.id, 'f-1');
  assert.equal(alpha.category, 'sensor');
  assert.equal(alpha.longitude, 18.06);
  assert.equal(alpha.latitude, 59.33);
  assert.equal(alpha.elevation, null); // 2-coordinate Point — no 3rd coordinate
  assert.equal(alpha.geometryType, 'Point');

  const beta = rowByName(sheet.rows, 'Beta');
  assert.equal(beta.id, null); // no Feature.id on this row
  assert.equal(beta.category, null); // missing property → empty cell
  assert.equal(beta.longitude, 18.07);
  assert.equal(beta.latitude, 59.34);
  assert.equal(beta.elevation, 12.5); // 3-coordinate Point → elevation extracted
  assert.equal(beta.geometryType, 'Point');

  const gamma = rowByName(sheet.rows, 'Gamma');
  // Documented v1 simplification: naive vertex-average over the ring
  // (including the repeated closing vertex), NOT an area-weighted centroid —
  // true centroid of this square would be (2, 2); the vertex average is (1.6, 1.6).
  assert.equal(gamma.longitude, 1.6);
  assert.equal(gamma.latitude, 1.6);
  assert.equal(gamma.elevation, null); // centroid path never derives elevation
  assert.equal(gamma.geometryType, 'Polygon');
  assert.equal(gamma.meta, JSON.stringify({ unit: 'm', tags: ['a', 'b'] })); // nested object → stringified cell
  assert.equal(typeof gamma.meta, 'string');

  const delta = rowByName(sheet.rows, 'Delta');
  assert.equal(delta.longitude, null);
  assert.equal(delta.latitude, null);
  assert.equal(delta.elevation, null);
  assert.equal(delta.geometryType, null);

  // Rides the generic profiler unchanged — 'latitude'/'longitude' column
  // names get inferredType 'latlon' for free (profile.ts's LAT_NAME/LON_NAME).
  return profileSource(source).then((profile) => {
    assert.equal(profile.kind, 'geojson');
    const cols = profile.sheets[0].columns;
    assert.equal(cols.find((c) => c.name === 'latitude')?.inferredType, 'latlon');
    assert.equal(cols.find((c) => c.name === 'longitude')?.inferredType, 'latlon');
  });
});

test('async parseSourceAsync gives the identical result for .geojson (sync-capable, no wasm)', async () => {
  const sync = parseSource({ name: 'sites.geojson', data: JSON.stringify(FEATURE_COLLECTION) });
  const async_ = await parseSourceAsync({ name: 'sites.geojson', data: JSON.stringify(FEATURE_COLLECTION) });
  assert.deepEqual(async_, sync);
});

test('a plain .json file whose root sniffs as a FeatureCollection routes through the GeoJSON adapter', () => {
  const source = parseSource({ name: 'sites.json', data: JSON.stringify(FEATURE_COLLECTION) });
  assert.equal(source.kind, 'geojson');
  assert.equal(source.sheets[0].rows.length, 4);
  assert.equal(looksLikeGeoJsonRoot(FEATURE_COLLECTION), true);
});

test('ordinary .json imports are unaffected: array-of-objects and object-of-arrays still parse as tabular json', () => {
  const arrayOfObjects = parseSource({
    name: 'rows.json',
    data: JSON.stringify([{ a: 1 }, { a: 2 }]),
  });
  assert.equal(arrayOfObjects.kind, 'json');
  assert.equal(arrayOfObjects.sheets.length, 1);
  assert.equal(arrayOfObjects.sheets[0].rows.length, 2);
  assert.equal(looksLikeGeoJsonRoot([{ a: 1 }, { a: 2 }]), false);

  // Multi-entity object-of-arrays JSON (the existing two-sheet convention).
  const multiEntity = parseSource({ name: 'two-sheet.json', data: genTwoSheetJson(5, 2) });
  assert.equal(multiEntity.kind, 'json');
  assert.equal(multiEntity.sheets.length, 2);
});

test('a bare Feature root is wrapped as a 1-feature collection', () => {
  const bareFeature = FEATURE_COLLECTION.features[0];
  const source = geoJsonSourceFromValue(bareFeature, 'single.geojson');
  assert.equal(source.kind, 'geojson');
  assert.equal(source.sheets[0].rows.length, 1);
  assert.equal(source.sheets[0].rows[0].name, 'Alpha');
  assert.equal(source.sheets[0].rows[0].longitude, 18.06);

  // parseGeoJson (JSON.parse + wrap) gives the same result for a bare Feature.
  const viaText = parseGeoJson('single.geojson', JSON.stringify(bareFeature));
  assert.deepEqual(viaText, source);
});

test('a bare geometry root (no properties/twin-identity) is rejected with a clear error', () => {
  assert.throws(
    () => parseGeoJson('point.geojson', JSON.stringify({ type: 'Point', coordinates: [1, 2] })),
    /bare GeoJSON geometry/i,
  );
});

test('malformed roots (not FeatureCollection/Feature, missing features array) throw clear errors', () => {
  assert.throws(() => geoJsonSourceFromValue({ type: 'NotGeoJSON' }, 'x.geojson'), /Not a GeoJSON document/);
  assert.throws(
    () => geoJsonSourceFromValue({ type: 'FeatureCollection' }, 'x.geojson'),
    /missing its 'features' array/,
  );
  assert.throws(() => geoJsonSourceFromValue([1, 2, 3], 'x.geojson'), /Not a GeoJSON document/);
});

// ── Geo pathway end-to-end: GeoJSON-derived sheet → transformSource → $turboTwin.location ──
test('a GeoJSON-derived sheet maps location end-to-end through transformSource (the existing geo pathway, fed not reinvented)', () => {
  const source = parseSource({ name: 'sites.geojson', data: JSON.stringify(FEATURE_COLLECTION) });

  const specInput: MappingSpecInput = {
    version: 1,
    entities: [
      {
        sheet: 'sites',
        target: { mode: 'existing', dtmi: TEST_DTMI },
        twinId: { from: 'name' }, // slugified — every feature here has a `name`
        geo: { latFrom: 'latitude', lonFrom: 'longitude', elevationFrom: 'elevation' },
      },
    ],
  };
  const spec = MappingSpecSchema.parse(specInput);
  const context: ValidationContext = {
    models: [{ dtmi: TEST_DTMI, properties: [{ name: 'displayName', type: 'string' }], relationships: [] }],
  };

  const result = transformSource(spec, source, { context });
  assert.deepEqual(
    result.specIssues.filter((i) => i.severity === 'error'),
    [],
  );

  const twins = result.twinChunks.flatMap(
    (c) =>
      (JSON.parse(c) as { digitalTwinsGraph: { digitalTwins: Record<string, unknown>[] } }).digitalTwinsGraph
        .digitalTwins,
  );
  const twinById = new Map(twins.map((t) => [t.$dtId as string, t]));

  // Alpha and Gamma have no elevation, so their location states none.
  const alpha = twinById.get('alpha') as { $turboTwin?: { location?: Record<string, number> } };
  assert.deepEqual(alpha.$turboTwin?.location, { latitude: 59.33, longitude: 18.06 });

  const beta = twinById.get('beta') as { $turboTwin?: { location?: Record<string, number> } };
  assert.deepEqual(beta.$turboTwin?.location, { latitude: 59.34, longitude: 18.07, elevation: 12.5 });

  const gamma = twinById.get('gamma') as { $turboTwin?: { location?: Record<string, number> } };
  assert.deepEqual(gamma.$turboTwin?.location, { latitude: 1.6, longitude: 1.6 });

  // Delta has no geometry: the twin is still created, with no location statement
  assert.equal(twins.length, 4);
  assert.equal(twinById.get('delta')?.$turboTwin, undefined);
});

test('property keys colliding with synthesized geometry columns are never clobbered', () => {
  // Real-world geo exports very commonly duplicate lon/lat into `properties`.
  // The property values must survive under their original names; the
  // SYNTHESIZED columns take the fallback names (`lon`/`lat` — still tagged
  // latlon by profile.ts's anchored regexes — then numeric suffixes).
  const source = geoJsonSourceFromValue(
    {
      type: 'FeatureCollection',
      features: [
        {
          type: 'Feature',
          properties: {
            name: 'dup',
            longitude: 'property-lon',
            latitude: 'property-lat',
            elevation: 'property-elev',
            geometryType: 'property-gt',
          },
          geometry: { type: 'Point', coordinates: [10, 20, 30] },
        },
      ],
    },
    'dupes.geojson',
  );
  const sheet = source.sheets[0];
  // No duplicate column names.
  assert.equal(new Set(sheet.columns).size, sheet.columns.length);
  const row = sheet.rows[0];
  // Source properties intact under their original names.
  assert.equal(row.longitude, 'property-lon');
  assert.equal(row.latitude, 'property-lat');
  assert.equal(row.elevation, 'property-elev');
  assert.equal(row.geometryType, 'property-gt');
  // Synthesized values live under the collision-safe fallbacks.
  assert.equal(row.lon, 10);
  assert.equal(row.lat, 20);
  assert.equal(row.geometryElevation, 30);
  assert.equal(row.geoJsonGeometryType, 'Point');
  assert.ok(sheet.columns.includes('lon') && sheet.columns.includes('lat'));
});
