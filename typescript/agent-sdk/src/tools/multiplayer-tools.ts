/**
 * Multiplayer Tools - Tools for multiplayer awareness
 *
 * Note: SpacetimeDB SDK v2.0.1 uses snake_case table accessor names
 * matching the schema keys. The generated bindings type `db` and `reducers` fully —
 * use those types rather than casting through `any`.
 */

import { tool } from '@langchain/core/tools';
import { z } from 'zod';

import {
  Identity,
  serializeForTool,
  type SpacetimeConnections,
  type SdkConfig,
  // Reads.
  MULTIPLAYER_TOOL_SCHEMAS,
  MULTIPLAYER_TOOL_DESCRIPTIONS,
  handleGetPlayerContext,
  handleGetFocusedTwins,
  // Writes.
  MULTIPLAYER_AGENT_WRITE_SCHEMAS,
  MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS,
  handleHighlightElement,
  handleCreateInsight,
  handleNavigateToTwin,
  handleCmdLookAtTwin,
  handleCmdOrbitTwin,
  handleCmdFlyAndLookAt,
  toCommandTarget,
  handleCmdFollowTwin,
  handleCmdSelectTwins,
  handleCmdStopCamera,
  type MultiplayerReducerConnectionLike,
  ANNOTATION_TOOL_SCHEMAS,
  ANNOTATION_TOOL_DESCRIPTIONS,
  handleCreateAnnotation,
  readSnapshot,
  sqlLit,
} from '@turbotwin/sdk';
import { getAgentPresenceId, getDefaultSessionId } from '../multiplayer.js';
import { getCurrentAgentContext } from '../base-agent.js';
import { awaitReducer, type CallerConnectionResolver } from './reducer-helpers.js';
import { callerReadRefusal } from './twin-tools.js';

/**
 * Camera/selection tool descriptions. Exported for the same reason as
 * TURBOT_UI_TOOL_DESCRIPTIONS: these strings are the only part of a tool the
 * model sees, so any hand-copied duplicate (e.g. in a benchmark) silently
 * drifts from production and makes a tool-selection benchmark grade fiction.
 */
export const CAMERA_TOOL_DESCRIPTIONS = {
  fly_and_look_at:
    'Fly the camera to one place while rotating to face another, and end on that exact pose (camera at the fly target, facing the look target). ' +
    'Each end is a twin (flyTwinId / lookAtTwinId) OR a point (flyLocation / lookAtLocation: latitude, longitude, altitude in METRES above sea level; convert feet yourself). ' +
    'Great for guided tours, e.g. "fly to the pump while looking at the sensor". ' +
    'Looking straight down from H m over a point: flyLocation {lat, lon, altitude: ground + H} and lookAtLocation {same lat, lon, altitude: ground} (or lookAtTwinId of the twin there). ' +
    'The blendStart controls when rotation begins (0 = immediately, 0.5 = halfway, 1 = on arrival).',
  select_twins:
    "Replace the target client's selection with specific twins. This triggers visual feedback (border rings) and any selection-driven UI in the consuming project.",
} as const;

/** A WGS84 point for a camera command end; altitude in metres above sea level. */
const GEO_POINT = z.object({
  latitude: z.number().describe('WGS84 latitude'),
  longitude: z.number().describe('WGS84 longitude'),
  altitude: z.number().optional().nullable().describe('Metres above sea level (default 0)'),
});

/** One camera end from its twin-or-point pair, or null unless exactly one is given. */
function commandEnd(
  twinId: string | null | undefined,
  point: z.infer<typeof GEO_POINT> | null | undefined,
): Parameters<typeof toCommandTarget>[0] | null {
  if (twinId && !point) return { tag: 'Twin', value: twinId };
  if (point && !twinId) return { tag: 'Location', value: point };
  return null;
}

/** BigInt / Identity / Timestamp / AlgebraicValue-safe JSON serializer.
 *  Delegates to the SDK's `serializeForTool` — same pattern as
 *  connection-tools.ts / reducer-registry.ts. Strict superset of the pre-slice BigInt-only replacer this
 *  helper used to inline. */
const safeJson = (v: unknown): string => JSON.stringify(serializeForTool(v));

