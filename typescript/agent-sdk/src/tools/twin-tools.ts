/**
 * Twin Tools — LangChain adapter over `@turbotwin/sdk`'s framework-free
 * `tool-handlers/twin` layer.
 *
 * Behaviour preserved verbatim from pre-slice:
 *   - `awaitReducer` (bounded 15s timeout, silent-failure
 *     guard) wraps `update_twin_property`'s reducer call via
 *     the shared `ReducerInvoker` strategy.
 *   - `TwinToolsOptions.resolveCallerConnections` (confused-deputy
 *     protection) stays adapter-side. The adapter resolves
 *     the caller BEFORE calling the shared handler and fails closed
 *     with its specific user-visible message when the caller can't
 *     be resolved — the shared handler is deliberately oblivious to
 *     which identity owns the connection.
 *   - LangChain schemas: `.optional().nullable()` uniformly via the
 *     shared `TWIN_TOOL_SCHEMAS`.
 *
 * Behaviour changes vs. pre-slice (also in the shared module header):
 *   - `get_recent_telemetry`'s `type` label now correctly strips
 *     `primitive_telemetry_` (pre-slice code used
 *     `primitiveTelemetry` which never matched snake_case names, so
 *     `type` was the full lowercased table name and the `byType`
 *     histogram was useless).
 *   - `get_recent_telemetry` widens to 8 primitive tables (adds
 *     `short` + `byte`) — pre-slice list already had 8; MCP had 6;
 *     the shared list is 8, no downside for SDK.
 *   - `get_recent_telemetry` union-filters (both `streamIds` exact
 *     and `streamName` substring). Pre-slice SDK only had
 *     `streamName`; the shared handler applies both when given.
 *   - `list_twins` / `list_telemetry_streams` / `get_recent_telemetry`
 *     no longer use `z.number().default(N)` in the schema — the
 *     default fires only for `undefined`, not `null`, so LangChain's
 *     explicit-null path used to silently collapse limit to 0. Now
 *     handled as `?? N` in the shared handler body.
 *   - Connection resolution moves to per-call (via closures) — was
 *     destructured at construction, which would have broken with a
 *     future `switch_org` in the agent (a latent bug MCP had already
 *     fixed).
 *
 * Caller-scoped reads (`TwinToolsOptions.resolveReadConnections`):
 *   - When given, the seven READ tools (`get_twin_info`, `list_twins`,
 *     `get_recent_telemetry`, `list_telemetry_streams`, `list_edits`,
 *     `find_twins_missing`, `query_collected_rows`)
 *     resolve the ASKING user's project connections per call and read
 *     there — server RLS/RBAC is the user's, never the agent's. Those
 *     connections subscribe no project rows: each tool fetches the rows it
 *     needs with one-off queries (@turbotwin/sdk one-off-reads.ts), one twin's rows for a
 *     one-twin tool, never the project's property values. A `null`
 *     resolution returns {@link CALLER_READ_REFUSAL} and never touches the
 *     static `connections`.
 *   - Reads take the PLAIN resolver: the write resolver is usually wrapped
 *     with `withEditProvenance`, which fires `set_edit_provenance` on every
 *     resolution — a read must not.
 *   - When absent, reads use the static `connections` exactly as before
 *     (per-project agents, vendored consumers).
 *
 * Agent undo (`TwinToolsOptions.agentUndo`):
 *   - Opt-in, default OFF: without it no undo tool is registered, so a
 *     vendored consumer gains no write tool on re-vendor.
 *   - `undo_edit` (the shared handler MCP binds) and `undo_last_turn` run on
 *     the provenance-wrapped write resolver: the actor is the human, so they
 *     can also undo these edits from History.
 *   - Both touch ONLY rows whose `session_id` is this chat's
 *     `agent:{agentName}:{session}`. Per-actor scope alone would let the model
 *     reverse the human's own manual edits (same actor).
 *   - `undo_edit` undoes core rows; `undo_last_turn` undoes the turn in every
 *     project module the resolver returns (core, telemetry, the simulator, the connector),
 *     one watermark per module, and reports each module's part.
 */

