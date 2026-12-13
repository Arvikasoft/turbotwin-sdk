/**
 * Multiplayer Tools - Tools for multiplayer awareness
 *
 * Ported from turbotwin-agent-sdk to MCP McpToolDef format.
 * SpacetimeDB SDK v2.0.1 uses snake_case table accessor names.
 */

import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, safeJson } from './types.js';
import {
  MULTIPLAYER_TOOL_SCHEMAS,
  MULTIPLAYER_TOOL_DESCRIPTIONS,
  MULTIPLAYER_AGENT_WRITE_SCHEMAS,
  MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS,
  handleGetPlayerContext,
  handleGetFocusedTwins,
  handleHighlightElement,
  handleCreateInsight,
  handleNavigateToTwin,
  handleCmdLookAtTwin,
  handleCmdOrbitTwin,
  handleCmdFlyAndLookAt,
  handleCmdFollowTwin,
  handleCmdSelectTwins,
  handleCmdStopCamera,
  type GetPlayerContextArgs,
  type GetFocusedTwinsArgs,
  type HighlightElementArgs,
  type CreateInsightArgs,
  type NavigateToTwinArgs,
  type MultiplayerReducerConnectionLike,
  toCommandTarget,
  readSnapshot,
} from '@turbotwin/sdk';

type CmdScope = { sessionId: bigint; targetPresenceId?: bigint };

/** The views the presence tools read from the cache (plain tables are read one-off). */
const FOCUS_NEEDS = { multiplayer: ['my_player_focuses'] };

/** Every presence row of the org, read one-off: `presence_state` is a plain table, and the cache keeps
 *  only the user's own row. No optional chaining: a missing table must throw, not read as "nobody". */
async function readPresenceRows(mp: unknown): Promise<any[]> {
  const snap = await readSnapshot(mp, { presence_state: null });
  return Array.from((snap.db.presence_state as any).iter());
}

/**
 * The user's own presence rows: from the cache (the standing subscription keeps that row), else one
 * one-off read, for a cache that does not hold it (yet).
 */
export async function ownPresenceRows(mp: any): Promise<any[]> {
  const myHex = mp.identity?.toHexString?.();
  const mine = (rows: Iterable<any>) => Array.from(rows).filter((p) => p.userIdentity?.toHexString?.() === myHex);
  const cached = mine(mp.db.presence_state?.iter?.() ?? []);
  if (cached.length > 0) return cached;
  const snap = await readSnapshot(mp, { presence_state: 'user_identity = :sender' });
  return mine((snap.db.presence_state as any)?.iter?.() ?? []);
}

// Resolve the (sessionId, targetPresenceId) pair shared by all 8 cinematic
// camera tools. sessionId comes from `args.sessionId` if provided, otherwise
// from the caller's own presence row (active_session_id). cmd_* reducers
// require a real session_id and additionally enforce that the caller is a
// SessionParticipant — this means the same code path works for Claude Code
// running with a human user identity (UE/web client owns the presence row,
// MCP server inherits via shared identity) and for a Docker agent invited
// to a specific session.
async function resolveCmdScope(ctx: ToolContext, args: Record<string, unknown>): Promise<CmdScope | string> {
  const mp = ctx.connections.multiplayer;
  if (!mp) return 'Multiplayer connection not available';

  let sessionId: bigint | null = null;
  if (args.sessionId != null) {
    sessionId = BigInt(args.sessionId as string);
  } else {
    const myPresence = (await ownPresenceRows(mp)).find((p) => p.isConnected);
    sessionId = (myPresence?.activeSessionId as bigint | undefined) ?? null;
  }

  if (sessionId == null) {
    return 'No active session found — pass `sessionId` explicitly, or ensure a webclient/UE client is in a session and the MCP server shares its identity';
  }

  return {
    sessionId,
    targetPresenceId: args.targetPresenceId != null ? BigInt(args.targetPresenceId as string) : undefined,
  };
}

