/**
 * Project resolver — maps the CALLER (the chatting user, from the ambient
 * AgentCallContext) to a live connection to *their current* project, authed
 * with their relayed token, via the ProjectConnectionPool.
 *
 * Chain: senderIdentity → presence_state.userIdentity → presenceId →
 * my_player_focuses.currentRoute → `/project/<id>` → service_projects / my_projects
 * id→projectName (projectNameFromOrg) → `{org}-{project}-core` and the project's
 * deployed modules → pool.acquire(user, modules, callerToken).
 *
 * Org-plane reads (presence/focus/projects) use Turbot's own connections; the
 * returned project connection is the USER's (the connection IS the user → its
 * reducer calls carry the user's identity + permissions).
 */
import {
  deployedOptionalModules,
  mintViaHttp,
  orgModuleNames,
  projectModuleNames,
  scopedTokenExpiresAt,
  type SdkConfig,
  type SpacetimeConnections,
} from '@turbotwin/sdk';
import { getCurrentAgentContext } from './base-agent.js';
import { getCallerToken } from './user-tokens.js';
import { ProjectConnectionPool } from './project-pool.js';
import { projectIdFromRoute, projectNameFromOrg } from './project-names.js';

/**
 * Stable relay audience for project tokens. The user's JWT works on every db
 * they're a member of (Spacetime authorizes by identity+membership, not audience),
 * so one cached token serves all the user's projects — minimal relay traffic.
 */
export const PROJECT_TOKEN_AUDIENCE = 'turbot:project';

const normHex = (s: string): string => s.replace(/^0x/, '').toLowerCase();

/** The asker's presence ids (Turbot's own mp cache). */
function askerPresenceIds(orgConnections: SpacetimeConnections, userHex: string): Set<string> {
  const mp = orgConnections.multiplayer;
  if (!mp?.db) return new Set();
  const want = normHex(userHex);
  return new Set(
    Array.from(mp.db.presence_state.iter())
      .filter((p) => p.userIdentity?.toHexString && normHex(p.userIdentity.toHexString()) === want)
      .map((p) => p.presenceId?.toString?.()),
  );
}

/**
 * The caller's focus row via presence → focus (org-plane reads). Presence is
 * one row per user, so every tab and client of theirs writes this one focus
 * row (the webclient re-sends its route on chat send, so it is the asking
 * tab's). The freshest lastUpdate across the ids only guards against a stale
 * extra row — the same rule as base-agent's askerLiveContext.
 */
function askerFocus(orgConnections: SpacetimeConnections, userHex: string): { route: string | null; at: bigint } | null {
  const mp = orgConnections.multiplayer;
  const ids = askerPresenceIds(orgConnections, userHex);
  if (!mp?.db || ids.size === 0) return null;
  let best: { currentRoute?: string } | null = null;
  let bestAt = -1n;
  for (const f of mp.db.my_player_focuses.iter()) {
    if (!ids.has(f.presenceId?.toString?.())) continue;
    const at = f.lastUpdate?.microsSinceUnixEpoch ?? 0n;
    if (at > bestAt) {
      best = f;
      bestAt = at;
    }
  }
  return best ? { route: best.currentRoute ?? null, at: bestAt } : null;
}

/** The caller's current route (see askerFocus), or null. */
export function currentRouteForUser(orgConnections: SpacetimeConnections, userHex: string): string | null {
  return askerFocus(orgConnections, userHex)?.route ?? null;
}

/**
 * When the asker's focus row was last written, in µs; 0n when none is
 * visible. Server time: compare it only with another value of this function.
 */
export function askerFocusMicros(orgConnections: SpacetimeConnections, userHex: string): bigint {
  return askerFocus(orgConnections, userHex)?.at ?? 0n;
}

/** How long a tool that needs a project or viewer page waits for a
 *  navigation sent earlier in the same turn to land. */
export const ROUTE_SETTLE_MS = 3_000;

/** Poll `read` until it returns non-null, or null once `timeoutMs` has passed. */
async function pollFor<T>(read: () => T | null, timeoutMs: number, intervalMs: number): Promise<T | null> {
  const end = Date.now() + timeoutMs;
  for (;;) {
    const v = read();
    if (v != null) return v;
    if (Date.now() >= end) return null;
    await new Promise((r) => setTimeout(r, intervalMs));
  }
}

/**
 * Wait inside a tool call until the asker's route passes `test` (a
 * navigate_route just sent them somewhere): the route, or null at the
 * timeout. Reads Turbot's own mp cache, whose focus view holds only the
 * sessions Turbot shares with the asker; without one this always times out.
 */
