/**
 * Multiplayer presence lifecycle for MCP server.
 *
 * Two modes, selected at startup via `TT_MCP_AGENT_MODE`:
 *
 * 1. User mode (default): the MCP server runs on a user's machine alongside
 *    their webclient or UE5 client. Same WorkOS identity → same SpacetimeDB
 *    identity. The webclient/UE owns the presence row + heartbeat; we just
 *    look it up so tools that need a presence_id (e.g., agent_*) can use it.
 *    This is what Claude Code does.
 *
 * 2. Agent mode (TT_MCP_AGENT_MODE=1): the MCP server runs as a service
 *    identity (e.g., onboarding agent in Docker) with no user client behind
 *    it. We register a fresh ActorType::Agent presence and heartbeat it
 *    ourselves.
 */

import type { ConnectionManager, SpacetimeConnections } from '@turbotwin/sdk';
import { findOwnPresenceId, leaveAgentPresence, registerAgentPresence, startPresenceHeartbeat, type PresenceLifecycleConnectionLike } from '@turbotwin/sdk';

let _presenceId: bigint | null = null;
let _stopHeartbeat: (() => void) | null = null;
let _presenceListeners: Array<(id: bigint | null) => void> = [];
/** The table the watcher listens on, and its listener, so a re-bind removes it. */
let _watched: { table: any; recompute: () => void } | null = null;
/** Managers whose multiplayer reconnects re-bind the watcher (one callback each: the manager has no off). */
const _reconnectManagers = new WeakSet<object>();

export interface MultiplayerOptions {
  displayName?: string;
  avatarColor?: string;
  projectId?: string;
  /** Re-bind the presence watcher when this manager reconnects multiplayer (a new connection object). */
  connectionManager?: Pick<ConnectionManager, 'onReconnect' | 'getConnections'>;
}

/**
 * Get the current presence ID (may be null if no presence row exists yet).
 */
export function getPresenceId(): bigint | null {
  return _presenceId;
}

/**
 * Subscribe to presence-id changes. Fires when our presence row appears,
 * disappears, or its is_connected flag flips. Returns an unsubscribe fn.
 */
export function subscribeToPresenceChanges(cb: (id: bigint | null) => void): () => void {
  _presenceListeners.push(cb);
  // Fire immediately so the subscriber syncs with current state.
  try {
    cb(_presenceId);
  } catch {
    /* swallow listener errors */
  }
  return () => {
    _presenceListeners = _presenceListeners.filter((l) => l !== cb);
  };
}

function isAgentMode(): boolean {
  const v = process.env.TT_MCP_AGENT_MODE;
  return v === '1' || v?.toLowerCase() === 'true';
}

function setPresenceId(newId: bigint | null): void {
  if (_presenceId === newId) return;
  _presenceId = newId;
  for (const l of _presenceListeners) {
    try {
      l(newId);
    } catch {
      /* swallow listener errors */
    }
  }
}

/**
 * Permanently watch presence_state for our identity. Updates _presenceId
 * (and fires subscribers) whenever a matching row appears, its connection
 * state flips, or it gets removed. Replaces the old timeout-based wait —
 * the user can open their webclient/UE *after* Claude Code starts and we
 * still pick up their presence as soon as it lands.
 */
function startPresenceWatcher(multiplayer: PresenceLifecycleConnectionLike): void {
  stopPresenceWatcher();
  const table = (multiplayer.db as any).presence_state;
  const recompute = (): void => {
    setPresenceId(findOwnPresenceId(multiplayer));
  };
  table.onInsert(recompute);
  table.onUpdate(recompute);
  table.onDelete(recompute);
  _watched = { table, recompute };
  recompute();
}

function stopPresenceWatcher(): void {
  if (!_watched) return;
  const { table, recompute } = _watched;
  _watched = null;
  table.removeOnInsert?.(recompute);
  table.removeOnUpdate?.(recompute);
  table.removeOnDelete?.(recompute);
}

/**
 * Join multiplayer.
 *
 * In user mode, inherits the existing presence row owned by the user's
 * webclient/UE. In agent mode, registers a fresh Agent presence and
 * heartbeats it.
 */
