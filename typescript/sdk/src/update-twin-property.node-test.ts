/**
 * update_twin_property sends `{ [propertyName]: propertyValue }` to the core
 * reducer `update_twin_properties_from_json`. A complex value (a geospatial
 * line, an Object or Map property) must reach the server as a JSON object:
 * the server's schema-aware pass reads `coordinates` from an object
 * (`parse_geospatial_json`), not from a string. Primitives stay text; the core
 * module coerces a numeric or boolean string by the property's schema
 * (json_to_primitive_element) and refuses a value that does not fit, so the
 * reducer's Err is the tool's only failure signal. A JSON string is its inner text.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { updateTwinProperty } from './tool-handlers/twin';

function capture() {
  const sent: Array<Record<string, unknown>> = [];
  const conn = {
    reducers: {
      async updateTwinPropertiesFromJson(args: { twinId: string; json: string }) {
        sent.push(JSON.parse(args.json));
      },
    },
  };
  return { sent, conn: conn as never };
}

test('a geospatial line given as JSON text reaches the server as an object', async () => {
  const { sent, conn } = capture();
  const line = {
    type: 'LineString',
    coordinates: [
      [-156.76, 67.26, 68.8],
      [-156.75, 67.27, 70.1],
    ],
  };
  await updateTwinProperty(conn, { twinId: 'road_1', propertyName: 'centerline', propertyValue: JSON.stringify(line) });
  assert.deepEqual(sent, [{ centerline: line }]);
});

test('a JSON array value is sent as an array', async () => {
  const { sent, conn } = capture();
  await updateTwinProperty(conn, { twinId: 't', propertyName: 'tags', propertyValue: '["a","b"]' });
  assert.deepEqual(sent, [{ tags: ['a', 'b'] }]);
});

test('primitive values are sent as text (the server coerces by schema)', async () => {
  const { sent, conn } = capture();
  for (const v of ['hello', '42', 'true', 'null', '{not json']) {
    await updateTwinProperty(conn, { twinId: 't', propertyName: 'p', propertyValue: v });
  }
  assert.deepEqual(
    sent.map((s) => s.p),
    ['hello', '42', 'true', 'null', '{not json'],
  );
});

test('a JSON string stores its inner value, without the quote marks', async () => {
  const { sent, conn } = capture();
  const reply = await updateTwinProperty(conn, { twinId: 't', propertyName: 'purpose', propertyValue: '"infill"' });
  // Inner text again for a number or boolean: the server coerces it by the property's schema.
  for (const v of ['"42"', '"true"', '"with \\"inner\\" quotes"']) {
    await updateTwinProperty(conn, { twinId: 't', propertyName: 'p', propertyValue: v });
  }
  assert.deepEqual(
    sent.map((s) => s.purpose ?? s.p),
    ['infill', '42', 'true', 'with "inner" quotes'],
  );
  assert.equal(reply, 'Property "purpose" updated to "infill" on twin "t".');
});

test('a property the server refuses is reported as a failure with its text', async () => {
  const conn = {
    reducers: {
      async updateTwinPropertiesFromJson() {
        throw new Error("Property 'x' is not defined in model 'dtmi:test:Pump;1'");
      },
    },
  };
  const reply = await updateTwinProperty(conn as never, { twinId: 't', propertyName: 'x', propertyValue: '1' });
  assert.ok(reply.startsWith('Failed to update property:'), reply);
  assert.ok(reply.includes("Property 'x' is not defined"), reply);
});
