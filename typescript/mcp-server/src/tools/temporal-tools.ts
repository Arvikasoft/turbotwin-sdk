/**
 * Temporal tools - time-travel SQL queries against the Spacetime database
 */

import { z } from 'zod';
import { executeTemporalSql } from '@turbotwin/sdk';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult } from './types.js';

export function createTemporalTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'query_temporal',
      description:
        'Execute a time-travel (temporal) SQL query against the Spacetime database. Supports AS OF queries for historical data, BETWEEN for time ranges, and SAMPLE for downsampling. Use this for questions about historical values. ' +
        "History can start later than the database: a data-retention setting limits how far back queries reach. START is the oldest queryable time, a range starts there, and AS OF before it fails with 'history begins at <micros>'.",
      inputSchema: z.object({
        // Project core/telemetry only: every documented temporal use targets them, and
        // other databases have dedicated tools (e.g. chat history).
        module: z.enum(['core', 'telemetry']).describe('Module to query'),
        sql: z.string().describe('The temporal SQL query (e.g., "SELECT * FROM digital_twin AS OF \'2025-01-01T00:00:00Z\'")'),
      }),
      handler: async (args) => {
        const { module, sql } = args as { module: string; sql: string };
        // Ask the connection manager instead of hand-building the map: it knows
        // every module it actually has a database for, including `asset` and
        // `bugReport` — both offered by MODULE_ENUM but absent from the old map,
        // so picking either always answered "not supported".
        const moduleMap = ctx.connectionManager.getModuleNames();
        const database = moduleMap[module];
        if (!database) {
          return textResult(
            JSON.stringify({ error: `Temporal queries are not supported for module '${module}' (no database is configured for it)`, sql }, null, 2),
          );
        }
        const result = await executeTemporalSql(ctx.config, database, sql);
        if (result.error) {
          return textResult(JSON.stringify({ error: result.error, sql }, null, 2));
        }
        return textResult(JSON.stringify({ rowCount: result.rows.length, rows: result.rows, sql }, null, 2));
      },
    },
  ];
}
