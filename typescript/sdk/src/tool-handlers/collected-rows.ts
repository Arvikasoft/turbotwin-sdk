/**
 * `query_collected_rows`: read the rows of a collected property.
 *
 * An Import Studio `collect` packs a child sheet's rows (a drill hole's assay
 * intervals) into ONE string property of the parent twin: a JSON array of row
 * objects, since the core stores no Array<Object>. A tool result carries only
 * the first MAX_TOOL_STRING_CHARS of such a value, so get_twin_info cannot
 * answer "the grade at 50 m". This handler reads the whole stored value, filters
 * it and returns only the matching rows and their count. Shared by the MCP
 * server and the agent SDK, like the twin handlers.
 */
import { z } from 'zod';
import { serializeForTool } from '../types.js';
import { findTwinPropertyValue, type TwinCoreConnectionLike } from './twin.js';

const DEFAULT_LIMIT = 50;
const MAX_LIMIT = 200;

export const COLLECTED_ROWS_TOOL_SCHEMAS = {
  query_collected_rows: z.object({
    twinId: z.string().describe('The twin that holds the collected property'),
    property: z.string().describe('Name of the collected property (its value is a JSON array of rows)'),
    where: z
      .array(
        z.object({
          field: z.string().describe('Row field name, e.g. au_gpt'),
          op: z.enum(['eq', 'lt', 'lte', 'gt', 'gte', 'contains']),
          value: z.union([z.string(), z.number(), z.boolean()]),
        }),
      )
      .optional()
      .nullable()
      .describe('Row filters, all must hold. lt/lte/gt/gte compare numbers; eq and contains ignore case'),
    depthAt: z
      .number()
      .optional()
      .nullable()
      .describe('A depth: keeps the interval rows whose from <= depthAt < to (from/to fields such as from_m/to_m)'),
    fields: z.array(z.string()).optional().nullable().describe('Return only these fields of each row'),
    limit: z.number().optional().nullable().describe(`Maximum rows to return (default ${DEFAULT_LIMIT}, max ${MAX_LIMIT})`),
  }),
} as const;

export const COLLECTED_ROWS_TOOL_DESCRIPTIONS = {
  query_collected_rows:
    "Read the rows of a COLLECTED property: a twin property whose value is a JSON array of row objects (an import packs a child sheet into one, such as a drill hole's assay intervals or a log's readings). READ-ONLY. " +
    'get_twin_info shows only the first 4096 characters of such a value; this tool reads the whole value and returns only the matching rows plus their count. ' +
    'Use it for any question about those rows ("the grade at 50 m in hole DH-007", "intervals above 2 g/t"): depthAt picks the interval that contains a depth, where filters by field (eq, lt, lte, gt, gte, contains), fields keeps some columns.',
} as const;

export type QueryCollectedRowsArgs = z.infer<typeof COLLECTED_ROWS_TOOL_SCHEMAS.query_collected_rows>;
type Row = Record<string, unknown>;

/**
 * Rows of a collected value, or null when it is not a JSON array of objects.
 */
// The same check as `parseCollectedRows` in @turbotwin/import-core, kept here
// so the SDK does not depend on that package (xlsx, web-ifc).
function parseRows(json: string): Row[] | null {
  let value: unknown;
  try {
    value = JSON.parse(json);
  } catch {
    return null;
  }
  if (!Array.isArray(value)) return null;
  return value.every((r) => r !== null && typeof r === 'object' && !Array.isArray(r)) ? (value as Row[]) : null;
}

const norm = (s: string) => s.toLowerCase().replace(/[^a-z0-9]/g, '');

/** The from/to pair of an interval sheet: from_m/to_m, fromDepth/toDepth, depth_from/depth_to, from/to. */
function intervalFields(fields: string[]): { from: string; to: string } | null {
  for (const from of fields) {
    const n = norm(from);
    if (!n.includes('from')) continue;
    const to = fields.find((f) => norm(f) === n.replace('from', 'to'));
    if (to) return { from, to };
  }
  return null;
}