export async function joinMultiplayer(connections: SpacetimeConnections, options?: MultiplayerOptions): Promise<bigint | null> {
  const { multiplayer } = connections;
  if (!multiplayer) {
    console.warn('[mcp] Cannot join multiplayer: connection not available');
    return null;
  }

  const presenceConn = multiplayer as unknown as PresenceLifecycleConnectionLike;
  startPresenceWatcher(presenceConn);
  // A reconnect gives a new connection whose cache the old listeners never see.
  const cm = options?.connectionManager;
  if (cm && !_reconnectManagers.has(cm)) {
    _reconnectManagers.add(cm);
    cm.onReconnect((module) => {
      const mp = cm.getConnections()?.multiplayer;
      if (module === 'multiplayer' && mp) startPresenceWatcher(mp as unknown as PresenceLifecycleConnectionLike);
    });
  }

  if (!isAgentMode()) {
    if (_presenceId !== null) {
      console.log(`[mcp] User mode: inherited presence (presenceId=${_presenceId})`);
    } else {
      console.log('[mcp] User mode: no presence yet — will attach reactively when the webclient/UE client opens a session');
    }
    return _presenceId;
  }

  // Agent mode — register a fresh Agent presence (the watcher above picks
  // it up; we just wait briefly for it to appear before starting the
  // heartbeat).
  const displayName = options?.displayName ?? 'Claude Code';
  const avatarColor = options?.avatarColor ?? '#7C3AED';
  const agentType = 'claude-code';

  console.log(`[mcp] Agent mode: registering presence as "${displayName}"...`);

  try {
    await registerAgentPresence(presenceConn, {
      displayName,
      avatarColor,
      agentType,
    });

    // Wait up to 5s for the watcher to observe our presence row.
    for (let i = 0; i < 50 && _presenceId === null; i++) {
      await new Promise((r) => setTimeout(r, 100));
    }
    if (_presenceId === null) {
      console.warn('[mcp] Could not confirm presence');
      return null;
    }
    console.log(`[mcp] Joined multiplayer (presenceId=${_presenceId})`);

    // Start heartbeat. `unref` so it never holds the CLI process open.
    // _presenceId follows is_connected, so it is null once a stall past the server's sweep
    // took this socket offline. Keep beating as the id registered here: the refusal that
    // beat gets is what registers the socket again.
    const ownId = _presenceId;
    // Each beat on the multiplayer connection of now: a reconnect replaces the one it started on.
    const current = () => (cm?.getConnections()?.multiplayer ?? presenceConn) as unknown as PresenceLifecycleConnectionLike;
    const live = {
      get identity() {
        return current().identity;
      },
      get db() {
        return current().db;
      },
      get reducers() {
        return current().reducers;
      },
    } as PresenceLifecycleConnectionLike;
    stopHeartbeat();
    _stopHeartbeat = startPresenceHeartbeat(live, () => _presenceId ?? ownId, {
      unref: true,
      onError: (err) => console.warn('[mcp] Heartbeat failed:', err),
      reregister: () => registerAgentPresence(live, { displayName, avatarColor, agentType }),
    });
    return _presenceId;
  } catch (error) {
    console.error('[mcp] Failed to join multiplayer:', error);
    return null;
  }
}

/** Stop the heartbeat interval */
function stopHeartbeat(): void {
  _stopHeartbeat?.();
  _stopHeartbeat = null;
}

/**
 * Leave the multiplayer session and stop heartbeat.
 *
 * In user mode this is a no-op for the presence row (the webclient/UE owns
 * it) — we only stop our local heartbeat (already null in user mode anyway).
 */
export async function leaveMultiplayer(connections: SpacetimeConnections): Promise<void> {
  stopHeartbeat();

  if (!_presenceId) return;

  if (!isAgentMode()) {
    // User mode: don't touch the user's presence row.
    _presenceId = null;
    return;
  }

  try {
    await leaveAgentPresence(connections.multiplayer as unknown as PresenceLifecycleConnectionLike, _presenceId);
    console.log('[mcp] Left multiplayer session');
    _presenceId = null;
  } catch (error) {
    console.error('[mcp] Failed to leave multiplayer:', error);
  }
}
