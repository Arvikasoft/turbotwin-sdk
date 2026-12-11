/**
 * Framework-free twin tool handlers — shared logic between the MCP server's
 * twin tools and the agent SDK's twin tools (follows memory.ts).
 *
 * 6 tools: `get_twin_info`, `list_twins`, `get_recent_telemetry`,
 * `list_telemetry_streams`, `update_twin_property`, and `list_edits`
 * (a plain read over the core module's `edit_journal` table).
 * Both consumers get the same tool names and handlers; the behaviour
 * choices are documented inline.
 *
 * ReducerInvoker strategy (write tools): re-used from `./memory.js`
 * — the MCP server passes nothing and gets `directReducerInvoker`; the
 * agent SDK passes its own `awaitReducer` (bounded 15s, so a rejected
 * write never reads as success).
 *
 * Structural connection interfaces: `TwinCoreConnectionLike` (digital_twin
 * + twin_property + the property value tables + dtdl_interface + optional
 * twin_telemetry_link (stream→twin join), plus updateTwinPropertiesFromJson
 * reducer) and `TwinTelemetryConnectionLike` (twin_transform +
 * complex_telemetry + dynamic access to the 19 primitive telemetry tables). `get_recent_telemetry` and
 * `list_telemetry_streams` take BOTH via a `{ core?, telemetry? }`
 * wrapper so the fallback branches work independently.
 *
 * Behaviour per tool:
 *
 *   get_twin_info: property ids are strings (`propertyId.toString()`), so
 *     the result always serializes; a failure answers `Failed to ...`.
 *
 *   Every optional number or flag in a schema is `.optional().nullable()`
 *     with NO `.default()`: zod's `.default()` fires only for `undefined`,
 *     and a model may send an explicit `null`. The handler resolves the
 *     default (`limit ?? 20`, `includeComplex ?? true`).
 *
 *   get_recent_telemetry: `type` is the table name without
 *     `primitive_telemetry_`. Readings are collected from every table,
 *     sorted by eventTime (newest first), then cut to `limit`, so the
 *     answer is the most recent readings, not the first ones found.
 *     Two filters: `streamIds` (exact match) and `streamName`
 *     (case-insensitive substring on stream name or twin id); both apply
 *     when both are given. The telemetry tables come from
 *     `PRIMITIVE_TELEMETRY_TABLES` (`../telemetry-tables.ts`), which the
 *     MCP server re-exports.
 *
 *   list_telemetry_streams: built on `findTelemetryStreams` — every row of
 *   the 21 telemetry tables is one stream, joined to
 *   core.twin_telemetry_link for twin ids. Without a telemetry
 *   connection it falls back to the link table (names only, no types).
 *
 *   update_twin_property: the handler makes the reducer call. Caller
 *   scoping stays in the agent SDK adapter — that adapter resolves
 *   `resolveCallerConnections()`, fails closed with its specific
 *   user-visible string when the caller can't be resolved, and
 *   passes the caller's `core` connection to this handler. Handler
 *   is oblivious to which identity owns the connection.
 *
 * Adapter-only concerns:
 *   - MCP server: `textResult()` wrapping, `McpToolDef` shape,
 *     `getCoreDb()`/`getTelemetryDb()` per-call re-resolution to
 *     survive `switch_org`/`switch_project`.
 *   - Agent SDK: `tool()` factory, `TwinToolsOptions` +
 *     `resolveCallerConnections`, `awaitReducer` as
 *     `ReducerInvoker` for `update_twin_property`.
 */
import { z } from 'zod';
import { serializeForTool } from '../types.js';
import { PRIMITIVE_TELEMETRY_TABLES, TELEMETRY_TABLE_NAMES, TABLE_TO_STREAM_TYPE } from '../telemetry-tables.js';
import { PROPERTY_VALUE_TABLES } from '../property-tables.js';

// Re-use the invoker types + default from memory.ts — do NOT redeclare.
export { type ReducerInvoker, directReducerInvoker } from './memory.js';
import { directReducerInvoker, type ReducerInvoker } from './memory.js';
import { decimalIdArg } from './id-arg.js';
import { moduleNotConnected } from '../naming.js';
import {
  undoJournalEdit,
  isUndoableKind,
  undoRowRefusal,
  NO_HISTORY_YET,
  type JournalModule,
  type UndoCapableConnection,
} from '../undo.js';
import { buildTwinDisplayNameMap, resolveTwinDisplayName } from '../twin-names.js';
import type { EditJournal } from '../generated/core/types.js';
import { Identity, Timestamp } from 'spacetimedb';
import { hasJournalHistory, newestJournalEdits, OLDER_WINDOW_MICROS } from '../journal-history.js';

// ─────────────────────────────────────────────────────────────────────────────
// Structural row interfaces (permissive — both consumers currently `as any`
// most row access, so we keep the shapes loose to avoid over-constraining).
// ─────────────────────────────────────────────────────────────────────────────

interface DigitalTwinRow {
  twinId: string;
  dtmi: string;
}

/** `edit_journal` row. `at` stays
 *  `unknown` — a SpacetimeDB Timestamp; serialized via `serializeForTool`
 *  like `eventTime` on the telemetry rows. */
interface EditJournalRow {
  editId: { toString(): string } | bigint | string;
  actorLabel: string;
  at?: unknown;
  kind?: { tag?: string };
  summary: string;
  /** Connection-scoped provenance recorded by `set_edit_provenance`
   *  (`agent:{agentName}:{chatSessionId}`). `undefined`/`null` means the
   *  human made the edit directly;
   *  the core connection has no display-name source, so this stays the
   *  self-declared string as-is. */
  sessionId?: string | null;
  /** Set once the edit has been undone (by that Undo row's id). */
  undoneBy?: unknown;
  /** Edit group (`g:<first edit id>`): rows one call journaled together, undone together. */
  editGroup?: string | null;
}

interface TwinPropertyRow {
  twinId: string;
  name: string;
  propertyId: { toString(): string } | bigint | string;
}

interface DtdlInterfaceRow {
  displayName?: string;
}

interface TwinTelemetryLinkRow {
  linkId: { toString(): string } | bigint | string;
  twinId: string;
  streamName: string;
  telemetryName?: string;
}

interface PrimitiveReadingRow {
  streamId: { toString(): string } | bigint | string;
  streamName?: string;
  value?: unknown;
  eventTime?: unknown;
}

interface TwinTransformRow {
  streamId: { toString(): string } | bigint | string;
  /** The real stream name (the row has no twin id; the link table joins on this). */
  streamName?: string;
  twinId?: string;
  position?: unknown;
  rotation?: unknown;
  scale?: unknown;
  eventTime?: unknown;
}

interface ComplexTelemetryRow {
  streamId: { toString(): string } | bigint | string;
  streamName?: string;
  value?: unknown;
  eventTime?: unknown;
}

// ─────────────────────────────────────────────────────────────────────────────
// Structural connection interfaces
// ─────────────────────────────────────────────────────────────────────────────

/** Core-module connection shape used by twin tools. Both mcp-server's
 *  `ctx.connections.core` and agent-SDK's `connections.core` satisfy this
 *  (both are typed as `any` from the caller's perspective; the shared
 *  handler pins the surface). */