import { tool } from '@langchain/core/tools';
import {
  readJournal,
  readStreamLinks,
  readTelemetry,
  readTwin,
  readTwinList,
  readTwinsMissing,
  viewOf,
  type Snapshot,
  type SpacetimeConnections,
  TWIN_TOOL_SCHEMAS,
  TWIN_TOOL_DESCRIPTIONS,
  getTwinInfo,
  listTwins,
  getRecentTelemetry,
  listTelemetryStreams,
  updateTwinProperty,
  listEdits,
  findTwinsMissing,
  type TwinsMissingCoreConnectionLike,
  COLLECTED_ROWS_TOOL_SCHEMAS,
  COLLECTED_ROWS_TOOL_DESCRIPTIONS,
  queryCollectedRows,
  undoEdit,
  undoLastTurn,
  AGENT_UNDO_TOOL_SCHEMAS,
  AGENT_UNDO_TOOL_DESCRIPTIONS,
  HISTORY_PAGE_POINTER,
  type TwinCoreConnectionLike,
  type TwinTelemetryConnectionLike,
} from '@turbotwin/sdk';
import { awaitReducer, type CallerConnectionResolver } from './reducer-helpers.js';
import {
  agentEditProvenance,
  lastTurnWatermark,
  skipTurnWatermark,
  type TurnConnections,
  type TurnModule,
} from './edit-provenance.js';
import { getCurrentAgentContext } from '../base-agent.js';

/**
 * Returned by every caller-scoped read tool when the asker's project
 * connections can't be resolved (no relayed token / no project open).
 */
export const CALLER_READ_REFUSAL =
  "I can't read your project right now - I read project data with your own permissions, from the project you have open. Open the project (a /project/<id>/... page in the web app) and ask again.";

/** The read refusal for a resolver miss: its stated reason (a string), else the generic one. */
export function callerReadRefusal(miss: unknown): string {
  return typeof miss === 'string' && miss ? `I can't read your project right now: ${miss}` : CALLER_READ_REFUSAL;
}

export interface TwinToolsOptions {
  /**
   * When provided, `update_twin_property` writes on the CALLER's connection so
   * server RBAC checks the human who asked — not the agent's privileged token.
   * If the resolver returns `null` (caller offline / no relayed
   * token) the write is refused, never run as the agent.
   */
  resolveCallerConnections?: CallerConnectionResolver;
  /**
   * When provided, every READ tool resolves the caller's project connections
   * per call through this (pass the PLAIN resolver, not the provenance-wrapped
   * write resolver). A miss → {@link callerReadRefusal}; the static
   * `connections` are never read. When absent, reads use `connections`.
   */
  resolveReadConnections?: CallerConnectionResolver;
  /**
   * Opt in to `undo_edit` + `undo_last_turn` (default OFF: no tool). Give the
   * SAME `agentName` passed to `withEditProvenance` around
   * `resolveCallerConnections`: the tools undo only rows journaled under this
   * chat's `agent:{agentName}:{session}`, and without that wrapper there are
   * none to undo.
   */
  agentUndo?: { agentName: string };
}

/**
 * Creates tools for interacting with digital twins.
 */
