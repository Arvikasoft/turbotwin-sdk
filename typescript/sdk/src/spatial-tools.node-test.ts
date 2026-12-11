/**
 * `find_twins_in` (box, radius, frustum).
 *
 * Pure unit tests against a stubbed connection, no network: box include and
 * exclude, a radius where the accepted and the rejected twin both sit INSIDE
 * the prefilter box (so only the haversine can tell them apart), the
 * longitude widening at high latitude, centre-by-twinId, limit/totalCount,
 * an unplaced twin, an empty result, and the dynamic half.
 *
 * Coordinates are arbitrary neutral points, not any real site.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { findTwinsIn, whatsInMyView, circleBoundingBox, type SpatialSources } from './tool-handlers/spatial';

interface Pos {
  twinId: string;
  latitude: number;
  longitude: number;
  elevation: number;
}

function sources(opts: {
  positions?: Pos[];
  twins?: { twinId: string; dtmi: string }[];
  metadata?: { twinId: string; locationMode?: { tag: string }; streamName?: string | null }[];
  transforms?: { streamName: string; latitude: number; longitude: number; elevation: number }[];
  withTelemetry?: boolean;
}): SpatialSources {
  const positions = opts.positions ?? [];
  return {
    core: {
      db: {
        twin_position: { iter: () => positions },
        digital_twin: { iter: () => opts.twins ?? [] },
        turbotwin_metadata: { iter: () => opts.metadata ?? [] },
        twin_property: { iter: () => [{ twinId: 'alpha', name: 'displayName', propertyId: 1 }] },
        primitive_property_string: { iter: () => [{ propertyId: 1, value: 'Alpha Unit' }] },
      },
    },
    telemetry: opts.withTelemetry ? { db: { twin_transform: { iter: () => opts.transforms ?? [] } } } : null,
  };
}

// Neutral low-latitude site.
const LAT = 10.0;
const LON = 20.0;

test('box: includes what is inside, excludes what is outside', async () => {
  const conn = sources({
    positions: [
      { twinId: 'alpha', latitude: 10.001, longitude: 20.001, elevation: 5 },
      { twinId: 'beta', latitude: 10.9, longitude: 20.001, elevation: 0 },
    ],
    twins: [
      { twinId: 'alpha', dtmi: 'dtmi:example:Pump;1' },
      { twinId: 'beta', dtmi: 'dtmi:example:Pump;1' },
    ],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      box: { south: 9.99, west: 19.99, north: 10.01, east: 20.01 },
    }),
  );
  assert.equal(out.shape, 'box');
  assert.equal(out.totalCount, 1);
  assert.equal(out.twins[0].twinId, 'alpha');
  assert.equal(out.twins[0].displayName, 'Alpha Unit');
  assert.equal(out.twins[0].dtmi, 'dtmi:example:Pump;1');
  assert.equal(out.twins[0].source, 'static');
  assert.equal(out.twins[0].elevation, 5);
});

test('radius: the haversine rejects a twin that the prefilter box accepts', async () => {
  // Both candidates sit inside the bounding box of a 1000 m circle; only the
  // diagonal one is further than 1000 m along the great circle.
  const conn = sources({
    positions: [
      { twinId: 'inside', latitude: LAT + 0.008, longitude: LON, elevation: 0 },
      { twinId: 'corner', latitude: LAT + 0.008, longitude: LON + 0.008, elevation: 0 },
    ],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      radius: { center: { lat: LAT, lon: LON }, meters: 1000 },
    }),
  );

  // Proof that the box alone would have returned both.
  const b = out.prefilterBox;
  for (const p of [
    { lat: LAT + 0.008, lon: LON },
    { lat: LAT + 0.008, lon: LON + 0.008 },
  ]) {
    assert.ok(
      p.lat >= b.south && p.lat <= b.north && p.lon >= b.west && p.lon <= b.east,
      'both candidates must be inside the prefilter box',
    );
  }

  assert.equal(out.shape, 'radius');
  assert.equal(out.totalCount, 1);
  assert.equal(out.twins[0].twinId, 'inside');
  assert.ok(out.twins[0].distanceM > 880 && out.twins[0].distanceM < 900, `unexpected distance ${out.twins[0].distanceM}`);
  assert.ok(out.twins[0].bearingDeg < 1 || out.twins[0].bearingDeg > 359, 'due north');
});

test('radius: longitude is widened by 1/cos(lat) so a high-latitude circle is not clipped', async () => {
  const highLat = 67.0;
  // 0.02 deg of longitude at lat 67 is only ~870 m, well inside a 1 km circle,
  // but more than twice the un-widened latitude half-span (~0.009 deg).
  const conn = sources({
    positions: [{ twinId: 'east', latitude: highLat, longitude: LON + 0.02, elevation: 0 }],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      radius: { center: { lat: highLat, lon: LON }, meters: 1000 },
    }),
  );
  const b = out.prefilterBox;
  assert.ok(b.north - highLat < 0.01, 'latitude half-span stays ~0.009 deg');
  assert.ok(b.east - LON > 0.02, `longitude must be widened past 0.02 deg, got ${b.east - LON}`);
  assert.equal(out.totalCount, 1);
  assert.equal(out.twins[0].twinId, 'east');
  assert.ok(out.twins[0].distanceM > 850 && out.twins[0].distanceM < 900, `unexpected distance ${out.twins[0].distanceM}`);
});

test('circleBoundingBox: widening factor is 1/cos(lat)', () => {
  const eq = circleBoundingBox(0, 0, 1000);
  const hi = circleBoundingBox(67, 0, 1000);
  assert.ok(Math.abs(eq.north - eq.east) < 1e-6, 'square at the equator');
  const ratio = hi.east / (hi.north - 67);
  assert.ok(ratio > 2.5 && ratio < 2.7, `expected ~1/cos(67)=2.56, got ${ratio}`);
});

test('radius: centre resolves from a twinId', async () => {
  const conn = sources({
    positions: [
      { twinId: 'anchor', latitude: LAT, longitude: LON, elevation: 0 },
      { twinId: 'near', latitude: LAT + 0.001, longitude: LON, elevation: 0 },
      { twinId: 'far', latitude: LAT + 0.5, longitude: LON, elevation: 0 },
    ],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      radius: { center: { twinId: 'anchor' }, meters: 500 },
    }),
  );
  assert.deepEqual(out.center, { lat: LAT, lon: LON });
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['anchor', 'near'],
  );

  const missing = await findTwinsIn(conn, { radius: { center: { twinId: 'ghost' }, meters: 500 } });
  assert.match(missing, /has no position/);
});

test('limit slices, totalCount does not, and results are nearest first', async () => {
  const conn = sources({
    positions: [
      { twinId: 'c', latitude: LAT + 0.003, longitude: LON, elevation: 0 },
      { twinId: 'a', latitude: LAT + 0.001, longitude: LON, elevation: 0 },
      { twinId: 'b', latitude: LAT + 0.002, longitude: LON, elevation: 0 },
    ],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      radius: { center: { lat: LAT, lon: LON }, meters: 1000 },
      limit: 2,
    }),
  );
  assert.equal(out.totalCount, 3);
  assert.equal(out.returned, 2);
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['a', 'b'],
  );
});

test('an unplaced twin has no position row and never appears', async () => {
  const conn = sources({
    positions: [{ twinId: 'placed', latitude: LAT, longitude: LON, elevation: 0 }],
    twins: [
      { twinId: 'placed', dtmi: 'dtmi:example:Pump;1' },
      { twinId: 'unplaced', dtmi: 'dtmi:example:Pump;1' },
    ],
  });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      box: { south: -90, west: -180, north: 90, east: 180 },
    }),
  );
  assert.equal(out.totalCount, 1);
  assert.equal(out.twins[0].twinId, 'placed');
});

test('an empty result is a normal answer, not an error', async () => {
  const conn = sources({ positions: [{ twinId: 'far', latitude: -40, longitude: 100, elevation: 0 }] });
  const out = JSON.parse(
    await findTwinsIn(conn, {
      radius: { center: { lat: LAT, lon: LON }, meters: 100 },
    }),
  );
  assert.equal(out.totalCount, 0);
  assert.equal(out.returned, 0);
  assert.deepEqual(out.twins, []);
});

test('dynamic twins come from twin_transform via the Dynamic metadata stream name', async () => {
  const opts = {
    positions: [{ twinId: 'static-1', latitude: LAT, longitude: LON, elevation: 0 }],
    metadata: [
      { twinId: 'truck-1', locationMode: { tag: 'Dynamic' }, streamName: 'stream-a' },
      { twinId: 'shed-1', locationMode: { tag: 'Static' }, streamName: 'stream-b' },
    ],
    transforms: [
      { streamName: 'stream-a', latitude: LAT + 0.001, longitude: LON, elevation: 3 },
      { streamName: 'stream-b', latitude: LAT + 0.001, longitude: LON, elevation: 3 },
      { streamName: 'unknown', latitude: LAT + 0.001, longitude: LON, elevation: 3 },
    ],
    withTelemetry: true,
  };
  const shape = { radius: { center: { lat: LAT, lon: LON }, meters: 1000 } };

  const out = JSON.parse(await findTwinsIn(sources(opts), shape));
  assert.deepEqual(
    out.twins.map((t: { twinId: string; source: string }) => [t.twinId, t.source]),
    [
      ['static-1', 'static'],
      ['truck-1', 'dynamic'],
    ],
  );

  const off = JSON.parse(await findTwinsIn(sources(opts), { ...shape, includeDynamic: false }));
  assert.equal(off.totalCount, 1);

  const noTelemetry = JSON.parse(await findTwinsIn(sources({ ...opts, withTelemetry: false }), shape));
  assert.equal(noTelemetry.totalCount, 1);
  assert.match(noTelemetry.note, /Dynamic twins were unavailable/);
});

test('a Dynamic twin answers from telemetry, never from its stale twin_position seed', async () => {
  // The core module writes a twin_position row for a Dynamic twin too (its
  // seed pose). Here the seed is inside the circle and the truck has driven
  // out of it: the seed must not answer, and the live pose must not be hidden.
  const opts = {
    positions: [
      { twinId: 'static-1', latitude: LAT, longitude: LON, elevation: 0 },
      { twinId: 'truck-1', latitude: LAT, longitude: LON, elevation: 0 },
    ],
    metadata: [{ twinId: 'truck-1', locationMode: { tag: 'Dynamic' }, streamName: 'stream-a' }],
    transforms: [{ streamName: 'stream-a', latitude: LAT + 0.5, longitude: LON, elevation: 3 }],
    withTelemetry: true,
  };
  const shape = { radius: { center: { lat: LAT, lon: LON }, meters: 1000 } };

  const out = JSON.parse(await findTwinsIn(sources(opts), shape));
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['static-1'],
    'the seed row must not answer for a truck that has driven away',
  );

  // Same truck, now parked inside the circle: one hit, from telemetry.
  const here = JSON.parse(
    await findTwinsIn(
      sources({
        ...opts,
        transforms: [{ streamName: 'stream-a', latitude: LAT + 0.001, longitude: LON, elevation: 3 }],
      }),
      shape,
    ),
  );
  assert.deepEqual(
    here.twins.map((t: { twinId: string; source: string }) => [t.twinId, t.source]),
    [
      ['static-1', 'static'],
      ['truck-1', 'dynamic'],
    ],
  );

  // No telemetry at all: the seed is the only thing left, and it is LABELLED.
  const seeded = JSON.parse(await findTwinsIn(sources({ ...opts, withTelemetry: false }), shape));
  assert.deepEqual(
    seeded.twins.map((t: { twinId: string; source: string }) => [t.twinId, t.source]),
    [
      ['static-1', 'static'],
      ['truck-1', 'seed'],
    ],
  );
  assert.match(seeded.note, /SEED position/);

  // Centred ON the truck: "within 500 m of truck-1" is where it IS.
  const centred = JSON.parse(
    await findTwinsIn(sources(opts), {
      radius: { center: { twinId: 'truck-1' }, meters: 500 },
    }),
  );
  assert.deepEqual(centred.center, { lat: LAT + 0.5, lon: LON });
  assert.deepEqual(
    centred.twins.map((t: { twinId: string; source: string }) => [t.twinId, t.source]),
    [['truck-1', 'dynamic']],
  );

  // includeDynamic: false drops the seed too, not just the live pose.
  const off = JSON.parse(
    await findTwinsIn(sources({ ...opts, withTelemetry: false }), {
      ...shape,
      includeDynamic: false,
    }),
  );
  assert.deepEqual(
    off.twins.map((t: { twinId: string }) => t.twinId),
    ['static-1'],
  );
});

test('argument validation: one shape only, sane box, sane radius', async () => {
  const conn = sources({});
  assert.match(await findTwinsIn(conn, {}), /exactly one shape/);
  assert.match(
    await findTwinsIn(conn, {
      box: { south: 0, west: 0, north: 1, east: 1 },
      radius: { center: { lat: 0, lon: 0 }, meters: 10 },
    }),
    /exactly one shape/,
  );
  assert.match(await findTwinsIn(conn, { box: { south: 10, west: 0, north: 9, east: 1 } }), /inverted/);
  assert.match(await findTwinsIn(conn, { radius: { center: { lat: 0, lon: 0 }, meters: -5 } }), /positive number of metres/);
  assert.match(await findTwinsIn(conn, { radius: { center: {}, meters: 5 } }), /needs either lat and lon, or twinId/);
});

test('asOf without the SQL lane refuses honestly instead of answering from the live cache', async () => {
  const conn = sources({ positions: [{ twinId: 'a', latitude: LAT, longitude: LON, elevation: 0 }] });
  const out = await findTwinsIn(conn, {
    box: { south: 9, west: 19, north: 11, east: 21 },
    asOf: '2026-09-01T10:00:00Z',
  });
  assert.match(out, /not wired into this caller/);
});

test('asOf older than the recorded backfill instant names the backfill time', async () => {
  const base = sources({ positions: [] });
  const conn: SpatialSources = {
    core: {
      db: {
        ...base.core!.db,
        system_config: {
          // micros since epoch, as the backfill script writes it.
          iter: () => [
            {
              configKey: 'twin_position_backfilled_at',
              configValue: String(Date.parse('2026-09-03T00:00:00Z') * 1000),
            },
          ],
        },
      },
    },
    temporal: { config: {} as never, coreModule: 'test-core' },
  };
  const out = await findTwinsIn(conn, {
    box: { south: 9, west: 19, north: 11, east: 21 },
    asOf: '2026-01-01T00:00:00Z',
  });
  assert.match(out, /does not cover 2026-01-01T00:00:00Z/);
  assert.match(out, /2026-09-03T00:00:00\.000Z/);

  // A zone-less asOf (validateTimestamp allows one) is the SAME instant the
  // server reads, not local time: half an hour after the backfill passes the
  // guard in every timezone, and half an hour before it is still refused.
  const after = await findTwinsIn(conn, {
    box: { south: 9, west: 19, north: 11, east: 21 },
    asOf: '2026-09-03T00:30:00',
  });
  assert.doesNotMatch(after, /does not cover/);
  const before = await findTwinsIn(conn, {
    box: { south: 9, west: 19, north: 11, east: 21 },
    asOf: '2026-09-02T23:30:00',
  });
  assert.match(before, /does not cover/);
});

test('asOf: a scan that fills the row cap says the answer is partial; a smaller one does not', async () => {
  const conn: SpatialSources = {
    ...sources({ positions: [] }),
    temporal: { config: { stdbUri: 'http://sql.invalid' } as never, coreModule: 'test-core' },
  };
  const rowsOf = (n: number) =>
    Array.from({ length: n }, (_, i) => ({ twin_id: `t${i}`, latitude: LAT, longitude: LON, elevation: 0 }));
  const realFetch = globalThis.fetch;
  const ask = async (n: number) => {
    globalThis.fetch = (async () => new Response(JSON.stringify({ rows: rowsOf(n) }))) as typeof fetch;
    try {
      return JSON.parse(
        await findTwinsIn(conn, { box: { south: 9, west: 19, north: 11, east: 21 }, asOf: '2026-09-01T10:00:00Z' }),
      );
    } finally {
      globalThis.fetch = realFetch;
    }
  };
  const full = await ask(5000);
  assert.equal(full.totalCount, 5000);
  assert.match(full.note, /used only 5000 of them/);
  const small = await ask(3);
  assert.equal(small.totalCount, 3);
  assert.doesNotMatch(small.note, /used only/);
});

// ─────────────────────────────────────────────────────────────────────────────
// Frustum (the third shape) + whats_in_my_view
// ─────────────────────────────────────────────────────────────────────────────

interface PoseRow {
  presenceId: bigint;
  geoLat?: number | null;
  geoLon?: number | null;
  geoElev?: number | null;
  headingDeg?: number | null;
  pitchDeg?: number | null;
  vfovDeg?: number | null;
  aspect?: number | null;
  lastUpdate?: { microsSinceUnixEpoch: bigint };
}

/** Camera over the site origin, 100 m up, looking NORTH and 30 deg down. */
const CAMERA: PoseRow = {
  presenceId: 11n,
  geoLat: LAT,
  geoLon: LON,
  geoElev: 100,
  headingDeg: 0,
  pitchDeg: -30,
  vfovDeg: 45,
  aspect: 16 / 9,
  lastUpdate: { microsSinceUnixEpoch: 1_000n },
};
const ASKER = 'abc123';

