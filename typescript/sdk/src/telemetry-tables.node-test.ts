import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import manifest from './generated/schema-manifest.json';
import { TelemetryStreamType } from './generated/telemetry/types.js';
import {
  TELEMETRY_TABLE_NAMES,
  PRIMITIVE_TELEMETRY_TABLES,
  TABLE_TO_STREAM_TYPE,
  NUMERIC_TELEMETRY_STREAM_TYPES,
} from './telemetry-tables.js';

/**
 * get_recent_telemetry and watch_telemetry read every primitive telemetry
 * table: the list is derived from the inventory, so decimal, unsigned,
 * temporal, bytes and uuid streams are never left out.
 */
test('every primitive telemetry table is covered, and only those', () => {
  assert.equal(PRIMITIVE_TELEMETRY_TABLES.length, 19);
  assert.deepEqual(
    [...PRIMITIVE_TELEMETRY_TABLES].sort(),
    TELEMETRY_TABLE_NAMES.filter((n) => n !== 'complex_telemetry' && n !== 'twin_transform')
      .slice()
      .sort(),
  );
});

/**
 * The TS side of the telemetry module's published schema baseline check:
 * the inventory names exactly the generated telemetry stream tables, and its
 * tags are exactly the generated `TelemetryStreamType` variants. The webclient
 * derives its stream-type tag sets from TABLE_TO_STREAM_TYPE, so a wrong tag
 * matters as much as a missing table.
 */
test('the inventory matches the generated telemetry schema', () => {
  const generatedTables = Object.keys(manifest.modules.telemetry.tables).filter(
    (n) => n.startsWith('primitive_telemetry_') || n === 'complex_telemetry' || n === 'twin_transform',
  );
  assert.deepEqual([...TELEMETRY_TABLE_NAMES].sort(), generatedTables.sort());
  assert.deepEqual(Object.values(TABLE_TO_STREAM_TYPE).sort(), Object.keys(TelemetryStreamType.variants).sort());
});

test('numeric stream tags cover every generated type except nonnumeric values', () => {
  const nonnumeric = new Set(['String', 'Bool', 'Date', 'DateTime', 'Time', 'Duration', 'Bytes', 'Uuid', 'Complex', 'Location']);
  assert.deepEqual(
    [...NUMERIC_TELEMETRY_STREAM_TYPES].sort(),
    Object.keys(TelemetryStreamType.variants)
      .filter((type) => !nonnumeric.has(type))
      .sort(),
  );
});