export function createMultiplayerTools(ctx: ToolContext): McpToolDef[] {
  function getMpDb(): any {
    const mp = ctx.connections.multiplayer;
    if (!mp) return null;
    return mp.db as any;
  }

  return [
    {
      // Reads use the shared handler. `player_focus` is private;
      // both MCP and agent-SDK read the per-user `my_player_focuses`
      // view. No optional chaining: a missing table must throw, not
      // masquerade as "nobody is focused".
      name: 'get_player_context',
      description: MULTIPLAYER_TOOL_DESCRIPTIONS.get_player_context,
      inputSchema: MULTIPLAYER_TOOL_SCHEMAS.get_player_context,
      needs: FOCUS_NEEDS,
      handler: async (args) => {
        const db = getMpDb();
        if (!db) return textResult('Multiplayer connection not available');
        return textResult(
          handleGetPlayerContext({
            presenceRows: await readPresenceRows(ctx.connections.multiplayer),
            focusRows: Array.from(db.my_player_focuses.iter()),
            args: args as GetPlayerContextArgs,
            // MCP has no ambient chat-sender concept; leave askerHex
            // undefined so the shared handler emits the flat summary
            // shape MCP had pre-slice.
            projectIdFallback: ctx.orgInfo?.projectName,
          }),
        );
      },
    },

    {
      name: 'get_focused_twins',
      description: MULTIPLAYER_TOOL_DESCRIPTIONS.get_focused_twins,
      inputSchema: MULTIPLAYER_TOOL_SCHEMAS.get_focused_twins,
      needs: FOCUS_NEEDS,
      handler: async (args) => {
        const db = getMpDb();
        if (!db) return textResult('Multiplayer connection not available');
        return textResult(
          handleGetFocusedTwins({
            presenceRows: await readPresenceRows(ctx.connections.multiplayer),
            focusRows: Array.from(db.my_player_focuses.iter()),
            args: args as GetFocusedTwinsArgs,
            projectIdFallback: ctx.orgInfo?.projectName,
          }),
        );
      },
    },

    {
      name: 'list_online_players',
      description: 'List all currently connected players with their actor type and status. Use this for a quick overview of who is online.',
      inputSchema: z.object({
        projectId: z.string().optional().nullable().describe('The project ID. Defaults to the configured project.'),
      }),
      handler: async (args) => {
        const db = getMpDb();
        if (!db) return textResult('Multiplayer connection not available');

        try {
          const projectId = (args.projectId as string | undefined) ?? ctx.orgInfo?.projectName;

          const presences = (await readPresenceRows(ctx.connections.multiplayer)).filter(
            (p: any) => (!projectId || p.projectId === projectId) && p.isConnected,
          );

          const players = presences.map((p: any) => ({
            displayName: p.displayName,
            actorType: p.actorType?.tag ?? 'unknown',
            status: p.status?.tag ?? 'unknown',
            statusMessage: p.statusMessage ?? null,
          }));

          return textResult(
            safeJson({
              onlineCount: players.length,
              players,
            }),
          );
        } catch (error) {
          return textResult(`Failed to list online players: ${error}`);
        }
      },
    },

    // agent_* writes.
    // Schemas + descriptions shared; handler bodies dispatch to shared
    // handlers with presenceId resolved adapter-side from ctx.presenceId.
    // No invoker passed → directReducerInvoker (matches MCP's pre-slice
    // `await` semantics byte-for-byte).
    {
      name: 'highlight_element',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.highlight_element,
      inputSchema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.highlight_element,
      handler: async (args) => {
        const mp = ctx.connections.multiplayer;
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot highlight: no presence ID (not joined to a session)');
        return textResult(await handleHighlightElement(mp as unknown as MultiplayerReducerConnectionLike, ctx.presenceId, args as HighlightElementArgs));
      },
    },

    {
      name: 'create_insight',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.create_insight,
      inputSchema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.create_insight,
      handler: async (args) => {
        const mp = ctx.connections.multiplayer;
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot create insight: no presence ID (not joined to a session)');
        return textResult(await handleCreateInsight(mp as unknown as MultiplayerReducerConnectionLike, ctx.presenceId, args as CreateInsightArgs));
      },
    },

    {
      name: 'navigate_to_twin',
      description: MULTIPLAYER_AGENT_WRITE_DESCRIPTIONS.navigate_to_twin,
      inputSchema: MULTIPLAYER_AGENT_WRITE_SCHEMAS.navigate_to_twin,
      handler: async (args) => {
        const mp = ctx.connections.multiplayer;
        if (!mp) return textResult('Multiplayer connection not available');
        if (!ctx.presenceId) return textResult('Cannot navigate: no presence ID (not joined to a session)');
        return textResult(await handleNavigateToTwin(mp as unknown as MultiplayerReducerConnectionLike, ctx.presenceId, args as NavigateToTwinArgs));
      },
    },

    // =====================================================================
    // Cinematic camera commands. Wrap the existing `cmd_*` reducers
    // (cmd_fly_to_twin, cmd_orbit_twin, ...) which insert PlayerCommandEvent
    // rows that connected UE5 / webclient clients pick up.
    //
    // The caller MUST be a SessionParticipant of the target session — the
    // module enforces this. Same code path supports Claude Code running with
    // a human user identity (UE/web client owns the presence row, MCP server
    // shares the identity) and a Docker agent invited to a specific session.
    // Defaults: `sessionId` resolves to the caller's active session via the
    // presence row; `targetPresenceId` defaults to broadcasting to all
    // session participants — override to address a single client.
    // =====================================================================

    {
      name: 'fly_to_twin',
      description:
        "Smoothly fly the connected client cameras to focus on a specific twin. Use this for guided tours, demos, or to direct a user's attention to a particular asset. Camera transition is interpolated server-side over `durationMs` if provided.",
      inputSchema: z.object({
        twinId: z.string().describe('Twin ID to fly the camera to'),
        message: z.string().optional().nullable().describe('Optional message shown to viewers alongside the camera move'),
        durationMs: z.number().int().positive().optional().nullable().describe('Camera transition duration in milliseconds (defaults to client preference)'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the caller's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        try {
          const mp = ctx.connections.multiplayer;
          if (!mp) return textResult('Multiplayer connection not available');
          await mp.reducers.cmdFlyToTwin({
            sessionId: scope.sessionId,
            targetPresenceId: scope.targetPresenceId,
            twinId: args.twinId as string,
            message: (args.message as string | null) ?? undefined,
            durationMs: (args.durationMs as number | null) ?? undefined,
          });
          return textResult(`Flying camera to twin "${args.twinId}"${args.message ? ` (${args.message})` : ''}`);
        } catch (error) {
          return textResult(`Failed to fly to twin: ${error}`);
        }
      },
    },

    // cmd_* writes — schemas stay MCP-side (Ms-vs-Secs divergence with
    // agent-SDK, message + sessionId LLM-facing surface). Handler bodies
    // dispatch to shared handlers with {sessionId, targetPresenceId}
    // resolved by `resolveCmdScope` (mp.identity-based, MCP's identity
    // model). No invoker passed → directReducerInvoker (matches MCP's
    // pre-slice behaviour verbatim).
    {
      name: 'orbit_twin',
      description:
        'Cinematically orbit the connected client cameras around a twin with auto-rotation. Use this when you want the viewer to inspect a twin from all sides — ideal for showcasing assets in demos or while explaining a feature. Camera continues orbiting until `durationMs` elapses or `stop_camera` is called.',
      inputSchema: z.object({
        twinId: z.string().describe('Twin ID to orbit around'),
        distance: z.number().positive().optional().nullable().describe('Orbit radius in world units (defaults to client preference based on twin size)'),
        pitch: z.number().optional().nullable().describe('Camera pitch in degrees, where 0 is horizontal and -45 looks down'),
        rotateSpeed: z.number().optional().nullable().describe('Orbit angular speed in degrees per second (positive = clockwise)'),
        durationMs: z.number().int().positive().optional().nullable().describe('Orbit duration in milliseconds (defaults to client preference)'),
        message: z.string().optional().nullable().describe('Optional message shown to viewers'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(
          await handleCmdOrbitTwin(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope, {
            twinId: args.twinId as string,
            distance: (args.distance as number | null) ?? undefined,
            pitch: (args.pitch as number | null) ?? undefined,
            rotateSpeed: (args.rotateSpeed as number | null) ?? undefined,
            durationMs: (args.durationMs as number | null) ?? undefined,
            message: (args.message as string | null) ?? undefined,
          }),
        );
      },
    },

    {
      name: 'look_at_twin',
      description:
        'Rotate the connected client cameras to face a twin without moving them. Use this when the viewer is already in a good position and you only need to redirect their gaze — for example, when calling out a nearby twin during a tour.',
      inputSchema: z.object({
        twinId: z.string().describe('Twin ID to rotate the camera toward'),
        message: z.string().optional().nullable().describe('Optional message shown to viewers'),
        durationMs: z.number().int().positive().optional().nullable().describe('Rotation duration in milliseconds (defaults to client preference)'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(
          await handleCmdLookAtTwin(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope, {
            twinId: args.twinId as string,
            message: (args.message as string | null) ?? undefined,
            durationMs: (args.durationMs as number | null) ?? undefined,
          }),
        );
      },
    },

    {
      name: 'fly_and_look_at',
      description:
        'Fly the camera to one target while keeping the gaze locked on a different target. Use this for cinematic reveals — e.g. flying past a building while watching a moving asset, or arcing around a structure to keep its facade in frame. `flyTarget` and `lookAtTarget` are CommandTarget values: `{ tag: "Twin", value: "<twin-id>" }` or `{ tag: "Location", value: { latitude, longitude, altitude? } }`.',
      inputSchema: z.object({
        flyTarget: z
          .discriminatedUnion('tag', [
            z.object({ tag: z.literal('Twin'), value: z.string().describe('Twin ID to fly to') }),
            z.object({
              tag: z.literal('Location'),
              value: z.object({
                latitude: z.number(),
                longitude: z.number(),
                altitude: z.number().optional().nullable(),
              }),
            }),
          ])
          .describe('Where the camera should fly to (twin or geo coordinate)'),
        lookAtTarget: z
          .discriminatedUnion('tag', [
            z.object({ tag: z.literal('Twin'), value: z.string().describe('Twin ID to look at') }),
            z.object({
              tag: z.literal('Location'),
              value: z.object({
                latitude: z.number(),
                longitude: z.number(),
                altitude: z.number().optional().nullable(),
              }),
            }),
          ])
          .describe('Where the camera should look (twin or geo coordinate)'),
        durationMs: z.number().int().positive().optional().nullable().describe('Total transition duration in milliseconds'),
        lookAtBlendStart: z
          .number()
          .min(0)
          .max(1)
          .optional()
          .nullable()
          .describe(
            'Normalised time (0-1) at which the camera should start blending toward `lookAtTarget` orientation. Defaults to 0 (blend over the entire flight).',
          ),
        message: z.string().optional().nullable().describe('Optional message shown to viewers'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(
          await handleCmdFlyAndLookAt(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope, {
            flyTarget: toCommandTarget(args.flyTarget as Parameters<typeof toCommandTarget>[0]),
            lookAtTarget: toCommandTarget(args.lookAtTarget as Parameters<typeof toCommandTarget>[0]),
            durationMs: (args.durationMs as number | null) ?? undefined,
            lookAtBlendStart: (args.lookAtBlendStart as number | null) ?? undefined,
            message: (args.message as string | null) ?? undefined,
          }),
        );
      },
    },

    {
      name: 'follow_twin',
      description:
        'Attach the connected client cameras to a moving twin so they orbit-follow it as it moves. Use this to track vehicles, drones, or any twin whose position updates over time. The camera stays attached until `stop_camera` is called.',
      inputSchema: z.object({
        twinId: z.string().describe('Twin ID to follow'),
        distance: z.number().positive().optional().nullable().describe('Follow distance in world units (defaults to client preference)'),
        pitch: z.number().optional().nullable().describe('Camera pitch in degrees relative to the twin'),
        message: z.string().optional().nullable().describe('Optional message shown to viewers'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(
          await handleCmdFollowTwin(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope, {
            twinId: args.twinId as string,
            distance: (args.distance as number | null) ?? undefined,
            pitch: (args.pitch as number | null) ?? undefined,
            message: (args.message as string | null) ?? undefined,
          }),
        );
      },
    },

    {
      name: 'select_twins',
      description:
        'Replace the connected client(s) selection with the given set of twins. Use this when you want users to see the same selection state — e.g. before a screenshot, when comparing assets, or to set up a discussion context.',
      inputSchema: z.object({
        twinIds: z.array(z.string()).min(1).describe('Twin IDs to select (replaces existing selection)'),
        message: z.string().optional().nullable().describe('Optional message explaining the selection'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(
          await handleCmdSelectTwins(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope, {
            twinIds: args.twinIds as string[],
            message: (args.message as string | null) ?? undefined,
          }),
        );
      },
    },

    {
      name: 'cinematic_highlight',
      description:
        "Pulse a cinematic highlight effect on one or more twins to draw attention without moving the camera. Use this to call out specific assets during an explanation — the highlight automatically fades after `durationMs`. Prefer this over `select_twins` when you don't want to disturb the viewer's existing selection.",
      inputSchema: z.object({
        twinIds: z.array(z.string()).min(1).describe('Twin IDs to highlight'),
        durationMs: z
          .number()
          .int()
          .positive()
          .optional()
          .nullable()
          .describe('How long the highlight should pulse in milliseconds (defaults to client preference)'),
        message: z.string().optional().nullable().describe('Optional message shown alongside the highlight'),
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        try {
          const twinIds = args.twinIds as string[];
          const mp = ctx.connections.multiplayer;
          if (!mp) return textResult('Multiplayer connection not available');
          await mp.reducers.cmdHighlightTwin({
            sessionId: scope.sessionId,
            targetPresenceId: scope.targetPresenceId,
            twinIds,
            durationMs: (args.durationMs as number | null) ?? undefined,
            message: (args.message as string | null) ?? undefined,
          });
          return textResult(`Highlighted ${twinIds.length} twin(s): ${twinIds.join(', ')}`);
        } catch (error) {
          return textResult(`Failed to highlight twins: ${error}`);
        }
      },
    },

    {
      name: 'stop_camera',
      description:
        'Stop any active cinematic camera action (fly, orbit, follow, look-at) and return control to the user. Use this to end a guided tour, cancel a long animation early, or hand control back after a demo.',
      inputSchema: z.object({
        targetPresenceId: z.string().optional().nullable().describe('Specific player presence ID to target (defaults to all session participants)'),
        sessionId: z.string().optional().nullable().describe("Session ID (defaults to the agent's active session)"),
      }),
      handler: async (args) => {
        const scope = await resolveCmdScope(ctx, args);
        if (typeof scope === 'string') return textResult(scope);
        return textResult(await handleCmdStopCamera(ctx.connections.multiplayer as unknown as MultiplayerReducerConnectionLike, scope));
      },
    },
  ];
}