function withCamera(
  base: SpatialSources,
  poses: PoseRow[] = [CAMERA],
  presences: { presenceId: bigint; hex: string; isConnected?: boolean }[] = [{ presenceId: 11n, hex: `0x${ASKER}` }],
): SpatialSources {
  return {
    ...base,
    multiplayer: {
      db: {
        presence_state: {
          iter: () =>
            presences.map((p) => ({
              presenceId: p.presenceId,
              userIdentity: { toHexString: () => p.hex },
              isConnected: p.isConnected ?? true,
            })),
        },
        my_session_camera_poses: { iter: () => poses },
      },
    },
    askerHex: ASKER.toUpperCase(),
  };
}

// Metres -> degrees at the site (equirectangular, same as the handler).
const M_PER_DEG_LAT = (6371008.8 * Math.PI) / 180;
const M_PER_DEG_LON = M_PER_DEG_LAT * Math.cos((LAT * Math.PI) / 180);
const north = (m: number) => LAT + m / M_PER_DEG_LAT;
const east = (m: number) => LON + m / M_PER_DEG_LON;
// Horizontal half-angle of a 45 deg vertical fov at 16:9.
const HALF_HFOV = Math.atan((Math.tan((22.5 * Math.PI) / 180) * 16) / 9);

test('frustum: ahead is in, just outside the cone is out, behind and beyond farM are out', async () => {
  const halfWidthAt500 = 500 * Math.tan(HALF_HFOV);
  const conn = withCamera(
    sources({
      positions: [
        { twinId: 'ahead', latitude: north(500), longitude: LON, elevation: 0 },
        { twinId: 'edge-in', latitude: north(500), longitude: east(halfWidthAt500 - 10), elevation: 0 },
        { twinId: 'edge-out', latitude: north(500), longitude: east(halfWidthAt500 + 20), elevation: 0 },
        { twinId: 'behind', latitude: north(-500), longitude: LON, elevation: 0 },
        { twinId: 'far', latitude: north(2500), longitude: LON, elevation: 0 },
      ],
    }),
  );
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.equal(out.shape, 'frustum');
  assert.equal(out.camera.presenceId, '11');
  assert.equal(out.camera.source, 'asker');
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['ahead', 'edge-in'],
  );
  assert.equal(out.twins[0].offAxisDeg, 0);
  assert.ok(out.twins[1].offAxisDeg > 30 && out.twins[1].offAxisDeg < 37);
  assert.match(out.note, /no authored elevation/);

  const wide = JSON.parse(await findTwinsIn(conn, { frustum: { farM: 3000 } }));
  assert.ok(wide.twins.some((t: { twinId: string }) => t.twinId === 'far'));
  assert.ok(!wide.twins.some((t: { twinId: string }) => t.twinId === 'behind'));
});

