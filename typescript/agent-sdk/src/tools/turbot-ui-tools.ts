/**
 * Turbot UI-driving tools — spotlight a webclient element or navigate the user's
 * route. Thin, self-documenting wrappers over `agent_highlight_element` using the
 * webclient's `element_id` directive convention:
 *   - `ui:<id>`     → the webclient spotlights [data-tt-spotlight="<id>"]
 *   - `route:<path>`→ the webclient runs react-router navigate(path)
 *
 * They scope to the ambient chat session (the Turbot DM, where the user is a
 * participant — so the membership-filtered my_highlight_states view delivers the
 * row). No mp module change: element_id is a free string and elementType is a
 * placeholder the webclient ignores for these prefixes.
 *
 * Keep the target ids below in sync with the web client's spotlight targets.
 */
import { tool } from '@langchain/core/tools';
import { z } from 'zod';
import {
  buildTwinDisplayNameMap,
  readSpatialCore,
  readTransforms,
  readTwinList,
  viewOf,
  type SpacetimeConnections,
  type TwinNamesDbLike,
  SPATIAL_TOOL_SCHEMAS,
  SPATIAL_TOOL_DESCRIPTIONS,
  SPATIAL_TOOL_DESCRIPTIONS_LIVE_ONLY,
  findTwinsIn,
  whatsInMyView,
  type FindTwinsInArgs,
  type WhatsInMyViewArgs,
  type SpatialSources,
  type SpatialCoreConnectionLike,
  type SpatialTelemetryConnectionLike,
  type SpatialMultiplayerConnectionLike,
  type SdkConfig,
} from '@turbotwin/sdk';
import { getAgentPresenceId, getDefaultSessionId } from '../multiplayer.js';
import { getCurrentAgentContext } from '../base-agent.js';
import { awaitReducer, type CallerConnectionResolver } from './reducer-helpers.js';
import { callerReadRefusal } from './twin-tools.js';
import { askerFocusMicros, currentRouteForUser, waitForAskerRoute, waitForAskerViewerReady } from '../project-resolver.js';
import { VIEWER3D_ROUTE_RE } from './render-tools.js';

