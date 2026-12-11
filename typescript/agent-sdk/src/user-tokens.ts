/**
 * User token relay — agent-side consumer.
 *
 * Agents request fresh, audience-scoped user auth tokens over the existing
 * multiplayer connection (`request_user_token` reducer) and receive grants via
 * the `my_user_token_grants` view over the PRIVATE `user_token_grant` table.
 * The view filters `agent_identity == sender` server-side — that filter is the
 * access control. A grant row is replaced per
 * `(agent, user, audience)`, so a fresh token can arrive as an update, not
 * only an insert.
 *
 * The manager keeps an in-memory cache keyed `(userIdentity|audience)` with
 * TTL eviction. When multiple clients answer one request, the freshest
 * `expires_at_ms` wins. Token values are NEVER logged.
 */

import {
  findOwnPresenceId,
  type Identity,
  type PresenceLifecycleConnectionLike,
  type SpacetimeConnections,
} from '@turbotwin/sdk';
import { getAgentPresenceId } from './multiplayer.js';

type MultiplayerConn = SpacetimeConnections['multiplayer'];

export interface IdentityLike {
  toHexString(): string;
  isEqual?(other: IdentityLike): boolean;
}

/** Row shape of `my_user_token_grants` (structural, like agent-tts's `tts_cache`
 *  access — the view is newer than the committed bindings). */
interface GrantRow {
  requestId?: bigint;
  userIdentity?: IdentityLike;
  agentIdentity?: IdentityLike;
  audience?: string;
  accessToken?: string;
  expiresAtMs?: bigint | number;
}
type GrantInsertHandler = (ctx: unknown, row: GrantRow) => void;
type GrantUpdateHandler = (ctx: unknown, oldRow: GrantRow, newRow: GrantRow) => void;
interface GrantView {
  onInsert(h: GrantInsertHandler): void;
  removeOnInsert(h: GrantInsertHandler): void;
  onUpdate(h: GrantUpdateHandler): void;
  removeOnUpdate(h: GrantUpdateHandler): void;
}
/** Structural access to the view — the bindings gain `my_user_token_grants` on the next regen. */
function grantView(conn: MultiplayerConn): GrantView | undefined {
  return (conn.db as { my_user_token_grants?: GrantView }).my_user_token_grants;
}

/** Default timeout for a request→grant round trip. */
const DEFAULT_REQUEST_TIMEOUT_MS = 10_000;

/** Don't serve cached tokens within this window of their expiry. */
const EXPIRY_SKEW_MS = 10_000;

/** Sweep interval for TTL eviction of expired cache entries. */
const SWEEP_INTERVAL_MS = 60_000;

interface CachedToken {
  token: string;
  /** Unix ms expiry from the grant. */
  expiresAtMs: number;
}

interface PendingWaiter {
  resolve: (token: string | null) => void;
  timer: NodeJS.Timeout;
}

/** Cache/waiter key: `<userIdentityHex>|<audience>`. */
function tokenKey(userIdentity: IdentityLike, audience: string): string {
  return `${userIdentity.toHexString()}|${audience}`;
}

/**
 * Per-process consumer for user token grants on the multiplayer connection.
 *
 * Lazily attaches to `connections.multiplayer` and re-attaches transparently
 * when the ConnectionManager swaps in a new connection instance after a
 * reconnect (the cache survives; in-flight waiters rely on their timeout and
 * the agent re-requests on demand).
 */
export class UserTokenManager {
  private readonly connections: SpacetimeConnections;
  private readonly cache = new Map<string, CachedToken>();
  private readonly waiters = new Map<string, Set<PendingWaiter>>();
  /** The multiplayer connection instance our handlers are attached to. */
  private attachedConn: MultiplayerConn | null = null;
  private sweepTimer: NodeJS.Timeout | null = null;

  constructor(connections: SpacetimeConnections) {
    this.connections = connections;
    this.ensureAttached();
    this.sweepTimer = setInterval(() => {
      this.evictExpired();
      this.ensureAttached();
    }, SWEEP_INTERVAL_MS);
    // Don't hold the process open for the sweep.
    this.sweepTimer.unref?.();
  }

  /** Detach handlers and stop the eviction sweep. */
  stop(): void {
    if (this.sweepTimer) {
      clearInterval(this.sweepTimer);
      this.sweepTimer = null;
    }
    this.detach();
    for (const set of this.waiters.values()) {
      for (const w of set) {
        clearTimeout(w.timer);
        w.resolve(null);
      }
    }
    this.waiters.clear();
    this.cache.clear();
  }

  /**
   * Synchronous cache read. Returns the cached token for
   * `(userIdentity, audience)` if present and not within the expiry skew
   * window, else null.
   */
  getUserToken(userIdentity: IdentityLike, audience: string): string | null {
    this.ensureAttached();
    const entry = this.cache.get(tokenKey(userIdentity, audience));
    if (!entry) return null;
    if (entry.expiresAtMs - EXPIRY_SKEW_MS <= Date.now()) {
      this.cache.delete(tokenKey(userIdentity, audience));
      return null;
    }
    return entry.token;
  }