test('frustum: the vertical test applies only to twins with an authored elevation', async () => {
  // Camera at 100 m looking at the horizon. A twin 200 m ahead at 5 m sits
  // 25 deg below the axis, outside a 45 deg vfov; one at 60 m (11 deg) is in;
  // one at 0 (unauthored) is tested horizontally only and stays in.
  const level: PoseRow = { ...CAMERA, pitchDeg: 0 };
  const conn = withCamera(
    sources({
      positions: [
        { twinId: 'low', latitude: north(200), longitude: LON, elevation: 5 },
        { twinId: 'ok', latitude: north(200), longitude: LON, elevation: 60 },
        { twinId: 'unknown', latitude: north(200), longitude: LON, elevation: 0 },
      ],
    }),
    [level],
  );
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.deepEqual(out.twins.map((t: { twinId: string }) => t.twinId).sort(), ['ok', 'unknown']);
});

test('frustum: results come closest-to-centre first, not nearest first', async () => {
  const conn = withCamera(
    sources({
      positions: [
        { twinId: 'near-off-axis', latitude: north(100), longitude: east(50), elevation: 0 },
        { twinId: 'far-centre', latitude: north(900), longitude: LON, elevation: 0 },
      ],
    }),
  );
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['far-centre', 'near-off-axis'],
  );
});