/** `route` (a pathname) is `path` or a page below it; `path`'s query and hash are ignored. */
const isAtPath = (route: string, path: string): boolean => {
  const want = path.replace(/[?#].*$/, '').replace(/\/+$/, '') || '/';
  return route === want || route.startsWith(`${want}/`);
};

/** Known spotlight ids by the page they are on (mirror webclient
 *  spotlightTargets.ts; its test pins the two). Only the visible sidebar's items
 *  exist in the DOM. A viewer control has a hand-named id, set through
 *  ToolRailButton's spotlightId prop. */
const PROJECT_NAV_IDS = [
  'nav-dashboard',
  'nav-twins',
  'nav-models',
  'nav-graph',
  'nav-map',
  'nav-viewer3d',
  'nav-import',
  'nav-history',
  'nav-simulator',
  'nav-connector',
  'nav-rest-api',
  'nav-telemetry',
  'nav-alerts',
  'nav-channels',
  'nav-assets',
  'nav-renders',
  'nav-reducers',
  'nav-config',
];
const ORG_NAV_IDS = [
  'nav-dashboard',
  'nav-projects',
  'nav-operations',
  'nav-services',
  'nav-web-apps',
  'nav-layers',
  'nav-assets',
  'nav-people',
  'nav-usage',
];
/** The 3D viewer's Layers button sits in its tool rail, which starts folded:
 *  while folded, the rail's menu button carries the id. */
const VIEWER_IDS = ['viewer-layers'];
const SPOTLIGHT_IDS = [...new Set([...PROJECT_NAV_IDS, ...ORG_NAV_IDS, ...VIEWER_IDS])];

/** The result for an id with no spotlight target, or null when it has one.
 *  Exported, with the sent text below, so the bench grades what ships. */
export const spotlightRefusal = (targetId: string): string | null =>
  SPOTLIGHT_IDS.includes(targetId)
    ? null
    : `Unknown targetId "${targetId}": nothing was shown. Use one of: ${SPOTLIGHT_IDS.join(', ')}. Otherwise say in words where it is.`;

// The client sends no confirmation (the directive is a highlight row; nothing
// writes back), so this text tells the model it cannot know whether it showed.
export const spotlightSent = (targetId: string): string =>
  `Spotlight sent for "${targetId}". I cannot see whether it showed: it shows only while that control is on the user's page. Also say in words where it is; do not claim they saw it.`;

/**
 * search_twins' answer to a miss. It searched names, so the answer must not read as
 * "no twin has that": the model told a user "no twins matched that campaign" when 209 did.
 */
export const searchTwinsMiss = (query: string, twinCount: number, models: string[]): string =>
  `No twin's name, id or model matches "${query}" in the user's current project (${twinCount} twins` +
  (models.length ? `; models: ${models.join(', ')}` : '') +
  "). This search reads names only, never property values, so it does not show that no twin has that value: search_twins_by_property reads a property's values. " +
  'The user may also use another word for the same thing: search again with a matching model or a related word before telling the user it does not exist.';

/**
 * Tool descriptions, exported so every consumer reads ONE string.
 *
 * These are the only part of a tool the model ever sees, so a hand-copied
 * duplicate silently stops matching production the first time one is edited —
 * which is what a hand-mirrored benchmark copy once did (it was grading a
 * tool surface we do not ship). Import this; never
 * retype it.
 */
export const TURBOT_UI_TOOL_DESCRIPTIONS = {
  spotlight_ui:
    "Visually spotlight (dim the page + ring) a webclient UI element on the user's screen, like a tutorial, with a short message. Use this to SHOW the user where something is. " +
    `Each targetId exists only on its page: on /project/<id>/*: ${PROJECT_NAV_IDS.join(', ')}; ` +
    `on /org/*: ${ORG_NAV_IDS.join(', ')}; ` +
    `on /project/<id>/viewer3d: ${VIEWER_IDS.join(', ')} (the Layers button; while the viewer's tools menu, top left, is folded the ring lands on that menu, so tell the user to open it). ` +
    "For IoT/data ingestion use nav-connector; for the 3D viewer use nav-viewer3d; for the 2D twin graph use nav-graph. The user's current route is in the Asker Live Context in your instructions.",
  navigate_route:
    'Navigate the user\'s webclient to a route (react-router path). Use this to TAKE the user somewhere, e.g. when they say "take me to the graph page". ' +
    'Project pages are under /project/<NUMERIC projectId>/<page> — get the NUMERIC projectId from the Asker Live Context route (/project/<id>/...) or list_org_projects. ' +
    'PAGE MAP (use exactly these): dashboard; twins (twin explorer); models (DTDL models); graph (2D twin GRAPH — NOT the 3D view); ' +
    'viewer3d (the 3D VIEWER — use for "3D view/viewer/scene"); map (2D geographic map); telemetry; alerts; channels (computed channels); ' +
    'simulator; connector (IoT ingestion); rest-api; assets; import (Import Studio); launcher; reducers; config. ' +
    'ORG ADMIN pages are absolute (no project id): /org (org dashboard); /org/projects; /org/operations (deployed modules & updates); ' +
    '/org/services (agent/connector CONTAINERS + service tokens — "manage agents" goes HERE); /org/layers; /org/assets (org asset library); ' +
    '/org/people (members, invitations to the organization, and who can open which project with which role); /org/usage (billing/usage).',
  list_org_projects:
    "List the organization's projects with their NUMERIC ids and names. Use this to resolve a project NAME the user mentions " +
    '(e.g. "take me to the iss demo project") to the numeric project id needed for navigation routes (/project/<id>/<page>).',
  search_twins:
    "Find twins in the USER's current project by a name fragment. Matches the twin's DISPLAY NAME (the project's configured label property, e.g. \"Primary Mill & Grinding\"), " +
    'its twinId, and its model DTMI, case-insensitively. ' +
    'ALWAYS use this to resolve a loosely-named twin ("the harmony module", "pump 3") to its twinId before camera/select actions — never ask the user for an exact id without searching first. Empty query lists the first twins. ' +
    'It never reads property values: a campaign or a status is search_twins_by_property. Returns the twins and `matched`, the count of every match.',
  // Re-exported from the SDK handler (tool-handlers/spatial.ts), never retyped:
  // find_twins_in searches by GEOGRAPHY, search_twins searches by NAME.
  // This is the live-only variant, bound when no resolveSdkConfig (SQL lane)
  // is passed; offering `asOf` there would send the planner after a
  // guaranteed refusal. With a resolver the full SPATIAL_TOOL_DESCRIPTIONS
  // one is bound instead.
  find_twins_in: SPATIAL_TOOL_DESCRIPTIONS_LIVE_ONLY.find_twins_in,
  whats_in_my_view: SPATIAL_TOOL_DESCRIPTIONS_LIVE_ONLY.whats_in_my_view,
} as const;

export interface TurbotUiToolsOptions {
  /** Caller→project resolver: lets search_twins read the USER's current
   *  project even on an org-only agent (no static core connection). When
   *  given it is the ONLY source: a miss refuses (quoting a stated reason),
   *  never the static set. */
  resolveCallerConnections?: CallerConnectionResolver;
  /** Per-call SQL-lane config (minted as the asking user), same shape as the
   *  temporal tools': a string is a refusal. When given, find_twins_in
   *  offers `asOf`; it is called only when a call sets `asOf`. */
  resolveSdkConfig?: (kind: 'core' | 'telemetry') => Promise<SdkConfig | string>;
}

export function createTurbotUiTools(connections: SpacetimeConnections, options?: TurbotUiToolsOptions) {
  const { multiplayer } = connections;

  // Scope to the session the current chat came from (the Turbot DM); fall back
  // to the agent's default session. Mirrors multiplayer-tools' resolveSessionId.
  const resolveSessionId = (): bigint | null => {
    const ambient = getCurrentAgentContext()?.sessionId;
    if (ambient != null) return ambient;
    return getDefaultSessionId(connections);
  };

  const emitDirective = async (elementId: string, message: string, durationMs: number): Promise<string> => {
    const presenceId = getAgentPresenceId(connections);
    if (!presenceId) return 'Cannot drive UI: agent has no presence ID (not joined to a session)';
    const sessionId = resolveSessionId();
    const args: Record<string, unknown> = {
      presenceId,
      elementId,
      elementType: { tag: 'GraphNode' }, // placeholder — webclient keys off the elementId prefix
      message: message ?? '',
      priority: 0,
      durationMs,
    };
    if (sessionId != null) args.sessionId = sessionId;
    // AWAIT the real reducer status: fire-and-forget here made server
    // rejections invisible and the model claimed success on silent failures.
    // Bounded: a call on a dropped socket is never answered.
    try {
      await awaitReducer(() => multiplayer.reducers.agentHighlightElement(args), 'agentHighlightElement');
      return 'ok';
    } catch (error) {
      return `Directive rejected by the server: ${error}`;
    }
  };

  const spotlightUi = tool(
    async ({ targetId, message }) => {
      // The webclient rings whatever [data-tt-spotlight] matches and reports
      // nothing back, so an unknown id would be a silent no-op.
      const refusal = spotlightRefusal(targetId);
      if (refusal) return refusal;
      try {
        const r = await emitDirective(`ui:${targetId}`, message ?? '', 12_000);
        return r === 'ok' ? spotlightSent(targetId) : r;
      } catch (error) {
        return `Failed to spotlight UI: ${error}`;
      }
    },
    {
      name: 'spotlight_ui',
      description: TURBOT_UI_TOOL_DESCRIPTIONS.spotlight_ui,
      schema: z.object({
        targetId: z.string().describe('A spotlight target id, e.g. "nav-connector" or "nav-telemetry".'),
        message: z
          .string()
          .optional()
          .nullable()
          .describe('Short caption shown next to the spotlight (e.g. "Connect IoT streams here").'),
      }),
    },
  );

  const navigateRoute = tool(
    async ({ path, message }) => {
      try {
        // An in-app path starts with exactly one "/" and has no control
        // characters or backslashes: browsers strip tab/newline and read "\"
        // as "/", so "/\t/x", "/\x" and "//x" all resolve to another host.
        // The webclient enforces same-origin too; this keeps a prompt
        // injection from even emitting one.
        if (!/^\/(?!\/)/.test(path) || /[\u0000-\u001F\u007F\\]/.test(path)) {
          return `Invalid path ${JSON.stringify(path)}: use an in-app path such as /project/1/twins or /org/services.`;
        }
        // Deterministic guard: project routes need the NUMERIC project id.
        // (The model has repeatedly tried config placeholders like
        // "{org}-_" from stale conversation history — reject, don't hope.)
        const m = /^\/project\/([^/]+)(\/|$)/.exec(path);
        if (m && !/^\d+$/.test(m[1])) {
          return (
            `Invalid path "${path}": the project segment must be the NUMERIC project id ` +
            `(e.g. /project/1/twins). Take the numeric id from the Asker Live Context route, ` +
            `or list_org_projects, then retry.`
          );
        }
        const askerHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.() ?? null;
        const arrivedAt = (route: string | null) => route != null && isAtPath(route, path);
        const before = askerHex ? currentRouteForUser(connections, askerHex) : null;
        const r = await emitDirective(`route:${path}`, message ?? '', 1_000);
        if (r !== 'ok') return r;
        const route = askerHex ? await waitForAskerRoute(connections, askerHex, arrivedAt) : null;
        if (!route) {
          return (
            `Navigation directive sent for ${path}, but I could not see the user's page change to it ` +
            `(they may be in another app, or I cannot see their page from this chat). Do NOT claim they have arrived. ` +
            `Routes must be real webclient paths: /project/<NUMERIC id>/<page> (get the id from the user's currentRoute).`
          );
        }
        const finish = 'Continue with their request in this same turn; do not ask them to come back.';
        if (!VIEWER3D_ROUTE_RE.test(route)) return `The user is now on ${route}. ${finish}`;
        // Already on that viewer: nothing reloads, so no ready re-send will come.
        if (arrivedAt(before)) return `The user is on ${route} with the 3D viewer open. ${finish}`;
        // A ready re-send that lands inside the same 250 ms poll as the arrival
        // is missed, and the wait ends as "still loading". That answer is safe:
        // the viewer holds camera commands until it is ready.
        const ready = await waitForAskerViewerReady(connections, askerHex!, route, askerFocusMicros(connections, askerHex!));
        return ready
          ? `The user is now on ${route} and the 3D viewer is ready. ${finish}`
          : `The user is now on ${route}; the 3D viewer is still loading, and camera commands sent now apply when it finishes. ${finish}`;
      } catch (error) {
        return `Failed to navigate: ${error}`;
      }
    },
    {
      name: 'navigate_route',
      description: TURBOT_UI_TOOL_DESCRIPTIONS.navigate_route,
      schema: z.object({
        path: z.string().describe('The route path, e.g. "/project/abc123/graph".'),
        message: z.string().optional().nullable().describe('Optional short note shown to the user.'),
      }),
    },
  );

  const listOrgProjects = tool(
    async () => {
      const org = connections.org;
      if (!org?.db) return 'Org module not connected — cannot list projects.';
      // service_projects = all projects for registered-service callers (the
      // built-in org-wide Turbot); my_projects = membership view (per-project
      // agents / fallback). Union + dedupe by id.
      // Org VIEW rows are `unknown` in the generated bindings — cast to the narrow
      // shape actually read, not to `any`, so the field accesses stay checked.
      type ProjectLike = { id?: { toString?(): string }; projectName?: string; displayName?: string };
      const rows = [
        ...Array.from(org.db.service_projects.iter()),
        ...Array.from(org.db.my_projects.iter()),
      ] as ProjectLike[];
      const seen = new Set<string>();
      const projects = rows
        .filter((p) => {
          const k = p.id?.toString?.();
          if (!k || seen.has(k)) return false;
          seen.add(k);
          return true;
        })
        .map((p) => ({
          id: p.id?.toString?.(),
          projectName: p.projectName,
          displayName: p.displayName ?? p.projectName,
        }));
      if (projects.length === 0) return 'No projects are visible to me in this organization.';
      return JSON.stringify({
        projects,
        note: 'Routes use the NUMERIC id: /project/<id>/<page>.',
      });
    },
    {
      name: 'list_org_projects',
      description: TURBOT_UI_TOOL_DESCRIPTIONS.list_org_projects,
      schema: z.object({}),
    },
  );

  /** With a caller resolver, the CALLER's project and nothing else (org-wide
   *  agent follows the user): the static set carries the agent's OWN token on
   *  the per-project shape, so falling back to it would read with the agent's
   *  rights. No resolver: the statically configured set (per-project agents). */
  const resolveProjectConnections = async (): Promise<SpacetimeConnections | string | null> => {
    const resolveCaller = options?.resolveCallerConnections;
    if (!resolveCaller) return connections.core ? connections : null;
    try {
      const resolved = await resolveCaller();
      if (typeof resolved === 'string') return callerReadRefusal(resolved);
      return resolved?.core ? resolved : null;
    } catch {
      return null;
    }
  };

  // The caller's connections subscribe no project rows: read what a call needs
  // with one-off queries (@turbotwin/sdk one-off-reads.ts). The static set reads its cache.
  const oneOff = !!options?.resolveCallerConnections;

  const searchTwins = tool(
    async ({ query, limit }) => {
      const resolved = await resolveProjectConnections();
      if (typeof resolved === 'string') return resolved;
      const core: SpacetimeConnections['core'] | null = resolved?.core
        ? await viewOf<SpacetimeConnections['core']>(resolved.core, oneOff, readTwinList)
        : null;
      if (!core?.db?.digital_twin) {
        return 'No project connection available for twin search — is the user on a project page?';
      }
      const q = (query ?? '').toLowerCase();
      // Display names (system_config display_name_property -> displayName ->
      // name), one scan per call — this is what makes "the twin called X" work.
      const names = buildTwinDisplayNameMap(core.db as unknown as TwinNamesDbLike);
      const all = Array.from(core.db.digital_twin.iter()) as any[];
      const hits = all
        .map((t) => ({ twinId: t.twinId, displayName: names.get(t.twinId), dtmi: t.dtmi }))
        .filter(
          (t) =>
            !q ||
            t.twinId?.toLowerCase().includes(q) ||
            t.displayName?.toLowerCase().includes(q) ||
            t.dtmi?.toLowerCase().includes(q),
        );
      if (hits.length === 0) {
        // A user's everyday word is often not in any name ("chiller" for a twin named
        // "Cooling Unit 2"): a bare miss made the model tell the user the thing does not exist.
        // The first 30 models are enough for a hint and keep the answer short.
        const models = [...new Set(all.map((t) => t.dtmi).filter(Boolean))].slice(0, 30);
        return searchTwinsMiss(query ?? '', all.length, models);
      }
      return JSON.stringify({
        twins: hits.slice(0, limit ?? 20),
        // Every match, past `limit`: "the pump" with one result listed is not one pump.
        matched: hits.length,
        // `fly_to_twin` does NOT exist on Turbot — it is an MCP-only tool. Naming it here
        // sent the model hunting for a tool that was never registered. The shipped
        // camera path is fly_and_look_at + select_twins.
        note: 'Use twinId with select_twins / fly_and_look_at, or mention it to the user.',
      });
    },
    {
      name: 'search_twins',
      description: TURBOT_UI_TOOL_DESCRIPTIONS.search_twins,
      schema: z.object({
        query: z
          .string()
          .describe('Name fragment to match against twin display names, twin ids and DTMIs (case-insensitive).'),
        limit: z.number().optional().nullable().describe('Max results (default 20).'),
      }),
    },
  );

  /** Project tables from the CALLER's project; camera poses and presences
   *  from the agent's own org-level mp connection (presence rows live there,
   *  same as get_player_context); the asker is the ambient chat sender. */
  const spatialSources = async (): Promise<SpatialSources | string | null> => {
    const resolved = await resolveProjectConnections();
    if (typeof resolved === 'string') return resolved;
    if (!resolved?.core?.db) return null;
    // `temporal` is filled in by find_twins_in only for an `asOf`
    // call with a resolveSdkConfig (one per-user mint per historical call,
    // none for live ones). Without a resolver this surface offers no `asOf`
    // at all (schema and description both drop it).
    const [core, telemetry] = await Promise.all([
      viewOf(resolved.core, oneOff, readSpatialCore),
      viewOf(resolved.telemetry, oneOff, readTransforms),
    ]);
    return {
      core: core as unknown as SpatialCoreConnectionLike,
      telemetry: (telemetry ?? null) as unknown as SpatialTelemetryConnectionLike | null,
      multiplayer: (multiplayer ?? null) as unknown as SpatialMultiplayerConnectionLike | null,
      askerHex: getCurrentAgentContext()?.senderIdentity?.toHexString?.() ?? null,
    };
  };
  const NO_PROJECT = 'No project connection available for spatial search — is the user on a project page?';

  const resolveSdkConfig = options?.resolveSdkConfig;
  const findTwinsInArea = tool(
    async (args) => {
      const sources = await spatialSources();
      if (!sources || typeof sources === 'string') return sources || NO_PROJECT;
      const a = args as FindTwinsInArgs;
      if (resolveSdkConfig && a.asOf) {
        try {
          const cfg = await resolveSdkConfig('core');
          if (typeof cfg === 'string') return cfg;
          sources.temporal = { config: cfg, coreModule: cfg.stdbCoreModule };
        } catch (error) {
          return `Failed to open the history lane: ${error}`;
        }
      }
      return findTwinsIn(sources, a);
    },
    resolveSdkConfig
      ? {
          name: 'find_twins_in',
          description: SPATIAL_TOOL_DESCRIPTIONS.find_twins_in,
          schema: SPATIAL_TOOL_SCHEMAS.find_twins_in,
        }
      : {
          name: 'find_twins_in',
          description: TURBOT_UI_TOOL_DESCRIPTIONS.find_twins_in,
          // `asOf` is dropped rather than retyped: no temporal lane without a resolver.
          schema: SPATIAL_TOOL_SCHEMAS.find_twins_in.omit({ asOf: true }),
        },
  );

  const whatsInView = tool(
    async (args) => {
      const sources = await spatialSources();
      if (!sources || typeof sources === 'string') return sources || NO_PROJECT;
      return whatsInMyView(sources, args as WhatsInMyViewArgs);
    },
    {
      name: 'whats_in_my_view',
      description: TURBOT_UI_TOOL_DESCRIPTIONS.whats_in_my_view,
      schema: SPATIAL_TOOL_SCHEMAS.whats_in_my_view,
    },
  );

  return [spotlightUi, navigateRoute, listOrgProjects, searchTwins, findTwinsInArea, whatsInView];
}
