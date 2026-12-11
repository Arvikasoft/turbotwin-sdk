/**
 * Temporal Tools - LangGraph wrappers over SDK temporal query helpers.
 *
 * Names, types and property ids resolve from a live cache (the caller's, via
 * `resolveReadConnections`, else the static `connections`); the history
 * request itself goes out with the config from `resolveSdkConfig` (minted as
 * the asking user), else the static `sdkConfig`.
 */

import { tool } from '@langchain/core/tools';
import { z } from 'zod';
import {
  executeTemporalSql,
  findTelemetryStreams,
  findTwinPropertyValue,
  parseRelativeTime,
  queryTelemetryAsOf,
  serializeForTool,
  validateNumericId,
  validateTimestamp,
  PRIMITIVE_TELEMETRY_TABLE_MAP,
  STREAM_TYPE_TO_TABLE,
  TELEMETRY_TABLE_NAMES,
  type SdkConfig,
  type SpacetimeConnections,
  type TwinCoreConnectionLike,
  type TwinTelemetryConnectionLike,
  readSnapshot,
  readTwin,
  viewOf,
  type Snapshot,
} from '@turbotwin/sdk';
import type { CallerConnectionResolver } from './reducer-helpers.js';
import { callerReadRefusal } from './twin-tools.js';

export interface TemporalToolsOptions {
  /** SDK config for making temporal HTTP queries */
  sdkConfig: SdkConfig;
  /**
   * Per-call config (e.g. minted as the asking user). A string return is a
   * refusal: the tool returns it as `{ error }` and sends no request. Also the
   * ONLY lane `query_temporal` runs on: without it that tool is not registered.
   */
  resolveSdkConfig?: (kind: 'core' | 'telemetry') => Promise<SdkConfig | string>;
  /**
   * The caller's live project connections, used only to resolve stream names,
   * types and property ids. null = refuse (never falls back to `connections`).
   * Absent = use the static `connections`, like every other read tool.
   */
  resolveReadConnections?: CallerConnectionResolver;
}

type ReadConns = { telemetry?: TwinTelemetryConnectionLike; core?: TwinCoreConnectionLike };

const asReadConns = (c: SpacetimeConnections): ReadConns => ({
  telemetry: (c.telemetry ?? undefined) as unknown as TwinTelemetryConnectionLike | undefined,
  core: (c.core ?? undefined) as unknown as TwinCoreConnectionLike | undefined,
});

export type StreamResolution =
  | { ok: true; streamName: string | null; streamId: string | null; streamType: string; table: string }
  | { found: false; error: string; hint: string; candidates?: { streamName: string; type: string }[] };

/**
 * Resolve what `query_telemetry_as_of` should read. With `streamType`, the
 * name/id pass through as given (no cache read). Without it, `streamName` is
 * a fragment resolved over the live cache (primitive types only): one match
 * (or one exact name) wins; several return candidates; none point at
 * list_telemetry_streams. The `found:false` objects are exactly what the tool
 * returns, so a bench fixture built on this returns production's text.
 */