test('frustum: a dynamic twin is tested at its live pose and carries offAxisDeg', async () => {
  const conn = withCamera(
    sources({
      metadata: [{ twinId: 'truck-1', locationMode: { tag: 'Dynamic' }, streamName: 's' }],
      transforms: [{ streamName: 's', latitude: north(300), longitude: LON, elevation: 0 }],
      withTelemetry: true,
    }),
  );
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.equal(out.twins.length, 1);
  assert.equal(out.twins[0].source, 'dynamic');
  assert.equal(out.twins[0].offAxisDeg, 0);
});

test('frustum: the asker resolves to their FRESHEST connected presence; presenceId overrides', async () => {
  const unreal: PoseRow = {
    ...CAMERA,
    presenceId: 12n,
    headingDeg: 180,
    lastUpdate: { microsSinceUnixEpoch: 2_000n },
  };
  const stranger: PoseRow = { ...CAMERA, presenceId: 99n, headingDeg: 90 };
  const conn = withCamera(
    sources({ positions: [{ twinId: 'south', latitude: north(-300), longitude: LON, elevation: 0 }] }),
    [CAMERA, unreal, stranger],
    [
      { presenceId: 11n, hex: `0x${ASKER}` },
      { presenceId: 12n, hex: ASKER },
      { presenceId: 99n, hex: '0xffff' },
    ],
  );
  const mine = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.equal(mine.camera.presenceId, '12', 'the newer Unreal pose wins over the older web one');
  assert.equal(mine.camera.headingDeg, 180);
  assert.equal(mine.twins[0].twinId, 'south');

  const theirs = JSON.parse(await findTwinsIn(conn, { frustum: { presenceId: '99' } }));
  assert.equal(theirs.camera.source, 'presence');
  assert.equal(theirs.camera.headingDeg, 90);
  assert.equal(theirs.totalCount, 0);
});