export interface TwinCoreConnectionLike {
  db: {
    digital_twin: {
      iter(): Iterable<DigitalTwinRow>;
      twinId: { find(id: string): DigitalTwinRow | undefined };
    };
    twin_property: { iter(): Iterable<TwinPropertyRow> };
    /** Optional (deploy skew) — display-name resolution degrades to the twin id. */
    system_config?: { iter(): Iterable<{ configKey: string; configValue: string }> };
    primitive_property_string?: { iter(): Iterable<{ propertyId: { toString(): string } | bigint | string; value: string }> };
    dtdl_interface: { dtmi: { find(dtmi: string): DtdlInterfaceRow | undefined } };
    twin_telemetry_link?: { iter(): Iterable<TwinTelemetryLinkRow> };
    /** Optional — deploy skew: core modules deployed before the edit
     *  journal have no such table, and older generated
     *  bindings have no accessor. `list_edits` degrades honestly. */
    edit_journal?: { iter(): Iterable<EditJournalRow> };
    /** Dynamic access to the property value tables (PROPERTY_VALUE_TABLES). */
    [tableName: string]: unknown;
  };
  reducers: {
    updateTwinPropertiesFromJson(args: { twinId: string; json: string }): Promise<void>;
  };
  /** Optional: `list_edits` with `from`/`to` calls `journal_history`. */
  procedures?: unknown;
}

/** Telemetry-module connection shape used by twin tools. The 19 primitive
 *  telemetry tables are accessed dynamically by name, hence the index
 *  signature. */
export interface TwinTelemetryConnectionLike {
  db: {
    twin_transform?: { iter(): Iterable<TwinTransformRow> };
    complex_telemetry?: { iter(): Iterable<ComplexTelemetryRow> };
    // Dynamic access for the 19 primitive telemetry tables:
    [tableName: string]: { iter?: () => Iterable<PrimitiveReadingRow> } | undefined;
  };
}

// ─────────────────────────────────────────────────────────────────────────────
// Constants
// ─────────────────────────────────────────────────────────────────────────────

// ─────────────────────────────────────────────────────────────────────────────
// Shared helpers
// ─────────────────────────────────────────────────────────────────────────────

