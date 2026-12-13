/**
 * Shared types for TurboTwin SDK
 *
 * Re-exports typed connections and provides utilities for working with
 * Spacetime types in a type-safe manner.
 *
 * Row types are derived from generated table schemas using Infer<>.
 * The generated index.ts files don't re-export Row types directly;
 * they're only used internally for schema definitions.
 */

import type { Infer } from 'spacetimedb';

import { DbConnection as CoreDbConnection } from './generated/core/index.js';
import { DbConnection as TelemetryDbConnection } from './generated/telemetry/index.js';
import { DbConnection as MemoryDbConnection } from './generated/memory/index.js';
import { DbConnection as MultiplayerDbConnection } from './generated/multiplayer/index.js';
// From the module entries, so their declarations stay in dist/generated/<module>/index.d.ts.
import { DbConnection as OrgDbConnection } from './modules/org.js';
import { DbConnection as SimulatorDbConnection } from './modules/simulator.js';
import type { DbConnection as AssetDbConnection } from './modules/asset.js';
import type { DbConnection as BugReportDbConnection } from './modules/bugReport.js';
import type { DbConnection as LauncherDbConnection } from './modules/launcher.js';
import type { DbConnection as ConnectorDbConnection } from './modules/connector.js';

// Import table schemas to derive row types
import DigitalTwinSchema from './generated/core/digital_twin_table.js';
import TwinPropertySchema from './generated/core/twin_property_table.js';
import TwinRelationshipInstanceSchema from './generated/core/twin_relationship_instance_table.js';
import DtdlInterfaceSchema from './generated/core/dtdl_interface_table.js';
import DtdlPropertySchema from './generated/core/dtdl_property_table.js';
import DtdlRelationshipSchema from './generated/core/dtdl_relationship_table.js';
import DtdlTelemetrySchema from './generated/core/dtdl_telemetry_table.js';
import ModuleUserSchema from './generated/core/module_user_table.js';
import TwinTelemetryLinkSchema from './generated/core/twin_telemetry_link_table.js';

import PrimitiveTelemetryDoubleSchema from './generated/telemetry/primitive_telemetry_double_table.js';
import PrimitiveTelemetryStringSchema from './generated/telemetry/primitive_telemetry_string_table.js';
import PrimitiveTelemetryIntegerSchema from './generated/telemetry/primitive_telemetry_integer_table.js';
import PrimitiveTelemetryBoolSchema from './generated/telemetry/primitive_telemetry_bool_table.js';
import PrimitiveTelemetryFloatSchema from './generated/telemetry/primitive_telemetry_float_table.js';
import PrimitiveTelemetryLongSchema from './generated/telemetry/primitive_telemetry_long_table.js';
import TwinTransformSchema from './generated/telemetry/twin_transform_table.js';
import ComplexTelemetrySchema from './generated/telemetry/complex_telemetry_table.js';

import PresenceStateSchema from './generated/multiplayer/presence_state_table.js';
// Multiplayer moved these to private tables with `my_*` views (March 2026);
// repoint to the view rows. `my_presence` has no view — presence stayed public,
// so MyPresenceRow aliases the public presence_state row.
import PlayerFocusSchema from './generated/multiplayer/my_player_focuses_table.js';
import WebCursorStateSchema from './generated/multiplayer/my_web_cursor_states_table.js';
import MyPresenceSchema from './generated/multiplayer/presence_state_table.js';
import HighlightStateSchema from './generated/multiplayer/my_highlight_states_table.js';
import AnnotationSchema from './generated/multiplayer/my_annotations_table.js';
import ChatMessageSchema from './generated/multiplayer/my_chat_messages_table.js';

// Re-export connection types
export {
  CoreDbConnection,
  TelemetryDbConnection,
  MemoryDbConnection,
  MultiplayerDbConnection,
  OrgDbConnection,
  SimulatorDbConnection,
};

