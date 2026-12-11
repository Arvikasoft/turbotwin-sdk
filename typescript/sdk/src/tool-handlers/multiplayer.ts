/**
 * Framework-free multiplayer tool handlers — shared logic between the MCP
 * server's multiplayer tools and the agent SDK's multiplayer tools.
 *
 * Reads: `get_player_context` and `get_focused_twins`.
 *
 *   1. **No structural `MultiplayerConnectionLike`**. The shared
 *      handler takes the FOCUS ROWS as an iterable from the
 *      adapter: both consumers read the per-user
 *      `db.my_player_focuses` view. Same pattern for `presence_state`
 *      rows for symmetry.
 *
 *   2. **`askerHex` opt-in enrichment**. With an `askerHex` (the agent
 *      SDK passes the chat sender), `get_player_context` tags each
 *      player with `isAsker` and adds a `summary.asker` block (the
 *      freshest connected presence of the sender). Without it (the MCP
 *      server has no ambient sender), the output shape stays flat.
 *
 *   3. **Handler-side `includeInactive ?? false`**. zod's `.default()`
 *      fires only for `undefined`, not `null`, so the schema has no
 *      `.default()` and the handler resolves it.
 *
 * **Two tables read**: `presence_state` (public, both consumers)
 * and `player_focus` / `my_player_focuses` (adapter chooses).
 *
 * Writes (below): the 3 `agent_*` tools and the 6 `cmd_*` camera and
 * selection tools, thin wrappers over the reducer calls that await the
 * caller's `ReducerInvoker`.
 */
import { z } from 'zod';
import { serializeForTool } from '../types.js';

// Re-use the invoker types from memory.ts — do NOT redeclare.
export { type ReducerInvoker, directReducerInvoker } from './memory.js';
import { directReducerInvoker, type ReducerInvoker } from './memory.js';

// ─────────────────────────────────────────────────────────────────────────────
// Serializer
// ─────────────────────────────────────────────────────────────────────────────

function safeStringify(v: unknown): string {
  return JSON.stringify(serializeForTool(v));
}

