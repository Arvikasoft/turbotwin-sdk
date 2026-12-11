/**
 * Watch tools - polling-based change detection for tables and telemetry
 */

import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { ensureNeeds, textResult, safeJson, telemetryCached, PRIMITIVE_TELEMETRY_TABLES } from './types.js';
import { moduleNotConnected, needsExactFilter, queryTableOneOff, readTelemetry } from '@turbotwin/sdk';
import { cachedTables, tableRef, userCounter, viewNeeds } from './table-tools.js';

/** Stored snapshot for change detection */
interface TableSnapshot {
  rows: Map<string, string>;
  timestamp: string;
}

/** Module-level snapshot storage (max 50 tables to prevent unbounded growth) */
const MAX_SNAPSHOTS = 50;
const snapshots = new Map<string, TableSnapshot>();

function pruneSnapshots() {
  if (snapshots.size <= MAX_SNAPSHOTS) return;
  // Evict oldest entries by timestamp
  const entries = [...snapshots.entries()].sort((a, b) => a[1].timestamp.localeCompare(b[1].timestamp));
  while (snapshots.size > MAX_SNAPSHOTS) {
    const oldest = entries.shift();
    if (oldest) snapshots.delete(oldest[0]);
  }
}

/**
 * Extract a primary key string from a row using the table registry or fallback heuristics.
 */
function extractRowKey(row: Record<string, unknown>): string {
  // Try common PK field patterns
  for (const field of ['id', 'twinId', 'streamId', 'propertyId', 'linkId', 'memoryId', 'presenceId', 'sessionId', 'messageId', 'highlightId', 'annotationId']) {
    if (row[field] !== undefined && row[field] !== null) {
      return `${field}:${String(row[field])}`;
    }
  }
  // Fallback: hash the entire row
  return safeJson(row);
}

