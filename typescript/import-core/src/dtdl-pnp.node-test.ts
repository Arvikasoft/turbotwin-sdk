/**
 * dtdl-pnp adapter test — Azure IoT Plug and Play (PnP) tolerance.
 * Three realistic PnP-flavored fixtures
 * (Thermostat-like semantic co-types + units, a TemperatureController-like
 * multi-interface doc with components + extends, a v3 doc with a Command +
 * inline Object schema + schemas-section reuse) plus a plain hand-written
 * DTDL v2 regression fixture that must pass through with zero warnings.
 * Mirrors geojson.node-test.ts's shape: fixtures built inline, no external
 * file needed.
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';

import { dtdlModelsFromNormalized, normalizeDtdlPnp, type NormalizedInterface } from './index';

// ── Fixture 1: Thermostat-like — semantic co-types + units ────────────────
const THERMOSTAT = {
  '@id': 'dtmi:com:example:Thermostat;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;2',
  displayName: 'Thermostat',
  contents: [
    {
      '@type': ['Telemetry', 'Temperature'],
      name: 'temperature',
      schema: 'double',
      unit: 'degreeCelsius',
    },
    {
      '@type': ['Property', 'Temperature'],
      name: 'targetTemperature',
      schema: 'double',
      unit: 'degreeCelsius',
      writable: true,
    },
    {
      '@type': 'Property',
      name: 'maxTempSetting',
      schema: 'double',
      writable: true,
    },
  ],
};

test('Thermostat: semantic co-types flatten to the base type; unit + semantic type preserved in comment with a warning', () => {
  const { interfaces, warnings } = normalizeDtdlPnp(THERMOSTAT);
  assert.equal(interfaces.length, 1);
  const iface = interfaces[0];
  assert.equal(iface.dtmi, 'dtmi:com:example:Thermostat;1');
  assert.equal(iface.context, 'dtmi:dtdl:context;2');
  assert.equal(iface.displayName, 'Thermostat');

  assert.equal(iface.telemetries.length, 1);
  const temp = iface.telemetries[0];
  assert.equal(temp.name, 'temperature');
  assert.deepEqual(temp.schema, { kind: 'primitive', name: 'double' });
  assert.equal(temp.comment, 'Unit: degreeCelsius; Semantic type: Temperature');

  assert.equal(iface.properties.length, 2);
  const target = iface.properties.find((p) => p.name === 'targetTemperature')!;
  assert.equal(target.writable, true);
  assert.equal(target.comment, 'Unit: degreeCelsius; Semantic type: Temperature');

  const maxTemp = iface.properties.find((p) => p.name === 'maxTempSetting')!;
  assert.equal(maxTemp.comment, null); // no unit, no extra co-type — nothing to preserve

  // Preservation is always accompanied by a warning so it stays auditable.
  const unitWarnings = warnings.filter((w) => w.includes("preserved in 'comment'"));
  assert.equal(unitWarnings.length, 2); // temperature + targetTemperature

  // Never throws, and the wire encoder accepts the output.
  const models = dtdlModelsFromNormalized(interfaces);
  assert.equal(models.length, 1);
});

// ── Fixture 2: TemperatureController-like — multi-interface + components + extends ──
const DEVICE_INFO_DTMI = 'dtmi:com:example:DeviceInformation;1';
const THERMOSTAT_DTMI = 'dtmi:com:example:Thermostat;1';
const TEMP_CONTROLLER_DTMI = 'dtmi:com:example:TemperatureController;1';

const TEMPERATURE_CONTROLLER_DOC = [
  {
    ...THERMOSTAT,
    // extends as a bare STRING (not an array) — must normalize to an array.
    extends: 'dtmi:com:example:BaseThermostat;1',
  },
  {
    '@id': DEVICE_INFO_DTMI,
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;2',
    displayName: 'Device Information',
    // extends as an ARRAY, referencing something outside this batch — extends
    // is passed through regardless of whether the target is present.
    extends: ['dtmi:com:example:BaseDevice;1'],
    contents: [{ '@type': 'Property', name: 'manufacturer', schema: 'string' }],
  },
  {
    '@id': TEMP_CONTROLLER_DTMI,
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;2',
    displayName: 'Temperature Controller',
    contents: [
      { '@type': 'Component', name: 'deviceInformation', schema: DEVICE_INFO_DTMI },
      { '@type': 'Component', name: 'thermostat1', schema: THERMOSTAT_DTMI },
      // Unresolvable within this batch — still passed through (may already
      // exist in the project), but with an explicit warning.
      { '@type': 'Component', name: 'externalThing', schema: 'dtmi:com:example:NotInThisBatch;1' },
    ],
  },
];

test('TemperatureController: multi-interface array, extends string→array and array pass-through, components resolved within the batch', () => {
  const { interfaces, warnings } = normalizeDtdlPnp(TEMPERATURE_CONTROLLER_DOC);
  assert.equal(interfaces.length, 3);

  const thermostat = interfaces.find((i) => i.dtmi === THERMOSTAT_DTMI)!;
  assert.deepEqual(thermostat.extendsDtmis, ['dtmi:com:example:BaseThermostat;1']); // string → array

  const deviceInfo = interfaces.find((i) => i.dtmi === DEVICE_INFO_DTMI)!;
  assert.deepEqual(deviceInfo.extendsDtmis, ['dtmi:com:example:BaseDevice;1']); // array pass-through

  const controller = interfaces.find((i) => i.dtmi === TEMP_CONTROLLER_DTMI)!;
  assert.equal(controller.components.length, 3);
  const deviceInfoComponent = controller.components.find((c) => c.name === 'deviceInformation')!;
  assert.equal(deviceInfoComponent.schemaDtmi, DEVICE_INFO_DTMI);
  const thermostatComponent = controller.components.find((c) => c.name === 'thermostat1')!;
  assert.equal(thermostatComponent.schemaDtmi, THERMOSTAT_DTMI);
  const externalComponent = controller.components.find((c) => c.name === 'externalThing')!;
  assert.equal(externalComponent.schemaDtmi, 'dtmi:com:example:NotInThisBatch;1');

  // Resolved-in-batch components produce NO "not found" warning...
  assert.equal(
    warnings.some((w) => w.includes('deviceInformation') && w.includes('not found')),
    false,
  );
  assert.equal(
    warnings.some((w) => w.includes('thermostat1') && w.includes('not found')),
    false,
  );
  // ...but the unresolvable one does, and is still passed through (not dropped).
  assert.ok(warnings.some((w) => w.includes('externalThing') && w.includes('not found among the interfaces')));

  const models = dtdlModelsFromNormalized(interfaces);
  assert.equal(models.length, 3);
});

// ── Fixture 3: v3 — Command skipped, inline Object schema, schemas-section reuse ──
const SENSOR_V3 = {
  '@id': 'dtmi:com:example:Sensor;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;3',
  displayName: 'Sensor',
  schemas: [
    {
      '@id': 'dtmi:com:example:Coordinates;1',
      '@type': 'Object',
      fields: [
        { name: 'lat', schema: 'double' },
        { name: 'lon', schema: 'double' },
      ],
    },
  ],
  contents: [
    {
      '@type': 'Property',
      name: 'location',
      schema: 'dtmi:com:example:Coordinates;1', // schemas-section reuse by DTMI
    },
    {
      '@type': 'Telemetry',
      name: 'reading',
      schema: {
        '@type': 'Object',
        fields: [
          { name: 'value', schema: 'double' },
          { name: 'quality', schema: 'string' },
        ],
      },
    },
    {
      '@type': 'Command',
      name: 'reset',
    },
  ],
};

test('v3 Sensor: @context;3 tolerated, schemas-section DTMI reuse inlined, inline Object schema, Command skipped with a warning', () => {
  const { interfaces, warnings } = normalizeDtdlPnp(SENSOR_V3);
  assert.equal(interfaces.length, 1);
  const iface = interfaces[0];
  assert.equal(iface.context, 'dtmi:dtdl:context;3');

  const location = iface.properties.find((p) => p.name === 'location')!;
  assert.deepEqual(location.schema, {
    kind: 'object',
    fields: [
      { name: 'lat', schema: 'double' },
      { name: 'lon', schema: 'double' },
    ],
  });

  const reading = iface.telemetries.find((t) => t.name === 'reading')!;
  assert.deepEqual(reading.schema, {
    kind: 'object',
    fields: [
      { name: 'value', schema: 'double' },
      { name: 'quality', schema: 'string' },
    ],
  });

  // Command is neither a property nor a telemetry — omitted, never throws.
  assert.equal(
    iface.properties.some((p) => p.name === 'reset'),
    false,
  );
  assert.equal(
    iface.telemetries.some((t) => t.name === 'reset'),
    false,
  );
  assert.ok(warnings.some((w) => w.includes('reset') && w.includes('Command')));

  const models = dtdlModelsFromNormalized(interfaces);
  assert.equal(models.length, 1);
});

// ── Regression: an ordinary hand-written DTDL v2 model passes through byte-stable ──
const PLAIN_MODEL = {
  '@id': 'dtmi:example:Pump;1',
  '@type': 'Interface',
  '@context': 'dtmi:dtdl:context;2',
  displayName: 'Pump',
  contents: [
    { '@type': 'Property', name: 'displayName', schema: 'string', writable: true },
    { '@type': 'Property', name: 'power', schema: 'double' },
    { '@type': 'Telemetry', name: 'flowRate', schema: 'double' },
    { '@type': 'Relationship', name: 'contains', target: 'dtmi:example:Site;1' },
  ],
};

test('regression: an ordinary (non-PnP) model normalizes byte-stable and produces zero warnings', () => {
  const { interfaces, warnings } = normalizeDtdlPnp(PLAIN_MODEL);
  assert.deepEqual(warnings, []);
  assert.equal(interfaces.length, 1);

  const expected: NormalizedInterface = {
    dtmi: 'dtmi:example:Pump;1',
    displayName: 'Pump',
    description: '',
    comment: null,
    context: 'dtmi:dtdl:context;2',
    extendsDtmis: [],
    properties: [
      {
        name: 'displayName',
        schema: { kind: 'primitive', name: 'string' },
        writable: true,
        displayName: '',
        description: '',
        comment: null,
      },
      {
        name: 'power',
        schema: { kind: 'primitive', name: 'double' },
        writable: false,
        displayName: '',
        description: '',
        comment: null,
      },
    ],
    telemetries: [
      {
        name: 'flowRate',
        schema: { kind: 'primitive', name: 'double' },
        displayName: '',
        description: '',
        comment: null,
      },
    ],
    components: [],
    relationships: [
      {
        name: 'contains',
        targetDtmi: 'dtmi:example:Site;1',
        writable: false,
        maxMultiplicity: 0,
        displayName: '',
        description: '',
        comment: null,
      },
    ],
  };
  assert.deepEqual(interfaces[0], expected);

  // The wire encoder matches CreateModelDialog.tsx's known-working `modelData` shape exactly.
  const models = dtdlModelsFromNormalized(interfaces);
  assert.deepEqual(models[0], {
    interface: {
      dtmi: 'dtmi:example:Pump;1',
      displayName: { entries: [{ key: 'en', value: 'Pump' }] },
      extendsDtmis: [],
      context: 'dtmi:dtdl:context;2',
      comment: null,
      description: { entries: [] },
    },
    properties: [
      {
        name: 'displayName',
        schema: { tag: 'Primitive', value: { tag: 'String' } },
        writable: true,
        displayName: { entries: [] },
        comment: null,
        description: { entries: [] },
      },
      {
        name: 'power',
        schema: { tag: 'Primitive', value: { tag: 'Double' } },
        writable: false,
        displayName: { entries: [] },
        comment: null,
        description: { entries: [] },
      },
    ],
    telemetries: [
      {
        name: 'flowRate',
        schema: { tag: 'Primitive', value: { tag: 'Double' } },
        displayName: { entries: [] },
        comment: null,
        description: { entries: [] },
      },
    ],
    components: [],
    relationships: [
      {
        name: 'contains',
        targetDtmi: 'dtmi:example:Site;1',
        writable: false,
        maxMultiplicity: 0,
        displayName: { entries: [] },
        comment: null,
        description: { entries: [] },
        properties: [],
      },
    ],
    visualAsset: null,
    ueClass: null,
  });
});

// ── Localized displayName/description, geospatial, Enum, Map, Array schemas ──

test("localized displayName/description objects resolve to 'en' (or first) value, with a warning for dropped locales", () => {
  const doc = {
    '@id': 'dtmi:example:Localized;1',
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;2',
    displayName: { en: 'English Name', de: 'Deutscher Name' },
    description: { fr: 'Seule langue' }, // no 'en' — falls back to first key
    contents: [],
  };
  const { interfaces, warnings } = normalizeDtdlPnp(doc);
  assert.equal(interfaces[0].displayName, 'English Name');
  assert.equal(interfaces[0].description, 'Seule langue');
  assert.ok(warnings.some((w) => w.includes('displayName') && w.includes('locales')));
});

test('geospatial schemas pass straight through (already first-class on the server)', () => {
  const doc = {
    '@id': 'dtmi:example:Geo;1',
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;3',
    contents: [{ '@type': 'Property', name: 'location', schema: 'point' }],
  };
  const { interfaces, warnings } = normalizeDtdlPnp(doc);
  assert.deepEqual(interfaces[0].properties[0].schema, { kind: 'geospatial', name: 'point' });
  assert.deepEqual(warnings, []);
});

test('Enum and Map inline schemas normalize; a nested (non-primitive) Object field is dropped with a warning, not the whole schema', () => {
  const doc = {
    '@id': 'dtmi:example:Complex;1',
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;2',
    contents: [
      {
        '@type': 'Property',
        name: 'status',
        schema: {
          '@type': 'Enum',
          valueSchema: 'string',
          enumValues: [
            { name: 'Ok', enumValue: 'ok' },
            { name: 'Fault', enumValue: 'fault' },
          ],
        },
      },
      {
        '@type': 'Property',
        name: 'tags',
        schema: {
          '@type': 'Map',
          mapKey: { name: 'key', schema: 'string' },
          mapValue: { name: 'value', schema: 'string' },
        },
      },
      {
        '@type': 'Property',
        name: 'nested',
        schema: {
          '@type': 'Object',
          fields: [
            { name: 'flat', schema: 'double' },
            {
              name: 'deep',
              schema: { '@type': 'Object', fields: [{ name: 'x', schema: 'double' }] },
            },
          ],
        },
      },
    ],
  };
  const { interfaces, warnings } = normalizeDtdlPnp(doc);
  const props = interfaces[0].properties;

  const status = props.find((p) => p.name === 'status')!;
  assert.deepEqual(status.schema, {
    kind: 'enum',
    valueSchema: 'String',
    values: [
      { name: 'Ok', value: 'ok' },
      { name: 'Fault', value: 'fault' },
    ],
  });

  const tags = props.find((p) => p.name === 'tags')!;
  assert.deepEqual(tags.schema, { kind: 'map', mapKeyName: 'key', mapValueName: 'value', valueSchema: 'string' });

  const nested = props.find((p) => p.name === 'nested')!;
  assert.deepEqual(nested.schema, { kind: 'object', fields: [{ name: 'flat', schema: 'double' }] });
  assert.ok(warnings.some((w) => w.includes('deep') && w.includes('primitive')));
});

test('a Relationship without an explicit target is skipped with a warning (server requires a concrete targetDtmi)', () => {
  const doc = {
    '@id': 'dtmi:example:NoTarget;1',
    '@type': 'Interface',
    '@context': 'dtmi:dtdl:context;2',
    contents: [
      { '@type': 'Relationship', name: 'related' }, // no `target`
    ],
  };
  const { interfaces, warnings } = normalizeDtdlPnp(doc);
  assert.equal(interfaces[0].relationships.length, 0);
  assert.ok(warnings.some((w) => w.includes('related') && w.includes('target')));
});

// ── Never throws on malformed input ────────────────────────────────────────

test('never throws: garbage top-level input, non-object array entries, missing @id, non-Interface @type', () => {
  assert.doesNotThrow(() => normalizeDtdlPnp(42));
  assert.doesNotThrow(() => normalizeDtdlPnp(null));
  assert.doesNotThrow(() => normalizeDtdlPnp('not a document'));
  assert.deepEqual(normalizeDtdlPnp(42).interfaces, []);
  assert.ok(normalizeDtdlPnp(42).warnings.length > 0);

  const { interfaces, warnings } = normalizeDtdlPnp([
    'not an object',
    { '@type': 'Interface' }, // missing @id
    { '@id': 'dtmi:example:NotAnInterface;1', '@type': 'SomethingElse' },
    { '@id': 'dtmi:example:Ok;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;2', contents: [] },
  ]);
  assert.equal(interfaces.length, 1);
  assert.equal(interfaces[0].dtmi, 'dtmi:example:Ok;1');
  assert.equal(warnings.length, 3);
});

test('an array-of-interfaces JSON-LD {"@graph": [...]} document is accepted', () => {
  const doc = { '@context': 'dtmi:dtdl:context;2', '@graph': [PLAIN_MODEL] };
  const { interfaces, warnings } = normalizeDtdlPnp(doc);
  assert.equal(interfaces.length, 1);
  assert.equal(interfaces[0].dtmi, 'dtmi:example:Pump;1');
  assert.deepEqual(warnings, []);
});
