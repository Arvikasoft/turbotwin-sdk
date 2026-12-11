/**
 * The core-module tables that hold twin property values, all keyed by `property_id` and carrying `twin_id`:
 * `complex_property` and one table per primitive schema type. This is the one list of them. The SDK's twin
 * tools and one-off reads use it, and the webclient builds its table lists from it (`@ttsdk/property-tables`),
 * so a value table added to the core module is added here only.
 */
export const PROPERTY_VALUE_TABLES = [
  'complex_property',
  'primitive_property_bool',
  'primitive_property_string',
  'primitive_property_integer',
  'primitive_property_long',
  'primitive_property_short',
  'primitive_property_double',
  'primitive_property_float',
  'primitive_property_date',
  'primitive_property_date_time',
  'primitive_property_time',
  'primitive_property_duration',
  'primitive_property_decimal',
  'primitive_property_byte',
  'primitive_property_bytes',
  'primitive_property_uuid',
  'primitive_property_unsigned_byte',
  'primitive_property_unsigned_short',
  'primitive_property_unsigned_integer',
  'primitive_property_unsigned_long',
] as const;
