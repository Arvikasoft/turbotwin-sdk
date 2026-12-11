/**
 * Stream discovery (`findTelemetryStreams` / `list_telemetry_streams`),
 * property values (`findTwinPropertyValue` / `get_twin_info`) and the
 * relative-time forms the history tools accept. In-memory caches, no server.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  findTelemetryStreams,
  findTwinPropertyValue,
  getRecentTelemetry,
  getTwinInfo,
  listTelemetryStreams,
  type TwinCoreConnectionLike,
  type TwinTelemetryConnectionLike,
} from './tool-handlers/twin';
import { parseRelativeTime } from './temporal';

const ts = (iso: string) => ({ __timestamp_micros_since_unix_epoch__: BigInt(Date.parse(iso)) * 1000n });
const rows = (r: any[]) => ({ iter: () => r });

function telemetry(): TwinTelemetryConnectionLike {
  return {
    db: {
      primitive_telemetry_double: rows([
        { streamId: 1n, streamName: 'iss-adco-cmg-momentum', value: 2822, eventTime: ts('2026-09-27T21:30:17Z') },
        { streamId: 2n, streamName: 'momentum', value: 1, eventTime: ts('2026-09-27T21:30:17Z') },
      ]),
      primitive_telemetry_string: rows([
        { streamId: 1n, streamName: 'momentum_mode', value: 'auto', eventTime: ts('2026-09-27T21:30:17Z') },
      ]),
      primitive_telemetry_bool: rows([
        { streamId: 5n, streamName: 'pump3_running', value: true, eventTime: ts('2026-09-27T21:30:17Z') },
      ]),
      complex_telemetry: rows([
        { streamId: 9n, streamName: 'the_momentum_vector', value: { tag: 'Map' }, eventTime: ts('2026-09-27T21:30:17Z') },
      ]),
      twin_transform: rows([
        {
          streamId: 3n,
          streamName: 'truck7_pose',
          latitude: 1,
          longitude: 2,
          elevation: 3,
          yaw: 0,
          pitch: 0,
          roll: 0,
          eventTime: ts('2026-09-27T21:30:17Z'),
          description: '',
        },
      ]),
    },
  };
}

function core(): TwinCoreConnectionLike {
  const twins = [{ twinId: 'pump-3', dtmi: 'dtmi:example:Pump;1' }];
  const props = [
    { twinId: 'pump-3', name: 'flowRate', propertyId: 10n },
    { twinId: 'pump-3', name: 'Label', propertyId: 11n },
    { twinId: 'pump-3', name: 'unset', propertyId: 12n },
  ];
  return {
    db: {
      digital_twin: { iter: () => twins, twinId: { find: (id: string) => twins.find((t) => t.twinId === id) } },
      twin_property: rows(props) as TwinCoreConnectionLike['db']['twin_property'],
      dtdl_interface: { dtmi: { find: () => ({ displayName: 'Pump' }) } },
      twin_telemetry_link: rows([
        { linkId: 1n, twinId: 'pump-3', streamName: 'pump3_running', telemetryName: 'running' },
        { linkId: 2n, twinId: 'iss', streamName: 'iss-adco-cmg-momentum', telemetryName: 'cmgMomentum' },
      ]) as TwinCoreConnectionLike['db']['twin_telemetry_link'],
      // pk accessor path (bigint id) ...
      primitive_property_double: {
        propertyId: { find: (id: bigint) => (id === 10n ? { propertyId: 10n, value: 42.5 } : undefined) },
      },
      // ... and the scan fallback (no accessor).
      primitive_property_string: rows([{ propertyId: 11n, value: 'Main pump' }]),
    },
    reducers: { updateTwinPropertiesFromJson: async () => {} },
  };
}

test('findTelemetryStreams: one stream per row across type tables, ranked exact > prefix > substring', () => {
  const all = findTelemetryStreams({ telemetry: telemetry(), core: core() });
  assert.equal(all.length, 6);
  const out = findTelemetryStreams({ telemetry: telemetry(), core: core() }, 'MOMENTUM');
  assert.deepEqual(
    out.map((s) => [s.streamName, s.type]),
    [
      ['momentum', 'Double'], // exact
      ['momentum_mode', 'String'], // prefix
      ['iss-adco-cmg-momentum', 'Double'], // substring
      ['the_momentum_vector', 'Complex'],
    ],
  );
  const iss = out[2];
  assert.equal(iss.value, 2822);
  assert.equal(iss.eventTime, '2026-09-27T21:30:17.000Z');
  assert.deepEqual(iss.twinIds, ['iss']);
  assert.equal(iss.telemetryName, 'cmgMomentum');
});

test('findTelemetryStreams: multi-word fragment, separators and link fields', () => {
  const conns = { telemetry: telemetry(), core: core() };
  assert.deepEqual(
    findTelemetryStreams(conns, 'CMG momentum').map((s) => s.streamName),
    ['iss-adco-cmg-momentum'],
  );
  assert.deepEqual(
    findTelemetryStreams(conns, 'cmg_momentum').map((s) => s.streamName),
    ['iss-adco-cmg-momentum'],
  );
  // matched via the linked twin id / telemetry name, not the stream name
  assert.deepEqual(
    findTelemetryStreams(conns, 'pump-3').map((s) => s.streamName),
    ['pump3_running'],
  );
  assert.deepEqual(
    findTelemetryStreams(conns, 'cmgMomentum').map((s) => s.streamName),
    ['iss-adco-cmg-momentum'],
  );
  assert.deepEqual(findTelemetryStreams(conns, 'nothing like it'), []);
  const pose = findTelemetryStreams(conns, 'truck7')[0];
  assert.equal(pose.type, 'Location');
  assert.deepEqual(pose.value, { latitude: 1, longitude: 2, elevation: 3, yaw: 0, pitch: 0, roll: 0 });
});

test('list_telemetry_streams: counts, limit, and the link-only fallback', async () => {
  const out = JSON.parse(await listTelemetryStreams({ telemetry: telemetry(), core: core() }, { query: 'momentum', limit: 2 }));
  assert.equal(out.totalCount, 4);
  assert.equal(out.returned, 2);
  assert.equal(out.hint, undefined);
  // No match must not dead-end: point at the twin-property path.
  const none = JSON.parse(await listTelemetryStreams({ telemetry: telemetry(), core: core() }, { query: 'pressure' }));
  assert.equal(none.totalCount, 0);
  assert.match(none.hint, /get_twin_info/);

  const links = JSON.parse(await listTelemetryStreams({ core: core() }, { query: 'cmg momentum' }));
  assert.equal(links.source, 'twin_telemetry_link');
  assert.match(links.note, /stream types unavailable/);
  assert.deepEqual(links.streams, [{ streamName: 'iss-adco-cmg-momentum', twinIds: ['iss'], telemetryName: 'cmgMomentum' }]);
});

// A new project has only its Core database. A telemetry tool without a
// telemetry connection must say so, or the model reports an outage.
test('telemetry tools without a telemetry connection name both causes: none deployed, or the connection is down', async () => {
  const answers = [
    await getRecentTelemetry({}, {}),
    await listTelemetryStreams({}, {}),
    JSON.parse(await listTelemetryStreams({ core: core() }, {})).note,
  ];
  for (const answer of answers) {
    assert.match(answer, /this project has no telemetry database/);
    assert.match(answer, /a new project has only its Core database/);
    assert.match(answer, /or its connection is down/);
  }
});

test('findTwinPropertyValue: double via pk accessor, string via scan, case-insensitive name', () => {
  assert.deepEqual(findTwinPropertyValue(core(), 'pump-3', 'flowRate'), {
    propertyId: '10',
    name: 'flowRate',
    table: 'primitive_property_double',
    type: 'Double',
    value: 42.5,
  });
  assert.deepEqual(findTwinPropertyValue(core(), 'pump-3', 'label'), {
    propertyId: '11',
    name: 'Label',
    table: 'primitive_property_string',
    type: 'String',
    value: 'Main pump',
  });
  assert.equal(findTwinPropertyValue(core(), 'pump-3', 'unset')?.table, null);
  assert.equal(findTwinPropertyValue(core(), 'pump-3', 'nope'), null);
});

test('get_twin_info includes current property values', async () => {
  const out = JSON.parse(await getTwinInfo(core(), { twinId: 'pump-3' }));
  assert.equal(out.propertyCount, 3);
  assert.deepEqual(out.properties[0], { name: 'flowRate', propertyId: '10', type: 'Double', value: 42.5 });
  assert.deepEqual(out.properties[1], { name: 'Label', propertyId: '11', type: 'String', value: 'Main pump' });
});

test('get_twin_info says when it cut the properties, and names the read that lists them all', async () => {
  const withProps = (n: number): TwinCoreConnectionLike => {
    const c = core();
    (c.db as any).twin_property = rows(
      Array.from({ length: n }, (_, i) => ({ propertyId: BigInt(1000 + i), twinId: 'pump-3', name: `p${i}` })),
    );
    return c;
  };
  const conn = withProps(27);
  (conn.db as any).primitive_property_double = rows([{ propertyId: 1025n, value: 148.2 }]);
  const cut = JSON.parse(await getTwinInfo(conn, { twinId: 'pump-3' }));
  assert.equal(cut.propertyCount, 27);
  assert.equal(cut.properties.length, 25);
  assert.deepEqual(cut.moreProperties, [
    { name: 'p25', propertyId: '1025', table: 'primitive_property_double' },
    { name: 'p26', propertyId: '1026', table: null },
  ]);
  assert.match(cut.note, /first 25 of 27 properties/);
  assert.match(cut.note, /moreProperties names the next 2/);
  assert.match(cut.note, /query_table on twin_property with a twinId filter and limit 27/);

  const whole = JSON.parse(await getTwinInfo(withProps(25), { twinId: 'pump-3' }));
  assert.equal(whole.properties.length, 25);
  assert.equal(whole.note, undefined);
  assert.equal(whole.moreProperties, undefined);
});

test('get_twin_info keeps the cut note ahead of the values, where history compaction cuts last', async () => {
  const c = core();
  (c.db as any).twin_property = rows(
    Array.from({ length: 26 }, (_, i) => ({ propertyId: BigInt(i), twinId: 'pump-3', name: `p${i}` })),
  );
  const json = await getTwinInfo(c, { twinId: 'pump-3' });
  assert.ok(json.indexOf('"note"') < json.indexOf('"properties"'), json.slice(0, 300));
});

test('get_twin_info caps the names it adds, and the note still names the read for the rest', async () => {
  const c = core();
  (c.db as any).twin_property = rows(
    Array.from({ length: 500 }, (_, i) => ({ propertyId: BigInt(i), twinId: 'pump-3', name: `p${i}` })),
  );
  const out = JSON.parse(await getTwinInfo(c, { twinId: 'pump-3' }));
  assert.equal(out.moreProperties.length, 200);
  assert.match(out.note, /moreProperties names the next 200/);
  assert.match(out.note, /limit 500/);
});

test('parseRelativeTime: "an hour ago", "a day ago", "now", "yesterday"', () => {
  const near = (iso: string, msAgo: number) => assert.ok(Math.abs(Date.now() - msAgo - Date.parse(iso)) < 5000, iso);
  near(parseRelativeTime('an hour ago'), 3_600_000);
  near(parseRelativeTime('a day ago'), 86_400_000);
  near(parseRelativeTime('2 hours ago'), 7_200_000);
  near(parseRelativeTime('now'), 0);
  near(parseRelativeTime('yesterday'), 86_400_000);
  assert.equal(parseRelativeTime('2026-09-27T21:30:17Z'), '2026-09-27T21:30:17Z');
  assert.equal(parseRelativeTime('2026-09-27 21:30:17 UTC'), '2026-09-27T21:30:17Z');
  assert.equal(parseRelativeTime('2026-09-27 21:30'), '2026-09-27T21:30:00Z');
  assert.equal(parseRelativeTime('2026-09-27T21:30:17+02:00'), '2026-09-27T21:30:17+02:00');
});

test('list_telemetry_streams: a large unfiltered list asks for exact example names', async () => {
  const many = rows(
    Array.from({ length: 12 }, (_, i) => ({
      streamId: BigInt(i + 1),
      streamName: `iss-sys-${i}`,
      value: i,
      eventTime: ts('2026-09-27T21:30:17Z'),
    })),
  );
  const conn = { telemetry: { db: { primitive_telemetry_double: many } } as TwinTelemetryConnectionLike };
  const all = JSON.parse(await listTelemetryStreams(conn, {}));
  assert.match(all.hint, /exact streamName/);
  const small = JSON.parse(await listTelemetryStreams({ telemetry: telemetry(), core: core() }, {}));
  assert.equal(small.hint, undefined); // few streams: no nudge
  const filtered = JSON.parse(await listTelemetryStreams(conn, { query: 'sys' }));
  assert.equal(filtered.hint, undefined); // a query already narrows the list
});
