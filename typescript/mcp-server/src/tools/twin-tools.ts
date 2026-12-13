/**
 * Twin tools — MCP adapter over `@turbotwin/sdk`'s framework-free
 * `tool-handlers/twin` layer, like memory-tools.
 *
 * All 5 tool bodies + `updateTwinPropertiesFromJson` reducer arg
 * shaping + `PRIMITIVE_TELEMETRY_TABLES` (widened to 8) live in the
 * SDK. This file wraps the handlers in the MCP `McpToolDef` shape so
 * tool return values arrive as `{ content: [{ type: 'text', text }] }`
 * (via `textResult`).
 *
 * Connection resolution stays per-call (not construction-time) so
 * `switch_org` / `switch_project` still work — same pattern as the
 * pre-slice `getCoreDb()` / `getTelemetryDb()` closures.
 *
 * Not-yet-adopted (matches memory-tools slice): the SDK-side
 * `awaitReducer` bounded-wait wrapper for the one write tool
 * (`update_twin_property`). MCP still uses the default direct invoker.
 *
 * Behaviour changes preserved verbatim from the extraction:
 *   - `get_recent_telemetry` now returns "top-N-by-eventTime" rather
 *     than "first-N-encountered". The pre-slice MCP semantics
 *     mismatched the tool's own name ("recent") — the workflow audit
 *     called this out. Call sites that relied on encounter-order are
 *     rare; the sort by eventTime desc is what LLM callers expect.
 *   - `get_recent_telemetry` now iterates 8 primitive tables (adds
 *     `short` + `byte`) instead of 6. Superset — MCP callers who
 *     never had short/byte data see zero output difference.
 *   - `list_telemetry_streams` still uses MCP's fallback path
 *     (core.twin_telemetry_link when telemetry.telemetry_stream is
 *     absent) — this adapter passes both connections to the shared
 *     handler to keep that fallback wired.
 */
import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, ensureNeeds, telemetryCached, TELEMETRY_NEEDS } from './types.js';
import { ownPresenceRows } from './multiplayer-tools.js';
import {
  viewOf,
  readTwin,
  readTwinList,
  readTwinsMissing,
  readTelemetry,
  readStreamLinks,
  readJournal,
  readUndoJournal,
  readSpatialCore,
  readTransforms,
  readPathNetwork,
  type Snapshot,
  TWIN_TOOL_SCHEMAS,
  TWIN_TOOL_DESCRIPTIONS,
  getTwinInfo,
  listTwins,
  searchTwins,
  getRecentTelemetry,
  listTelemetryStreams,
  updateTwinProperty,
  listEdits,
  undoEdit,
  findTwinsMissing,
  type TwinsMissingCoreConnectionLike,
  type FindTwinsMissingArgs,
  COLLECTED_ROWS_TOOL_SCHEMAS,
  COLLECTED_ROWS_TOOL_DESCRIPTIONS,
  queryCollectedRows,
  type QueryCollectedRowsArgs,
  SPATIAL_TOOL_SCHEMAS,
  SPATIAL_TOOL_DESCRIPTIONS,
  findTwinsIn,
  whatsInMyView,
  findPathTool,
  type SpatialCoreConnectionLike,
  type SpatialTelemetryConnectionLike,
  type SpatialMultiplayerConnectionLike,
  type FindTwinsInArgs,
  type WhatsInMyViewArgs,
  type FindPathArgs,
  type TwinCoreConnectionLike,
  type TwinTelemetryConnectionLike,
  type GetTwinInfoArgs,
  type ListTwinsArgs,
  type SearchTwinsArgs,
  type GetRecentTelemetryArgs,
  type ListTelemetryStreamsArgs,
  type UpdateTwinPropertyArgs,
  type ListEditsArgs,
  type UndoEditArgs,
} from '@turbotwin/sdk';

/** The journal `list_edits` and `undo_edit` read: each module keeps its own, with its own edit ids. */
const JOURNAL_MODULE = {
  module: z
    .enum(['core', 'telemetry', 'simulator', 'connector'])
    .optional()
    .nullable()
    .describe(
      "Which module's journal (default core): 'core' = twins, models, relationships, properties; 'telemetry' = streams, computed channels, alert rules, REST endpoints; 'simulator' = simulation configs, simulated units and their assignments, tuning knobs; 'connector' = connector configs and their credential changes. Edit ids are per module.",
    ),
};
/** The camera pose view the frustum shape reads (a view: a one-off read never materializes it). */
const CAMERA_NEEDS = { multiplayer: ['my_session_camera_poses'] };
const JOURNAL_MODULE_NOTE =
  ' Each module keeps its own journal: pass module telemetry for stream, channel, alert rule and REST endpoint edits, module simulator for simulation config, unit, assignment and tuning edits, module connector for connector config edits (default core).';

