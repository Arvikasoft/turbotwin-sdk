// Unit tests for upsertProjectSurface.ts (the one add_project_surface writer).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { upsertProjectSurface } from './upsertProjectSurface.ts';

/** A fake core connection that records what the reducer was sent. */
function recorder() {
  const sent = [];
  return { sent, conn: { reducers: { addProjectSurface: async (args) => void sent.push(args) } } };
}

// Arbitrary neutral coordinates, not any real site.
const GEO = { lon: 20, lat: 10, alt: 600, headingDeg: 15 };

const row = (over) => ({
  surfaceId: 7n,
  assetRef: 'asset:5',
  name: 'Surface A',
  assetId: 5n,
  layerOrder: 2,
  enabled: true,
  isGround: true,
  clipsGround: false,
  geoOriginLon: 0,
  geoOriginLat: 0,
  geoOriginAlt: 0,
  geoHeadingDeg: 0,
  footprintGeojson: '',
  twinId: undefined,
  ...over,
});

test('a new row goes on top of the stack, enabled, not ground, not clipping', async () => {
  const { sent, conn } = recorder();
  await upsertProjectSurface(
    conn,
    undefined,
    { assetId: 9n, name: 'B', geo: GEO, footprintGeojson: '' },
    [row({ layerOrder: 3 }), row({ layerOrder: 1 })],
  );
  assert.deepEqual(sent, [
    {
      assetId: 9n,
      name: 'B',
      layerOrder: 4,
      enabled: true,
      isGround: false,
      clipsGround: false,
      geoOriginLon: GEO.lon,
      geoOriginLat: GEO.lat,
      geoOriginAlt: GEO.alt,
      geoHeadingDeg: GEO.headingDeg,
      footprintGeojson: '',
    },
  ]);
});

test('a new row is never below order 1 (order 0 belongs to the background layers)', async () => {
  for (const rows of [[], [row({ layerOrder: -5 })]]) {
    const { sent, conn } = recorder();
    await upsertProjectSurface(
      conn,
      undefined,
      { assetId: 9n, geo: GEO, footprintGeojson: '' },
      rows,
    );
    assert.equal(sent[0].layerOrder, 1);
  }
});

test('a field the caller names wins over the stored row', async () => {
  const { sent, conn } = recorder();
  await upsertProjectSurface(
    conn,
    row({ layerOrder: 0, isGround: true }),
    {
      assetId: 5n,
      layerOrder: 1,
      isGround: false,
      geo: GEO,
      footprintGeojson: '{"type":"Polygon","coordinates":[]}',
    },
    [],
  );
  assert.equal(sent[0].layerOrder, 1);
  assert.equal(sent[0].isGround, false);
  assert.equal(sent[0].footprintGeojson, '{"type":"Polygon","coordinates":[]}');
});

test('re-sending an existing row keeps its stored order, visibility and clip flag', async () => {
  const stored = row({ layerOrder: 30, enabled: false, clipsGround: true, footprintGeojson: '{}' });
  const { sent, conn } = recorder();
  // A re-send that names the asset's name and ground flag, a new position and
  // the stored footprint, nothing about the stack.
  await upsertProjectSurface(
    conn,
    stored,
    { assetId: 5n, name: 'Surface A', isGround: true, geo: GEO, footprintGeojson: '{}' },
    [stored, row({ surfaceId: 8n, layerOrder: 31 })],
  );
  assert.equal(sent[0].layerOrder, 30);
  assert.equal(sent[0].enabled, false);
  assert.equal(sent[0].clipsGround, true);
});