  /**
   * Emit a `request_user_token` for the target user and await the matching
   * grant (matched by `(userIdentity, audience)` — multiple answering clients
   * are fine, the freshest grant wins). Resolves null on timeout, including
   * when the reducer is rejected (e.g. target user offline) or never answered.
   */
  async requestUserToken(
    userIdentity: IdentityLike,
    sessionId: bigint,
    audience: string,
    timeoutMs: number = DEFAULT_REQUEST_TIMEOUT_MS,
    presenceId?: bigint,
  ): Promise<string | null> {
    this.ensureAttached();
    const multiplayer = this.connections.multiplayer;
    if (!multiplayer) {
      console.warn('[agent-sdk] requestUserToken: no multiplayer connection');
      return null;
    }

    // Before joinMultiplayer (a new instance waiting for its predecessor) our
    // identity's presence row already exists, and the relay accepts it.
    const pid =
      presenceId ??
      getAgentPresenceId(this.connections) ??
      findOwnPresenceId(multiplayer as unknown as PresenceLifecycleConnectionLike);
    if (pid == null) {
      console.warn('[agent-sdk] requestUserToken: agent has no presence row (joinMultiplayer first)');
      return null;
    }

    const key = tokenKey(userIdentity, audience);

    const grantPromise = new Promise<string | null>((resolve) => {
      const waiter: PendingWaiter = {
        resolve,
        timer: setTimeout(() => {
          this.waiters.get(key)?.delete(waiter);
          console.warn(`[agent-sdk] requestUserToken: timed out after ${timeoutMs}ms (audience=${audience})`);
          resolve(null);
        }, timeoutMs),
      };
      let set = this.waiters.get(key);
      if (!set) {
        set = new Set();
        this.waiters.set(key, set);
      }
      set.add(waiter);
    });

    // Fire the reducer but never await it: the SDK neither answers nor rejects
    // a call whose socket closes, so awaiting it outlived the waiter's timeout
    // forever and wedged the chat turn (and the session queue behind it). The
    // waiter's timer is the bound.
    void (async () => {
      try {
        await multiplayer.reducers.requestUserToken({
          presenceId: pid,
          sessionId,
          // `IdentityLike` is the structural shape this module's public API accepts;
          // the reducer wants the nominal `Identity` class. The runtime value IS an
          // Identity (it comes from a bindings row via AgentCallContext.senderIdentity)
          // — this is a nominal/structural gap, not an unknown value, so narrow it
          // rather than reaching for `any`.
          userIdentity: userIdentity as unknown as Identity,
          audience,
        });
      } catch (err) {
        const msg = err instanceof Error ? err.message : String(err);
        console.warn(`[agent-sdk] requestUserToken reducer failed (audience=${audience}): ${msg}`);
        // Fall through — the waiter resolves on timeout, or earlier if another
        // client pushes an unsolicited grant.
      }
    })();

    return grantPromise;
  }

  /**
   * Cache-get-or-request convenience: returns a cached token immediately,
   * otherwise round-trips a request.
   */
  async getOrRequestUserToken(
    userIdentity: IdentityLike,
    sessionId: bigint,
    audience: string,
    timeoutMs: number = DEFAULT_REQUEST_TIMEOUT_MS,
    presenceId?: bigint,
  ): Promise<string | null> {
    const cached = this.getUserToken(userIdentity, audience);
    if (cached) return cached;
    return this.requestUserToken(userIdentity, sessionId, audience, timeoutMs, presenceId);
  }

  // -------------------------------------------------------------------------
  // Internals
  // -------------------------------------------------------------------------

  /**
   * Attach the grant handlers + `my_user_token_grants` subscription to the
   * current multiplayer connection, re-attaching if the ConnectionManager
   * replaced the instance after a reconnect.
   */
  private ensureAttached(): void {
    const multiplayer = this.connections.multiplayer;
    if (!multiplayer || multiplayer === this.attachedConn) return;

    this.detach();

    try {
      const view = grantView(multiplayer);
      if (!view) throw new Error('my_user_token_grants view missing from multiplayer bindings');
      // A re-grant for the same (agent, user, audience) REPLACES the row —
      // the server deletes the old one and inserts a new grant_id, so it may
      // arrive as insert or (PK'd view) as update. Handle both.
      view.onInsert(this.onGrantInsert);
      view.onUpdate(this.onGrantUpdate);
      this.attachedConn = multiplayer;
    } catch (err) {
      console.warn('[agent-sdk] UserTokenManager: could not attach grant handler:', err);
      return;
    }

    // The view is server-filtered to grants addressed to this identity; no
    // client-side WHERE needed (and none would be a security boundary).
    try {
      multiplayer
        .subscriptionBuilder()
        .onError((...args: unknown[]) => {
          const error = args.length > 1 ? args[1] : args[0];
          console.warn('[agent-sdk] my_user_token_grants subscription error:', error);
        })
        .subscribe(['SELECT * FROM my_user_token_grants']);
    } catch (err) {
      console.warn('[agent-sdk] UserTokenManager: grant subscription failed:', err);
    }
  }