test('frustum: honest sentences when there is no camera to look through', async () => {
  const base = sources({});
  assert.match(await findTwinsIn(base, { frustum: {} }), /Camera poses are unavailable/);
  assert.match(await findTwinsIn(withCamera(base, []), { frustum: {} }), /No camera pose for you yet/);
  assert.match(await findTwinsIn(withCamera(base, [CAMERA], []), { frustum: {} }), /no connected presence/);
  assert.match(
    await findTwinsIn(withCamera(base, [CAMERA], [{ presenceId: 11n, hex: ASKER, isConnected: false }]), { frustum: {} }),
    /no connected presence/,
  );
  assert.match(await findTwinsIn(withCamera(base), { frustum: { presenceId: '42' } }), /No camera pose for presence 42/);
  const anonymous = withCamera(base);
  anonymous.askerHex = null;
  assert.match(await findTwinsIn(anonymous, { frustum: {} }), /give frustum.presenceId/);
  assert.match(await findTwinsIn(withCamera(base), { frustum: { farM: 0 } }), /positive number of metres/);
  assert.match(
    await findTwinsIn(withCamera(base), { frustum: {}, box: { south: 0, west: 0, north: 1, east: 1 } }),
    /exactly one shape/,
  );
});

test('frustum: the MCP path uses the connection identity when no askerHex is given', async () => {
  const conn = withCamera(sources({ positions: [{ twinId: 'a', latitude: north(100), longitude: LON, elevation: 0 }] }));
  conn.askerHex = null;
  conn.multiplayer!.identity = { toHexString: () => `0x${ASKER}` };
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.equal(out.camera.presenceId, '11');
});