function errStr(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

/** BigInt/Identity/AlgebraicValue-safe JSON. Delegates to the SDK's
 *  `serializeForTool` — strict superset of both consumers' earlier
 *  local `safeJson` helpers. */
function safeJson(value: unknown): string {
  return JSON.stringify(serializeForTool(value));
}

/** Matches the provenance string the agent SDK records via
 *  `set_edit_provenance`:
 *  `agent:{agentName}:{chatSessionId}`. Self-declared metadata — a
 *  non-matching `sessionId` (or none at all) just means "direct". */
const AGENT_SESSION_RE = /^agent:([^:]+):(\d+)$/;

// ─────────────────────────────────────────────────────────────────────────────
// Stream discovery + property values (shared by the tools below and by the
// agent SDK's history tools, which resolve names and types through these).
// ─────────────────────────────────────────────────────────────────────────────

/** One telemetry stream: every primitive/complex/transform row is one stream. */
export interface TelemetryStreamInfo {
  streamName: string;
  streamId: string;
  /** Stream type tag (`Double`, `Complex`, `Location`, ...) — needed for history queries. */
  type: string;
  value: unknown;
  eventTime: unknown;
  twinIds?: string[];
  telemetryName?: string;
}

/** Lowercase; runs of spaces, `-` and `_` become one space. */
const normName = (s: string): string =>
  s
    .toLowerCase()
    .replace(/[\s_-]+/g, ' ')
    .trim();

/**
 * 0 exact, 1 prefix, 2 substring, 3 every word found somewhere; null = no match.
 * Ranked on the best field; `fields[0]` is the stream name.
 */
function matchRank(query: string, fields: (string | undefined)[]): number | null {
  const q = normName(query);
  if (!q) return 0;
  const hay = fields.filter((f): f is string => !!f).map(normName);
  let best: number | null = null;
  for (const h of hay) {
    const r = h === q ? 0 : h.startsWith(q) ? 1 : h.includes(q) ? 2 : null;
    if (r !== null && (best === null || r < best)) best = r;
  }
  if (best !== null) return best;
  return q.split(' ').every((w) => hay.some((h) => h.includes(w))) ? 3 : null;
}

/** core.twin_telemetry_link grouped by stream name. */
function linksByStream(core?: TwinCoreConnectionLike): Map<string, { twinIds: string[]; telemetryName?: string }> {
  const out = new Map<string, { twinIds: string[]; telemetryName?: string }>();
  for (const l of core?.db.twin_telemetry_link?.iter?.() ?? []) {
    const e = out.get(l.streamName) ?? { twinIds: [], telemetryName: l.telemetryName };
    if (!e.twinIds.includes(l.twinId)) e.twinIds.push(l.twinId);
    out.set(l.streamName, e);
  }
  return out;
}

/**
 * Every telemetry stream in the telemetry module's cache, joined to its linked
 * twins, filtered and ranked by `query` (see `matchRank`): case-insensitive,
 * `-`/`_`/space-insensitive, and a multi-word query matches when every word
 * occurs in the stream name, a linked twin id or the telemetry name — so
 * "CMG momentum" finds `iss-adco-cmg-momentum`. Empty query = all streams.
 */
export function findTelemetryStreams(
  conn: { telemetry?: TwinTelemetryConnectionLike; core?: TwinCoreConnectionLike },
  query?: string | null,
): TelemetryStreamInfo[] {
  if (!conn.telemetry) return [];
  const links = linksByStream(conn.core);
  const ranked: { rank: number; info: TelemetryStreamInfo }[] = [];
  for (const table of TELEMETRY_TABLE_NAMES) {
    const t = conn.telemetry.db[table] as { iter?: () => Iterable<PrimitiveReadingRow & TwinTransformRow> } | undefined;
    if (!t?.iter) continue;
    try {
      for (const row of t.iter()) {
        const { streamId, streamName, eventTime, description: _d, ...rest } = row as TwinTransformRow & { description?: unknown };
        // twin_transform: the value is the pose columns; the name follows the
        // getRecentTelemetry convention only when a row carries no stream name.
        const name = table === 'twin_transform' ? streamName || `transform:${row.twinId ?? ''}` : (row.streamName ?? '');
        const link = links.get(name);
        const rank = query ? matchRank(query, [name, link?.telemetryName, ...(link?.twinIds ?? [])]) : 0;
        if (rank === null) continue;
        ranked.push({
          rank,
          info: {
            streamName: name,
            streamId: streamId?.toString?.() ?? String(streamId),
            type: TABLE_TO_STREAM_TYPE[table],
            value: serializeForTool(table === 'twin_transform' ? rest : row.value),
            eventTime: serializeForTool(eventTime),
            ...(link ? { twinIds: link.twinIds, telemetryName: link.telemetryName } : {}),
          },
        });
      }
    } catch {
      // A table missing on this connection — skip it, like getRecentTelemetry.
    }
  }
  return ranked.sort((a, b) => a.rank - b.rank).map((r) => r.info);
}

/** A twin property's current value and the table that holds it. */
export interface TwinPropertyValue {
  propertyId: string;
  name: string;
  /** Value table (`primitive_property_double`, `complex_property`); null = no value set. */
  table: string | null;
  /** `Double`, `DateTime`, `Complex`, ...; null = no value set. */
  type: string | null;
  value: unknown;
}

interface PropertyValueTable {
  iter?: () => Iterable<{ propertyId: unknown; value?: unknown }>;
  propertyId?: { find?: (id: bigint) => { value?: unknown } | undefined };
}

/** `primitive_property_date_time` → `DateTime`, `complex_property` → `Complex`. */
const propertyType = (table: string): string =>
  table === 'complex_property'
    ? 'Complex'
    : table.replace('primitive_property_', '').replace(/(^|_)([a-z])/g, (_m, _s, c: string) => c.toUpperCase());

/** Tool-result form: a long string value is clipped (serializeForTool). */
function propertyValueOf(core: TwinCoreConnectionLike, p: TwinPropertyRow): TwinPropertyValue {
  const v = wholePropertyValueOf(core, p);
  return { ...v, value: serializeForTool(v.value) };
}

/** The stored value as the cache holds it, never clipped. */
function wholePropertyValueOf(core: TwinCoreConnectionLike, p: TwinPropertyRow): TwinPropertyValue {
  const propertyId = p.propertyId.toString();
  const id = BigInt(propertyId);
  for (const table of PROPERTY_VALUE_TABLES) {
    const t = core.db[table] as PropertyValueTable | undefined;
    if (!t) continue;
    try {
      const row =
        typeof t.propertyId?.find === 'function'
          ? t.propertyId.find(id)
          : Array.from(t.iter?.() ?? []).find((r) => String(r.propertyId) === propertyId);
      if (row) return { propertyId, name: p.name, table, type: propertyType(table), value: row.value };
    } catch {
      // Table missing on this connection (deploy skew) — keep looking.
    }
  }
  return { propertyId, name: p.name, table: null, type: null, value: null };
}

/**
 * A twin property's current value from the core cache: the `twin_property`
 * row by twin id and name (exact, then case-insensitive), then its value in
 * `complex_property` or one of the 19 `primitive_property_*` tables.
 * null = the twin has no such property now. The value is serialized for a
 * tool result (a long string clipped) unless `whole`, which returns it as stored.
 */
export function findTwinPropertyValue(
  core: TwinCoreConnectionLike,
  twinId: string,
  propertyName: string,
  opts?: { whole?: boolean },
): TwinPropertyValue | null {
  return findTwinPropertyValues(core, [twinId], propertyName, opts).get(twinId) ?? null;
}

/** findTwinPropertyValue for many twins with one scan of `twin_property`; a twin without the property has no entry. */
export function findTwinPropertyValues(
  core: TwinCoreConnectionLike,
  twinIds: Iterable<string>,
  propertyName: string,
  opts?: { whole?: boolean },
): Map<string, TwinPropertyValue> {
  const lower = propertyName.toLowerCase();
  const exact = new Map<string, TwinPropertyRow>();
  const folded = new Map<string, TwinPropertyRow>();
  const wanted = new Set(twinIds);
  for (const p of core.db.twin_property.iter()) {
    if (!wanted.has(p.twinId)) continue;
    const by = p.name === propertyName ? exact : p.name.toLowerCase() === lower ? folded : null;
    if (by && !by.has(p.twinId)) by.set(p.twinId, p);
  }
  const out = new Map<string, TwinPropertyValue>();
  for (const id of wanted) {
    const prop = exact.get(id) ?? folded.get(id);
    if (prop) out.set(id, opts?.whole ? wholePropertyValueOf(core, prop) : propertyValueOf(core, prop));
  }
  return out;
}

// ─────────────────────────────────────────────────────────────────────────────
// Zod schemas + descriptions
// ─────────────────────────────────────────────────────────────────────────────

export const TWIN_TOOL_SCHEMAS = {
  get_twin_info: z.object({
    twinId: z.string().describe('The ID of the digital twin to look up'),
  }),
  list_twins: z.object({
    dtmi: z.string().optional().nullable().describe('Only twins of this model: its whole dtmi with the version, dtmi:x:Pump;1'),
    limit: z.number().optional().nullable().describe('Maximum number of twins to return (default 20)'),
  }),
  search_twins: z.object({
    query: z
      .string()
      .describe(
        'Fragment to match against twin display names, twin ids and model DTMIs (case-insensitive). Empty lists the first twins.',
      ),
    limit: z.number().optional().nullable().describe('Maximum number of matches to return (default 20)'),
  }),
  get_recent_telemetry: z.object({
    // Exact set match on streamId.
    streamIds: z.array(z.string()).optional().nullable().describe('Filter by specific stream IDs (exact match)'),
    // Case-insensitive substring on streamName / twinId.
    streamName: z.string().optional().nullable().describe('Filter by stream name or twinId (partial match, case-insensitive)'),
    limit: z.number().optional().nullable().describe('Maximum number of readings to return (default 20)'),
    includeComplex: z
      .boolean()
      .optional()
      .nullable()
      .describe('Include complex types (transform/location, complex structured data). Default true.'),
  }),
  list_telemetry_streams: z.object({
    query: z
      .string()
      .optional()
      .nullable()
      .describe(
        'Name fragment to find, e.g. "cmg momentum" (case-, dash- and underscore-insensitive; every word must match the stream name, a linked twin id or the telemetry name). Omit to list all.',
      ),
    limit: z.number().optional().nullable().describe('Maximum number of streams to return (default 50)'),
  }),
  update_twin_property: z.object({
    twinId: z.string().describe('The ID of the digital twin'),
    propertyName: z.string().describe('Name of the property to update'),
    propertyValue: z.string().describe('New value as plain text, no added quotes (infill, 42, true); an object or list as JSON'),
  }),
  list_edits: z.object({
    limit: z.number().optional().nullable().describe('Maximum number of edits to return (default 20, max 100)'),
    actor: z
      .string()
      .optional()
      .nullable()
      .describe('Filter by actor label (case-insensitive substring match on the actor identity/label)'),
    from: z
      .string()
      .optional()
      .nullable()
      .describe('Read from history: edits at or after this ISO 8601 time (default: the oldest kept)'),
    to: z.string().optional().nullable().describe('Read from history: edits at or before this ISO 8601 time (default: now)'),
  }),
  undo_edit: z.object({
    editId: decimalIdArg.describe('The editId of the journal entry to undo (from list_edits)'),
  }),
  find_twins_missing: z.object({
    kind: z
      .enum(['location', 'binding'])
      .describe(
        "'location' = twins with no position (Dynamic twins excluded); 'binding' = Static or Dynamic twins with no 3D asset (no twin binding and no binding on their model)",
      ),
    limit: z.number().optional().nullable().describe('Maximum number of twins to return (default 50, max 200)'),
  }),
} as const;

export const TWIN_TOOL_DESCRIPTIONS = {
  get_twin_info:
    'Get a digital twin: its resolved display name (twinDisplayName), model type, and its properties with their CURRENT VALUES and types (first 25), plus the total property count.',
  list_twins:
    'List digital twins in the system with twinId, resolved displayName (the human label), and dtmi, with totalCount. Can filter by exact model dtmi; a dtmi no twin has returns 0 and a note naming the models there are.',
  search_twins:
    "Find twins by a name fragment: matches the resolved DISPLAY NAME (the project's configured label property), the twinId, and the model DTMI, case-insensitively. " +
    'Use this to resolve a loosely-named twin ("pump 3", "the harmony module") to its twinId before calling tools that take an exact id. Empty query lists the first twins.',
  get_recent_telemetry:
    'Latest reading of each telemetry stream (current values) - use for "what is X now", latest readings, "is it still running". READ-ONLY. Filter by a stream-name fragment or exact stream ids. Covers every telemetry type, including transforms and complex values.',
  list_telemetry_streams:
    'Find telemetry streams (sensors, metrics) by a name fragment - use whenever the user mentions a stream, sensor, reading or metric you do not have the exact name for. READ-ONLY. Returns the exact stream name, its TYPE (needed for history queries), latest value and time, and linked twins.',
  update_twin_property: 'Update a property value on a digital twin.',
  list_edits:
    "List this project's edit history (who did what, when): twin moves/rotations, creates, deletes, and property changes, newest first. " +
    'Read-only — answers "who moved that twin?" / "what changed recently?". Can filter by actor. ' +
    'The live journal holds the newest 2000 edits; pass from/to (ISO times) to read older ones from history, back to the retention floor. Without from, the window is the day before to.',
  undo_edit:
    'Undo one edit from the journal by editId (find it with list_edits) — WRITES to the project: restores the pre-edit state from temporal history. ' +
    'Covers twin moves/rotations, twin creations (undo = delete), twin deletions (undo = restore the whole twin), and property changes. It is refused while a later live edit by anyone changed the same part ' +
    'of the target (a move and a rotation are separate parts); the EditConflict names that edit. Undoing an Undo entry performs a redo. ' +
    'An edit with an editGroup (for example a gizmo move and rotation, or several properties set in one call) is undone together with the rest of its group.',
  find_twins_missing:
    'Find twins that are missing something, for data-quality / hygiene questions ("which twins have no location?", "what has no 3D model?"). READ-ONLY, fixes nothing. ' +
    "kind 'location': twins with no stored position. Dynamic twins are excluded (telemetry places them); mesh-section twins are placed by their parent's mesh. " +
    "kind 'binding': Static or Dynamic twins with no effective asset binding - no twin asset binding AND no model asset binding for their model (mesh-section twins excluded). " +
    'Each twin carries its mode (Static, Dynamic, None or unknown). None is also the default for a twin nobody has placed yet, so a None or unknown twin may be a real unplaced object or an abstract one (a site, an area): say so rather than calling all of them errors. ' +
    'Returns twinIds (pass straight to select_twins to show them), names, dtmi, the total count and whether the list was truncated.',
} as const;

export type TwinToolName = keyof typeof TWIN_TOOL_DESCRIPTIONS;

/** Where an edit the agent may not undo goes instead (webclient History page). */
export const HISTORY_PAGE_POINTER =
  'Undo it from the History page (/project/<id>/history), which lists every edit and undoes your own.';

/** The pooled-connection race, stated where the model reads it. */
const CONCURRENT_CHAT_CAVEAT =
  'If the same person runs two chats with me at once, an edit can be recorded under the other chat, so it may be missed here.';

/**
 * Agent undo, bound only by an
 * agent that opts in (agent-sdk `createTwinTools({ agentUndo })`). Not on MCP:
 * MCP's `undo_edit` is TWIN_TOOL_* and has no chat to scope to.
 */
export const AGENT_UNDO_TOOL_SCHEMAS = {
  undo_edit: TWIN_TOOL_SCHEMAS.undo_edit,
  undo_last_turn: z.object({}),
} as const;

export const AGENT_UNDO_TOOL_DESCRIPTIONS = {
  undo_edit:
    'Undo ONE edit you made in THIS chat, by editId (from list_edits) — WRITES to the project. Only twin moves/rotations, twin creations (undo = delete), twin deletions (undo = restore the twin) ' +
    "and property changes can be undone, and only while no later edit changed the same part of that twin. An edit you did not make in this chat (the user's own, " +
    "another chat's, another agent's) is refused; point the user to the History page. " +
    CONCURRENT_CHAT_CAVEAT,
  undo_last_turn:
    'Undo the edits you made in THIS chat during your most recent turn that changed anything, in every module it wrote. WRITES to the project. ' +
    'Undoable: twin moves, rotations, creations and property changes; telemetry stream, computed channel, alert rule and REST endpoint edits; simulator edits (configs, units, assignments, tuning); connector config edits. ' +
    'Each module is its own database, so each part is undone or refused on its own. Returns summary (one part per module, e.g. "twin edits undone; telemetry edits refused: ..."), complete, and three lists: undone, ' +
    'notUndoable (relationships, asset bindings, cascade rules, models, REST and connector credentials and OpenAPI specs cannot be undone here: say so and point to the History page), ' +
    'and blocked (a later edit on the same target, often a notUndoable one, stops it; give the reason). Report every part as it is: when complete is false, say which part was refused and that it can still be undone from History; never call the turn, a notUndoable or a blocked edit undone. ' +
    'It never redoes an undo. ' +
    CONCURRENT_CHAT_CAVEAT,
} as const;

// ─────────────────────────────────────────────────────────────────────────────
// Arg types
// ─────────────────────────────────────────────────────────────────────────────

export type GetTwinInfoArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.get_twin_info>;
export type ListTwinsArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.list_twins>;
export type SearchTwinsArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.search_twins>;
export type GetRecentTelemetryArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.get_recent_telemetry>;
export type ListTelemetryStreamsArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.list_telemetry_streams>;
export type UpdateTwinPropertyArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.update_twin_property>;
/** `module` picks the journal (default core); MCP exposes it, agents do not. */
export type ListEditsArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.list_edits> & { module?: JournalModule | null };
export type UndoEditArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.undo_edit> & { module?: JournalModule | null };
export type FindTwinsMissingArgs = z.infer<typeof TWIN_TOOL_SCHEMAS.find_twins_missing>;

// ─────────────────────────────────────────────────────────────────────────────
// Handlers
// ─────────────────────────────────────────────────────────────────────────────

const MAX_TWIN_INFO_PROPERTIES = 25;
/** Names past the values, about 60 characters each: this keeps one result near 12 KB plus the values. */
const MAX_TWIN_INFO_MORE_PROPERTIES = 200;

export async function getTwinInfo(conn: TwinCoreConnectionLike, args: GetTwinInfoArgs): Promise<string> {
  const { twinId } = args;
  try {
    const twin = conn.db.digital_twin.twinId.find(twinId);
    if (!twin) {
      return `Twin with ID "${twinId}" not found.`;
    }

    const properties = Array.from(conn.db.twin_property.iter()).filter((p) => p.twinId === twinId);

    const model = conn.db.dtdl_interface.dtmi.find(twin.dtmi);
    const more = properties.slice(MAX_TWIN_INFO_PROPERTIES, MAX_TWIN_INFO_PROPERTIES + MAX_TWIN_INFO_MORE_PROPERTIES);

    return safeJson({
      twinId: twin.twinId,
      // Resolved human label: system_config display_name_property -> displayName
      // -> name property -> twin id (same rule as every client).
      twinDisplayName: resolveTwinDisplayName(conn.db, twinId),
      dtmi: twin.dtmi,
      modelDisplayName: model?.displayName ?? 'Unknown',
      propertyCount: properties.length,
      // Without this a property past the cut reads as absent. It stays ahead of the values:
      // history compaction cuts a long result from the end.
      ...(more.length > 0 && {
        note:
          `Values shown for the first ${MAX_TWIN_INFO_PROPERTIES} of ${properties.length} properties. A property not in "properties" may still exist: ` +
          `moreProperties names the next ${more.length} and the table holding each value (null = no value set); query_table on that table with a propertyId filter reads it. ` +
          `query_table on twin_property with a twinId filter and limit ${properties.length} lists every name and propertyId.`,
      }),
      properties: properties.slice(0, MAX_TWIN_INFO_PROPERTIES).map((p) => {
        const { name, propertyId, type, value } = propertyValueOf(conn, p);
        return { name, propertyId, type, value };
      }),
      ...(more.length > 0 && {
        moreProperties: more.map((p) => {
          const { name, propertyId, table } = wholePropertyValueOf(conn, p);
          return { name, propertyId, table };
        }),
      }),
    });
  } catch (err) {
    return `Failed to get twin info: ${errStr(err)}`;
  }
}

const MAX_NOTED_MODELS = 20;

/** A dtmi that hits nothing is usually a wrong dtmi: a model asked "how many holes" must not read that as zero holes. */
function noTwinsOfModelNote(dtmi: string, twins: Array<{ dtmi: string }>): string {
  const counts = new Map<string, number>();
  for (const t of twins) counts.set(t.dtmi, (counts.get(t.dtmi) ?? 0) + 1);
  const models = [...counts].map(([model, n]) => `${model} (${n})`);
  return (
    `No twin has the exact model "${dtmi}". The filter is the whole dtmi with its version, so this does not show there are none. ` +
    (models.length
      ? `Models on this project's twins: ${models.slice(0, MAX_NOTED_MODELS).join(', ')}.`
      : 'This project has no twins.') +
    (models.length > MAX_NOTED_MODELS ? ` And ${models.length - MAX_NOTED_MODELS} more.` : '')
  );
}

export async function listTwins(conn: TwinCoreConnectionLike, args: ListTwinsArgs): Promise<string> {
  const { dtmi, limit } = args;
  try {
    const all = Array.from(conn.db.digital_twin.iter());
    const twins = dtmi ? all.filter((t) => t.dtmi === dtmi) : all;

    // Handler-side default — the schema does NOT use `.default()` because
    // Zod `.default()` only fires for `undefined`, not `null` (LangChain
    // will happily send explicit `null` for a `.nullable()` field).
    const n = limit ?? 20;
    const limited = twins.slice(0, n);

    // One scan for the whole page, not per twin.
    const displayNames = buildTwinDisplayNameMap(conn.db);

    return safeJson({
      totalCount: twins.length,
      returned: limited.length,
      twins: limited.map((t) => ({
        twinId: t.twinId,
        displayName: displayNames.get(t.twinId),
        dtmi: t.dtmi,
      })),
      ...(dtmi && !twins.length ? { note: noTwinsOfModelNote(dtmi, all) } : {}),
    });
  } catch (err) {
    return `Failed to list twins: ${errStr(err)}`;
  }
}

/**
 * Search twins by display name, twin id, or model DTMI (case-insensitive
 * substring). Same matching rule as the agent's `turbot-ui-tools` search —
 * display names come from the shared resolver, so "the twin called X" works
 * regardless of which property the project configured as its label.
 */
export async function searchTwins(conn: TwinCoreConnectionLike, args: SearchTwinsArgs): Promise<string> {
  const { query, limit } = args;
  try {
    const q = (query ?? '').toLowerCase();
    // One scan per call, same as list_twins.
    const names = buildTwinDisplayNameMap(conn.db);
    const matches = Array.from(conn.db.digital_twin.iter())
      .map((t) => ({ twinId: t.twinId, displayName: names.get(t.twinId), dtmi: t.dtmi }))
      .filter(
        (t) =>
          !q ||
          t.twinId.toLowerCase().includes(q) ||
          t.displayName?.toLowerCase().includes(q) ||
          t.dtmi.toLowerCase().includes(q),
      );

    const n = limit ?? 20;
    const limited = matches.slice(0, n);
    return safeJson({
      totalCount: matches.length,
      returned: limited.length,
      twins: limited,
    });
  } catch (err) {
    return `Failed to search twins: ${errStr(err)}`;
  }
}

/** Core tables `find_twins_missing` reads. */
export interface TwinsMissingCoreConnectionLike {
  db: {
    digital_twin: { iter(): Iterable<DigitalTwinRow> };
    turbotwin_metadata: {
      iter(): Iterable<{ twinId: string; locationMode?: { tag?: string } | string | null; meshSection?: string | null }>;
    };
    twin_position: { iter(): Iterable<{ twinId: string }> };
    twin_asset_binding: { iter(): Iterable<{ twinId: string }> };
    model_asset_binding: { iter(): Iterable<{ dtmi: string }> };
    system_config?: { iter(): Iterable<{ configKey: string; configValue: string }> };
    twin_property?: { iter(): Iterable<TwinPropertyRow> };
    primitive_property_string?: { iter(): Iterable<{ propertyId: { toString(): string } | bigint | string; value: string }> };
  };
}

/**
 * Twins missing a location or an asset binding.
 * Read-only; results feed `select_twins`.
 *
 * Mode comes from `turbotwin_metadata.location_mode`; a twin with no metadata
 * row is `unknown` (the DTDL graph import writes none without a `$turboTwin`
 * location block). `None` is also the "never placed" default `add_twin`
 * writes, so it is not proof of an abstract twin; the mode is returned per
 * twin so the model can say which ones may be abstract (sites, orgs).
 *   - `location`: no `twin_position` row and not `Dynamic` (placed by
 *     telemetry `twin_transform`).
 *   - `binding`: `Static` or `Dynamic` (the twins that render) with no twin
 *     binding and no binding on their model.
 * Mesh-section twins (`mesh_section` set) render as a region of their
 * ancestor's mesh, so they are excluded from both. An EMPTY metadata cache
 * next to a non-empty twin table is a blinded subscription, not a project of
 * unplaced twins (the fail-open rule), so it refuses.
 *
 * One pass over the subscribed cache, O(twins): the rows are already in memory.
 */
export async function findTwinsMissing(conn: TwinsMissingCoreConnectionLike, args: FindTwinsMissingArgs): Promise<string> {
  const { kind, limit } = args;
  try {
    const db = conn.db;
    const twins = Array.from(db.digital_twin.iter());
    const meta = Array.from(db.turbotwin_metadata.iter());
    if (twins.length > 0 && meta.length === 0) {
      return "Can't tell Static from Dynamic twins: the twin metadata table is unavailable on this connection. Nothing was checked.";
    }
    const modeOf = new Map<string, string>();
    const sections = new Set<string>();
    for (const m of meta) {
      modeOf.set(m.twinId, (typeof m.locationMode === 'string' ? m.locationMode : m.locationMode?.tag) ?? 'unknown');
      if (m.meshSection) sections.add(m.twinId);
    }
    const mode = (t: DigitalTwinRow) => modeOf.get(t.twinId) ?? 'unknown';

    let isMissing: (t: DigitalTwinRow) => boolean;
    if (kind === 'location') {
      const placed = new Set(Array.from(db.twin_position.iter(), (p) => p.twinId));
      isMissing = (t) => mode(t) !== 'Dynamic' && !placed.has(t.twinId);
    } else {
      const bound = new Set(Array.from(db.twin_asset_binding.iter(), (b) => b.twinId));
      const boundModels = new Set(Array.from(db.model_asset_binding.iter(), (b) => b.dtmi));
      isMissing = (t) => (mode(t) === 'Static' || mode(t) === 'Dynamic') && !bound.has(t.twinId) && !boundModels.has(t.dtmi);
    }

    const missing = twins.filter((t) => !sections.has(t.twinId) && isMissing(t));
    const n = Math.max(1, Math.min(Math.floor(limit ?? 50), 200));
    const limited = missing.slice(0, n);
    const names = buildTwinDisplayNameMap(db);
    return safeJson({
      kind,
      totalCount: missing.length,
      returned: limited.length,
      truncated: missing.length > limited.length,
      twinIds: limited.map((t) => t.twinId),
      twins: limited.map((t) => ({ twinId: t.twinId, displayName: names.get(t.twinId), dtmi: t.dtmi, mode: mode(t) })),
    });
  } catch (err) {
    return `Failed to find twins missing a ${kind}: ${errStr(err)}`;
  }
}

export async function getRecentTelemetry(
  conn: { telemetry?: TwinTelemetryConnectionLike },
  args: GetRecentTelemetryArgs,
): Promise<string> {
  const { streamIds, streamName, limit, includeComplex } = args;
  if (!conn.telemetry) {
    return moduleNotConnected('telemetry');
  }

  try {
    type Reading = {
      type: string;
      streamId: string;
      streamName: string;
      twinId?: string;
      value: unknown;
      eventTime: string;
    };

    const byType: Record<string, number> = {};
    const collected: Reading[] = [];
    const streamNameLower = streamName?.toLowerCase();
    const streamIdSet = streamIds && streamIds.length > 0 ? new Set(streamIds) : null;
    const n = limit ?? 20;
    const wantComplex = includeComplex ?? true;

    const pushRow = (reading: Reading): void => {
      byType[reading.type] = (byType[reading.type] || 0) + 1;
      collected.push(reading);
    };

    // Every primitive telemetry table (derived from the canonical inventory).
    for (const tableName of PRIMITIVE_TELEMETRY_TABLES) {
      const table = conn.telemetry.db[tableName];
      if (!table?.iter) continue;

      try {
        for (const row of table.iter()) {
          const rowStreamId = row.streamId?.toString?.() ?? String(row.streamId);
          if (streamIdSet && !streamIdSet.has(rowStreamId)) continue;
          if (streamNameLower && !row.streamName?.toLowerCase().includes(streamNameLower)) continue;
          pushRow({
            // Table names are snake_case, so the snake_case prefix is the one to strip.
            type: tableName.replace('primitive_telemetry_', ''),
            streamId: rowStreamId,
            streamName: row.streamName ?? '',
            value: row.value,
            eventTime: serializeForTool(row.eventTime) as string,
          });
        }
      } catch {
        // Skip tables that error (missing on some connections, etc.).
      }
    }

    if (wantComplex) {
      const transformTable = conn.telemetry.db.twin_transform;
      if (transformTable?.iter) {
        try {
          for (const row of transformTable.iter()) {
            const rowStreamId = row.streamId?.toString?.() ?? String(row.streamId);
            if (streamIdSet && !streamIdSet.has(rowStreamId)) continue;
            if (streamNameLower && !row.twinId?.toLowerCase().includes(streamNameLower)) continue;
            pushRow({
              type: 'transform',
              streamId: rowStreamId,
              streamName: `transform:${row.twinId ?? ''}`,
              twinId: row.twinId,
              value: serializeForTool({
                position: row.position,
                rotation: row.rotation,
                scale: row.scale,
              }),
              eventTime: serializeForTool(row.eventTime) as string,
            });
          }
        } catch {
          // Skip if table errors.
        }
      }

      const complexTable = conn.telemetry.db.complex_telemetry;
      if (complexTable?.iter) {
        try {
          for (const row of complexTable.iter()) {
            const rowStreamId = row.streamId?.toString?.() ?? String(row.streamId);
            if (streamIdSet && !streamIdSet.has(rowStreamId)) continue;
            if (streamNameLower && !row.streamName?.toLowerCase().includes(streamNameLower)) continue;
            pushRow({
              type: 'complex',
              streamId: rowStreamId,
              streamName: row.streamName ?? '',
              value: serializeForTool(row.value),
              eventTime: serializeForTool(row.eventTime) as string,
            });
          }
        } catch {
          // Skip if table errors.
        }
      }
    }

    // Sort by eventTime descending, then cut: the top N by time ("recent"),
    // not the first N found.
    const sorted = collected.sort((a, b) => b.eventTime.localeCompare(a.eventTime)).slice(0, n);

    return safeJson({
      totalCount: collected.length,
      returned: sorted.length,
      byType,
      readings: sorted,
    });
  } catch (err) {
    return `Failed to get telemetry: ${errStr(err)}`;
  }
}

const NO_STREAM_HINT =
  'No telemetry stream matches. The value may be a twin PROPERTY instead: resolve the twin with search_twins, then read it with get_twin_info.';

/** An unfiltered list of many streams gets summarised; without exact names the
 *  user cannot ask the history tools anything. */
const MANY_STREAMS_THRESHOLD = 10;
const MANY_STREAMS_HINT =
  'Many streams: group them by system in your answer AND quote 3-5 exact streamName ' +
  'values as examples - the history tools (query_telemetry_as_of, query_temporal) need exact names.';

export async function listTelemetryStreams(
  conn: { telemetry?: TwinTelemetryConnectionLike; core?: TwinCoreConnectionLike },
  args: ListTelemetryStreamsArgs,
): Promise<string> {
  const { query, limit } = args;
  const n = limit ?? 50;
  try {
    if (conn.telemetry) {
      const streams = findTelemetryStreams(conn, query);
      const limited = streams.slice(0, n);
      return safeJson({
        totalCount: streams.length,
        returned: limited.length,
        streams: limited,
        // Without this hint, models answered "no pressure data" for a value that
        // lives in a twin PROPERTY.
        ...(query && streams.length === 0 ? { hint: NO_STREAM_HINT } : {}),
        ...(!query && streams.length > MANY_STREAMS_THRESHOLD ? { hint: MANY_STREAMS_HINT } : {}),
      });
    }

    // No telemetry module: names + links only, from core.twin_telemetry_link.
    if (conn.core?.db.twin_telemetry_link?.iter) {
      const streams = Array.from(linksByStream(conn.core))
        .map(([streamName, l]) => ({ streamName, twinIds: l.twinIds, telemetryName: l.telemetryName }))
        .map((s) => ({ s, rank: query ? matchRank(query, [s.streamName, s.telemetryName, ...s.twinIds]) : 0 }))
        .filter((r): r is { s: typeof r.s; rank: number } => r.rank !== null)
        .sort((a, b) => a.rank - b.rank)
        .map((r) => r.s);
      const limited = streams.slice(0, n);
      return safeJson({
        source: 'twin_telemetry_link',
        note: `stream types unavailable. ${moduleNotConnected('telemetry')}`,
        totalCount: streams.length,
        returned: limited.length,
        streams: limited,
        ...(!query && streams.length > MANY_STREAMS_THRESHOLD ? { hint: MANY_STREAMS_HINT } : {}),
      });
    }

    return moduleNotConnected('telemetry');
  } catch (err) {
    return `Failed to list streams: ${errStr(err)}`;
  }
}

/**
 * List the project's edit journal,
 * newest first. Read-only. The `edit_journal` table lives in the CORE
 * module — one core DB per project, so no project argument is needed; the
 * connection IS the project scope (same as every other tool here).
 *
 * Sorts by `editId` descending, not `at`: ids are allocated monotonically
 * (live max+1 — see the module's `journal()` helper), so id order IS time
 * order, without parsing Timestamp values. Output keeps the fields an agent
 * needs to explain history (`editId`, `at`, `kind`, `actorLabel`, `summary`)
 * plus, additively, `sessionId` when the row carries provenance
 * (`target_ids`/`undone_by` are not returned). A `sessionId` matching the agent SDK's
 * `agent:{name}:{chatSessionId}` shape also gets a readable `agentNote`
 * ("via agent {name}") so an agent reading the output understands the edit
 * was agent-performed on the human's behalf; `actorLabel` itself is left
 * alone (still the human's hex — this module has no display-name source).
 *
 * `from`/`to` read the window from temporal history (`journal_history`)
 * instead of the live table, which keeps only the newest 2000 edits.
 * With any other `module` (telemetry, simulator, connector), `conn` is that
 * module's connection (live journal only: none has `journal_history`).
 */
export async function listEdits(conn: TwinCoreConnectionLike, args: ListEditsArgs): Promise<string> {
  const { limit, actor } = args;
  // Handler-side default + cap — schema has no `.default()` (Zod defaults
  // don't fire for explicit `null`, same landmine as list_twins).
  const n = Math.min(Math.max(limit ?? 20, 1), 100);
  try {
    let edits: EditJournalRow[];
    let total: number;
    let history: { source: 'history'; historyFloor?: unknown } | undefined;
    if (args.from || args.to) {
      if (args.module && args.module !== 'core')
        return `Older edits are read from the core journal only: the ${args.module} module keeps its live journal.`;
      if (!hasJournalHistory(conn)) {
        return "Older edits are not available: this project's core module predates journal_history (needs a module update).";
      }
      const to = parseToolTime(args.to, Date.now());
      if (typeof to === 'string') return to;
      // No `from`: the day before `to`. A window from 0 reads all history (about 60 s on a 70k-edit project).
      const from = parseToolTime(args.from, Number((to.microsSinceUnixEpoch - OLDER_WINDOW_MICROS) / 1000n));
      if (typeof from === 'string') return from;
      // A full identity goes to the server; any other fragment filters the page here,
      // so a fragment sees only the newest `limit` rows of the window.
      const hex = actor?.replace(/^0x/i, '');
      const byIdentity = hex && /^[0-9a-f]{64}$/i.test(hex) ? Identity.fromString(hex) : undefined;
      const page = await newestJournalEdits(conn, { from, to, actor: byIdentity, limit: n });
      edits = byIdentity ? page.edits : filterByActor(page.edits, actor);
      total = page.total;
      history = { source: 'history', historyFloor: page.historyFloor };
    } else {
      const table = conn.db.edit_journal;
      if (args.module && args.module !== 'core' && !table?.iter) return NO_HISTORY_YET;
      if (!table?.iter) {
        return "Edit history is not available — this project's core module predates the edit journal (needs a module update).";
      }
      edits = filterByActor(Array.from(table.iter()), actor);
      total = edits.length;
    }

    const sorted = edits
      .sort((a, b) => {
        const ai = BigInt(a.editId.toString());
        const bi = BigInt(b.editId.toString());
        return ai < bi ? 1 : ai > bi ? -1 : 0;
      })
      .slice(0, n);

    return safeJson({
      totalCount: total,
      returned: sorted.length,
      ...history,
      edits: sorted.map((e) => {
        const agentMatch = e.sessionId ? AGENT_SESSION_RE.exec(e.sessionId) : null;
        return {
          editId: e.editId.toString(),
          at: serializeForTool(e.at),
          kind: e.kind?.tag ?? 'Unknown',
          actorLabel: e.actorLabel,
          summary: e.summary,
          // Additive-only fields — present only when the row carries
          // provenance, so pre-Phase-1 consumers see no shape change.
          ...(e.sessionId ? { sessionId: e.sessionId } : {}),
          ...(e.editGroup ? { editGroup: e.editGroup } : {}),
          ...(agentMatch ? { agentNote: `via agent ${agentMatch[1]}` } : {}),
        };
      }),
    });
  } catch (err) {
    return `Failed to list edits: ${errStr(err)}`;
  }
}

function filterByActor(edits: EditJournalRow[], actor: string | null | undefined): EditJournalRow[] {
  if (!actor) return edits;
  const needle = actor.toLowerCase();
  return edits.filter((e) => e.actorLabel?.toLowerCase().includes(needle));
}

/** An ISO 8601 tool argument as a Timestamp (`fallbackMs` when absent), or the refusal text. */
function parseToolTime(value: string | null | undefined, fallbackMs: number): Timestamp | string {
  const ms = value ? Date.parse(value) : fallbackMs;
  return Number.isNaN(ms)
    ? `Invalid time "${value}": use ISO 8601, e.g. 2026-10-01T00:00:00Z.`
    : Timestamp.fromDate(new Date(ms));
}

/**
 * Undo a journaled edit. Client-side
 * orchestration is the shared `undo.ts` (same code the webclient's History
 * panel and Ctrl+Z run): the core module's `undo_before_state` procedure
 * reads the pre-edit state server-side, and its typed payload goes to the
 * `undo_edit` reducer, which validates the
 * latest-live-edit conflict rule, and payload↔kind before applying. Server
 * refusals (EditConflict, unsupported kinds) come back as the returned
 * message. With any other `module` (telemetry, simulator, connector), `conn`
 * is that module's connection and the row goes to its `undo_edit` procedure.
 */
export async function undoEdit(
  conn: TwinCoreConnectionLike,
  args: UndoEditArgs,
  /** Agent scope: only rows whose `sessionId` is exactly this
   *  provenance string; anything else is refused with the History pointer. */
  scope?: { onlySessionId: string },
): Promise<string> {
  try {
    const table = conn.db.edit_journal;
    if (args.module && args.module !== 'core' && !table?.iter) return NO_HISTORY_YET;
    if (!table?.iter) {
      return "Undo is not available — this project's core module predates the edit journal (needs a module update).";
    }
    const edits = Array.from(table.iter()) as unknown as EditJournal[];
    const wanted = String(args.editId);
    const target = edits.find((e) => e.editId.toString() === wanted);
    if (!target) {
      // The core module keeps only its newest edits live (older rows are trimmed).
      const ids = edits.map((e) => BigInt(e.editId.toString()));
      if (/^\d+$/.test(wanted) && ids.length > 0 && BigInt(wanted) < ids.reduce((a, b) => (b < a ? b : a))) {
        return `Edit #${wanted} is older than the edit history this project keeps, so it can no longer be undone.`;
      }
      return `Edit #${wanted} not found in the journal — list_edits shows valid ids.`;
    }
    if (scope && target.sessionId !== scope.onlySessionId) {
      return `Refused: edit #${wanted} (${target.summary}) was not made by me in this chat, so I won't undo it. ${HISTORY_PAGE_POINTER}`;
    }
    if (target.undoneBy != null) {
      return `Edit #${wanted} was already undone (by edit #${target.undoneBy}). To redo, undo_edit that Undo entry.`;
    }
    await undoJournalEdit(conn as unknown as UndoCapableConnection, target, args.module ?? 'core');
    const group = target.editGroup
      ? ` with the rest of its edit group ${target.editGroup} (${edits.filter((e) => e.editGroup === target.editGroup).length} edits)`
      : '';
    return `Undone edit #${wanted}${group}: ${target.summary}. A new Undo entry was journaled — undoing IT performs a redo.`;
  } catch (err) {
    return `Undo failed: ${errStr(err)}`;
  }
}

/** One module's part of an agent turn for {@link undoLastTurn}: the module's
 *  connection (`undefined` when it is not connected now) and the turn's
 *  `edit_id` watermark in that module's journal (ids are per module). */
export interface TurnModulePart {
  module: JournalModule;
  conn: TwinCoreConnectionLike | undefined;
  aboveEditId: bigint;
}

/** What `undo_last_turn` calls each module's part of a turn. */
const TURN_PART_LABEL: Record<JournalModule, string> = {
  core: 'twin edits',
  telemetry: 'telemetry edits',
  simulator: 'simulator edits',
  connector: 'connector edits',
};

/**
 * Undo one chat's agent edits of its last turn in every module the turn
 * wrote (core, telemetry, the simulator, the connector: each its own database, journal and
 * conflict rule), the module written last first, each module's rows newest
 * first. Each row goes through {@link undoJournalEdit}, so the server's Writer
 * and conflict rules decide; nothing is pre-judged here except the kind (rows
 * the server has no undo arm for are reported `notUndoable`, never
 * attempted). A grouped row undoes its whole group (one agent turn in that
 * module, `undo_edit_group`), all or nothing. Undo rows are skipped: this tool
 * never redoes.
 *
 * No transaction spans two databases, so a part can be refused while the
 * others are undone; that is permanent and reported as it is: `summary` names
 * every part, `complete` is false, and the refused rows stay undoable from
 * History.
 */
export async function undoLastTurn(parts: readonly TurnModulePart[], scope: { onlySessionId: string }): Promise<string> {
  try {
    type Row = { module: JournalModule; editId: string; kind: string; summary: string };
    const found: { module: JournalModule; conn: TwinCoreConnectionLike; mine: EditJournalRow[] }[] = [];
    const unreachable: JournalModule[] = [];
    for (const p of parts) {
      const table = p.conn?.db.edit_journal;
      if (!table?.iter) {
        if (p.module === 'core') {
          return "Undo is not available — this project's core module predates the edit journal (needs a module update).";
        }
        unreachable.push(p.module);
        continue;
      }
      const mine = (Array.from(table.iter()) as EditJournalRow[])
        .filter((e) => e.sessionId === scope.onlySessionId && BigInt(e.editId.toString()) > p.aboveEditId)
        .sort((a, b) => (BigInt(a.editId.toString()) < BigInt(b.editId.toString()) ? 1 : -1));
      found.push({ module: p.module, conn: p.conn!, mine });
    }
    const liveOf = (mine: EditJournalRow[]) => mine.filter((e) => e.undoneBy == null && e.kind?.tag !== 'Undo');
    const modules = found
      .map((f) => ({ ...f, live: liveOf(f.mine) }))
      .filter((f) => f.live.length > 0)
      // The module written last goes first: its newest row has the latest `at`.
      .sort((a, b) => (atMicros(a.live[0]) < atMicros(b.live[0]) ? 1 : -1));
    const notChecked = unreachable.map((m) => `${TURN_PART_LABEL[m]}: not checked, that module is not connected now`);
    if (modules.length === 0) {
      const none = found.some((f) => f.mine.length)
        ? 'Nothing left to undo from my last turn in this chat: its edits are already undone, and undo_last_turn never redoes.'
        : 'Nothing to undo: I made no edits in this chat during my last turn that changed anything.';
      return notChecked.length ? `${none} (${notChecked.join('; ')}.) ${HISTORY_PAGE_POINTER}` : none;
    }

    const undone: Row[] = [];
    const notUndoable: Row[] = [];
    const blocked: Array<Row & { reason: string }> = [];
    const summary: string[] = [];
    for (const { module, conn, live } of modules) {
      const row = (e: EditJournalRow): Row => ({
        module,
        editId: e.editId.toString(),
        kind: e.kind?.tag ?? 'Unknown',
        summary: e.summary,
      });
      let ok = 0;
      const refused: string[] = [];
      // A group is undone whole by its first member; its other members share the result.
      const groups = new Map<string, string | null>();
      for (const e of live) {
        if (!isUndoableKind(e.kind?.tag ?? '') || undoRowRefusal(e as unknown as EditJournal)) {
          notUndoable.push(row(e));
          refused.push('not undoable by me');
          continue;
        }
        let reason = e.editGroup ? groups.get(e.editGroup) : undefined;
        if (reason === undefined) {
          try {
            await undoJournalEdit(conn as unknown as UndoCapableConnection, e as unknown as EditJournal, module);
            reason = null;
          } catch (err) {
            reason = errStr(err);
          }
          if (e.editGroup) groups.set(e.editGroup, reason);
        }
        if (reason === null) {
          ok++;
          undone.push(row(e));
        } else {
          blocked.push({ ...row(e), reason });
          refused.push(reason);
        }
      }
      const label = TURN_PART_LABEL[module];
      summary.push(
        refused.length === 0
          ? `${label} undone`
          : ok === 0
            ? `${label} refused: ${refused[0]}`
            : `${label} partly undone (${ok} of ${live.length}), the rest refused: ${refused[0]}`,
      );
    }
    summary.push(...notChecked);
    const complete = notUndoable.length === 0 && blocked.length === 0 && notChecked.length === 0;
    return safeJson({
      summary: summary.join('; '),
      complete,
      undone,
      notUndoable,
      blocked,
      ...(complete ? {} : { history: HISTORY_PAGE_POINTER }),
    });
  } catch (err) {
    return `Undo failed: ${errStr(err)}`;
  }
}

/** A journal row's `at` in microseconds (0 when the row carries none). */
function atMicros(e: EditJournalRow): bigint {
  const at = e.at as { microsSinceUnixEpoch?: bigint } | undefined;
  return at?.microsSinceUnixEpoch ?? 0n;
}

/**
 * A complex value (geospatial line, Object, Map) arrives as JSON text and must
 * reach the server as JSON: its schema-aware pass reads e.g. `coordinates`
 * from an object, not from a string. Primitives stay text; the core module
 * coerces a numeric or boolean string by the property's schema
 * (json_to_primitive_element) and refuses a value that does not fit. A JSON
 * string is its inner text: a model that JSON-encodes "infill" means infill.
 */
function jsonPropertyValue(value: string): unknown {
  try {
    const parsed: unknown = JSON.parse(value);
    if (typeof parsed === 'string') return parsed;
    return parsed !== null && typeof parsed === 'object' ? parsed : value;
  } catch {
    return value;
  }
}

export async function updateTwinProperty(
  conn: TwinCoreConnectionLike,
  args: UpdateTwinPropertyArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  const { twinId, propertyName, propertyValue } = args;
  const value = jsonPropertyValue(propertyValue);
  try {
    await invoker(
      () =>
        conn.reducers.updateTwinPropertiesFromJson({
          twinId,
          json: JSON.stringify({ [propertyName]: value }),
        }),
      'update_twin_property',
    );
    return `Property "${propertyName}" updated to "${typeof value === 'string' ? value : propertyValue}" on twin "${twinId}".`;
  } catch (err) {
    return `Failed to update property: ${errStr(err)}`;
  }
}