export function createWatchTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'poll_table_changes',
      description:
        'Compare current table contents to a stored snapshot to detect added, modified, and removed rows. First call captures a baseline; subsequent calls show changes since last poll.',
      inputSchema: z.object({
        tableName: z.string().describe('The table name to poll (e.g., "digital_twin", "twin_property")'),
        since: z.string().optional().describe('ISO timestamp — ignored (snapshots are managed internally), kept for API compatibility'),
      }),
      handler: async (args) => {
        const { tableName } = args as { tableName: string };
        try {
          // Each poll reads the table: from the cache while it is subscribed, else one-off
          // (a view is subscribed on demand first). The baseline must cover the WHOLE
          // table: queryTable defaults to 50 rows, and a 50-row window in cache order
          // both hides changes past it and reports phantom added/removed rows whenever
          // an unrelated insert shifts the window. `changes` is still capped at 50 below.
          const ref = tableRef(ctx, tableName);
          if (ref && !ref.cached && needsExactFilter(ref.src)) {
            return textResult(
              safeJson({ error: `${ref.src} is never read whole, so poll_table_changes cannot watch it; query_table reads its rows by an exact filter.` }),
            );
          }
          const note = await ensureNeeds(ctx, viewNeeds(ctx, tableName));
          if (note) return textResult(safeJson({ error: `${note} No snapshot was taken.` }));
          const queryResult = await queryTableOneOff(ctx.connections, { tableName, limit: Number.MAX_SAFE_INTEGER }, userCounter(ctx), cachedTables(ctx));
          if (typeof queryResult === 'string') return textResult(safeJson({ error: queryResult }));
          if ('error' in queryResult) {
            return textResult(safeJson({ error: queryResult.error }));
          }

          const now = new Date().toISOString();
          const currentRows = new Map<string, string>();

          for (const row of queryResult.rows) {
            const rowObj = row as Record<string, unknown>;
            const key = extractRowKey(rowObj);
            const hash = safeJson(rowObj);
            currentRows.set(key, hash);
          }

          const previousSnapshot = snapshots.get(tableName);

          if (!previousSnapshot) {
            // First poll — store baseline
            snapshots.set(tableName, { rows: currentRows, timestamp: now });
            pruneSnapshots();
            return textResult(
              safeJson({
                tableName,
                snapshotTime: now,
                baseline: true,
                rowCount: currentRows.size,
                message: 'Baseline snapshot captured. Call again to detect changes.',
              }),
            );
          }

          // Compare
          const added: unknown[] = [];
          const modified: unknown[] = [];
          const removed: string[] = [];

          for (const [key, hash] of currentRows) {
            const prevHash = previousSnapshot.rows.get(key);
            if (!prevHash) {
              added.push(JSON.parse(hash));
            } else if (prevHash !== hash) {
              modified.push(JSON.parse(hash));
            }
          }

          for (const key of previousSnapshot.rows.keys()) {
            if (!currentRows.has(key)) {
              removed.push(key);
            }
          }

          // Update snapshot
          snapshots.set(tableName, { rows: currentRows, timestamp: now });
          pruneSnapshots();

          return textResult(
            safeJson({
              tableName,
              previousSnapshotTime: previousSnapshot.timestamp,
              snapshotTime: now,
              added: added.length,
              modified: modified.length,
              removed: removed.length,
              changes: {
                added: added.slice(0, 50),
                modified: modified.slice(0, 50),
                removed: removed.slice(0, 50),
              },
            }),
          );
        } catch (err) {
          return textResult(safeJson({ error: `Failed to poll table: ${err instanceof Error ? err.message : String(err)}` }));
        }
      },
    },
    {
      name: 'watch_telemetry',
      description: 'Poll telemetry tables for readings newer than a given timestamp. Returns latest values per stream with timestamps.',
      inputSchema: z.object({
        streamIds: z.array(z.string()).optional().describe('Filter by specific stream IDs (omit for all)'),
        since: z.string().optional().describe('ISO timestamp — return only readings after this time (default: 5 minutes ago)'),
      }),
      handler: async (args) => {
        const { streamIds, since } = args as { streamIds?: string[]; since?: string };

        const telemetryConn = ctx.connections.telemetry;
        if (!telemetryConn) {
          return textResult(moduleNotConnected('telemetry'));
        }

        const streamIdSet = streamIds ? new Set(streamIds) : null;

        // Default to 5 minutes ago
        const sinceMs = since ? new Date(since).getTime() : Date.now() - 5 * 60 * 1000;

        try {
          // Each telemetry table holds one row per stream (its latest reading): the cache while it
          // holds them (get_recent_telemetry loads them on demand), else one-off.
          const telemetryDb = (telemetryCached(ctx) ? telemetryConn : await readTelemetry(telemetryConn)).db as any;
          // Collect latest reading per stream
          const latestByStream = new Map<string, { type: string; streamId: string; streamName: string; value: unknown; eventTime: unknown }>();

          for (const tableName of PRIMITIVE_TELEMETRY_TABLES) {
            const table = telemetryDb[tableName];
            if (!table?.iter) continue;

            try {
              for (const row of table.iter() as Iterable<any>) {
                if (streamIdSet && !streamIdSet.has(row.streamId?.toString())) continue;

                // Parse event time for filtering
                let eventTimeMs = 0;
                if (row.eventTime) {
                  if (typeof (row.eventTime as any).toDate === 'function') {
                    eventTimeMs = (row.eventTime as any).toDate().getTime();
                  } else {
                    eventTimeMs = Number(row.eventTime) / 1000; // microseconds to ms
                  }
                }

                if (eventTimeMs < sinceMs) continue;

                const streamKey = row.streamId?.toString() ?? row.streamName;
                const existing = latestByStream.get(streamKey);

                // Keep the latest reading per stream
                if (!existing) {
                  latestByStream.set(streamKey, {
                    type: tableName.replace('primitive_telemetry_', ''),
                    streamId: row.streamId?.toString(),
                    streamName: row.streamName,
                    value: row.value,
                    eventTime: row.eventTime,
                  });
                }
              }
            } catch {
              // Skip tables that error
            }
          }

          const readings = Array.from(latestByStream.values());

          return textResult(
            safeJson({
              since: since ?? new Date(sinceMs).toISOString(),
              streamCount: readings.length,
              readings,
            }),
          );
        } catch (err) {
          return textResult(`Error watching telemetry: ${err instanceof Error ? err.message : String(err)}`);
        }
      },
    },
  ];
}