// Derive and export row types from schemas
// Core
export type DigitalTwinRow = Infer<typeof DigitalTwinSchema>;
export type TwinPropertyRow = Infer<typeof TwinPropertySchema>;
export type TwinRelationshipInstanceRow = Infer<typeof TwinRelationshipInstanceSchema>;
export type DtdlInterfaceRow = Infer<typeof DtdlInterfaceSchema>;
export type DtdlPropertyRow = Infer<typeof DtdlPropertySchema>;
export type DtdlRelationshipRow = Infer<typeof DtdlRelationshipSchema>;
export type DtdlTelemetryRow = Infer<typeof DtdlTelemetrySchema>;
/** @deprecated Renamed to ModuleUserRow in the module — kept as alias for compatibility */
export type UserRow = Infer<typeof ModuleUserSchema>;
export type ModuleUserRow = Infer<typeof ModuleUserSchema>;
export type TwinTelemetryLinkRow = Infer<typeof TwinTelemetryLinkSchema>;
// Telemetry
export type PrimitiveTelemetryDoubleRow = Infer<typeof PrimitiveTelemetryDoubleSchema>;
export type PrimitiveTelemetryStringRow = Infer<typeof PrimitiveTelemetryStringSchema>;
export type PrimitiveTelemetryIntegerRow = Infer<typeof PrimitiveTelemetryIntegerSchema>;
export type PrimitiveTelemetryBoolRow = Infer<typeof PrimitiveTelemetryBoolSchema>;
export type PrimitiveTelemetryFloatRow = Infer<typeof PrimitiveTelemetryFloatSchema>;
export type PrimitiveTelemetryLongRow = Infer<typeof PrimitiveTelemetryLongSchema>;
export type TwinTransformRow = Infer<typeof TwinTransformSchema>;
export type ComplexTelemetryRow = Infer<typeof ComplexTelemetrySchema>;
// Multiplayer
export type PresenceStateRow = Infer<typeof PresenceStateSchema>;
export type PlayerFocusRow = Infer<typeof PlayerFocusSchema>;
export type WebCursorStateRow = Infer<typeof WebCursorStateSchema>;
export type MyPresenceRow = Infer<typeof MyPresenceSchema>;
export type HighlightStateRow = Infer<typeof HighlightStateSchema>;
export type AnnotationRow = Infer<typeof AnnotationSchema>;
export type ChatMessageRow = Infer<typeof ChatMessageSchema>;

/**
 * Typed connections interface for Spacetime modules
 */
export interface SpacetimeConnections {
  // The key exists even if the database was skipped (null), or if a
  // connection failed or was cleared during a switch (undefined).
  core: CoreDbConnection | null | undefined;
  telemetry: TelemetryDbConnection | null | undefined;
  memory: MemoryDbConnection | null | undefined;
  multiplayer: MultiplayerDbConnection | null | undefined;
  org?: OrgDbConnection;
  simulator?: SimulatorDbConnection;
  connector?: ConnectorDbConnection;
  launcher?: LauncherDbConnection;
  asset?: AssetDbConnection;
  bugReport?: BugReportDbConnection;
  // Externally-registered customer modules (see ConnectionManager.registerExternalModule).
  // Builtin/optional members above keep their strong types; arbitrary external
  // module names resolve to `any` and the consumer casts to its own generated type.
  [externalModule: string]: any;
}

/**
 * The four built-in modules, each with its own required SdkConfig field. An
 * empty name skips the module, so a skipped one is not connected.
 */
export const MODULE_NAMES = ['core', 'telemetry', 'memory', 'multiplayer'] as const;
export type ModuleName = (typeof MODULE_NAMES)[number];

/**
 * All module names including optional ones
 */
export const ALL_MODULE_NAMES = [
  'core',
  'telemetry',
  'memory',
  'multiplayer',
  'org',
  'simulator',
  'connector',
  'launcher',
  'asset',
  'bugReport',
] as const;
export type AllModuleName = (typeof ALL_MODULE_NAMES)[number];

/**
 * A module key accepted by the ConnectionManager: any builtin/optional name, or
 * an arbitrary string naming an externally-registered customer module. The
 * `(string & {})` keeps literal-name autocomplete while still accepting any string.
 */
export type ModuleKey = AllModuleName | (string & {});

/**
 * Get typed db accessor for a module
 */
export function getModuleDb<T extends ModuleName>(
  connections: SpacetimeConnections,
  module: T,
): NonNullable<SpacetimeConnections[T]>['db'] {
  const connection = connections[module];
  if (!connection) throw new Error(`Module "${module}" is not connected`);
  return connection.db;
}

/**
 * Spacetime Timestamp type (internal representation)
 */
export interface SpacetimeTimestamp {
  __timestamp_micros_since_unix_epoch__: bigint;
}

/**
 * Spacetime Identity type (internal representation)
 */
export interface SpacetimeIdentity {
  __identity__: string | bigint;
}

/**
 * Check if value is a Spacetime timestamp
 */
export function isTimestamp(value: unknown): value is SpacetimeTimestamp {
  return typeof value === 'object' && value !== null && '__timestamp_micros_since_unix_epoch__' in value;
}

/**
 * Check if value is a Spacetime identity
 */