export interface MultiplayerToolsOptions {
  /** @deprecated Ignored. It only fed the removed `query_chat_history` tool. */
  sdkConfig?: SdkConfig;
  /**
   * Opt-in: register `create_annotation`, written AS THE ASKING USER (their
   * relayed JWT over HTTP `/call`, their own presence), and drop
   * `create_insight`. Off by default: a host without the caller relay would
   * get a tool that always refuses. Turbot-authored notes are not offered
   * because no human can ever delete them.
   */
  callerAnnotation?: {
    /** ws(s):// or http(s):// Spacetime base URL. */
    stdbUri: string;
    /** The org's multiplayer database name. */
    multiplayerDb: string;
    /** The asking user's relayed bearer; null = refuse. */
    getCallerToken: () => Promise<string | null | undefined>;
    /** The asker's project connections; null = refuse (the twin check reads core as them). */
    resolveReadConnections: CallerConnectionResolver;
  };
  /**
   * Opt-in: make every camera/selection command (the `cmd_*` tools) target
   * only the asker. A model-supplied `targetPresenceId` is ignored, and when
   * the asker has no connected presence the tool returns a refusal instead of
   * sending an untargeted (session-wide) command. `true` also drops
   * `targetPresenceId` from the tool schemas. A predicate is evaluated per
   * call on the resolved session id, so one agent can apply the rule only in
   * some sessions (for example a project chat room); the schemas then keep the
   * field and a supplied value is ignored where the predicate holds.
   */
  askerOnlyCommands?: boolean | ((sessionId: bigint) => boolean);
}

/** Refusal when an asker-only command finds no connected presence to target. */
export const ASKER_ONLY_NO_PRESENCE =
  'Refused: I could not find your connected viewer to move, and in this conversation I only send camera commands to the person asking. No command was sent.';

/**
 * Creates tools for multiplayer awareness - knowing what players are viewing
 */

// The web 3D viewer (bevy) now dispatches orbit/follow/stop and the geo
// fly-to/look-at variants too (see the web client's
// player-command responder), so only ClearSelection still writes a
// `player_command_event` row the webclient SILENTLY DROPS: bevy's `Select`
// handler looks the twin id up in `TwinIndex`, so an empty id warns and
// drops rather than clearing.
//
// The reducer still ACKS, so the tool used to return plain success — and the
// model would tell the user it cleared while nothing changed. That is the
// bug: not the missing feature, the confident false report. A trace-based
// benchmark scores it 1.00.
//
// The command DOES work in the Unreal client (UPlayerCommandDispatcher speaks
// the full vocabulary), so refusing outright would be wrong too. Instead we
// tell the model the truth and let it tell the user.
//
// Delete this the moment the bevy protocol grows a clear-selection verb.
const WEB_VIEWER_UNSUPPORTED =
  ' NOTE: the WEB 3D viewer does not implement this command — it will only take effect ' +
  'in the Unreal desktop client. If the user is on the web viewer, tell them plainly ' +
  'that this is not supported there yet rather than claiming the camera moved.';

/** Append the honest caveat to a command result. */
const webUnsupported = (result: string): string =>
  result.toLowerCase().startsWith('cannot') ? result : `${result}${WEB_VIEWER_UNSUPPORTED}`;

/** Minimal table surface the placement resolver needs — same structural-cast
 *  pattern as twin-tools' TwinCoreConnectionLike. */
type PlacementTablesLike = {
  db?: {
    turbotwin_metadata?: { iter(): Iterable<{ twinId?: string }> };
  };
};

/**
 * Fail-open placement resolver. Refuse ONLY when
 * absence is positively confirmed: the core `turbotwin_metadata` cache has
 * rows and none is this twin's. Every twin-creation path inserts a default
 * metadata row (Dynamic twins included — their live position joins via the
 * row's stream_name, not any twinId on twin_transform), so row presence is
 * the whole decidable predicate here, and what this guard actually catches
 * is twin ids that do not exist in core at all. It does NOT catch a real
 * twin with no placement — location_mode=None rows are still navigable
 * (mesh_section twins, scene-graph children).
 *
 * An EMPTY iteration is 'unknown', never 'unplaced': accessor presence
 * proves bindings, not subscription, and a blinded cache (failed subscribe
 * batch, narrowed moduleTables, reconnect window) iterates empty without
 * throwing. Real projects always have metadata rows, so empty means blind
 * or an empty project — fail open either way, and the caller fires the
 * command exactly as before. Never judge by coordinate values: twins
 * sharing one site-anchor coordinate are placed (the client resolves
 * geometry from the twin id).
 */
export function resolveTwinPlacement(connections: SpacetimeConnections, twinId: string): 'placed' | 'unplaced' | 'unknown' {
  try {
    const meta = (connections.core as unknown as PlacementTablesLike | undefined)?.db?.turbotwin_metadata;
    if (!meta?.iter) return 'unknown';
    let sawRow = false;
    for (const row of meta.iter()) {
      if (row?.twinId === twinId) return 'placed';
      sawRow = true;
    }
    return sawRow ? 'unplaced' : 'unknown';
  } catch {
    return 'unknown';
  }
}