export function waitForAskerRoute(
  orgConnections: SpacetimeConnections,
  userHex: string,
  test: (route: string) => boolean,
  timeoutMs = 8_000,
  intervalMs = 250,
): Promise<string | null> {
  return pollFor(
    () => {
      const route = currentRouteForUser(orgConnections, userHex);
      return route != null && test(route) ? route : null;
    },
    timeoutMs,
    intervalMs,
  );
}

/**
 * Wait until the asker's focus row is written again on `route` after
 * `afterMicros` (askerFocusMicros once they arrived). The web viewer re-sends
 * its route when it reports ready, so this is the "3D viewer ready" signal.
 * It needs no camera pose, which a project without a georeference never has.
 * False at the timeout, and always without a shared session.
 * Any focus write on that route counts (a selection change too), so it can
 * say ready a little early; the web viewer holds a camera command sent before
 * it is ready, so early costs nothing. No tool needs the exact moment; that would
 * take a ready column on the focus row.
 */
export async function waitForAskerViewerReady(
  orgConnections: SpacetimeConnections,
  userHex: string,
  route: string,
  afterMicros: bigint,
  timeoutMs = 20_000,
  intervalMs = 250,
): Promise<boolean> {
  const fresh = await pollFor(
    () => {
      const f = askerFocus(orgConnections, userHex);
      return f && f.route === route && f.at > afterMicros ? true : null;
    },
    timeoutMs,
    intervalMs,
  );
  return fresh === true;
}

export interface ProjectResolverDeps {
  pool: ProjectConnectionPool;
  /** Turbot's org-plane connections (multiplayer for presence, org for project list). */
  orgConnections: SpacetimeConnections;
  /** Org slug used in db names (`{org}-{project}-core`). */
  org: string;
  /** Override id→projectName (default reads `my_projects`). */
  resolveProjectName?: (projectId: string) => string | null;
}

export interface CallerProject {
  connections: SpacetimeConnections;
  project: string;
  projectId: string;
}

/**
 * Build the resolver Turbot's project-data tools call to get the caller's
 * project connections, or (a string) the specific reason it cannot, in words
 * the user can act on: no asking user, not
 * on a project page (after giving a navigation in this turn ROUTE_SETTLE_MS to
 * land), a project id Turbot cannot name, a browser that did not answer the
 * permission request (asked twice), or a failed connection.
 */
export function createProjectResolverWithReason(deps: ProjectResolverDeps) {
  const resolveName = deps.resolveProjectName ?? ((id: string) => projectNameFromOrg(deps.orgConnections, id));

  // Every caller-scoped tool awaits this unguarded, so any throw on the way
  // (an org view the name lookup reads, the relay) becomes a reason here.
  return async function resolveCallerProject(): Promise<CallerProject | string> {
    try {
      return await resolve();
    } catch (err) {
      return `reading your project failed (${err instanceof Error ? err.message : String(err)}).`;
    }
  };

  async function resolve(): Promise<CallerProject | string> {
    const ctx = getCurrentAgentContext();
    const userHex = ctx?.senderIdentity?.toHexString?.();
    if (!userHex) return 'this request has no asking user, and I read project data only as the person asking.';

    const hasProject = (route: string) => projectIdFromRoute(route) != null;
    let route = currentRouteForUser(deps.orgConnections, userHex);
    if (!route || !hasProject(route)) {
      route = (await waitForAskerRoute(deps.orgConnections, userHex, hasProject, ROUTE_SETTLE_MS)) ?? route;
    }
    const projectId = projectIdFromRoute(route);
    if (!projectId) {
      return route
        ? `you are not on a project page (your page is ${route}). Use navigate_route to /project/<id>/<page>, then retry in this same turn.`
        : 'I cannot see which page you have open from this chat. Open the project in the web app, then ask again.';
    }

    const project = resolveName(projectId);
    if (!project) return `project ${projectId} from your page is not one I can see in this organization.`;

    // One retry: the relay answer is often only late (a busy tab), not absent.
    const token = (await getCallerToken(PROJECT_TOKEN_AUDIENCE)) ?? (await getCallerToken(PROJECT_TOKEN_AUDIENCE));
    if (!token) {
      return 'your browser did not answer my request for your permissions (I asked twice). The web app has to stay open and connected while I read your project.';
    }

    // Telemetry, the simulator and the connector only when deployed; the pool
    // opens only the modules its options name.
    const { core } = projectModuleNames(deps.org, project);
    const optional = deployedOptionalModules(deps.orgConnections, projectId);
    try {
      const connections = await deps.pool.acquire(userHex, { core, ...optional }, token);
      return { connections, project, projectId };
    } catch (err) {
      return `connecting to project ${project} as you failed (${err instanceof Error ? err.message : String(err)}).`;
    }
  }
}