/** A number from a number or a numeric string; NaN otherwise. */
const num = (v: unknown): number => (typeof v === 'number' ? v : typeof v === 'string' && v.trim() !== '' ? Number(v) : NaN);

function matches(cell: unknown, op: string, value: string | number | boolean): boolean {
  if (op === 'contains') return cell != null && String(cell).toLowerCase().includes(String(value).toLowerCase());
  if (op === 'eq') {
    const a = num(cell);
    const b = num(value);
    if (!Number.isNaN(a) && !Number.isNaN(b)) return a === b;
    return cell != null && String(cell).toLowerCase() === String(value).toLowerCase();
  }
  const a = num(cell);
  const b = num(value);
  if (Number.isNaN(a) || Number.isNaN(b)) return false;
  return op === 'lt' ? a < b : op === 'lte' ? a <= b : op === 'gt' ? a > b : a >= b;
}

export async function queryCollectedRows(conn: TwinCoreConnectionLike, args: QueryCollectedRowsArgs): Promise<string> {
  const { twinId, property } = args;
  try {
    if (!conn.db.digital_twin.twinId.find(twinId)) return `Twin with ID "${twinId}" not found.`;
    const found = findTwinPropertyValue(conn, twinId, property, { whole: true });
    if (!found) {
      const names = Array.from(conn.db.twin_property.iter())
        .filter((p) => p.twinId === twinId)
        .map((p) => p.name);
      return `Twin "${twinId}" has no property "${property}". Its properties: ${names.join(', ') || 'none'}.`;
    }
    const rows = typeof found.value === 'string' ? parseRows(found.value) : null;
    if (!rows) {
      return `Property "${found.name}" on twin "${twinId}" is not a collected property (its value is not a JSON array of row objects); get_twin_info shows its value.`;
    }

    const fields = [...new Set(rows.flatMap((r) => Object.keys(r)))];
    const field = (name: string) => fields.find((f) => f === name) ?? fields.find((f) => f.toLowerCase() === name.toLowerCase());
    const unknown = [...(args.where ?? []).map((w) => w.field), ...(args.fields ?? [])].filter((f) => !field(f));
    if (unknown.length) {
      return serializeAnswer({ error: `No field ${unknown.map((f) => `"${f}"`).join(', ')} in these rows.`, fields });
    }

    let hits = rows;
    let interval: { from: string; to: string } | undefined;
    if (args.depthAt != null) {
      const pair = intervalFields(fields);
      if (!pair) {
        return serializeAnswer({
          error: `The rows of "${found.name}" have no from/to interval fields (such as from_m and to_m), so depthAt cannot pick a row. Filter with where on a depth field instead.`,
          fields,
        });
      }
      interval = pair;
      const d = args.depthAt;
      hits = hits.filter((r) => num(r[pair.from]) <= d && d < num(r[pair.to]));
    }
    for (const w of args.where ?? []) {
      const f = field(w.field)!;
      hits = hits.filter((r) => matches(r[f], w.op, w.value));
    }

    const limit = Math.min(Math.max(1, args.limit ?? DEFAULT_LIMIT), MAX_LIMIT);
    const keep = args.fields?.length ? args.fields.map((f) => field(f)!) : null;
    const out = hits.slice(0, limit).map((r) => (keep ? Object.fromEntries(keep.map((f) => [f, r[f]])) : r));
    return serializeAnswer({
      twinId,
      property: found.name,
      totalRows: rows.length,
      matched: hits.length,
      truncated: hits.length > out.length,
      ...(interval ? { interval } : {}),
      fields,
      rows: out,
    });
  } catch (err) {
    return `Failed to query collected rows: ${err instanceof Error ? err.message : String(err)}`;
  }
}

const serializeAnswer = (value: unknown) => JSON.stringify(serializeForTool(value));