export function resolveStreamForHistory(
  conns: ReadConns,
  args: { streamName?: string | null; streamId?: string | null; streamType?: string | null },
): StreamResolution {
  const { streamName, streamId, streamType } = args;
  if (streamType) {
    const table = PRIMITIVE_TELEMETRY_TABLE_MAP[streamType];
    if (!table)
      return {
        found: false,
        error: `Unknown stream type: ${streamType}`,
        hint: 'omit streamType to resolve a name fragment',
      };
    if (!streamName && !streamId)
      return { found: false, error: 'pass streamName or streamId', hint: 'call list_telemetry_streams' };
    return { ok: true, streamName: streamName || null, streamId: streamId || null, streamType, table };
  }
  if (streamId) {
    return {
      found: false,
      error: 'streamId needs streamType: stream ids repeat across type tables',
      hint: 'pass streamType with streamId, or pass a streamName fragment instead',
    };
  }
  if (!streamName)
    return { found: false, error: 'pass streamName (a fragment is fine)', hint: 'call list_telemetry_streams' };

  const matches = findTelemetryStreams(conns, streamName);
  const primitive = matches.filter((m) => PRIMITIVE_TELEMETRY_TABLE_MAP[m.type]);
  const exact = primitive.filter((m) => m.streamName.toLowerCase() === streamName.toLowerCase());
  const picks = exact.length === 1 ? exact : primitive;
  if (picks.length === 1) {
    const [m] = picks;
    return {
      ok: true,
      streamName: m.streamName,
      streamId: null,
      streamType: m.type,
      table: PRIMITIVE_TELEMETRY_TABLE_MAP[m.type],
    };
  }
  if (picks.length > 1) {
    return {
      found: false,
      error: `${picks.length} streams match "${streamName}"`,
      candidates: picks.slice(0, 10).map((m) => ({ streamName: m.streamName, type: m.type })),
      hint: 'ask the user which one, or call again with the exact streamName',
    };
  }
  const other = matches[0];
  if (other) {
    return {
      found: false,
      error: `"${other.streamName}" is a ${other.type} stream; query_telemetry_as_of reads primitive values only`,
      hint: `use query_temporal: SELECT * FROM ${STREAM_TYPE_TO_TABLE[other.type]} AS OF '<ISO>' WHERE stream_name = '${other.streamName}'`,
    };
  }
  return { found: false, error: `No telemetry stream matches "${streamName}"`, hint: 'call list_telemetry_streams' };
}

/**
 * query_temporal's guard: one SELECT statement, nothing else. null = allowed.
 * A ';' inside a '...' value is data (every DTMI ends in ';1'); one trailing ';'
 * is allowed, and executeTemporalSql drops it before sending.
 */
export function selectOnlyError(sql: string): string | null {
  const s = sql.trim();
  if (!/^select\b/i.test(s)) return 'query_temporal runs a single SELECT only';
  // Tracks '...' values only (a doubled '' flips twice, so it stays inside). An apostrophe
  // in a comment or a "quoted" identifier throws the count off, so a later ';' can pass.
  // The server refuses a second statement, so this guard only gives the model an early,
  // clear error.
  let inValue = false;
  for (let i = 0; i < s.length; i++) {
    if (s[i] === "'") inValue = !inValue;
    else if (s[i] === ';' && !inValue && s.slice(i + 1).trim()) {
      return 'query_temporal runs one statement: send each SELECT in its own call';
    }
  }
  return null;
}

const QUERY_TEMPORAL_DESCRIPTION =
  "READ-ONLY SQL over the user's open project, with time travel - use for trends, ranges, min/max, when did X change, or anything the typed tools cannot answer. " +
  'Grammar (snake_case tables): ' +
  "point in time: SELECT * FROM <t> AS OF '<ISO>' or AS OF 1 HOUR AGO (digits + SECOND/MINUTE/HOUR/DAY/WEEK, singular or plural; AS OF NOW is rejected - use a plain SELECT for now). " +
  'sampled range: ... BETWEEN 6 HOURS AGO AND NOW SAMPLE 50, or ... BETWEEN START AND NOW EVERY 1 HOUR (BETWEEN ALWAYS needs SAMPLE n or EVERY n <unit>). ' +
  'every change in a range: ... ALL BETWEEN 1 DAY AGO AND NOW LIMIT 100. ' +
  "by event time instead of commit time: ... FOR event_time AS OF '<ISO>'. " +
  "ALWAYS narrow with WHERE (stream_name = '...', twin_id = '...', property_id = ...): SAMPLE returns up to n rows PER matching row, and your token cannot exceed the row limit. " +
  'Tables: primitive_telemetry_<type> (ONE row per stream: stream_name, value, event_time), complex_telemetry, twin_transform, alert_rule, alert_event, computed_channel (module telemetry); ' +
  'digital_twin, twin_property + primitive_property_<type> (property_id, twin_id, value), twin_relationship_instance (module core). ' +
  "History can start later than the project: a data-retention setting limits how far back queries reach. START is the oldest queryable time; AS OF before it fails with 'history begins at <micros>' (say so, do not retry earlier). " +
  "Private tables answer 'not found'.";