/** ok:false refusal for a twin absent from core — the reducer is NOT called. */
const unplacedRefusal = (twinId: string): string =>
  safeJson({
    ok: false,
    reason: `twin '${twinId}' does not exist in this project; a camera command would silently do nothing`,
  });

export function createMultiplayerTools(connections: SpacetimeConnections, options?: MultiplayerToolsOptions) {
  const { multiplayer } = connections;
  const db = multiplayer.db;

  // Reads. Both
  // read tools now dispatch to shared handlers in turbotwin-sdk. The
  // adapter still picks the RLS-scoped `my_player_focuses` view for
  // focus rows (MCP reads the public `player_focus` table); the
  // shared handler is oblivious to which table the rows came from.
  //
  // `askerHex` is derived here from the ambient AsyncLocalStorage
  // AgentCallContext — when present, the shared handler tags each
  // player with `isAsker` and emits the `summary.asker` block. MCP
  // has no ambient sender concept and omits it.
  //
  // Note: the SDK's pre-slice schema used
  // `z.boolean().nullable().default(false)` on `includeInactive` —
  // fixed in the shared schema (`.optional().nullable()` with
  // handler-side `?? false`), same landmine as prior slices.
  const getPlayerContext = tool(
    async (args) => {
      const askerHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase();
      return handleGetPlayerContext({
        presenceRows: Array.from(db.presence_state.iter()),
        focusRows: Array.from(db.my_player_focuses.iter()),
        args,
        askerHex,
      });
    },
    {
      name: 'get_player_context',
      description: MULTIPLAYER_TOOL_DESCRIPTIONS.get_player_context,
      schema: MULTIPLAYER_TOOL_SCHEMAS.get_player_context,
    },
  );

  const getFocusedTwins = tool(
    async (args) =>
      handleGetFocusedTwins({
        presenceRows: Array.from(db.presence_state.iter()),
        focusRows: Array.from(db.my_player_focuses.iter()),
        args,
      }),
    {
      name: 'get_focused_twins',
      description: MULTIPLAYER_TOOL_DESCRIPTIONS.get_focused_twins,
      schema: MULTIPLAYER_TOOL_SCHEMAS.get_focused_twins,
    },
  );

  const getPlayersViewingTwin = tool(
    async ({ twinId }) => {
      try {
        const focuses = Array.from(db.my_player_focuses.iter()).filter((f) => f.focusedTwinId === twinId);

        const presences = Array.from(db.presence_state.iter()).filter((p) => p.isConnected);

        const presenceMap = new Map(presences.map((p) => [p.presenceId.toString(), p]));

        const viewers = focuses
          .map((f) => {
            const presence = presenceMap.get(f.presenceId.toString());
            if (!presence) return null;

            return {
              displayName: presence.displayName,
              actorType: presence.actorType?.tag ?? 'unknown',
              status: presence.status?.tag ?? 'unknown',
              tab: f.currentTab,
              route: f.currentRoute,
            };
          })
          .filter(Boolean);

        return safeJson({
          twinId,
          viewerCount: viewers.length,
          viewers,
        });
      } catch (error) {
        return `Failed to get players viewing twin: ${error}`;
      }
    },
    {
      name: 'get_players_viewing_twin',
      description:
        'Get a list of players who are currently viewing a specific twin. Use this when you want to know if anyone is looking at a particular asset.',
      schema: z.object({
        twinId: z.string().describe('The twin ID to check'),
      }),
    },
  );

  // agent_* writes — schemas + descriptions shared. Passes `awaitReducer`
  // as the invoker → fixes the pre-slice fire-and-forget bug (the
  // 3 reducer calls used to be UNAWAITED at lines 313/345/376; reducer
  // rejections became unhandledRejections and the model was told the
  // write succeeded regardless).
  const highlightElement = tool(
    async (args) => {
      const presenceId = getAgentPresenceId(connections);
      if (!presenceId) return 'Cannot highlight: agent has no presence ID (not joined to a session)';
      return handleHighlightElement(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        presenceId,
        args,
        awaitReducer,
      );
    },
    {
      name: 'highlight_element',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.highlight_element,
      schema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.highlight_element,
    },
  );

  const createInsight = tool(
    async (args) => {
      const presenceId = getAgentPresenceId(connections);
      if (!presenceId) return 'Cannot create insight: agent has no presence ID (not joined to a session)';
      return handleCreateInsight(multiplayer as unknown as MultiplayerReducerConnectionLike, presenceId, args, awaitReducer);
    },
    {
      name: 'create_insight',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.create_insight,
      schema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.create_insight,
    },
  );

  const navigateToTwin = tool(
    async (args) => {
      if (resolveTwinPlacement(connections, args.twinId) === 'unplaced') return unplacedRefusal(args.twinId);
      const presenceId = getAgentPresenceId(connections);
      if (!presenceId) return 'Cannot navigate: agent has no presence ID (not joined to a session)';
      return handleNavigateToTwin(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        presenceId,
        args,
        awaitReducer,
      );
    },
    {
      name: 'navigate_to_twin',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.navigate_to_twin,
      schema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.navigate_to_twin,
    },
  );

  // query_chat_history was removed: it read private chat history with the
  // agent's own rights, across every session, for any user. Use
  // search_chat_history / get_recent_messages, or the multiplayer module's
  // chat_history procedure on the asking user's own connection.

  // =========================================================================
  // Camera & Selection Command Tools
  // =========================================================================

  /**
   * Resolve sessionId for a tool invocation.
   * Priority:
   *   1. Explicit `sessionId` arg passed by the LLM
   *   2. Ambient agent call context (the session the current chat came from)
   *   3. Default session
   */
  const resolveSessionId = (sessionId?: string | null): bigint | null => {
    if (sessionId != null) return BigInt(sessionId);
    const ambient = getCurrentAgentContext()?.sessionId;
    if (ambient != null) return ambient;
    return getDefaultSessionId(connections);
  };

  /**
   * The asker's presence in the given session (falling back to their freshest
   * connected presence). Camera/selection directives issued from chat MUST
   * target the asker's presence: untargeted commands are session broadcasts,
   * and clients ignore broadcasts for sessions where their participant row is
   * not is_active — which is the PERMANENT state of a DM with an agent. So an
   * untargeted cmd_* sent into a DM reaches nobody, while the tool still
   * reports success ("camera flying…" with no camera moving).
   */
  const resolveAskerPresenceId = (sessionId: bigint | null): bigint | null => {
    const askerHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase();
    if (!askerHex) return null;
    const presences = Array.from(db.presence_state.iter()).filter(
      (p) => p.isConnected && p.userIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase() === askerHex,
    );
    if (presences.length === 0) return null;
    // Prefer the presence that is a participant of the command's session — the
    // server rejects targets that aren't session members.
    if (sessionId != null) {
      const inSession = new Set(
        Array.from(db.my_session_participants.iter())
          .filter((sp) => sp.sessionId?.toString?.() === sessionId.toString())
          .map((sp) => sp.presenceId?.toString?.()),
      );
      const member = presences.find((p) => inSession.has(p.presenceId?.toString?.()));
      if (member) return BigInt(member.presenceId);
    }
    return BigInt(presences[0].presenceId);
  };

  const callerAnnotation = options?.callerAnnotation;
  const createAnnotation =
    callerAnnotation &&
    tool(
      async (args) => {
        // Fail closed at every step; never fall back to Turbot's identity.
        const caller = await callerAnnotation.resolveReadConnections();
        if (!caller || typeof caller === 'string') return callerReadRefusal(caller);
        // The caller's connection subscribes no project rows: read this twin's row.
        const core = caller.core
          ? ((await readSnapshot(caller.core, { digital_twin: `twin_id = ${sqlLit(args.twinId)}` })) as {
              db?: { digital_twin?: { twinId?: { find(id: string): unknown } } };
            })
          : undefined;
        if (!core?.db?.digital_twin?.twinId?.find(args.twinId)) {
          return `No twin ${args.twinId} in the project you have open; find its id with search_twins. No annotation was made.`;
        }
        // The note goes in the session the request came from (the DM, or the
        // lobby the reply is already posted to), never `none`: that resolves to
        // the org lobby, which would show a restricted project's data to every
        // org member. Turbot is not a member of project rooms, so it cannot pick
        // one. Refuse rather than fall back to the lobby.
        const sessionId = getCurrentAgentContext()?.sessionId ?? null;
        if (sessionId == null) {
          return 'Refused: I could not tell which conversation this came from, so I will not post a note the whole org can see. No annotation was made.';
        }
        // The asker's presence in that chat, so the webclient tab they chat from
        // (isOwn compares presence ids) gets the edit/resolve/delete menu.
        const presenceId = resolveAskerPresenceId(sessionId);
        if (presenceId == null) {
          return 'Refused: I could not find your connected session to attach the note to (are you still connected?). No annotation was made.';
        }
        const token = await callerAnnotation.getCallerToken();
        if (!token) {
          return 'Refused: I could not verify your permissions to run this (are you still connected?). No changes were made.';
        }
        const base = callerAnnotation.stdbUri.replace(/^ws/, 'http');
        return handleCreateAnnotation(
          async (reducer, jsonArgs) => {
            const res = await fetch(`${base}/v1/database/${callerAnnotation.multiplayerDb}/call/${reducer}`, {
              method: 'POST',
              headers: { Authorization: `Bearer ${token}`, 'Content-Type': 'application/json' },
              body: JSON.stringify(jsonArgs),
              signal: AbortSignal.timeout(10_000),
            });
            if (!res.ok) throw new Error(`HTTP ${res.status} ${(await res.text()).slice(0, 300)}`);
          },
          presenceId,
          args,
          sessionId,
        );
      },
      {
        name: 'create_annotation',
        description: ANNOTATION_TOOL_DESCRIPTIONS.create_annotation,
        schema: ANNOTATION_TOOL_SCHEMAS.create_annotation,
      },
    );

  const askerOnlyOption = options?.askerOnlyCommands;
  const isAskerOnly = (sessionId: bigint): boolean =>
    typeof askerOnlyOption === 'function' ? askerOnlyOption(sessionId) : askerOnlyOption === true;
  /** With `askerOnlyCommands: true` the model is never offered a target. */
  const cmdSchema = <T extends z.ZodObject<{ targetPresenceId: z.ZodTypeAny }>>(schema: T): T =>
    askerOnlyOption === true ? (schema.omit({ targetPresenceId: true }) as unknown as T) : schema;

  /**
   * Session + target for a cmd_* call: explicit target wins, else the asker.
   * In asker-only mode the explicit target is ignored and a missing asker
   * presence is a refusal, never an untargeted broadcast.
   */
  const resolveCommandTarget = (
    explicit?: string | null,
  ): { sessionId: bigint | null; targetPresenceId: bigint | undefined; refusal?: string } => {
    const sessionId = resolveSessionId();
    if (sessionId != null && isAskerOnly(sessionId)) {
      const asker = resolveAskerPresenceId(sessionId);
      if (asker == null) return { sessionId, targetPresenceId: undefined, refusal: ASKER_ONLY_NO_PRESENCE };
      return { sessionId, targetPresenceId: asker };
    }
    const targetPresenceId = explicit != null ? BigInt(explicit) : (resolveAskerPresenceId(sessionId) ?? undefined);
    return { sessionId, targetPresenceId };
  };

  // cmd_* writes — schemas stay SDK-side (durationSecs vs. MCP's
  // durationMs; no message/sessionId LLM-facing surface).
  // resolveCommandTarget is agent-SDK-only (ambient AsyncLocalStorage
  // senderIdentity + my_session_participants membership check). Passes
  // `awaitReducer` for its bounded wait.
  const lookAtTwin = tool(
    async ({ twinId, durationSecs, targetPresenceId }) => {
      if (resolveTwinPlacement(connections, twinId) === 'unplaced') return unplacedRefusal(twinId);
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdLookAtTwin(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        {
          twinId,
          durationMs: durationSecs != null ? Math.round(durationSecs * 1000) : undefined,
        },
        awaitReducer,
      );
    },
    {
      name: 'look_at_twin',
      description:
        'Rotate the camera to face a specific twin without moving the camera position. Use this to direct attention to a twin.',
      schema: cmdSchema(
        z.object({
          twinId: z.string().describe('The twin ID to look at'),
          durationSecs: z.number().optional().nullable().describe('Rotation duration in seconds (default 0.5)'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const lookAtLocation = tool(
    async ({ latitude, longitude, altitude, durationSecs, targetPresenceId }) => {
      try {
        const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
        if (!sessionId) return 'Cannot send command: no active session found';
        if (refusal) return refusal;

        await awaitReducer(
          () =>
            multiplayer.reducers.cmdLookAtLocation({
              sessionId,
              targetPresenceId: target,
              latitude,
              longitude,
              altitude: altitude ?? undefined,
              durationMs: durationSecs != null ? Math.round(durationSecs * 1000) : undefined,
            }),
          'cmdLookAtLocation',
        );
        return `Camera rotating to face location (${latitude}, ${longitude})`;
      } catch (error) {
        return `Failed to look at location: ${error}`;
      }
    },
    {
      name: 'look_at_location',
      description:
        'Rotate the camera to face a geographic coordinate without moving. Use this to direct attention to a location.',
      schema: cmdSchema(
        z.object({
          latitude: z.number().describe('WGS84 latitude'),
          longitude: z.number().describe('WGS84 longitude'),
          altitude: z.number().optional().nullable().describe('Altitude in meters (default: terrain level)'),
          durationSecs: z.number().optional().nullable().describe('Rotation duration in seconds (default 0.5)'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const flyAndLookAt = tool(
    async ({ flyTwinId, flyLocation, lookAtTwinId, lookAtLocation, durationSecs, blendStart, targetPresenceId }) => {
      const fly = commandEnd(flyTwinId, flyLocation);
      const look = commandEnd(lookAtTwinId, lookAtLocation);
      if (!fly || !look) {
        return 'Give exactly one of flyTwinId / flyLocation and exactly one of lookAtTwinId / lookAtLocation.';
      }
      for (const end of [fly, look]) {
        if (end.tag === 'Twin' && resolveTwinPlacement(connections, end.value) === 'unplaced')
          return unplacedRefusal(end.value);
      }
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdFlyAndLookAt(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        {
          flyTarget: toCommandTarget(fly),
          lookAtTarget: toCommandTarget(look),
          durationMs: durationSecs != null ? Math.round(durationSecs * 1000) : undefined,
          lookAtBlendStart: blendStart ?? undefined,
        },
        awaitReducer,
      );
    },
    {
      name: 'fly_and_look_at',
      description: CAMERA_TOOL_DESCRIPTIONS.fly_and_look_at,
      schema: cmdSchema(
        z.object({
          flyTwinId: z.string().optional().nullable().describe('Twin ID to fly to (or give flyLocation)'),
          flyLocation: GEO_POINT.optional().nullable().describe('Point to fly the camera to (or give flyTwinId)'),
          lookAtTwinId: z
            .string()
            .optional()
            .nullable()
            .describe('Twin ID to face during/after flight (or give lookAtLocation)'),
          lookAtLocation: GEO_POINT.optional().nullable().describe('Point to face (or give lookAtTwinId)'),
          durationSecs: z.number().optional().nullable().describe('Flight duration in seconds (default 5)'),
          blendStart: z
            .number()
            .optional()
            .nullable()
            .describe('When to start rotating toward look-at target (0.0-1.0, default 0.0 = immediately)'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const orbitTwin = tool(
    async ({ twinId, distance, pitch, rotateSpeed, durationSecs, targetPresenceId }) => {
      if (resolveTwinPlacement(connections, twinId) === 'unplaced') return unplacedRefusal(twinId);
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdOrbitTwin(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        {
          twinId,
          distance: distance ?? undefined,
          pitch: pitch ?? undefined,
          rotateSpeed: rotateSpeed ?? undefined,
          durationMs: durationSecs != null ? Math.round(durationSecs * 1000) : undefined,
        },
        awaitReducer,
      );
    },
    {
      name: 'orbit_twin',
      description:
        'Start a cinematic orbit around a twin. The camera auto-rotates at the specified speed. Use this for presentations — e.g., orbiting a building while narrating.',
      schema: cmdSchema(
        z.object({
          twinId: z.string().describe('Twin ID to orbit around'),
          distance: z.number().optional().nullable().describe('Orbit distance in cm (0 = project default)'),
          pitch: z.number().optional().nullable().describe('Camera pitch in degrees (default 30, positive = above)'),
          rotateSpeed: z.number().optional().nullable().describe('Auto-rotation speed in deg/sec (default 20)'),
          durationSecs: z
            .number()
            .optional()
            .nullable()
            .describe('Duration in seconds (0 or omit = indefinite, use stop_camera to end)'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const followTwin = tool(
    async ({ twinId, distance, pitch, targetPresenceId }) => {
      if (resolveTwinPlacement(connections, twinId) === 'unplaced') return unplacedRefusal(twinId);
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdFollowTwin(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        {
          twinId,
          distance: distance ?? undefined,
          pitch: pitch ?? undefined,
        },
        awaitReducer,
      );
    },
    {
      name: 'follow_twin',
      description:
        'Attach the camera to a moving twin and orbit around it. The user keeps orbit controls (mouse). Use this for tracking vehicles, equipment, or any twin with a dynamic position.',
      schema: cmdSchema(
        z.object({
          twinId: z.string().describe('Twin ID to follow'),
          distance: z.number().optional().nullable().describe('Follow distance in cm (0 = use twin radius)'),
          pitch: z.number().optional().nullable().describe('Camera pitch in degrees (default 30)'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const stopCamera = tool(
    async ({ targetPresenceId }) => {
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdStopCamera(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        awaitReducer,
      );
    },
    {
      name: 'stop_camera',
      description:
        'Stop any active camera action (flight, orbit, follow) and return to free-look mode. Use this to end a cinematic sequence.',
      schema: cmdSchema(
        z.object({
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const selectTwins = tool(
    async ({ twinIds, targetPresenceId }) => {
      const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
      if (!sessionId) return 'Cannot send command: no active session found';
      if (refusal) return refusal;
      return handleCmdSelectTwins(
        multiplayer as unknown as MultiplayerReducerConnectionLike,
        { sessionId, targetPresenceId: target },
        { twinIds },
        awaitReducer,
      );
    },
    {
      name: 'select_twins',
      description: CAMERA_TOOL_DESCRIPTIONS.select_twins,
      schema: cmdSchema(
        z.object({
          twinIds: z.array(z.string()).describe('Twin IDs to select'),
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  const clearSelection = tool(
    async ({ targetPresenceId }) => {
      try {
        const { sessionId, targetPresenceId: target, refusal } = resolveCommandTarget(targetPresenceId);
        if (!sessionId) return 'Cannot send command: no active session found';
        if (refusal) return refusal;

        await awaitReducer(
          () =>
            multiplayer.reducers.cmdClearSelection({
              sessionId,
              targetPresenceId: target,
            }),
          'cmdClearSelection',
        );
        return webUnsupported('Selection cleared');
      } catch (error) {
        return `Failed to clear selection: ${error}`;
      }
    },
    {
      name: 'clear_selection',
      description: 'Clear all selected twins on the target client.',
      schema: cmdSchema(
        z.object({
          targetPresenceId: z
            .string()
            .optional()
            .nullable()
            .describe('Target a specific player presence. Omit to target the user you are replying to (default).'),
        }),
      ),
    },
  );

  return [
    getPlayerContext,
    getFocusedTwins,
    getPlayersViewingTwin,
    highlightElement,
    // One annotate tool per agent: with the caller relay, the user-owned note
    // replaces the undeletable Turbot-authored insight.
    createAnnotation || createInsight,
    navigateToTwin,
    lookAtTwin,
    lookAtLocation,
    flyAndLookAt,
    orbitTwin,
    followTwin,
    stopCamera,
    selectTwins,
    clearSelection,
  ];
}

/**
 * Creates session management tools for multiplayer sessions.
 * These tools allow agents to create, enter, leave, and query sessions.
 */
export function createSessionTools(connections: SpacetimeConnections, options?: MultiplayerToolsOptions) {
  const { multiplayer } = connections;
  const db = multiplayer.db;

  const createSession = tool(
    async ({ presenceId, scope, sessionType, title, participantIdentities, metadataJson }) => {
      try {
        await awaitReducer(
          () =>
            multiplayer.reducers.createSession({
              presenceId: BigInt(presenceId),
              scope: scope ?? null,
              sessionType: { tag: sessionType },
              access: { tag: 'Private' },
              title: title ?? '',
              // The tool schema takes HEX STRINGS from the LLM; the reducer takes
              // Identity. This coercion was missing — the `as any` on `reducers` hid
              // it, so create_session shipped raw strings into a BSATN Identity field.
              // The tool schema takes HEX STRINGS from the LLM; the reducer takes
              // Identity. This coercion was missing — the `as any` on `reducers` hid it,
              // so create_session shipped raw strings into a BSATN Identity field.
              participantIdentities: (participantIdentities ?? []).map((hex) => Identity.fromString(hex)),
              metadataJson: metadataJson ?? '',
            }),
          'create_session',
        );
        return `Session created: type=${sessionType}${scope ? `, scope=${scope}` : ''}${title ? `, title="${title}"` : ''}`;
      } catch (error) {
        return `Failed to create session: ${error}`;
      }
    },
    {
      name: 'create_session',
      description:
        'Create a new multiplayer session with participants added atomically. Returns when the session has been created on the server.',
      schema: z.object({
        presenceId: z.string().describe('The agent presence ID'),
        scope: z.string().optional().nullable().describe('Optional scope label (e.g., project name). Null for org-wide.'),
        // No `Default`: server-minted only (org lobby + one room per project); `create_session` rejects it.
        sessionType: z.enum(['Onboarding', 'Collaboration', 'Review', 'DirectMessage']).describe('Type of session'),
        title: z.string().optional().nullable().describe('Optional session title'),
        participantIdentities: z
          .array(z.string())
          .optional()
          .nullable()
          .describe('Hex-encoded identities of participants to add'),
        metadataJson: z.string().optional().nullable().describe('Optional JSON metadata (e.g., tour ID)'),
      }),
    },
  );

  const enterSession = tool(
    async ({ presenceId, sessionId, keepDefault }) => {
      try {
        await awaitReducer(
          () =>
            multiplayer.reducers.enterSession({
              presenceId: BigInt(presenceId),
              sessionId: BigInt(sessionId),
              keepDefault: keepDefault ?? false,
            }),
          'enter_session',
        );
        return `Entered session ${sessionId}${keepDefault ? ' (keeping default session active)' : ''}`;
      } catch (error) {
        return `Failed to enter session: ${error}`;
      }
    },
    {
      name: 'enter_session',
      description:
        'Enter a multiplayer session. This activates the session spatial layer. Optionally keep the default session active too.',
      schema: z.object({
        presenceId: z.string().describe('The agent presence ID'),
        sessionId: z.string().describe('The session ID to enter'),
        keepDefault: z
          .boolean()
          .optional()
          .nullable()
          .default(false)
          .describe('Keep default session active while in this session'),
      }),
    },
  );

  const leaveSession = tool(
    async ({ presenceId, sessionId }) => {
      try {
        await awaitReducer(
          () =>
            multiplayer.reducers.leaveSessionScope({
              presenceId: BigInt(presenceId),
              sessionId: BigInt(sessionId),
            }),
          'leave_session',
        );
        return `Left session ${sessionId}`;
      } catch (error) {
        return `Failed to leave session: ${error}`;
      }
    },
    {
      name: 'leave_session',
      description:
        'Step out of a multiplayer session. You stay a member: the session and its chat history stay in list_my_sessions. To stop being a member, use quit_session.',
      schema: z.object({
        presenceId: z.string().describe('The agent presence ID'),
        sessionId: z.string().describe('The session ID to leave'),
      }),
    },
  );

  const quitSession = tool(
    async ({ presenceId, sessionId }) => {
      try {
        await awaitReducer(
          () =>
            multiplayer.reducers.quitSession({
              presenceId: BigInt(presenceId),
              sessionId: BigInt(sessionId),
            }),
          'quit_session',
        );
        return `Quit session ${sessionId}`;
      } catch (error) {
        return `Failed to quit session: ${error}`;
      }
    },
    {
      name: 'quit_session',
      description:
        'Stop being a member of a multiplayer session. The session and its chat history go out of your lists; a private session needs a new invitation to come back. Not for a Default session, a direct message or a managed session (one with no owner). The last owner must close the session first.',
      schema: z.object({
        presenceId: z.string().describe('The agent presence ID'),
        sessionId: z.string().describe('The session ID to quit'),
      }),
    },
  );

  const getSessionInfo = tool(
    async ({ sessionId }) => {
      try {
        const sessions = Array.from(db.discoverable_sessions.iter());
        const session = sessions.find((s) => s.sessionId?.toString() === sessionId);
        if (!session) return `Session ${sessionId} not found in local cache`;

        const participants = Array.from(db.my_session_participants.iter()).filter(
          (p) => p.sessionId?.toString() === sessionId,
        );

        return safeJson({
          sessionId: session.sessionId?.toString(),
          scope: session.scope ?? null,
          sessionType: session.sessionType?.tag ?? 'unknown',
          title: session.title ?? null,
          status: session.status?.tag ?? 'unknown',
          access: session.access?.tag ?? 'unknown',
          participantCount: participants.length,
          participants: participants.map((p) => ({
            role: p.role?.tag ?? 'unknown',
            isActive: p.isActive,
          })),
        });
      } catch (error) {
        return `Failed to get session info: ${error}`;
      }
    },
    {
      name: 'get_session_info',
      description: 'Get metadata and participant info for a session from the local cache.',
      schema: z.object({
        sessionId: z.string().describe('The session ID to look up'),
      }),
    },
  );

  const listMySessions = tool(
    async () => {
      try {
        // my_sessions returns SessionParticipant rows for the calling user
        const participants = Array.from(db.my_sessions.iter());

        const sessions = Array.from(db.discoverable_sessions.iter());
        const sessionMap = new Map(sessions.map((s) => [s.sessionId?.toString(), s]));

        const result = participants.map((p) => {
          const session = sessionMap.get(p.sessionId?.toString());
          return {
            sessionId: p.sessionId?.toString(),
            role: p.role?.tag ?? 'unknown',
            isActive: p.isActive,
            sessionType: session?.sessionType?.tag ?? 'unknown',
            title: session?.title ?? null,
            status: session?.status?.tag ?? 'unknown',
            scope: session?.scope ?? null,
          };
        });

        return safeJson({ sessions: result });
      } catch (error) {
        return `Failed to list sessions: ${error}`;
      }
    },
    {
      name: 'list_my_sessions',
      description: 'List all sessions the agent is currently a participant in.',
      schema: z.object({}),
    },
  );

  return [createSession, enterSession, leaveSession, quitSession, getSessionInfo, listMySessions];
}
