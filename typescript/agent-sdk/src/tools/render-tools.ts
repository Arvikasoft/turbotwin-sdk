/**
 * Turbot AI-render handoff tool — `render_view`.
 *
 * Turbot cannot capture pixels itself: only the browser's 3D viewer can
 * screenshot the live scene. So a "photoreal render" ask is necessarily a
 * client round-trip — this tool fires a directive that reaches the user's OWN
 * connected browser tab, which pre-fills and opens that client's EXISTING
 * "AI Render" dialog with the agent's prompt. The human still has to click "Generate" themselves: a paid
 * action must never be auto-submitted by the agent, and the exact context must
 * be visibly shown before it's sent. This tool's job ends at "directive
 * delivered, dialog opened" — it must NEVER claim the render was generated.
 *
 * Reuses the SAME free-string `element_id` convention as `spotlight_ui` /
 * `navigate_route` (see `turbot-ui-tools.ts`'s header) on the existing
 * `agent_highlight_element` reducer — no mp module change, no new table.
 * Convention: `render:<JSON payload>` where payload is `{ prompt, style? }`.
 * Keep the prefix in sync with the web client's spotlight-target definitions.
 *
 * DIRECTED, not broadcast — but NOT via multiplayer-tools.ts's
 * resolveCommandTarget/resolveAskerPresenceId pair. Those resolve a
 * `targetPresenceId` for the `cmd_*` camera family, which the TS bindings
 * and `MultiplayerReducerConnectionLike` (turbotwin-sdk's
 * tool-handlers/multiplayer.ts) show DOES carry a per-presence target field.
 * `agent_highlight_element` has NO such field — only `session_id`. Delivery is via `my_highlight_states`, a MEMBERSHIP-based
 * view (every session the reader belongs to), so for this reducer "the
 * session" IS the whole addressing mechanism; there is nothing to target
 * more narrowly than that.
 *
 * `spotlight_ui`/`navigate_route`'s `emitDirective` falls back to
 * `getDefaultSessionId` (the org's shared Default/general-chat session) when
 * there's no ambient session — acceptable for a UI hint, but a render
 * directive landing there would pre-fill the paid-adjacent dialog for EVERY
 * participant of that shared session, not just the asker who typed the
 * prompt. So `render_view` deliberately does NOT use that fallback: if there
 * is no ambient chat session on the call context, it refuses rather than
 * risk a multi-participant delivery.
 */
import { tool } from '@langchain/core/tools';
import { z } from 'zod';
import type { SpacetimeConnections } from '@turbotwin/sdk';
import { getAgentPresenceId } from '../multiplayer.js';
import { getCurrentAgentContext } from '../base-agent.js';
import { awaitReducer } from './reducer-helpers.js';
import { ROUTE_SETTLE_MS, currentRouteForUser, waitForAskerRoute } from '../project-resolver.js';

/** Mirrors the render service's own hard reject threshold for the prompt —
 *  keep in sync with the web client's `MAX_PROMPT_CHARS`. */
const MAX_PROMPT_CHARS = 4000;

/** Known style preset ids, named in the schema so the model tends to pick
 *  one — mirrors the render dialog's own preset list. A soft hint only:
 *  an unrecognized or omitted id just falls back to the dialog's own default
 *  preset — never validated here or server-side. */
const STYLE_PRESET_IDS = ['photoreal', 'golden-hour', 'overcast', 'night', 'winter', 'custom'] as const;

/** Mirrors the web client's spotlight-target `RENDER_PREFIX`. */
const RENDER_PREFIX = 'render:';

/** The web 3D viewer's route, e.g. `/project/42/viewer3d` — the viewer is
 *  mounted as a nested route under `/project/:projectId/*`. */
export const VIEWER3D_ROUTE_RE = /^\/project\/[^/]+\/viewer3d(\/|$)/;

/**
 * Tool description, exported for the same reason as
 * `TURBOT_UI_TOOL_DESCRIPTIONS` / `CAMERA_TOOL_DESCRIPTIONS`: this string is
 * the only part of the tool the model ever sees — import it, never hand-copy
 * it: a hand-copied duplicate silently stops matching production the first
 * time one of the two is edited, and any benchmark then grades a prompt we
 * do not ship.
 */
export const RENDER_TOOL_DESCRIPTIONS = {
  render_view:
    'Generate a photoreal AI render of the user\'s current 3D view (e.g. "render this at dusk", "give me a photoreal image of this scene"). ' +
    'Only works while the user has the 3D viewer open (the .../viewer3d route) — check the Asker Live Context route first, and if the user is elsewhere, ' +
    "call navigate_route to send them to the project's 3D viewer before retrying. " +
    'This does NOT generate an image and does NOT spend AI credits itself: it only PRE-FILLS and opens the EXISTING AI Render dialog on the ' +
    "user's own screen with your prompt (and an optional style) so they can review it and click Generate themselves — generating is a paid, " +
    'human-only action. Never tell the user a render was created, is being generated, or is in progress — only that the dialog is open for them to review.',
} as const;