/**
 * The same resolver with the reason dropped: null on any miss, including a
 * failed connection. Kept only for the downstream copy of this repo's agents/
 * vendored into another repo, which still calls it until its next vendor sync
 * picks up createProjectResolverWithReason; delete it (and its index.ts export)
 * once no vendored copy calls it. Nothing in this repo uses it.
 */
export function createProjectResolver(deps: ProjectResolverDeps) {
  const resolve = createProjectResolverWithReason(deps);
  return async function getCallerProjectConnections(): Promise<CallerProject | null> {
    const r = await resolve();
    return typeof r === 'string' ? null : r;
  };
}

/** Longest a user's minted temporal token is reused (see createCallerTemporalConfigResolver). */
const CALLER_TOKEN_CACHE_MS = 120_000;

export interface CallerTemporalDeps {
  /** stdbUri etc. Its `stdbToken` is NEVER used. */
  base: SdkConfig;
  /** Org slug: mints on `${org}-org`, reads `${org}-${project}-${kind}`. */
  org: string;
  /** Agent org plane (presence, service_projects / my_projects). */
  orgConnections: SpacetimeConnections;
  /** The asking user's relayed bearer. */
  getCallerToken: () => Promise<string | null>;
  /** Fixed databases for a per-project agent. */
  staticModules?: { core: string; telemetry: string };
  /** Override id→projectName (default: projectNameFromOrg). */
  resolveProjectName?: (projectId: string) => string | null;
}

/**
 * Per-call temporal config minted AS THE ASKING USER: resolves their project
 * (same chain as createProjectResolver, else `staticModules`; telemetry only
 * with an Active deployment, else a refusal that says so), mints a
 * `temporal:read` token with their relayed bearer over HTTP `/call`, and
 * returns a config whose only bearer is that token. A string is a refusal.
 * The resolved project name is not proof of membership; the mint is the gate.
 *
 * Minted tokens are cached per `${callerHex}|${db}` until
 * min(exp - 60 s, now + 120 s), because each mint costs: it draws on a rate
 * budget shared across the fleet (about 100 mints/min per egress IP), and each
 * HTTP /call mint runs the org module's connect/disconnect, which flips the
 * caller's admin_user.is_connected to false. Concurrent misses for the same
 * key share one in-flight mint. Failed mints are never cached.
 * The cap does NOT bound a removed user's live reads through the pooled
 * WebSocket (the server checks tokens only at handshake); it only bounds how
 * long this HTTP lane reuses a token minted before a removal.
 * Never use the SDK's process-global cache: it is keyed by db+scope only and
 * would serve one user's token to another. Never key any state on the minted
 * token's identity; it is a fresh random identity every time.
 */
export function createCallerTemporalConfigResolver(
  deps: CallerTemporalDeps,
): (kind: 'core' | 'telemetry') => Promise<SdkConfig | string> {
  const resolveName = deps.resolveProjectName ?? ((id: string) => projectNameFromOrg(deps.orgConnections, id));
  const mint = mintViaHttp(deps.base.stdbUri, orgModuleNames(deps.org).org, deps.getCallerToken);
  const cache = new Map<string, { token: string; until: number }>();
  const inflight = new Map<string, Promise<string>>();

  return async (kind) => {
    const userHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.();
    if (!userHex) return 'History is read as the person asking, and this request has no asking user.';

    const projectId = projectIdFromRoute(currentRouteForUser(deps.orgConnections, userHex));
    const project = projectId ? resolveName(projectId) : null;
    let db: string | undefined;
    if (!projectId || !project) db = deps.staticModules?.[kind];
    else if (kind === 'core') db = projectModuleNames(deps.org, project).core;
    else {
      db = deployedOptionalModules(deps.orgConnections, projectId).telemetry;
      if (!db) return 'This project has no active Telemetry deployment.';
    }
    if (!db) return 'I cannot tell which project you are in; open it, then ask again.';

    const key = `${normHex(userHex)}|${db}`;
    const hit = cache.get(key);
    let token = hit && hit.until > Date.now() ? hit.token : '';
    if (!token) {
      // Parallel tool calls in one turn all miss together: share one mint.
      let pending = inflight.get(key);
      if (!pending) {
        pending = mint(db, 'temporal:read').finally(() => inflight.delete(key));
        inflight.set(key, pending);
      }
      try {
        token = await pending;
      } catch (e) {
        return `no history access to ${db}: ${e instanceof Error ? e.message : String(e)}`;
      }
      const now = Date.now();
      for (const [k, v] of cache) if (v.until <= now) cache.delete(k);
      const until = Math.min(scopedTokenExpiresAt(token), now + CALLER_TOKEN_CACHE_MS);
      if (until > now) cache.set(key, { token, until });
    }
    return { ...deps.base, stdbToken: token, getScopedToken: undefined, stdbCoreModule: db, stdbTelemetryModule: db };
  };
}
