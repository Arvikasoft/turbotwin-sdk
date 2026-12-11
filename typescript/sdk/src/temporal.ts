/**
 * Temporal Query Helpers - Query historical data using AS OF queries
 *
 * Pure functions with no framework dependencies.
 * Takes SdkConfig for URI/token instead of importing config.
 */

import type { SdkConfig } from './connection.js';
import { fetchScoped } from './scopedToken.js';
import { PRIMITIVE_TELEMETRY_TABLE_MAP } from './telemetry-tables.js';
import { serializeForJson } from './types.js';

/**
 * Sanitize a string value for safe interpolation into a SQL string literal.
 * Doubling ' keeps the value inside the literal, so ';' and '--' stay as data.
 */
export function sanitizeSqlString(value: string): string {
  return value
    .replace(/'/g, "''") // Escape single quotes
    .replace(/[\x00\\]/g, ''); // oxlint-disable-line no-control-regex -- strips NUL bytes and backslashes on purpose
}

/**
 * Validate that a value is a safe numeric string (integer or bigint).
 */
export function validateNumericId(value: string): string {
  if (!/^\d+$/.test(value)) {
    throw new Error(`Invalid numeric ID: ${value}`);
  }
  return value;
}

/**
 * Validate that a value is a safe ISO 8601 timestamp for SQL interpolation.
 */
export function validateTimestamp(value: string): string {
  const iso8601 = /^\d{4}-\d{2}-\d{2}(T\d{2}:\d{2}:\d{2}(\.\d{1,6})?(Z|[+-]\d{2}:\d{2})?)?$/;
  if (!iso8601.test(value)) {
    throw new Error(`Invalid timestamp format: ${value}`);
  }
  return value;
}

/**
 * Stream type tag → primitive telemetry table name. Sourced from the
 * canonical inventory in `telemetry-tables.ts` — a previous local copy here
 * covered only 8 of the 19 primitive types, so temporal queries failed for
 * Decimal, the unsigned types, Date/DateTime/Time/Duration, Bytes and Uuid.
 */
export const TELEMETRY_TABLE_MAP: Record<string, string> = PRIMITIVE_TELEMETRY_TABLE_MAP;

/**
 * Parse relative time strings like "24 hours ago", "an hour ago", "now",
 * "yesterday" (24 h ago). Returns ISO timestamp string.
 */
export function parseRelativeTime(timeStr: string): string {
  const now = Date.now();
  const lower = timeStr.toLowerCase().trim();

  if (lower === 'now') return new Date(now).toISOString();
  if (lower === 'yesterday') return new Date(now - 24 * 60 * 60 * 1000).toISOString();

  const agoMatch = lower.match(/^(\d+|an?)\s*(second|minute|hour|day|week)s?\s*ago$/);
  if (agoMatch) {
    const amount = /^\d/.test(agoMatch[1]) ? parseInt(agoMatch[1], 10) : 1;
    const unit = agoMatch[2];

    const multipliers: Record<string, number> = {
      second: 1000,
      minute: 60 * 1000,
      hour: 60 * 60 * 1000,
      day: 24 * 60 * 60 * 1000,
      week: 7 * 24 * 60 * 60 * 1000,
    };

    const ms = now - amount * multipliers[unit];
    return new Date(ms).toISOString();
  }

  // "2026-09-27 21:30:17 UTC" / "2026-09-27 21:30" (how users write it; no zone
  // = UTC, the zone the agent prompt states) → ISO, which validateTimestamp needs.
  const spaced = timeStr.trim().match(/^(\d{4}-\d{2}-\d{2})[ T](\d{2}:\d{2})(:\d{2}(?:\.\d{1,6})?)?\s*(?:Z|UTC)?$/i);
  if (spaced) return `${spaced[1]}T${spaced[2]}${spaced[3] ?? ':00'}Z`;

  // Already an ISO timestamp with an offset (or unrecognized) — pass through unchanged.
  return timeStr;
}

/**
 * SATS-JSON schema/row types returned by the HTTP /sql endpoint.
 * The endpoint returns an ARRAY of statement results: [{ schema, rows }],
 * where each row is a positional array matching schema.elements.
 */
interface SatsSchemaElement {
  name?: { some?: string };
  algebraic_type?: unknown;
}

interface SqlStmtResult {
  schema?: { elements?: SatsSchemaElement[] };
  rows?: unknown[][];
}

/**
 * Check whether an algebraic type is a SpacetimeDB timestamp
 * (a Product with a single `__timestamp_micros_since_unix_epoch__` element).
 */
function isTimestampType(algebraicType: unknown): boolean {
  const elements = (algebraicType as { Product?: { elements?: SatsSchemaElement[] } })?.Product?.elements;
  return Array.isArray(elements) && elements.length === 1 && elements[0]?.name?.some === '__timestamp_micros_since_unix_epoch__';
}

/**
 * Decode a single SATS-JSON value. Timestamps (encoded as `[micros]`)
 * become ISO strings; named Products become plain objects; everything
 * else passes through unchanged.
 */
function decodeSatsValue(value: unknown, algebraicType: unknown): unknown {
  if (isTimestampType(algebraicType) && Array.isArray(value) && value.length === 1) {
    const micros = Number(value[0]);
    if (Number.isFinite(micros)) {
      return new Date(micros / 1000).toISOString();
    }
    return value;
  }

  const elements = (algebraicType as { Product?: { elements?: SatsSchemaElement[] } })?.Product?.elements;
  if (Array.isArray(elements) && Array.isArray(value) && elements.every((e) => e.name?.some)) {
    const obj: Record<string, unknown> = {};
    elements.forEach((element, i) => {
      obj[element.name!.some!] = decodeSatsValue(value[i], element.algebraic_type);
    });
    return obj;
  }

  return value;
}

/**
 * Convert a statement result's positional rows into objects keyed by
 * schema column names.
 */
function stmtRowsToObjects(stmt: SqlStmtResult): unknown[] {
  const elements = stmt.schema?.elements ?? [];
  return (stmt.rows ?? []).map((row) => {
    const obj: Record<string, unknown> = {};
    row.forEach((value, i) => {
      const element = elements[i];
      const name = element?.name?.some ?? `col_${i}`;
      obj[name] = decodeSatsValue(value, element?.algebraic_type);
    });
    return obj;
  });
}

/**
 * Execute a temporal SQL query via HTTP API.
 * Takes explicit config instead of importing from env.
 */
export async function executeTemporalSql(
  config: SdkConfig,
  moduleName: string,
  query: string,
): Promise<{ rows: unknown[]; error?: string }> {
  // Build URL - use HTTPS for cloud, convert ws:// to http://
  let baseUrl = config.stdbUri;
  if (baseUrl.startsWith('ws://')) {
    baseUrl = baseUrl.replace('ws://', 'http://');
  } else if (baseUrl.startsWith('wss://')) {
    baseUrl = baseUrl.replace('wss://', 'https://');
  }

  const url = `${baseUrl}/v1/database/${moduleName}/sql`;

  try {
    // Scoped-token lane: mint per `(db, 'temporal:read')` when the
    // host app injects `getScopedToken`, and re-mint + retry once on a 403.
    // Unset ⇒ `stdbToken`, exactly as before.
    const response = await fetchScoped(
      {
        getScopedToken: config.getScopedToken,
        fallbackToken: config.stdbToken,
        db: moduleName,
        scope: 'temporal:read',
      },
      (token) =>
        fetch(url, {
          method: 'POST',
          headers: {
            'Content-Type': 'text/plain',
            ...(token ? { Authorization: `Bearer ${token}` } : {}),
          },
          // Drops one trailing ';': the server's temporal parser reads `... ALL;` as a
          // table alias and answers with current rows, no error. Harmless on a server
          // that strips it itself.
          body: query.trim().replace(/\s*;$/, ''),
        }),
    );

    if (!response.ok) {
      const errorText = await response.text();
      return { rows: [], error: `HTTP ${response.status}: ${errorText}` };
    }

    const result = (await response.json()) as
      | SqlStmtResult[]
      | { rows?: unknown[]; tables?: Array<{ rows: unknown[] }>; error?: string };

    // SpacetimeDB HTTP SQL API returns an array of statement results:
    // [{ schema: { elements }, rows: [[...positional values]] }]
    if (Array.isArray(result)) {
      if (result.length === 0) {
        return { rows: [] };
      }
      return { rows: stmtRowsToObjects(result[0]) };
    }

    if (result.error) {
      return { rows: [], error: result.error };
    }

    // Legacy response shapes
    if (result.tables && result.tables.length > 0) {
      return { rows: result.tables[0].rows || [] };
    }

    if (result.rows) {
      return { rows: result.rows };
    }

    return { rows: [] };
  } catch (error) {
    return { rows: [], error: `Fetch error: ${error}` };
  }
}

/**
 * Query telemetry value at a specific point in time.
 * Returns structured result.
 */
export async function queryTelemetryAsOf(
  config: SdkConfig,
  options: {
    streamName?: string | null;
    streamId?: string | null;
    streamType: string;
    timeAgo: string;
  },
): Promise<{
  query: string;
  timestamp: string;
  found: boolean;
  rowCount?: number;
  data?: unknown;
  error?: string;
  suggestion?: string;
}> {
  const { streamName, streamId, streamType, timeAgo } = options;

  const tableName = TELEMETRY_TABLE_MAP[streamType];
  if (!tableName) {
    return {
      query: '',
      timestamp: '',
      found: false,
      error: `Unknown stream type: ${streamType}`,
    };
  }

  const timestamp = parseRelativeTime(timeAgo);

  let whereClause = '';
  if (streamId) {
    whereClause = `WHERE stream_id = ${validateNumericId(streamId)}`;
  } else if (streamName) {
    whereClause = `WHERE stream_name = '${sanitizeSqlString(streamName)}'`;
  }

  const query = `SELECT * FROM ${tableName} AS OF '${validateTimestamp(timestamp)}' ${whereClause}`;

  const result = await executeTemporalSql(config, config.stdbTelemetryModule, query);

  if (result.error) {
    return { query, timestamp, found: false, error: result.error };
  }

  if (result.rows.length === 0) {
    return {
      query,
      timestamp,
      found: false,
      error: `No data found for ${streamName || `stream_id=${streamId}`} at ${timestamp}`,
    };
  }

  const serializedRows = result.rows.map((row) => serializeForJson(row));

  return {
    query,
    timestamp,
    found: true,
    rowCount: result.rows.length,
    data: serializedRows.length === 1 ? serializedRows[0] : serializedRows,
  };
}

/**
 * Query a twin property value at a specific point in time.
 */
export async function queryPropertyAsOf(
  config: SdkConfig,
  options: {
    twinId: string;
    propertyName: string;
    timeAgo: string;
  },
): Promise<{ query: string; timestamp: string; found: boolean; data?: unknown; error?: string }> {
  const { twinId, propertyName, timeAgo } = options;

  const timestamp = parseRelativeTime(timeAgo);
  const query = `SELECT * FROM twin_property AS OF '${validateTimestamp(timestamp)}' WHERE twin_id = '${sanitizeSqlString(twinId)}' AND name = '${sanitizeSqlString(propertyName)}'`;

  const result = await executeTemporalSql(config, config.stdbCoreModule, query);

  if (result.error) {
    return { query, timestamp, found: false, error: result.error };
  }

  if (result.rows.length === 0) {
    return {
      query,
      timestamp,
      found: false,
      error: `No property "${propertyName}" found for twin "${twinId}" at ${timestamp}`,
    };
  }

  return {
    query,
    timestamp,
    found: true,
    data: serializeForJson(result.rows[0]),
  };
}

/**
 * Check if temporal queries are available
 */
export async function checkTemporalAvailability(config: SdkConfig): Promise<{
  temporalAvailable: { telemetry: boolean; core: boolean };
  telemetryError?: string;
  coreError?: string;
}> {
  const now = new Date().toISOString();
  // The HTTP `/sql` endpoint needs a scoped token; `executeTemporalSql` already
  // re-mints and retries once on a 403, so a 403 that reaches here is terminal.
  const telemetryResult = await executeTemporalSql(
    config,
    config.stdbTelemetryModule,
    `SELECT * FROM primitive_telemetry_double AS OF '${now}' LIMIT 1`,
  );
  const coreResult = await executeTemporalSql(config, config.stdbCoreModule, `SELECT * FROM digital_twin AS OF '${now}' LIMIT 1`);

  return {
    temporalAvailable: {
      telemetry: !telemetryResult.error,
      core: !coreResult.error,
    },
    telemetryError: telemetryResult.error,
    coreError: coreResult.error,
  };
}