/** Who a viewer hand-off directive goes to: the agent's presence and the
 *  asker's ambient chat session. */
export interface ViewerDirectiveTarget {
  presenceId: bigint;
  sessionId: bigint;
}

/**
 * The checks every hand-off to the asker's open 3D viewer makes before it
 * writes a directive (`render_view`, `snap_to_ground`): the agent has a
 * presence, the call has an ambient chat session (never the shared Default
 * session: see this file's header) and an asker, and the asker is on the 3D
 * viewer route (a `navigate_route` earlier in the turn gets a moment to
 * land). Returns the target, or the text to give the model.
 */
export async function viewerDirectiveTarget(
  connections: SpacetimeConnections,
  what: string,
  toolName: string,
): Promise<ViewerDirectiveTarget | string> {
  const presenceId = getAgentPresenceId(connections);
  if (!presenceId) return 'Cannot drive UI: agent has no presence ID (not joined to a session)';
  // Ambient session ONLY — no getDefaultSessionId() fallback. See file
  // header: this reducer has no per-presence target, so "the session" is
  // the whole delivery scope, and the shared Default session can hold
  // many participants who never asked for this.
  const sessionId = getCurrentAgentContext()?.sessionId;
  if (sessionId == null) return `Cannot send ${what} directive: no active chat session to scope it to.`;
  const askerHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase();
  if (!askerHex) return 'Cannot resolve who is asking — no sender identity on this call.';
  const onViewer = (route: string) => VIEWER3D_ROUTE_RE.test(route);
  const route = currentRouteForUser(connections, askerHex);
  if (!(route && onViewer(route)) && !(await waitForAskerRoute(connections, askerHex, onViewer, ROUTE_SETTLE_MS))) {
    return (
      `The user needs to have the 3D viewer open for ${what}. Call ` +
      `navigate_route to send them to the project's 3D viewer, then call ${toolName} again in this same turn.`
    );
  }
  return { presenceId, sessionId };
}

/** Write a hand-off directive (`agent_highlight_element` with a prefixed
 *  element id) and AWAIT the reducer: an unawaited call turns a server
 *  rejection into an invisible unhandledRejection and the model reports
 *  success regardless. Returns the rejection text, or null. */
export async function sendViewerDirective(
  multiplayer: SpacetimeConnections['multiplayer'],
  target: ViewerDirectiveTarget,
  elementId: string,
): Promise<string | null> {
  const args: Record<string, unknown> = {
    presenceId: target.presenceId,
    elementId,
    elementType: { tag: 'GraphNode' }, // placeholder — webclient keys off the elementId prefix
    message: '',
    priority: 0,
    durationMs: 5_000, // a hand-off payload, not a lingering UI highlight
    sessionId: target.sessionId,
  };
  try {
    await awaitReducer(() => multiplayer.reducers.agentHighlightElement(args), 'agentHighlightElement');
    return null;
  } catch (error) {
    return `Directive rejected by the server: ${error}`;
  }
}

export function createRenderTools(connections: SpacetimeConnections) {
  const { multiplayer } = connections;

  const renderView = tool(
    async ({ prompt, style }) => {
      const trimmed = (prompt ?? '').trim();
      if (!trimmed) return 'A non-empty prompt is required.';

      const target = await viewerDirectiveTarget(connections, 'a render', 'render_view');
      if (typeof target === 'string') return target;
      const elementId = `${RENDER_PREFIX}${JSON.stringify({ prompt: trimmed, style: style || undefined })}`;
      const rejected = await sendViewerDirective(multiplayer, target, elementId);
      if (rejected) return rejected;

      return (
        "Done — I've opened the AI Render dialog on the user's screen with that prompt pre-filled. " +
        "Generating an image spends the org's AI credits, so they need to review it and click Generate " +
        "themselves; I can't do that step for them."
      );
    },
    {
      name: 'render_view',
      description: RENDER_TOOL_DESCRIPTIONS.render_view,
      schema: z.object({
        prompt: z
          .string()
          .min(1)
          .max(MAX_PROMPT_CHARS)
          .describe(
            'What the render should show/change, e.g. "make it dusk with warm lighting". Required, non-empty, max 4000 characters.',
          ),
        style: z
          .string()
          .optional()
          .nullable()
          .describe(
            `Optional style preset hint. Known ids: ${STYLE_PRESET_IDS.join(', ')}. ` +
              "An unrecognized or omitted id just falls back to the dialog's default — this is a soft hint, not validated server-side.",
          ),
      }),
    },
  );

  return [renderView];
}