test('frustum: a viewer that reported no fov gets the default, and says so', async () => {
  const conn = withCamera(sources({}), [{ ...CAMERA, vfovDeg: null, aspect: null }]);
  const out = JSON.parse(await findTwinsIn(conn, { frustum: {} }));
  assert.equal(out.camera.vfovDeg, 45);
  assert.match(out.note, /no field of view/);
});

test('whats_in_my_view is the frustum bound to the asker', async () => {
  const conn = withCamera(
    sources({
      positions: [
        { twinId: 'a', latitude: north(100), longitude: LON, elevation: 0 },
        { twinId: 'b', latitude: north(2500), longitude: LON, elevation: 0 },
      ],
    }),
  );
  const out = JSON.parse(await whatsInMyView(conn, {}));
  assert.equal(out.shape, 'frustum');
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['a'],
  );
  const far = JSON.parse(await whatsInMyView(conn, { farM: 3000, limit: 1 }));
  assert.equal(far.totalCount, 2);
  assert.equal(far.returned, 1);
});

// The viewer opens kilometres above the site. A fixed 2 km far stopped short of
// the ground and answered "nothing in view" with the whole site on screen.
test('frustum: with no farM the view reaches the ground from a high camera; an explicit farM still wins', async () => {
  const high: PoseRow = { ...CAMERA, geoElev: 3000, pitchDeg: -45 };
  const conn = withCamera(sources({ positions: [{ twinId: 'site', latitude: north(2500), longitude: LON, elevation: 500 }] }), [
    high,
  ]);
  const out = JSON.parse(await whatsInMyView(conn, {}));
  assert.equal(out.camera.farM, 12000);
  assert.deepEqual(
    out.twins.map((t: { twinId: string }) => t.twinId),
    ['site'],
  );
  const short = JSON.parse(await whatsInMyView(conn, { farM: 2000 }));
  assert.equal(short.camera.farM, 2000);
  assert.equal(short.totalCount, 0);
});

