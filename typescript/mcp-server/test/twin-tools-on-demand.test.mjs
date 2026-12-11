/**
 * The twin, spatial, telemetry and edit tools read one-off (the shared plans in
 * @turbotwin/sdk one-off-reads.ts), so each answers from an EMPTY cache exactly
 * what its SDK handler answered over the full subscribed cache (today's answer).
 * No read takes twin_property or a primitive_property_* table whole.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  onDemandTables,
  getTwinInfo,
  listTwins,
  searchTwins,
  findTwinsIn,
  findTwinsMissing,
  findPathTool,
  queryCollectedRows,
  getRecentTelemetry,
  listTelemetryStreams,
  listEdits,
  TELEMETRY_TABLE_NAMES,
} from '@turbotwin/sdk';
import { createTwinTools } from '../src/tools/twin-tools.ts';
import { createWatchTools } from '../src/tools/watch-tools.ts';
import { runTool } from '../src/tools/types.ts';
import { fakeConn, hexId } from './fake-conn.mjs';

const ME = hexId('aa');
const now = BigInt(Date.now()) * 1000n;
const line = (coords) => ({ tag: 'Geospatial', value: { tag: 'LineString', value: { coordinates: coords } } });

const coreServer = {
  system_config: [],
  digital_twin: [
    { twinId: 'pump-1', dtmi: 'dtmi:x:Pump;1' },
    { twinId: 'pipe-1', dtmi: 'dtmi:x:Pipe;1' },
    { twinId: 'truck-1', dtmi: 'dtmi:x:Truck;1' },
  ],
  dtdl_interface: [{ dtmi: 'dtmi:x:Pump;1', displayName: 'Pump' }],
  twin_property: [
    { propertyId: 1n, twinId: 'pump-1', name: 'name' },
    { propertyId: 2n, twinId: 'pipe-1', name: 'name' },
    { propertyId: 3n, twinId: 'pump-1', name: 'temperature' },
    { propertyId: 4n, twinId: 'pipe-1', name: 'route' },
    { propertyId: 5n, twinId: 'pipe-1', name: 'diameter' },
    { propertyId: 6n, twinId: 'pump-1', name: 'samples' },
  ],
  primitive_property_string: [
    { propertyId: 1n, twinId: 'pump-1', value: 'Pump One' },
    { propertyId: 2n, twinId: 'pipe-1', value: 'Main Pipe' },
    { propertyId: 6n, twinId: 'pump-1', value: '[{"depth":1,"au":2},{"depth":2,"au":3}]' },
  ],
  primitive_property_double: [
    { propertyId: 3n, twinId: 'pump-1', value: 71.5 },
    { propertyId: 5n, twinId: 'pipe-1', value: 0.5 },
  ],
  complex_property: [
    {
      propertyId: 4n,
      twinId: 'pipe-1',
      name: 'route',
      value: line([
        { longitude: 10, latitude: 60 },
        { longitude: 10.01, latitude: 60 },
      ]),
    },
  ],
  twin_position: [{ twinId: 'pump-1', latitude: 60, longitude: 10, elevation: 0 }],
  turbotwin_metadata: [
    { twinId: 'pump-1', locationMode: { tag: 'Static' } },
    { twinId: 'pipe-1', locationMode: { tag: 'Static' } },
    { twinId: 'truck-1', locationMode: { tag: 'Dynamic' }, streamName: 'truck-1-pose' },
  ],
  twin_asset_binding: [],
  model_asset_binding: [{ dtmi: 'dtmi:x:Pump;1' }],
  twin_telemetry_link: [{ twinId: 'pump-1', streamName: 'pump-1-temp', telemetryName: 'temp' }],
  edit_journal: [
    { editId: 1n, at: { microsSinceUnixEpoch: 1n }, kind: { tag: 'PropertyChanged' }, actorLabel: 'aa', summary: 'set temperature' },
    { editId: 2n, at: { microsSinceUnixEpoch: 2n }, kind: { tag: 'TwinMoved' }, actorLabel: 'aa', summary: 'moved pump-1' },
  ],
};
const telemetryServer = {
  primitive_telemetry_double: [{ streamId: 1n, streamName: 'pump-1-temp', value: 70, eventTime: now }],
  twin_transform: [{ streamId: 9n, streamName: 'truck-1-pose', twinId: 'truck-1', latitude: 60.0005, longitude: 10.0005, elevation: 0, eventTime: now }],
};
const mpServer = {
  presence_state: [{ presenceId: 1n, isConnected: true, userIdentity: ME }],
  my_session_camera_poses: [
    { presenceId: 1n, geoLat: 60, geoLon: 9.999, geoElev: 2, headingDeg: 90, pitchDeg: 0, vfovDeg: 45, aspect: 1.7, lastUpdate: { microsSinceUnixEpoch: now } },
  ],
};

/** A ctx over fake connections whose cache is full (`cached`: every table subscribed) or empty (the small standing set). */
function makeCtx(cached) {
  const calls = [];
  const core = fakeConn({
    identity: ME,
    server: coreServer,
    cached,
    extra: {
      reducers: { undoEdit: async (a) => void calls.push(['undoEdit', a]) },
      procedures: { undoBeforeState: async () => ({ tag: 'Location', value: {} }) },
    },
  });
  const ctx = {
    connections: {
      core,
      telemetry: fakeConn({ identity: ME, server: telemetryServer, cached }),
      multiplayer: fakeConn({ identity: ME, server: mpServer, cached }),
    },
    // With a full cache the standing subscription holds every table, else none.
    connectionManager: { getModuleNames: () => ({ core: '' }), isTableCached: () => !!cached },
    config: {},
  };
  ctx.onDemand = onDemandTables((m) => ctx.connections[m], { applyTimeoutMs: 100, warn: () => {} });
  const byName = Object.fromEntries([...createTwinTools(ctx), ...createWatchTools(ctx)].map((t) => [t.name, t]));
  const run = async (name, args = {}) => (await runTool(ctx, byName[name], args)).content.map((c) => c.text).join('\n');
  return { ctx, run, calls };
}

