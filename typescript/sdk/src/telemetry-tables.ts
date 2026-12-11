/**
 * Canonical telemetry table inventory — THE single source of truth for the
 * 21 type-specific telemetry tables (19 primitive + complex + transform).
 *
 * Consumers: the SDK's own temporal layer, the agent-sdk/mcp-server tools,
 * and the web client. One list, so a temporal query covers every type.
 */

/**
 * All telemetry table names in the telemetry module:
 * 19 primitive types + 1 complex type + 1 location/transform type.
 */
export const TELEMETRY_TABLE_NAMES = [
  // Numeric types (signed)
  'primitive_telemetry_double',
  'primitive_telemetry_float',
  'primitive_telemetry_integer',
  'primitive_telemetry_long',
  'primitive_telemetry_short',
  'primitive_telemetry_byte',
  'primitive_telemetry_decimal',
  // Unsigned numeric types
  'primitive_telemetry_unsigned_byte',
  'primitive_telemetry_unsigned_short',
  'primitive_telemetry_unsigned_integer',
  'primitive_telemetry_unsigned_long',
  // Text/Boolean types
  'primitive_telemetry_string',
  'primitive_telemetry_bool',
  // Temporal types
  'primitive_telemetry_date',
  'primitive_telemetry_date_time',
  'primitive_telemetry_time',
  'primitive_telemetry_duration',
  // Binary types
  'primitive_telemetry_bytes',
  'primitive_telemetry_uuid',
  // Complex and location types
  'complex_telemetry',
  'twin_transform',
] as const;

/** Type for telemetry table names */
export type TelemetryTableName = (typeof TELEMETRY_TABLE_NAMES)[number];

/** Table name → stream type tag */
export const TABLE_TO_STREAM_TYPE: Record<TelemetryTableName, string> = {
  primitive_telemetry_double: 'Double',
  primitive_telemetry_float: 'Float',
  primitive_telemetry_integer: 'Integer',
  primitive_telemetry_long: 'Long',
  primitive_telemetry_short: 'Short',
  primitive_telemetry_byte: 'Byte',
  primitive_telemetry_decimal: 'Decimal',
  primitive_telemetry_unsigned_byte: 'UnsignedByte',
  primitive_telemetry_unsigned_short: 'UnsignedShort',
  primitive_telemetry_unsigned_integer: 'UnsignedInteger',
  primitive_telemetry_unsigned_long: 'UnsignedLong',
  primitive_telemetry_string: 'String',
  primitive_telemetry_bool: 'Bool',
  primitive_telemetry_date: 'Date',
  primitive_telemetry_date_time: 'DateTime',
  primitive_telemetry_time: 'Time',
  primitive_telemetry_duration: 'Duration',
  primitive_telemetry_bytes: 'Bytes',
  primitive_telemetry_uuid: 'Uuid',
  complex_telemetry: 'Complex',
  twin_transform: 'Location',
};

/** Stream type tag → table name (reverse of TABLE_TO_STREAM_TYPE) */
export const STREAM_TYPE_TO_TABLE: Record<string, TelemetryTableName> = Object.fromEntries(
  Object.entries(TABLE_TO_STREAM_TYPE).map(([table, type]) => [type, table as TelemetryTableName]),
) as Record<string, TelemetryTableName>;

/**
 * Stream type tag → primitive table name, for value-shaped queries
 * (temporal AS OF / history). Excludes `Complex` and `Location` — those
 * tables have different schemas and their own query paths. Includes a
 * `Boolean` alias some callers use for `Bool`.
 */
export const PRIMITIVE_TELEMETRY_TABLE_MAP: Record<string, string> = {
  ...Object.fromEntries(Object.entries(STREAM_TYPE_TO_TABLE).filter(([type]) => type !== 'Complex' && type !== 'Location')),
  Boolean: 'primitive_telemetry_bool',
};

/**
 * The 19 `primitive_telemetry_*` table names, derived from the inventory
 * above. Consumers that scan raw readings (get_recent_telemetry,
 * watch_telemetry) iterate this — a hand-written copy is how decimal,
 * unsigned, temporal, bytes and uuid streams went silently unread.
 */
export const PRIMITIVE_TELEMETRY_TABLES: readonly string[] = TELEMETRY_TABLE_NAMES.filter((name) =>
  name.startsWith('primitive_telemetry_'),
);

/** Numeric stream tags accepted by charts and numeric alert conditions. */
export const NUMERIC_TELEMETRY_STREAM_TYPES: ReadonlySet<string> = new Set([
  'Double',
  'Float',
  'Integer',
  'Long',
  'Short',
  'Byte',
  'Decimal',
  'UnsignedByte',
  'UnsignedShort',
  'UnsignedInteger',
  'UnsignedLong',
]);