export function createTwinTools(ctx: ToolContext): McpToolDef[] {
  // Every read is one-off (the shared plans in @turbotwin/sdk one-off-reads.ts), so a tool answers
  // the same with the full subscribed cache and with none: viewOf runs the unchanged handler on a snapshot.
  const read = <T>(conn: T, plan: (c: unknown) => Promise<Snapshot>): Promise<T> => viewOf<T>(conn, true, plan);
  // The latest readings: the cache while it holds them (get_recent_telemetry loads them), else one-off.
  const readings = <T>(conn: T): Promise<T> => viewOf<T>(conn, !telemetryCached(ctx), readTelemetry);

  // Per-call resolution to survive switch_org / switch_project.
  const core = (): TwinCoreConnectionLike | undefined => (ctx.connections.core ?? undefined) as unknown as TwinCoreConnectionLike | undefined;
  const telemetry = (): TwinTelemetryConnectionLike | undefined =>
    (ctx.connections.telemetry ?? undefined) as unknown as TwinTelemetryConnectionLike | undefined;

  // find_twins_in reads its own (all-optional) table shape. It also gets the
  // temporal lane so `asOf` answers instead of refusing; the core database name
  // comes from the connection manager, the same source query_temporal uses.
  const spatialSources = async (coreRead: (c: unknown) => Promise<Snapshot> = readSpatialCore) => {
    const coreModule = ctx.connectionManager.getModuleNames().core;
    const [core, telemetry] = await Promise.all([
      read(ctx.connections.core ?? undefined, coreRead),
      read(ctx.connections.telemetry ?? undefined, readTransforms),
    ]);
    return {
      core: core as unknown as SpatialCoreConnectionLike | undefined,
      telemetry: telemetry as unknown as SpatialTelemetryConnectionLike | undefined,
      multiplayer: undefined as SpatialMultiplayerConnectionLike | undefined,
      temporal: coreModule ? { config: ctx.config, coreModule } : null,
    };
  };
  /**
   * The frustum shape's camera: the asker is the connection's own identity (the user's token), so
   * their own presence rows (the cache, else one one-off read) and the camera pose view, subscribed
   * on demand. The note names a view that did not load.
   */
  const askerCamera = async (): Promise<{ mp?: SpatialMultiplayerConnectionLike; note?: string }> => {
    const note = await ensureNeeds(ctx, CAMERA_NEEDS);
    const mp = ctx.connections.multiplayer as any;
    if (!mp) return { note };
    const own = await ownPresenceRows(mp);
    return { note, mp: { identity: mp.identity, db: { presence_state: { iter: () => own }, my_session_camera_poses: mp.db.my_session_camera_poses } } };
  };
  const withNote = (note: string | undefined, text: string) => (note ? `${note}\n\n${text}` : text);

  const requireCore = (): TwinCoreConnectionLike => {
    const c = core();
    if (!c) throw new Error('Core module not connected');
    return c;
  };
  /** The connection whose journal `module` names (default core). */
  const journalConn = (args: unknown): TwinCoreConnectionLike => {
    const module = (args as { module?: string | null }).module;
    if (module === 'simulator' || module === 'connector') {
      const s = ctx.connections[module];
      if (!s) throw new Error(`${module === 'simulator' ? 'Simulator' : 'Connector'} module not connected`);
      return s as unknown as TwinCoreConnectionLike;
    }
    if (module !== 'telemetry') return requireCore();
    const t = telemetry();
    if (!t) throw new Error('Telemetry module not connected');
    return t as unknown as TwinCoreConnectionLike;
  };

  return [
    {
      name: 'get_twin_info',
      description: TWIN_TOOL_DESCRIPTIONS.get_twin_info,
      inputSchema: TWIN_TOOL_SCHEMAS.get_twin_info,
      handler: async (args) => {
        const a = args as GetTwinInfoArgs;
        return textResult(await getTwinInfo(await read(requireCore(), (c) => readTwin(c, a.twinId)), a));
      },
    },
    {
      name: 'list_twins',
      description: TWIN_TOOL_DESCRIPTIONS.list_twins,
      inputSchema: TWIN_TOOL_SCHEMAS.list_twins,
      handler: async (args) => textResult(await listTwins(await read(requireCore(), readTwinList), args as ListTwinsArgs)),
    },
    {
      name: 'search_twins',
      description: TWIN_TOOL_DESCRIPTIONS.search_twins,
      inputSchema: TWIN_TOOL_SCHEMAS.search_twins,
      handler: async (args) => textResult(await searchTwins(await read(requireCore(), readTwinList), args as SearchTwinsArgs)),
    },
    {
      name: 'find_twins_in',
      description: SPATIAL_TOOL_DESCRIPTIONS.find_twins_in,
      inputSchema: SPATIAL_TOOL_SCHEMAS.find_twins_in,
      handler: async (args) => {
        const a = args as FindTwinsInArgs;
        const sources = await spatialSources();
        // Only the frustum shape looks through a camera.
        const camera = a.frustum ? await askerCamera() : {};
        sources.multiplayer = camera.mp;
        return textResult(withNote(camera.note, await findTwinsIn(sources, a)));
      },
    },
    {
      name: 'whats_in_my_view',
      description: SPATIAL_TOOL_DESCRIPTIONS.whats_in_my_view,
      inputSchema: SPATIAL_TOOL_SCHEMAS.whats_in_my_view,
      needs: CAMERA_NEEDS,
      handler: async (args) => {
        const sources = await spatialSources();
        // runTool has subscribed the view (needs); askerCamera's ensure finds it ready.
        sources.multiplayer = (await askerCamera()).mp;
        return textResult(await whatsInMyView(sources, args as WhatsInMyViewArgs));
      },
    },
    {
      // Only the MCP server registers this tool; the Turbot agent does not bind it.
      name: 'find_path',
      description: SPATIAL_TOOL_DESCRIPTIONS.find_path,
      inputSchema: SPATIAL_TOOL_SCHEMAS.find_path,
      handler: async (args) => {
        const a = args as FindPathArgs;
        return textResult(await findPathTool(await spatialSources((c) => readPathNetwork(c, a)), a));
      },
    },
    {
      name: 'find_twins_missing',
      description: TWIN_TOOL_DESCRIPTIONS.find_twins_missing,
      inputSchema: TWIN_TOOL_SCHEMAS.find_twins_missing,
      handler: async (args) => {
        const a = args as FindTwinsMissingArgs;
        const core = await read(requireCore(), (c) => readTwinsMissing(c, a.kind));
        return textResult(await findTwinsMissing(core as unknown as TwinsMissingCoreConnectionLike, a));
      },
    },
    {
      name: 'query_collected_rows',
      description: COLLECTED_ROWS_TOOL_DESCRIPTIONS.query_collected_rows,
      inputSchema: COLLECTED_ROWS_TOOL_SCHEMAS.query_collected_rows,
      handler: async (args) => {
        const a = args as QueryCollectedRowsArgs;
        return textResult(await queryCollectedRows(await read(requireCore(), (c) => readTwin(c, a.twinId)), a));
      },
    },
    {
      name: 'get_recent_telemetry',
      description: TWIN_TOOL_DESCRIPTIONS.get_recent_telemetry,
      inputSchema: TWIN_TOOL_SCHEMAS.get_recent_telemetry,
      // The plugin UI's telemetry pane polls this every 5 s: loaded on demand, its ticks read the cache.
      warm: TELEMETRY_NEEDS,
      handler: async (args) => textResult(await getRecentTelemetry({ telemetry: await readings(telemetry()) }, args as GetRecentTelemetryArgs)),
    },
    {
      name: 'list_telemetry_streams',
      description: TWIN_TOOL_DESCRIPTIONS.list_telemetry_streams,
      inputSchema: TWIN_TOOL_SCHEMAS.list_telemetry_streams,
      handler: async (args) => {
        const [t, c] = await Promise.all([readings(telemetry()), read(core(), readStreamLinks)]);
        return textResult(await listTelemetryStreams({ telemetry: t, core: c }, args as ListTelemetryStreamsArgs));
      },
    },
    {
      name: 'list_edits',
      description: TWIN_TOOL_DESCRIPTIONS.list_edits + JOURNAL_MODULE_NOTE,
      inputSchema: TWIN_TOOL_SCHEMAS.list_edits.extend(JOURNAL_MODULE),
      handler: async (args) => {
        const a = args as ListEditsArgs;
        return textResult(await listEdits(await read(journalConn(a), (c) => readJournal(c, a)), a));
      },
    },
    {
      name: 'undo_edit',
      description: TWIN_TOOL_DESCRIPTIONS.undo_edit + JOURNAL_MODULE_NOTE,
      inputSchema: TWIN_TOOL_SCHEMAS.undo_edit.extend(JOURNAL_MODULE),
      handler: async (args) => textResult(await undoEdit(await read(journalConn(args), readUndoJournal), args as UndoEditArgs)),
    },
    {
      name: 'update_twin_property',
      description: TWIN_TOOL_DESCRIPTIONS.update_twin_property,
      inputSchema: TWIN_TOOL_SCHEMAS.update_twin_property,
      // No invoker → directReducerInvoker → matches pre-slice
      // `await ctx.connections.core!.reducers.updateTwinPropertiesFromJson(...)`
      // byte-for-byte.
      handler: async (args) => textResult(await updateTwinProperty(requireCore(), args as UpdateTwinPropertyArgs)),
    },
  ];
}