/** Today's answers: the SDK handlers straight on a full cache. */
const full = makeCtx(true).ctx.connections;
const today = {
  get_twin_info: (a) => getTwinInfo(full.core, a),
  list_twins: (a) => listTwins(full.core, a),
  search_twins: (a) => searchTwins(full.core, a),
  find_twins_missing: (a) => findTwinsMissing(full.core, a),
  query_collected_rows: (a) => queryCollectedRows(full.core, a),
  find_twins_in: (a) => findTwinsIn({ core: full.core, telemetry: full.telemetry, multiplayer: full.multiplayer, temporal: null }, a),
  find_path: (a) => findPathTool({ core: full.core, telemetry: full.telemetry, temporal: null }, a),
  get_recent_telemetry: (a) => getRecentTelemetry({ telemetry: full.telemetry }, a),
  list_telemetry_streams: (a) => listTelemetryStreams({ telemetry: full.telemetry, core: full.core }, a),
  list_edits: (a) => listEdits(full.core, a),
};

const CASES = [
  ['get_twin_info', { twinId: 'pump-1' }, /Pump One/],
  ['get_twin_info', { twinId: 'nope' }, /not found/],
  ['list_twins', {}, /Main Pipe/],
  ['list_twins', { dtmi: 'dtmi:x:Nope;1' }, /No twin has the exact model/],
  ['search_twins', { query: 'pump one' }, /pump-1/],
  ['find_twins_missing', { kind: 'location' }, /pipe-1/],
  ['find_twins_missing', { kind: 'binding' }, /"twinIds":\["pipe-1","truck-1"\]/],
  ['query_collected_rows', { twinId: 'pump-1', property: 'samples' }, /depth/],
  ['find_twins_in', { radius: { center: { twinId: 'pump-1' }, meters: 500 } }, /truck-1/],
  ['find_twins_in', { box: { south: 59, west: 9, north: 61, east: 11 } }, /Pump One/],
  ['find_twins_in', { frustum: {} }, /"source":"asker"/],
  ['find_path', { from: { twinId: 'pump-1' }, to: { lat: 60, lon: 10.01 }, filter: { property: 'diameter', min: 0.1 } }, /Main Pipe/],
  // The filter's name in another case: the handler matched it case-insensitively over the cache.
  ['find_path', { from: { twinId: 'pump-1' }, to: { lat: 60, lon: 10.01 }, filter: { property: 'DIAMETER', min: 0.1 } }, /Main Pipe/],
  ['find_path', { from: { lat: 60, lon: 10 }, to: { lat: 60, lon: 10.01 }, lineProperty: 'route' }, /lengthM/],
  ['get_recent_telemetry', {}, /pump-1-temp/],
  ['list_telemetry_streams', { query: 'pump' }, /"twinIds":\["pump-1"\]/],
  ['list_edits', {}, /moved pump-1/],
];