test('frustum: a camera near the ground keeps the 2 km default', async () => {
  const out = JSON.parse(await whatsInMyView(withCamera(sources({ positions: [] })), {}));
  assert.equal(out.camera.farM, 2000);
});

const secondsAgo = (s: number) => ({ microsSinceUnixEpoch: BigInt(Date.now() - s * 1000) * 1000n });

test('frustum: an old pose reports its age and says it may not be the current view', async () => {
  const conn = withCamera(sources({ positions: [] }), [{ ...CAMERA, lastUpdate: secondsAgo(3 * 86400) }]);
  const out = JSON.parse(await whatsInMyView(conn, {}));
  assert.ok(Math.abs(out.camera.poseAgeSeconds - 3 * 86400) < 5);
  assert.match(out.note, /3 days old/);
  assert.match(out.note, /may not be what they see now/);
});

test('frustum: a fresh pose reports its age with no warning; a pose with no timestamp reports null', async () => {
  const fresh = JSON.parse(
    await whatsInMyView(withCamera(sources({ positions: [] }), [{ ...CAMERA, lastUpdate: secondsAgo(10) }]), {}),
  );
  assert.ok(fresh.camera.poseAgeSeconds < 15);
  assert.doesNotMatch(fresh.note, /may not be what they see now/);

  const { lastUpdate: _dropped, ...noTime } = CAMERA;
  const unknown = JSON.parse(await whatsInMyView(withCamera(sources({ positions: [] }), [noTime]), {}));
  assert.equal(unknown.camera.poseAgeSeconds, null);
  assert.doesNotMatch(unknown.note, /may not be what they see now/);
});