  private detach(): void {
    const prev = this.attachedConn;
    if (!prev) return;
    try {
      const view = grantView(prev);
      view?.removeOnInsert(this.onGrantInsert);
      view?.removeOnUpdate(this.onGrantUpdate);
    } catch {
      // Old connection may already be torn down.
    }
    this.attachedConn = null;
  }

  private onGrantUpdate = (ctx: unknown, _oldRow: GrantRow, row: GrantRow): void => this.onGrantInsert(ctx, row);

  /** Bound handler so removeOnInsert works across re-attachments. */
  private onGrantInsert = (_ctx: unknown, row: GrantRow): void => {
    try {
      const multiplayer = this.connections.multiplayer;
      const myIdentity = multiplayer?.identity;

      // The view already scopes rows to this agent; this is a sanity check, not
      // the access control.
      if (myIdentity && row.agentIdentity && !row.agentIdentity.isEqual?.(myIdentity)) return;

      const userIdentity: IdentityLike | undefined = row.userIdentity;
      const audience: string | undefined = row.audience;
      const token: string | undefined = row.accessToken;
      const expiresAtMs = Number(row.expiresAtMs ?? 0);
      if (!userIdentity || !audience || !token) return;
      // Grants persist now, so the view replays its whole result set on every
      // (re)subscribe — an expired leftover must never resolve a waiter.
      if (expiresAtMs - EXPIRY_SKEW_MS <= Date.now()) return;

      const key = tokenKey(userIdentity, audience);

      // Freshest expiry wins when multiple clients answer.
      const existing = this.cache.get(key);
      if (!existing || expiresAtMs > existing.expiresAtMs) {
        this.cache.set(key, { token, expiresAtMs });
      }

      // Resolve any pending request waiters for this (user, audience).
      const set = this.waiters.get(key);
      if (set) {
        this.waiters.delete(key);
        for (const w of set) {
          clearTimeout(w.timer);
          w.resolve(token);
        }
      }

      // Never log token values.
      console.log(`[agent-sdk] user token grant received (audience=${audience}, request=${row.requestId})`);
    } catch (err) {
      console.warn('[agent-sdk] UserTokenManager: error handling grant:', err);
    }
  };

  private evictExpired(): void {
    const now = Date.now();
    for (const [key, entry] of this.cache) {
      if (entry.expiresAtMs - EXPIRY_SKEW_MS <= now) this.cache.delete(key);
    }
  }
}

// ---------------------------------------------------------------------------
// Manager per connections object (one per agent runtime; several runners in
// one process each get their own)
// ---------------------------------------------------------------------------

/** A Map, not a WeakMap: getCallerToken needs "the only manager", and the sweep timer holds each key alive anyway. */
const managers = new Map<object, UserTokenManager>();

/**
 * Get (or lazily create) the UserTokenManager bound to a connections object.
 * {@link getCallerToken} picks the manager of the agent that owns the current
 * turn, or the process's only manager.
 */
export function getUserTokenManager(connections: SpacetimeConnections): UserTokenManager {
  let mgr = managers.get(connections as unknown as object);
  if (!mgr) {
    mgr = new UserTokenManager(connections);
    managers.set(connections as unknown as object, mgr);
  }
  return mgr;
}

/** Stop and forget the manager of `connections` (AgentRunner.stop). */
export function disposeUserTokenManager(connections: SpacetimeConnections): void {
  managers.get(connections as unknown as object)?.stop();
  managers.delete(connections as unknown as object);
}

/**
 * Resolve a fresh token for the CALLER of the current agent invocation —
 * the chat message sender carried ambiently via `AgentCallContext`
 * (cache-get-or-request). Returns null outside an agent context, when the
 * context has no sender, or on timeout.
 *
 * This is what audience-scoped tools call (e.g. the Databricks data tool);
 * the token never appears in LLM-visible tool arguments.
 */
export async function getCallerToken(
  audience: string,
  timeoutMs: number = DEFAULT_REQUEST_TIMEOUT_MS,
): Promise<string | null> {
  // Imported lazily to avoid a module cycle (base-agent imports this module).
  const { getCurrentAgentContext } = await import('./base-agent.js');
  const ctx = getCurrentAgentContext();
  if (!ctx?.senderIdentity) return null;
  const owner = ctx.agentConnections as unknown as object | undefined;
  // A context without agentConnections takes the process's only manager: right for a process
  // with one runner. A process that runs several runners must set agentConnections on every
  // context it enters (AgentRunner does). Otherwise a token request gets no manager (null),
  // or, once only one runner is left, that runner's manager, which may serve another org.
  const mgr = owner ? managers.get(owner) : managers.size === 1 ? managers.values().next().value : undefined;
  if (!mgr) return null;
  return mgr.getOrRequestUserToken(
    ctx.senderIdentity as IdentityLike,
    ctx.sessionId,
    audience,
    timeoutMs,
    ctx.presenceId ?? undefined,
  );
}