for (const [name, args, expect] of CASES) {
  test(`${name} ${JSON.stringify(args)} answers from an empty cache what it answered over the full cache`, async () => {
    const want = await today[name](args);
    assert.match(want, expect);
    for (const cached of [false, true]) {
      const { ctx, run } = makeCtx(cached);
      assert.equal(await run(name, args), want);
      const queries = Object.values(ctx.connections).flatMap((c) => c.queries);
      const whole = queries.filter((q) => /^SELECT \* FROM (twin_property|primitive_property_\w+)$/.test(q));
      assert.deepEqual(whole, [], 'no read takes twin_property or a property value table whole');
    }
  });
}

test('get_recent_telemetry and watch_telemetry read the standing telemetry cache with no request (the UI polls every 5 s)', async () => {
  const { ctx, run } = makeCtx(true);
  assert.match(await run('get_recent_telemetry', {}), /pump-1-temp/);
  assert.match(await run('watch_telemetry', {}), /pump-1-temp/);
  assert.deepEqual(ctx.connections.telemetry.queries, []);
});

test('get_recent_telemetry on an empty cache subscribes the value tables once, then it, watch_telemetry and list_telemetry_streams read the cache', async () => {
  const { ctx, run } = makeCtx(false);
  const tel = ctx.connections.telemetry;
  assert.match(await run('get_recent_telemetry', {}), /pump-1-temp/, 'the first call answers one-off');
  assert.doesNotMatch(await run('get_recent_telemetry', {}), /not loaded/);
  await new Promise((r) => setTimeout(r, 10));
  assert.deepEqual([...tel.subscribed].sort(), [...TELEMETRY_TABLE_NAMES].sort(), 'each value table subscribed once');
  const before = tel.queries.length;
  assert.match(await run('get_recent_telemetry', {}), /pump-1-temp/);
  assert.match(await run('watch_telemetry', {}), /pump-1-temp/);
  assert.match(await run('list_telemetry_streams', { query: 'pump' }), /pump-1-temp/);
  assert.deepEqual(tel.queries.slice(before), [], 'no telemetry read once the tables are loaded');
});

test('find_twins_in subscribes the camera pose view only for the frustum shape', async () => {
  const { ctx, run } = makeCtx(false);
  await run('find_twins_in', { box: { south: 59, west: 9, north: 61, east: 11 } });
  assert.deepEqual(ctx.connections.multiplayer.subscribed, []);
  await run('find_twins_in', { frustum: {} });
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_session_camera_poses']);
});

test('undo_edit finds the row in a one-off read of the journal and undoes it through the module', async () => {
  const { run, calls } = makeCtx(false);
  assert.match(await run('undo_edit', { editId: '2' }), /Undone edit #2: moved pump-1/);
  assert.deepEqual(calls, [['undoEdit', { editId: 2n, before: { tag: 'Location', value: {} } }]]);
  assert.match(await run('undo_edit', { editId: '0' }), /older than the edit history/);
});

test('watch_telemetry reads the latest readings one-off', async () => {
  for (const cached of [false, true]) {
    const out = JSON.parse(await makeCtx(cached).run('watch_telemetry', { streamIds: ['1'] }));
    assert.equal(out.streamCount, 1);
    assert.equal(out.readings[0].streamName, 'pump-1-temp');
  }
});