export function isIdentity(value: unknown): value is SpacetimeIdentity {
  return typeof value === 'object' && value !== null && '__identity__' in value;
}

/**
 * Check if value is an enum type (has tag property)
 */
export function isEnumType(value: unknown): value is { tag: string; value?: unknown } {
  return typeof value === 'object' && value !== null && 'tag' in value && typeof (value as { tag: unknown }).tag === 'string';
}

/**
 * Convert Spacetime timestamp to ISO string
 */
export function timestampToISOString(timestamp: SpacetimeTimestamp): string {
  const micros = timestamp.__timestamp_micros_since_unix_epoch__;
  const ms = Number(micros / 1000n);
  return new Date(ms).toISOString();
}

/**
 * Convert Spacetime timestamp to Date
 */
export function timestampToDate(timestamp: SpacetimeTimestamp): Date {
  const micros = timestamp.__timestamp_micros_since_unix_epoch__;
  const ms = Number(micros / 1000n);
  return new Date(ms);
}

/**
 * Longest string a tool result carries whole. A collected-rows property (an
 * import `collect` packs a hole's intervals into one JSON string, 100s of KB)
 * would otherwise flood the model's context from get_twin_info, query_table
 * or search_tables. Only serializeForTool clips; serializeForJson and the
 * app-facing TableRegistry.queryTable and temporal helpers keep values whole.
 * One cap for every tool. poll_table_changes compares serialized rows, so a
 * same-length edit past the head goes unseen. A tool that needs a long value
 * whole reads it with its own handler, as query_collected_rows does.
 */
export const MAX_TOOL_STRING_CHARS = 4096;
/** Handlers serialize nested values and then the whole result, so a clipped string must pass a second time unchanged. */
const CLIPPED = /… \(clipped: \d+ chars in all[^)]*\)$/;
/** A collected-rows value (a JSON array of row objects) gets a pointer to the tool that reads it whole. */
const COLLECTED_HINT = '; a collected property: query_collected_rows reads its rows';

function clipToolString(value: string): string {
  if (CLIPPED.test(value)) return value;
  const hint = /^\s*\[\s*\{/.test(value) ? COLLECTED_HINT : '';
  return `${value.slice(0, MAX_TOOL_STRING_CHARS)}… (clipped: ${value.length} chars in all${hint})`;
}

/**
 * Deep serialize any Spacetime value to JSON-safe format
 *
 * Handles:
 * - BigInt → string
 * - Timestamp → ISO string
 * - Identity → hex string
 * - Enums → { tag: string } or just tag string
 * - Arrays and nested objects
 */
export function serializeForJson(value: unknown): unknown {
  return serialize(value, false);
}

/**
 * serializeForJson for a tool result that a model reads: a string over
 * MAX_TOOL_STRING_CHARS becomes its head plus a note of its full length.
 */
export function serializeForTool(value: unknown): unknown {
  return serialize(value, true);
}

function serialize(value: unknown, clip: boolean): unknown {
  if (value === null || value === undefined) {
    return value;
  }

  if (clip && typeof value === 'string') {
    return value.length > MAX_TOOL_STRING_CHARS ? clipToolString(value) : value;
  }

  // BigInt to string
  if (typeof value === 'bigint') {
    return value.toString();
  }

  // Arrays
  if (Array.isArray(value)) {
    return value.map((v) => serialize(v, clip));
  }

  // Objects
  if (typeof value === 'object') {
    // Timestamp
    if (isTimestamp(value)) {
      return timestampToISOString(value);
    }

    // Identity
    if (isIdentity(value)) {
      return serialize(value.__identity__, clip);
    }

    // Enum type
    if (isEnumType(value)) {
      if ('value' in value && value.value !== undefined) {
        return { tag: value.tag, value: serialize(value.value, clip) };
      }
      return value.tag;
    }

    // Regular object - recursively serialize
    const result: Record<string, unknown> = {};
    for (const [key, val] of Object.entries(value)) {
      result[key] = serialize(val, clip);
    }
    return result;
  }

  return value;
}

/**
 * Serialize a row (or array of rows) to JSON string
 */
export function rowsToJson<T>(rows: T | T[]): string {
  return JSON.stringify(serializeForJson(rows));
}

/**
 * Type-safe table iterator that returns properly typed rows
 */
export function iterateTable<T>(table: { iter(): Iterable<T> }): T[] {
  return Array.from(table.iter());
}

/**
 * Get row count from a table
 */
export function getTableRowCount(table: { iter(): Iterable<unknown> }): number {
  return Array.from(table.iter()).length;
}