function errStr(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

// ─────────────────────────────────────────────────────────────────────────────
// Row shapes — permissive, so either consumer's rows fit.
// ─────────────────────────────────────────────────────────────────────────────

/** `presence_state` row shape: the fields both consumers read. */
export interface PresenceStateRow {
  presenceId: { toString(): string } | bigint;
  userIdentity?: { toHexString(): string };
  displayName?: string;
  actorType?: { tag?: string };
  isConnected?: boolean;
  status?: { tag?: string };
  statusMessage?: string | null;
  projectId?: string;
  activeSessionId?: bigint | null;
  lastUpdate?: { microsSinceUnixEpoch?: bigint };
}

/** `player_focus` / `my_player_focuses` row shape (identical fields). */
export interface PlayerFocusRow {
  presenceId: { toString(): string } | bigint;
  projectId?: string;
  focusedTwinId?: string | null;
  focusedTwinDtmi?: string | null;
  currentTab?: string | null;
  currentRoute?: string | null;
  selectedTwinIdsJson?: string | null;
  viewedStreamsJson?: string | null;
  graphCenterX?: number | null;
  graphCenterY?: number | null;
  graphZoom?: number | null;
  lastUpdate?: { microsSinceUnixEpoch?: bigint };
}

// ─────────────────────────────────────────────────────────────────────────────
// Zod schemas + descriptions
// ─────────────────────────────────────────────────────────────────────────────

export const MULTIPLAYER_TOOL_SCHEMAS = {
  get_player_context: z.object({
    projectId: z
      .string()
      .optional()
      .nullable()
      .describe('The project ID to get player context for. Defaults to the configured project (adapter-supplied) or unfiltered.'),
    includeInactive: z.boolean().optional().nullable().describe('Include disconnected players (default false)'),
  }),
  get_focused_twins: z.object({
    projectId: z
      .string()
      .optional()
      .nullable()
      .describe('The project ID to get focused twins for. Defaults to the configured project (adapter-supplied) or unfiltered.'),
  }),
} as const;

export const MULTIPLAYER_TOOL_DESCRIPTIONS = {
  get_player_context:
    'Get information about what players are currently viewing in the application. This includes their current tab, focused twin, selected items, and viewing position. Use this to understand user context and provide more relevant responses. ' +
    'It does not list what their 3D camera sees: for "what am I looking at" use whats_in_my_view.',
  // Says "selected", not "currently viewing": that wording drew "what am I
  // looking at" away from whats_in_my_view.
  get_focused_twins:
    'Get the twins players have FOCUSED (selected) in the app, grouped by twin. This is their selection, NOT what their 3D camera sees: for "what am I looking at" use whats_in_my_view. Use this to understand which assets users are interested in.',
} as const;

export type MultiplayerToolName = keyof typeof MULTIPLAYER_TOOL_DESCRIPTIONS;

export type GetPlayerContextArgs = z.infer<typeof MULTIPLAYER_TOOL_SCHEMAS.get_player_context>;
export type GetFocusedTwinsArgs = z.infer<typeof MULTIPLAYER_TOOL_SCHEMAS.get_focused_twins>;

// ─────────────────────────────────────────────────────────────────────────────
// Handler inputs
// ─────────────────────────────────────────────────────────────────────────────

/** Inputs for `handleGetPlayerContext`. Adapter passes the two row
 *  iterables (choosing between `player_focus` and `my_player_focuses`)
 *  plus an optional `askerHex` for the SDK's ambient-chat-sender
 *  enrichment. */
export interface GetPlayerContextInputs {
  presenceRows: Iterable<PresenceStateRow>;
  focusRows: Iterable<PlayerFocusRow>;
  args: GetPlayerContextArgs;
  /** Ambient chat-sender identity, lowercased hex without `0x` prefix.
   *  When present (agent-SDK path), players are tagged with `isAsker`
   *  and a `summary.asker` block is emitted. When absent (MCP path),
   *  the output shape stays flat. Optional. */
  askerHex?: string;
  /** Fallback for `args.projectId` when the caller didn't supply one.
   *  MCP passes `ctx.orgInfo?.projectName`; SDK passes `null` /
   *  `undefined` (its view is already RLS-scoped). Optional. */
  projectIdFallback?: string;
}

export interface GetFocusedTwinsInputs {
  presenceRows: Iterable<PresenceStateRow>;
  focusRows: Iterable<PlayerFocusRow>;
  args: GetFocusedTwinsArgs;
  projectIdFallback?: string;
}

// ─────────────────────────────────────────────────────────────────────────────
// Handlers
// ─────────────────────────────────────────────────────────────────────────────

interface PlayerRecord {
  displayName: string | undefined;
  actorType: string;
  isAsker?: boolean;
  isConnected: boolean;
  status: string;
  statusMessage: string | null;
  currentTab: string | null;
  currentRoute: string | null;
  focusedTwinId: string | null;
  focusedTwinDtmi: string | null;
  selectedTwinIds: string[];
  viewedStreams: string[];
  graphView: { centerX: number; centerY: number; zoom: number | null } | null;
}

export function handleGetPlayerContext(inputs: GetPlayerContextInputs): string {
  try {
    const projectId = inputs.args.projectId ?? inputs.projectIdFallback ?? undefined;
    const includeInactive = inputs.args.includeInactive ?? false;
    const askerHex = inputs.askerHex;

    const presences = Array.from(inputs.presenceRows)
      .filter((p) => !projectId || p.projectId === projectId)
      .filter((p) => includeInactive || p.isConnected);

    const focuses = Array.from(inputs.focusRows).filter((f) => !projectId || f.projectId === projectId);

    const focusMap = new Map(focuses.map((f) => [f.presenceId.toString(), f]));

    const isAsker = (p: PresenceStateRow): boolean => {
      if (!askerHex) return false;
      const hex = p.userIdentity?.toHexString?.().replace(/^0x/, '').toLowerCase();
      return !!hex && hex === askerHex;
    };

    const players: PlayerRecord[] = presences.map((p) => {
      const focus = focusMap.get(p.presenceId.toString());
      let selectedTwinIds: string[] = [];
      if (focus?.selectedTwinIdsJson) {
        try {
          selectedTwinIds = JSON.parse(focus.selectedTwinIdsJson);
        } catch {
          /* ignore */
        }
      }
      let viewedStreams: string[] = [];
      if (focus?.viewedStreamsJson) {
        try {
          viewedStreams = JSON.parse(focus.viewedStreamsJson);
        } catch {
          /* ignore */
        }
      }
      const rec: PlayerRecord = {
        displayName: p.displayName,
        actorType: p.actorType?.tag ?? 'unknown',
        isConnected: !!p.isConnected,
        status: p.status?.tag ?? 'unknown',
        statusMessage: p.statusMessage ?? null,
        currentTab: focus?.currentTab ?? null,
        currentRoute: focus?.currentRoute ?? null,
        focusedTwinId: focus?.focusedTwinId ?? null,
        focusedTwinDtmi: focus?.focusedTwinDtmi ?? null,
        selectedTwinIds,
        viewedStreams,
        graphView:
          focus?.graphCenterX != null
            ? {
                centerX: focus.graphCenterX,
                centerY: focus.graphCenterY ?? 0,
                zoom: focus.graphZoom ?? null,
              }
            : null,
      };
      if (askerHex) {
        rec.isAsker = isAsker(p);
      }
      return rec;
    });

    const onlineCount = players.filter((p) => p.isConnected).length;
    const tabCounts = players.reduce(
      (acc, p) => {
        if (p.currentTab) acc[p.currentTab] = (acc[p.currentTab] || 0) + 1;
        return acc;
      },
      {} as Record<string, number>,
    );
    const focusedTwins = players.filter((p) => p.focusedTwinId).map((p) => ({ player: p.displayName, twinId: p.focusedTwinId }));

    // Asker enrichment (agent-SDK path only). One human may have SEVERAL
    // presences (webclient tab, MCP, stale rows). The asker's CURRENT place
    // is the presence with the freshest focus update.
    let askerSummary: {
      displayName: string | undefined;
      currentRoute: string | null;
      currentTab: string | null;
      focusedTwinId: string | null;
    } | null = null;
    if (askerHex) {
      const askerPresences = presences.filter(isAsker);
      const freshest = askerPresences
        .map((p) => ({ p, f: focusMap.get(p.presenceId.toString()) }))
        .filter((x): x is { p: PresenceStateRow; f: PlayerFocusRow } => !!x.f)
        .sort(
          (a, b) => Number(b.f.lastUpdate?.microsSinceUnixEpoch ?? 0n) - Number(a.f.lastUpdate?.microsSinceUnixEpoch ?? 0n),
        )[0];
      const asker = freshest
        ? (players.find((p) => p.displayName === freshest.p.displayName && p.isAsker) ?? null)
        : (players.find((p) => p.isAsker) ?? null);
      const askerFocus = freshest?.f ?? null;
      askerSummary = asker
        ? {
            displayName: asker.displayName,
            currentRoute: askerFocus?.currentRoute ?? asker.currentRoute,
            currentTab: askerFocus?.currentTab ?? asker.currentTab,
            focusedTwinId: askerFocus?.focusedTwinId ?? asker.focusedTwinId,
          }
        : null;
    }

    const summary: Record<string, unknown> = {
      onlineCount,
      tabDistribution: tabCounts,
      focusedTwins,
    };
    if (askerHex) {
      // Chat-context-aware summary. THE PERSON YOU ARE TALKING TO — use
      // THIS for "where am I", route/project questions, and building
      // navigation paths. Only surfaced when the adapter supplies askerHex.
      summary.asker = askerSummary;
    }

    return safeStringify({ summary, players });
  } catch (err) {
    return `Failed to get player context: ${errStr(err)}`;
  }
}

export function handleGetFocusedTwins(inputs: GetFocusedTwinsInputs): string {
  try {
    const projectId = inputs.args.projectId ?? inputs.projectIdFallback ?? undefined;

    const focuses = Array.from(inputs.focusRows).filter((f) => (!projectId || f.projectId === projectId) && f.focusedTwinId);

    const presences = Array.from(inputs.presenceRows).filter((p) => (!projectId || p.projectId === projectId) && p.isConnected);

    const presenceMap = new Map(presences.map((p) => [p.presenceId.toString(), p]));

    const focusedTwins = focuses
      .map((f) => {
        const presence = presenceMap.get(f.presenceId.toString());
        if (!presence) return null;
        return {
          twinId: f.focusedTwinId,
          twinDtmi: f.focusedTwinDtmi ?? null,
          viewedBy: presence.displayName,
          actorType: presence.actorType?.tag ?? 'unknown',
          tab: f.currentTab,
        };
      })
      .filter((x): x is NonNullable<typeof x> => x !== null);

    const grouped = focusedTwins.reduce(
      (acc, item) => {
        const key = item.twinId ?? '';
        if (!acc[key]) {
          acc[key] = { twinId: item.twinId, twinDtmi: item.twinDtmi, viewers: [] };
        }
        acc[key].viewers.push({
          name: item.viewedBy,
          actorType: item.actorType,
          tab: item.tab,
        });
        return acc;
      },
      {} as Record<
        string,
        {
          twinId: string | null | undefined;
          twinDtmi: string | null;
          viewers: Array<{ name: string | undefined; actorType: string; tab: string | null | undefined }>;
        }
      >,
    );

    return safeStringify({
      focusedTwins: Object.values(grouped),
      totalViewers: presences.length,
    });
  } catch (err) {
    return `Failed to get focused twins: ${errStr(err)}`;
  }
}

// ═════════════════════════════════════════════════════════════════════════════
// WRITE HANDLERS
// ═════════════════════════════════════════════════════════════════════════════
//
// Nine write tools split into two families with fundamentally different
// identity models — the shared handlers keep both families as thin wrappers
// over the reducer calls; adapter-side code owns identity resolution and
// schema shape:
//
//   agent_* family (3 tools, byte-identical schemas):
//     highlight_element, create_insight, navigate_to_twin
//   Take `conn, presenceId, args, invoker?`. Reducer calls `.agent_*(...)`
//   with `presenceId + tool-specific + optional sessionId`.
//   Schemas + descriptions ARE shared. The MCP server's ctx.presenceId and
//   the agent SDK's getAgentPresenceId() are resolved adapter-side and
//   passed in.
//
//   cmd_* family (6 tools, DIVERGENT schemas):
//     look_at_twin, orbit_twin, fly_and_look_at, follow_twin,
//     select_twins, stop_camera
//   Take `conn, {sessionId, targetPresenceId?, ...normalized}, invoker?`.
//   Reducer calls `.cmd_*(...)`. Schemas STAY adapter-side because:
//     - MCP uses `durationMs`, SDK uses `durationSecs * 1000`
//     - MCP surfaces optional `message` + `sessionId`; SDK omits both
//     - MCP's `fly_and_look_at` accepts Twin|Location union; SDK collapses
//       to twin-id strings
//   Each adapter defines its own schema and normalizes to the shared
//   handler's arg shape. Session/target resolvers ALSO stay adapter-side —
//   they use different identity models (MCP `mp.identity`, SDK
//   ambient AsyncLocalStorage `senderIdentity` + `my_session_participants`
//   membership check).
//
// **Awaited writes**: every handler awaits the invoker, so a reducer
// rejection reaches the model as a failure, never as an unhandledRejection
// next to a reported success. The agent SDK adapter can pass `awaitReducer`
// for a bounded wait.

// ─────────────────────────────────────────────────────────────────────────────
// Structural reducer surface — the 9 write tools' reducer methods.
// Kept permissive, so either consumer's generated reducers fit.
// ─────────────────────────────────────────────────────────────────────────────

/** Shape of `CommandTarget` used by `cmd_fly_and_look_at`. Both variants
 *  are supported — the agent SDK adapter always wraps into `{ tag: 'Twin', value }`;
 *  the MCP server passes either variant based on its discriminated-union
 *  schema. */
export type CommandTarget =
  | { tag: 'Twin'; value: string }
  | { tag: 'Location'; value: { latitude: number; longitude: number; altitude?: number } };

/** A tool-schema target (altitude may arrive as null) → the reducer's
 *  `CommandTarget` (absent altitude is `undefined`). */
export function toCommandTarget(
  t:
    | { tag: 'Twin'; value: string }
    | { tag: 'Location'; value: { latitude: number; longitude: number; altitude?: number | null } },
): CommandTarget {
  if (t.tag === 'Twin') return { tag: 'Twin', value: t.value };
  const { latitude, longitude, altitude } = t.value;
  return { tag: 'Location', value: { latitude, longitude, altitude: altitude ?? undefined } };
}

/** Enum tag for `agentHighlightElement.elementType`. */
export type MultiplayerElementType =
  | 'Twin'
  | 'Relationship'
  | 'TelemetryStream'
  | 'Annotation'
  | 'GraphNode'
  | 'GraphEdge'
  | 'Viewport3DObject';

/** Structural interface exposing the 9 multiplayer-write reducers used
 *  here, so the shared handler compiles cleanly without leaking `any`
 *  from every call site. */
export interface MultiplayerReducerConnectionLike {
  reducers: {
    agentHighlightElement(args: {
      presenceId: bigint;
      elementId: string;
      elementType: { tag: MultiplayerElementType };
      message: string;
      priority: number;
      durationMs: number;
      sessionId?: bigint;
    }): Promise<void>;
    agentCreateInsight(args: { presenceId: bigint; twinId: string; insight: string; sessionId?: bigint }): Promise<void>;
    agentNavigateToTwin(args: { presenceId: bigint; twinId: string; message?: string; sessionId?: bigint }): Promise<void>;
    cmdLookAtTwin(args: {
      sessionId: bigint;
      targetPresenceId?: bigint;
      twinId: string;
      message?: string;
      durationMs?: number;
    }): Promise<void>;
    cmdOrbitTwin(args: {
      sessionId: bigint;
      targetPresenceId?: bigint;
      twinId: string;
      distance?: number;
      pitch?: number;
      rotateSpeed?: number;
      durationMs?: number;
      message?: string;
    }): Promise<void>;
    cmdFlyAndLookAt(args: {
      sessionId: bigint;
      targetPresenceId?: bigint;
      flyTarget: CommandTarget;
      lookAtTarget: CommandTarget;
      durationMs?: number;
      lookAtBlendStart?: number;
      message?: string;
    }): Promise<void>;
    cmdFollowTwin(args: {
      sessionId: bigint;
      targetPresenceId?: bigint;
      twinId: string;
      distance?: number;
      pitch?: number;
      message?: string;
    }): Promise<void>;
    cmdSelectTwins(args: { sessionId: bigint; targetPresenceId?: bigint; twinIds: string[]; message?: string }): Promise<void>;
    cmdStopCamera(args: { sessionId: bigint; targetPresenceId?: bigint }): Promise<void>;
  };
}

// ─────────────────────────────────────────────────────────────────────────────
// Shared schemas + descriptions for the 3 agent_* writes. cmd_* schemas
// are NOT shared here —
// they diverge in shape/units between consumers.
// ─────────────────────────────────────────────────────────────────────────────

export const MULTIPLAYER_AGENT_WRITE_SCHEMAS = {
  highlight_element: z.object({
    elementId: z.string().describe('The ID of the element to highlight (e.g., twin ID)'),
    elementType: z
      .enum(['Twin', 'Relationship', 'TelemetryStream', 'Annotation', 'GraphNode', 'GraphEdge', 'Viewport3DObject'])
      .describe('Type of element'),
    message: z.string().optional().nullable().describe('Optional message to show with the highlight'),
    durationSecs: z.number().optional().nullable().describe('How long to show the highlight (seconds, default 10)'),
    sessionId: z.string().optional().nullable().describe('Session ID to scope the highlight to. Defaults to the active session.'),
  }),
  create_insight: z.object({
    twinId: z.string().describe('The twin ID to attach the insight to'),
    content: z.string().describe('The insight content/message'),
    insightType: z.enum(['Anomaly', 'Warning', 'Info', 'Recommendation']).describe('Type of insight'),
    sessionId: z.string().optional().nullable().describe('Session ID to scope the insight to. Defaults to the active session.'),
  }),
  navigate_to_twin: z.object({
    twinId: z.string().describe('The twin ID to navigate to'),
    message: z.string().optional().nullable().describe('Optional message explaining why to view this twin'),
    sessionId: z
      .string()
      .optional()
      .nullable()
      .describe('Session ID to scope the navigation to. Defaults to the active session.'),
  }),
} as const;

export const MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS = {
  highlight_element:
    'Highlight an element (twin, relationship, etc.) in the UI to draw user attention to it. Use this when pointing out something important.',
  create_insight:
    'Create a persistent insight annotation on a twin. Use this to leave notes about anomalies, recommendations, or other observations for users to see.',
  navigate_to_twin:
    'Guide users to view a specific twin by sending a navigation suggestion. Use this when you want to direct user attention to a particular asset.',
} as const;

export type HighlightElementArgs = z.infer<typeof MULTIPLAYER_AGENT_WRITE_SCHEMAS.highlight_element>;
export type CreateInsightArgs = z.infer<typeof MULTIPLAYER_AGENT_WRITE_SCHEMAS.create_insight>;
export type NavigateToTwinArgs = z.infer<typeof MULTIPLAYER_AGENT_WRITE_SCHEMAS.navigate_to_twin>;

// ─────────────────────────────────────────────────────────────────────────────
// agent_* write handlers
// ─────────────────────────────────────────────────────────────────────────────

/** highlight_element. The handler awaits `invoker(...)`, which awaits the
 *  reducer promise. The agent SDK passes `awaitReducer` for its bounded wait;
 *  the MCP server passes nothing and gets `directReducerInvoker`. */
export async function handleHighlightElement(
  conn: MultiplayerReducerConnectionLike,
  presenceId: bigint,
  args: HighlightElementArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  const { elementId, elementType, message, durationSecs, sessionId } = args;
  const dur = durationSecs ?? 10;
  try {
    const reducerArgs = {
      presenceId,
      elementId,
      elementType: { tag: elementType as MultiplayerElementType },
      message: message ?? '',
      priority: 0,
      durationMs: dur * 1000,
      ...(sessionId != null ? { sessionId: BigInt(sessionId) } : {}),
    };
    await invoker(() => conn.reducers.agentHighlightElement(reducerArgs), 'highlight_element');
    return `Highlighted ${elementType} "${elementId}" for ${dur} seconds${message ? ` with message: "${message}"` : ''}`;
  } catch (err) {
    return `Failed to highlight element: ${errStr(err)}`;
  }
}

export async function handleCreateInsight(
  conn: MultiplayerReducerConnectionLike,
  presenceId: bigint,
  args: CreateInsightArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  const { twinId, content, insightType, sessionId } = args;
  try {
    const reducerArgs = {
      presenceId,
      twinId,
      insight: content,
      ...(sessionId != null ? { sessionId: BigInt(sessionId) } : {}),
    };
    await invoker(() => conn.reducers.agentCreateInsight(reducerArgs), 'create_insight');
    return `Created ${insightType} insight on twin "${twinId}": ${content}`;
  } catch (err) {
    return `Failed to create insight: ${errStr(err)}`;
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// create_annotation — written AS THE ASKING USER.
//
// Not an agent_* write: a Turbot-authored annotation can never be edited,
// resolved or deleted by a human (every mp annotation mutator requires the
// author's presence, and an agent presence row is never removed). So the
// adapter sends this with the asker's relayed JWT over HTTP `/call` and the
// asker's own presence; the note is theirs. HTTP `/call` takes SATS-JSON
// positional args, hence `createAnnotationArgs`.
// ─────────────────────────────────────────────────────────────────────────────

export const ANNOTATION_TOOL_SCHEMAS = {
  create_annotation: z.object({
    twinId: z.string().describe('The exact twin id from search_twins or the selected twin, not a display name'),
    content: z.string().min(1).describe('The note text'),
    // AgentInsight deliberately absent: this note is the user's, not Turbot's.
    annotationType: z
      .enum(['Comment', 'Question', 'Issue', 'Suggestion'])
      .optional()
      .nullable()
      .describe('Kind of note (default Comment)'),
  }),
} as const;

export const ANNOTATION_TOOL_DESCRIPTIONS = {
  create_annotation:
    "Leave a note on a twin, saved as the ASKING USER's own annotation: they can edit, resolve or delete it in the Annotations panel. Use for 'annotate / add a note / flag / comment on <twin>'. Get the twin id from search_twins or the user's selected twin. Twins only, never a coordinate. It shows in the Annotations panel, not as a 3D marker.",
} as const;

export type CreateAnnotationArgs = z.infer<typeof ANNOTATION_TOOL_SCHEMAS.create_annotation>;

/**
 * SATS-JSON positional args for mp `create_annotation` (order pinned against
 * the generated reducer by annotation-args.node-test.ts). Enum variants go over
 * HTTP `/call` in camelCase (`twin`, `comment`, `public`): the server matches
 * them exactly, and PascalCase is refused with 400 "unknown variant `Twin`"
 * (checked against a live module). `sessionId` omitted
 * = `none`: the server picks the presence's active Default session, usually
 * the org lobby (every org member reads it). Pass the session the request came
 * from so the note is seen by no one beyond that conversation.
 */
export function createAnnotationArgs(presenceId: bigint, a: CreateAnnotationArgs, sessionId?: bigint): unknown[] {
  const u64 = (v: bigint, what: string) => {
    const n = Number(v);
    if (!Number.isSafeInteger(n)) throw new Error(`${what} ${v} is not a safe integer`);
    return n;
  };
  const none = { none: [] };
  const variant = (name: string) => ({ [name[0].toLowerCase() + name.slice(1)]: [] });
  return [
    u64(presenceId, 'presence id'), // presenceId
    sessionId != null ? { some: u64(sessionId, 'session id') } : none, // sessionId
    variant('Twin'), // anchorType
    { some: a.twinId }, // anchorElementId
    none, // worldX
    none, // worldY
    none, // worldZ
    a.content,
    variant(a.annotationType ?? 'Comment'),
    variant('Public'),
    none, // visibleToIdentitiesJson
  ];
}

export async function handleCreateAnnotation(
  call: (reducer: string, jsonArgs: unknown[]) => Promise<void>,
  presenceId: bigint,
  args: CreateAnnotationArgs,
  sessionId?: bigint,
): Promise<string> {
  try {
    await call('create_annotation', createAnnotationArgs(presenceId, args, sessionId));
    return `Annotated "${args.twinId}" as you (${args.annotationType ?? 'Comment'}): it is yours to edit, resolve or delete in the Annotations panel. It shows there only, not as a 3D marker.`;
  } catch (err) {
    return `Failed to create annotation: ${errStr(err)}`;
  }
}

export async function handleNavigateToTwin(
  conn: MultiplayerReducerConnectionLike,
  presenceId: bigint,
  args: NavigateToTwinArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  const { twinId, message, sessionId } = args;
  try {
    const reducerArgs = {
      presenceId,
      twinId,
      message: message ?? undefined,
      ...(sessionId != null ? { sessionId: BigInt(sessionId) } : {}),
    };
    await invoker(() => conn.reducers.agentNavigateToTwin(reducerArgs), 'navigate_to_twin');
    return `Navigation guidance sent to view twin "${twinId}"${message ? ` with message: "${message}"` : ''}`;
  } catch (err) {
    return `Failed to navigate to twin: ${errStr(err)}`;
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// cmd_* write handlers — schemas stay adapter-side; these take pre-normalized
// args (sessionId + optional targetPresenceId + reducer-specific fields).
// ─────────────────────────────────────────────────────────────────────────────

/** Common shape for all 6 cmd_* handlers' resolved-args. */
export interface CmdTarget {
  sessionId: bigint;
  targetPresenceId?: bigint;
}

export async function handleCmdLookAtTwin(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  args: { twinId: string; message?: string; durationMs?: number },
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdLookAtTwin({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
          twinId: args.twinId,
          message: args.message,
          durationMs: args.durationMs,
        }),
      'cmd_look_at_twin',
    );
    return `Camera rotating to face twin "${args.twinId}"`;
  } catch (err) {
    return `Failed to look at twin: ${errStr(err)}`;
  }
}

export async function handleCmdOrbitTwin(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  args: {
    twinId: string;
    distance?: number;
    pitch?: number;
    rotateSpeed?: number;
    durationMs?: number;
    message?: string;
  },
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdOrbitTwin({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
          twinId: args.twinId,
          distance: args.distance,
          pitch: args.pitch,
          rotateSpeed: args.rotateSpeed,
          durationMs: args.durationMs,
          message: args.message,
        }),
      'cmd_orbit_twin',
    );
    return `Camera orbiting twin "${args.twinId}"${args.durationMs ? ` for ${args.durationMs / 1000}s` : ''}`;
  } catch (err) {
    return `Failed to orbit twin: ${errStr(err)}`;
  }
}

export async function handleCmdFlyAndLookAt(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  args: {
    flyTarget: CommandTarget;
    lookAtTarget: CommandTarget;
    durationMs?: number;
    lookAtBlendStart?: number;
    message?: string;
  },
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdFlyAndLookAt({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
          flyTarget: args.flyTarget,
          lookAtTarget: args.lookAtTarget,
          durationMs: args.durationMs,
          lookAtBlendStart: args.lookAtBlendStart,
          message: args.message,
        }),
      'cmd_fly_and_look_at',
    );
    const flyDesc = args.flyTarget.tag === 'Twin' ? `twin "${args.flyTarget.value}"` : 'geo location';
    const lookDesc = args.lookAtTarget.tag === 'Twin' ? `twin "${args.lookAtTarget.value}"` : 'geo location';
    return `Flying to ${flyDesc} while looking at ${lookDesc}`;
  } catch (err) {
    return `Failed to fly and look at: ${errStr(err)}`;
  }
}