export function createTwinTools(connections: SpacetimeConnections, options?: TwinToolsOptions) {
  const resolveCallerConnections = options?.resolveCallerConnections;
  const resolveReadConnections = options?.resolveReadConnections;

  // Per-call resolution (was destructured at construction in pre-slice; that
  // pinned the connection identity for the tool's lifetime, which would break
  // any future switch_org path — a latent bug MCP had already fixed).
  const coreConn = (): TwinCoreConnectionLike => connections.core as unknown as TwinCoreConnectionLike;

  // Read set for this call: the caller's (a miss → the refusal text) or the
  // static one. The caller's connections subscribe no project rows, so each
  // tool reads the rows it needs through `core(...)` / `telemetry(...)` (one-off
  // queries, see @turbotwin/sdk one-off-reads.ts); the static set reads its full cache.
  const oneOff = !!resolveReadConnections;
  const readSet = async (): Promise<
    | {
        core: (read: (c: unknown) => Promise<Snapshot>) => Promise<TwinCoreConnectionLike>;
        telemetry: (read: (c: unknown) => Promise<Snapshot>) => Promise<TwinTelemetryConnectionLike | undefined>;
      }
    | string
  > => {
    const c = resolveReadConnections ? await resolveReadConnections() : connections;
    if (!c || typeof c === 'string') return callerReadRefusal(c);
    return {
      core: (read) => viewOf<TwinCoreConnectionLike>(c.core as unknown as TwinCoreConnectionLike, oneOff, read),
      telemetry: (read) =>
        viewOf<TwinTelemetryConnectionLike | undefined>(
          c.telemetry as unknown as TwinTelemetryConnectionLike | undefined,
          oneOff,
          read,
        ),
    };
  };

  const getTwinInfoTool = tool(
    async (args) => {
      const c = await readSet();
      return typeof c === 'string' ? c : getTwinInfo(await c.core((k) => readTwin(k, args.twinId)), args);
    },
    {
      name: 'get_twin_info',
      description: TWIN_TOOL_DESCRIPTIONS.get_twin_info,
      schema: TWIN_TOOL_SCHEMAS.get_twin_info,
    },
  );

  const listTwinsTool = tool(
    async (args) => {
      const c = await readSet();
      if (typeof c === 'string') return c;
      // Every twin even with a dtmi: a dtmi that hits none answers with the models there are.
      const core = await c.core(readTwinList);
      return listTwins(core, args);
    },
    {
      name: 'list_twins',
      description: TWIN_TOOL_DESCRIPTIONS.list_twins,
      schema: TWIN_TOOL_SCHEMAS.list_twins,
    },
  );

  const getRecentTelemetryTool = tool(
    async (args) => {
      const c = await readSet();
      return typeof c === 'string' ? c : getRecentTelemetry({ telemetry: await c.telemetry(readTelemetry) }, args);
    },
    {
      name: 'get_recent_telemetry',
      description: TWIN_TOOL_DESCRIPTIONS.get_recent_telemetry,
      schema: TWIN_TOOL_SCHEMAS.get_recent_telemetry,
    },
  );

  const listTelemetryStreamsTool = tool(
    // Passes core too so the shared handler's fallback branch works when
    // telemetry_stream is absent — no equivalent in pre-slice SDK (which
    // returned an { error, suggestion } JSON on missing telemetry_stream);
    // callers can now get the twin_telemetry_link fallback if the core
    // module is connected.
    async (args) => {
      const c = await readSet();
      if (typeof c === 'string') return c;
      const [telemetry, core] = await Promise.all([c.telemetry(readTelemetry), c.core(readStreamLinks)]);
      return listTelemetryStreams({ telemetry, core }, args);
    },
    {
      name: 'list_telemetry_streams',
      description: TWIN_TOOL_DESCRIPTIONS.list_telemetry_streams,
      schema: TWIN_TOOL_SCHEMAS.list_telemetry_streams,
    },
  );

  const listEditsTool = tool(
    async (args) => {
      const c = await readSet();
      if (typeof c === 'string') return c;
      // A from/to window reads `journal_history`, a procedure of the raw
      // connection, so the one-off view carries it instead of the live table.
      return listEdits(await c.core((k) => readJournal(k, args)), args);
    },
    {
      name: 'list_edits',
      description: TWIN_TOOL_DESCRIPTIONS.list_edits,
      schema: TWIN_TOOL_SCHEMAS.list_edits,
    },
  );

  const findTwinsMissingTool = tool(
    async (args) => {
      const c = await readSet();
      if (typeof c === 'string') return c;
      const core = await c.core((k) => readTwinsMissing(k, args.kind));
      return findTwinsMissing(core as unknown as TwinsMissingCoreConnectionLike, args);
    },
    {
      name: 'find_twins_missing',
      description: TWIN_TOOL_DESCRIPTIONS.find_twins_missing,
      schema: TWIN_TOOL_SCHEMAS.find_twins_missing,
    },
  );

  const queryCollectedRowsTool = tool(
    async (args) => {
      const c = await readSet();
      return typeof c === 'string' ? c : queryCollectedRows(await c.core((k) => readTwin(k, args.twinId)), args);
    },
    {
      name: 'query_collected_rows',
      description: COLLECTED_ROWS_TOOL_DESCRIPTIONS.query_collected_rows,
      schema: COLLECTED_ROWS_TOOL_SCHEMAS.query_collected_rows,
    },
  );

  const updateTwinPropertyTool = tool(
    async (args) => {
      // Caller-scoping happens HERE (adapter), not in the shared
      // handler — the handler is deliberately oblivious to which identity
      // owns the connection. Fail closed with the exact user-visible
      // string when the resolver returns null.
      let writeCore: TwinCoreConnectionLike = coreConn();
      if (resolveCallerConnections) {
        const caller = await resolveCallerConnections();
        if (typeof caller === 'string')
          return `I can't update that on your behalf right now: ${caller} No changes were made.`;
        if (!caller?.core) {
          return `I can't update that on your behalf right now — I couldn't verify your permissions (are you still connected?). No changes were made.`;
        }
        writeCore = caller.core as unknown as TwinCoreConnectionLike;
      }
      // Pass awaitReducer as the invoker → bounded 15s wait, so
      // reducer rejections surface to the model instead of a false "updated".
      return updateTwinProperty(writeCore, args, awaitReducer);
    },
    {
      name: 'update_twin_property',
      description: TWIN_TOOL_DESCRIPTIONS.update_twin_property,
      schema: TWIN_TOOL_SCHEMAS.update_twin_property,
    },
  );

  const tools = [
    getTwinInfoTool,
    listTwinsTool,
    getRecentTelemetryTool,
    listTelemetryStreamsTool,
    listEditsTool,
    findTwinsMissingTool,
    queryCollectedRowsTool,
    updateTwinPropertyTool,
  ];
  if (!options?.agentUndo) return tools;
  const { agentName } = options.agentUndo;

  /** This chat's provenance + its write connections, or a refusal string. */
  const undoScope = async (): Promise<{ mine: string; conns: TurnConnections } | string> => {
    const sessionId = getCurrentAgentContext()?.sessionId;
    if (sessionId == null)
      return `I can only undo edits I made in this chat, and there is no chat here. ${HISTORY_PAGE_POINTER}`;
    let conns: TurnConnections = connections;
    if (resolveCallerConnections) {
      skipTurnWatermark(); // this resolution is the undo's, not a write of the turn
      const caller = await resolveCallerConnections();
      if (typeof caller === 'string') return `I can't undo that on your behalf right now: ${caller} No changes were made.`;
      if (!caller?.core) {
        return `I can't undo that on your behalf right now — I couldn't verify your permissions (are you still connected?). No changes were made.`;
      }
      conns = caller;
    }
    return { mine: agentEditProvenance(agentName, sessionId), conns };
  };

  const undoEditTool = tool(
    async (args) => {
      const s = await undoScope();
      return typeof s === 'string'
        ? s
        : undoEdit(s.conns.core as unknown as TwinCoreConnectionLike, args, { onlySessionId: s.mine });
    },
    {
      name: 'undo_edit',
      description: AGENT_UNDO_TOOL_DESCRIPTIONS.undo_edit,
      schema: AGENT_UNDO_TOOL_SCHEMAS.undo_edit,
    },
  );

  const undoLastTurnTool = tool(
    async () => {
      const s = await undoScope();
      if (typeof s === 'string') return s;
      const mark = lastTurnWatermark(s.mine, s.conns);
      if (mark === undefined) {
        return `I have no record of edits from an earlier turn in this chat (I may have restarted since). ${HISTORY_PAGE_POINTER}`;
      }
      if (mark === 'elsewhere') {
        return `My last edits in this chat were made in a different project, or are older than the edit history this project keeps, so I can't tell which they were from here. ${HISTORY_PAGE_POINTER}`;
      }
      const parts = (Object.entries(mark) as [TurnModule, bigint][]).map(([module, aboveEditId]) => ({
        module,
        conn: s.conns[module] as TwinCoreConnectionLike | undefined,
        aboveEditId,
      }));
      return undoLastTurn(parts, { onlySessionId: s.mine });
    },
    {
      name: 'undo_last_turn',
      description: AGENT_UNDO_TOOL_DESCRIPTIONS.undo_last_turn,
      schema: AGENT_UNDO_TOOL_SCHEMAS.undo_last_turn,
    },
  );

  return [...tools, undoEditTool, undoLastTurnTool];
}