/**
 * Create temporal query tools
 */
export function createTemporalTools(connections: SpacetimeConnections, options: TemporalToolsOptions) {
  const { sdkConfig } = options;
  const configFor = async (kind: 'core' | 'telemetry'): Promise<SdkConfig | string> =>
    options.resolveSdkConfig ? await options.resolveSdkConfig(kind) : sdkConfig;
  // The caller's connections subscribe no project rows: `core` and `telemetry`
  // fetch what a call resolves names over (one-off queries, @turbotwin/sdk one-off-reads.ts).
  const readConns = async (
    core: (c: unknown) => Promise<Snapshot>,
    telemetry: (c: unknown) => Promise<Snapshot>,
  ): Promise<ReadConns | string> => {
    if (!options.resolveReadConnections) return asReadConns(connections);
    const c = await options.resolveReadConnections();
    if (!c || typeof c === 'string') return callerReadRefusal(c);
    const [coreView, telemetryView] = await Promise.all([viewOf(c.core, true, core), viewOf(c.telemetry, true, telemetry)]);
    return asReadConns({ core: coreView, telemetry: telemetryView } as SpacetimeConnections);
  };
  const noRows = async (): Promise<Snapshot> => ({ db: {} });
  const streamNames = (c: unknown) => readSnapshot(c, Object.fromEntries(TELEMETRY_TABLE_NAMES.map((t) => [t, null])));

  const queryTelemetryAsOfTool = tool(
    async ({ streamName, streamId, streamType, timeAgo }) => {
      try {
        let conns: ReadConns = {};
        if (!streamType && !streamId && streamName) {
          const c = await readConns((k) => readSnapshot(k, { twin_telemetry_link: null }), streamNames);
          if (typeof c === 'string') return c;
          conns = c;
        }
        const r = resolveStreamForHistory(conns, { streamName, streamId, streamType });
        if (!('ok' in r)) return JSON.stringify(r);
        const cfg = await configFor('telemetry');
        if (typeof cfg === 'string') return JSON.stringify({ error: cfg });
        const result = await queryTelemetryAsOf(cfg, {
          streamName: r.streamName,
          streamId: r.streamId,
          streamType: r.streamType,
          timeAgo,
        });
        return JSON.stringify(
          !result.found && streamType ? { ...result, hint: 'omit streamType to resolve a name fragment' } : result,
        );
      } catch (error) {
        return JSON.stringify({ error: `Temporal query failed: ${error}` });
      }
    },
    {
      name: 'query_telemetry_as_of',
      description:
        'Value of a telemetry stream at a past time (what was X an hour ago). Pass a name fragment - it resolves the exact stream and its type. ' +
        'Several matches return candidates to choose from. Complex and location streams: use query_temporal.',
      schema: z.object({
        streamName: z
          .string()
          .nullable()
          .optional()
          .describe('Stream name or a fragment of it (e.g. "cmg momentum"); resolved to the exact stream'),
        streamId: z
          .string()
          .nullable()
          .optional()
          .describe('Exact stream id; requires streamType (ids repeat across type tables)'),
        streamType: z
          .enum(Object.keys(PRIMITIVE_TELEMETRY_TABLE_MAP) as [string, ...string[]])
          .nullable()
          .optional()
          .describe('Telemetry type; omit it to resolve from the stream name'),
        timeAgo: z
          .string()
          .describe('When: "an hour ago", "24 hours ago", "yesterday", or an ISO timestamp like "2025-01-25T12:00:00Z"'),
      }),
    },
  );

  // check_temporal_availability was removed: temporal is always on, and it
  // was the only tool that touched two databases per call.

  const queryPropertyAsOfTool = tool(
    async ({ twinId, propertyName, timeAgo }) => {
      try {
        const conns = await readConns((k) => readTwin(k, twinId), noRows);
        if (typeof conns === 'string') return conns;
        const prop = conns.core?.db ? findTwinPropertyValue(conns.core, twinId, propertyName) : null;
        if (!prop) {
          return JSON.stringify({
            found: false,
            error: 'no such property now',
            hint: 'search_twins/get_twin_info, or query_temporal for deleted properties',
          });
        }
        if (!prop.table) {
          return JSON.stringify({
            found: false,
            error: `property "${prop.name}" has no value now, so its value table is unknown`,
            hint: 'query_temporal over primitive_property_<type> WHERE property_id = ' + prop.propertyId,
          });
        }
        const cfg = await configFor('core');
        if (typeof cfg === 'string') return JSON.stringify({ error: cfg });
        const timestamp = parseRelativeTime(timeAgo);
        const query = `SELECT * FROM ${prop.table} AS OF '${validateTimestamp(timestamp)}' WHERE property_id = ${validateNumericId(prop.propertyId)}`;
        const result = await executeTemporalSql(cfg, cfg.stdbCoreModule, query);
        if (result.error) return JSON.stringify({ query, timestamp, found: false, error: result.error });
        if (result.rows.length === 0) {
          return JSON.stringify({
            query,
            timestamp,
            found: false,
            error: `No value for "${prop.name}" on twin "${twinId}" at ${timestamp}`,
          });
        }
        return JSON.stringify({
          query,
          timestamp,
          found: true,
          twinId,
          propertyName: prop.name,
          type: prop.type,
          data: serializeForTool(result.rows[0]),
        });
      } catch (error) {
        return JSON.stringify({
          error: `Temporal property query failed: ${error}`,
        });
      }
    },
    {
      name: 'query_property_as_of',
      description:
        'Value of a twin property at a past time (what was it yesterday). Resolves the property by name on the twin, then reads its history.',
      schema: z.object({
        twinId: z.string().describe('The twin ID'),
        propertyName: z.string().describe('The property name (case-insensitive)'),
        timeAgo: z.string().describe('When: "an hour ago", "24 hours ago", "yesterday", or an ISO timestamp'),
      }),
    },
  );

  // Registered ONLY with a per-call resolver: the static sdkConfig carries the
  // agent's own token, and raw SQL must never run with the agent's rights.
  const resolveSdkConfig = options.resolveSdkConfig;
  const queryTemporalTool = resolveSdkConfig
    ? tool(
        async ({ module, sql }) => {
          try {
            const bad = selectOnlyError(sql);
            if (bad) return JSON.stringify({ error: bad, sql });
            const cfg = await resolveSdkConfig(module);
            if (typeof cfg === 'string') return JSON.stringify({ error: cfg, sql });
            const db = module === 'core' ? cfg.stdbCoreModule : cfg.stdbTelemetryModule;
            const result = await executeTemporalSql(cfg, db, sql);
            if (result.error) return JSON.stringify({ error: result.error, sql });
            return JSON.stringify({
              rowCount: result.rows.length,
              rows: result.rows.slice(0, 100).map((r) => serializeForTool(r)),
              truncated: result.rows.length > 100,
              sql,
            });
          } catch (error) {
            return JSON.stringify({ error: `Temporal query failed: ${error}`, sql });
          }
        },
        {
          name: 'query_temporal',
          description: QUERY_TEMPORAL_DESCRIPTION,
          schema: z.object({
            module: z
              .enum(['core', 'telemetry'])
              .describe('telemetry: streams, transforms, alerts, computed channels; core: twins, properties, relationships'),
            sql: z.string().describe('One SELECT statement'),
          }),
        },
      )
    : null;

  return [queryTelemetryAsOfTool, queryPropertyAsOfTool, ...(queryTemporalTool ? [queryTemporalTool] : [])];
}