export async function handleCmdFollowTwin(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  args: {
    twinId: string;
    distance?: number;
    pitch?: number;
    message?: string;
  },
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdFollowTwin({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
          twinId: args.twinId,
          distance: args.distance,
          pitch: args.pitch,
          message: args.message,
        }),
      'cmd_follow_twin',
    );
    return `Camera following twin "${args.twinId}"`;
  } catch (err) {
    return `Failed to follow twin: ${errStr(err)}`;
  }
}

export async function handleCmdSelectTwins(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  args: { twinIds: string[]; message?: string },
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdSelectTwins({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
          twinIds: args.twinIds,
          message: args.message,
        }),
      'cmd_select_twins',
    );
    return `Selected ${args.twinIds.length} twin(s): ${args.twinIds.join(', ')}`;
  } catch (err) {
    return `Failed to select twins: ${errStr(err)}`;
  }
}

export async function handleCmdStopCamera(
  conn: MultiplayerReducerConnectionLike,
  target: CmdTarget,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.cmdStopCamera({
          sessionId: target.sessionId,
          targetPresenceId: target.targetPresenceId,
        }),
      'cmd_stop_camera',
    );
    return 'Camera stopped — returned to free-look mode';
  } catch (err) {
    return `Failed to stop camera: ${errStr(err)}`;
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Presence lifecycle (register → find own row → heartbeat → leave)
//
// mcp-server and the agent-SDK each drive an agent presence, and each had its
// own copy of these four steps. The copies had already drifted (awaited vs
// fire-and-forget reducer calls, `.unref()`ed vs not), so the mechanics live
// here and each consumer keeps only its own control flow on top: mcp-server
// its permanent user-mode watcher, the agent-SDK its await-with-timeout join.
// ─────────────────────────────────────────────────────────────────────────────

/** Minimal connection shape the presence lifecycle needs. */
export interface PresenceLifecycleConnectionLike {
  identity?: { toHexString(): string };
  db: { presence_state: { iter(): Iterable<PresenceStateRow> } };
  reducers: {
    registerPresence(args: {
      displayName: string;
      avatarColor: string;
      clientType: { tag: string };
      clientVersion: string;
      actorType: { tag: string };
      agentType: string;
      associatedTwinId: string | undefined;
    }): unknown;
    heartbeat(args: { presenceId: bigint }): unknown;
    leaveSession(args: { presenceId: bigint }): unknown;
  };
}

/** Who to appear as in the online-players list. */
export interface AgentPresenceIdentity {
  displayName: string;
  avatarColor: string;
  /** Agent type identifier (e.g. "turbot", "claude-code"). */
  agentType: string;
  clientVersion?: string;
}

/**
 * Our own live presence row's id, or null when it hasn't landed yet.
 * Matches on identity hex + `isConnected` — a disconnected row is stale.
 */
export function findOwnPresenceId(conn: PresenceLifecycleConnectionLike): bigint | null {
  const myHex = conn.identity?.toHexString?.();
  for (const p of conn.db.presence_state.iter()) {
    if (p.isConnected && p.userIdentity?.toHexString?.() === myHex) {
      return p.presenceId as bigint;
    }
  }
  return null;
}

/** Register an `ActorType::Agent` presence for this process. */
export async function registerAgentPresence(
  conn: PresenceLifecycleConnectionLike,
  identity: AgentPresenceIdentity,
): Promise<void> {
  await conn.reducers.registerPresence({
    displayName: identity.displayName,
    avatarColor: identity.avatarColor,
    clientType: { tag: 'AgentProcess' },
    clientVersion: identity.clientVersion ?? '1.0.0',
    actorType: { tag: 'Agent' },
    agentType: identity.agentType,
    // `undefined`, not `null`: an SDK Option<String> is typed `string | undefined`.
    associatedTwinId: undefined,
  });
}

/**
 * Heartbeat our presence until the returned stop function is called.
 *
 * `getPresenceId` is read per tick so a consumer whose id arrives (or changes)
 * later doesn't need to restart the timer.
 *
 * The server refuses a beat from a connection it holds no client row for (the
 * stale sweep took it after a stall), and never revives the presence from one.
 * Pass `reregister` to register the connection again on that refusal; without
 * it every later beat is refused and the presence stays offline.
 */
export function startPresenceHeartbeat(
  conn: PresenceLifecycleConnectionLike,
  getPresenceId: () => bigint | null,
  opts?: {
    intervalMs?: number;
    /** Don't hold the process open on this timer (mcp-server runs in a CLI). */
    unref?: boolean;
    onError?: (err: unknown) => void;
    /** Register this connection again (e.g. `registerAgentPresence` with the same identity). */
    reregister?: () => Promise<unknown>;
  },
): () => void {
  let reregistering = false;
  let stopped = false;
  const timer = setInterval(() => {
    void (async () => {
      const presenceId = getPresenceId();
      if (presenceId === null) return;
      try {
        await conn.reducers.heartbeat({ presenceId });
      } catch (err) {
        opts?.onError?.(err);
        const notRegistered = (err instanceof Error ? err.message : String(err)).includes('not registered');
        // A beat still in flight when stop() ran must not register the socket again.
        if (!notRegistered || !opts?.reregister || reregistering || stopped) return;
        reregistering = true;
        try {
          await opts.reregister();
        } catch (regErr) {
          opts.onError?.(regErr);
        } finally {
          reregistering = false;
        }
      }
    })();
  }, opts?.intervalMs ?? 15_000);
  if (opts?.unref) (timer as { unref?: () => void }).unref?.();
  return () => {
    stopped = true;
    clearInterval(timer);
  };
}

/** Drop our presence row. */
export async function leaveAgentPresence(conn: PresenceLifecycleConnectionLike, presenceId: bigint): Promise<void> {
  await conn.reducers.leaveSession({ presenceId });
}
