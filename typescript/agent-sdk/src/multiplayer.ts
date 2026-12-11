/**
 * Multiplayer session helpers for agents
 *
 * Generalized version of the Turbot-specific multiplayer logic.
 * No hardcoded names, colors, or agent types.
 *
 * Note: SpacetimeDB generated bindings use snake_case table names.
 * We cast through `any` to access the table handles directly.
 */

import type { SpacetimeConnections } from '@turbotwin/sdk';
import {
  findOwnPresenceId,
  leaveAgentPresence,
  registerAgentPresence,
  startPresenceHeartbeat,
  type PresenceLifecycleConnectionLike,
} from '@turbotwin/sdk';
import { getCurrentAgentContext } from './base-agent.js';

export interface JoinMultiplayerOptions {
  /** Display name shown to other players */
  displayName: string;
  /** Avatar color (hex string, e.g. "#6366F1") */
  avatarColor: string;
  /** Agent type identifier (e.g. "turbot", "assistant") */
  agentType: string;
  /** Project ID (used for session discovery, not passed to reducer) */
  projectId?: string;
  /** Client version string */
  clientVersion?: string;
  /** Timeout in ms to wait for presence confirmation (default: 5000) */
  timeoutMs?: number;
  /** If true, verify the Default session exists after joining */
  autoJoinGeneralChat?: boolean;
  /**
   * Whether a refused heartbeat may register this connection again (default: yes). A runner
   * that is shutting down says no: a replacement instance shares the presence, and a socket
   * joining it reads to that replacement as yet another instance.
   */
  canReregister?: () => boolean;
}

/**
 * Presence per joined connection set: one entry per AgentRunner in the process,
 * keyed by the `connections` passed to `joinMultiplayer`. A Map, not a WeakMap:
 * "the only entry" needs a size, and the heartbeat holds the key alive anyway.
 * `stopHeartbeat` deletes the entry.
 */
const presence = new Map<object, { id: bigint; stop: (() => void) | null }>();

/** `connections`; else the current turn's owner; else the only entry; else none (never a guess). */
function presenceKey(connections?: object): object | undefined {
  const key = connections ?? getCurrentAgentContext()?.agentConnections;
  if (key) return key;
  // The "only entry" fits a process with one runner. With several runners, a call must pass
  // `connections` or run inside a turn: otherwise it gets none, or, once one runner is left,
  // that runner's presence.
  return presence.size === 1 ? presence.keys().next().value : undefined;
}

/**
 * Get the agent's presence ID (set after joinMultiplayer is called).
 *
 * No argument: the presence of the agent that owns the current turn, else the
 * process's only joined agent. Several runners and no turn: `null`.
 */
export function getAgentPresenceId(connections?: SpacetimeConnections): bigint | null {
  const key = presenceKey(connections);
  return (key && presence.get(key)?.id) ?? null;
}

/**
 * Join the multiplayer session as an agent
 * This makes the agent visible in the online players list
 */
export async function joinMultiplayer(
  connections: SpacetimeConnections,
  options: JoinMultiplayerOptions,
): Promise<bigint | null> {
  const { multiplayer } = connections;

  if (!multiplayer) {
    console.warn('[agent-sdk] Cannot join multiplayer: connection not available');
    return null;
  }

  const {
    displayName,
    avatarColor,
    agentType,
    clientVersion = '1.0.0',
    timeoutMs = 5000,
    autoJoinGeneralChat = false,
    canReregister = () => true,
  } = options;

  // Access db tables using snake_case names (SpacetimeDB binding convention)
  const db = multiplayer.db;
  const presenceConn = multiplayer as unknown as PresenceLifecycleConnectionLike;

  console.log(`[agent-sdk] Joining multiplayer session as "${displayName}"...`);

  try {
    // Set up a promise that resolves when we see our presence update
    const presencePromise = new Promise<bigint | null>((resolve) => {
      const timeout = setTimeout(() => {
        console.warn('[agent-sdk] Timeout waiting for presence update after registerPresence');
        resolve(null);
      }, timeoutMs);

      const checkPresence = () => {
        const presenceId = findOwnPresenceId(presenceConn);
        if (presenceId !== null) {
          clearTimeout(timeout);
          db.presence_state.removeOnInsert(checkPresence);
          db.presence_state.removeOnUpdate(checkPresence);
          resolve(presenceId);
        }
      };

      db.presence_state.onInsert(checkPresence);
      db.presence_state.onUpdate(checkPresence);

      checkPresence();
    });

    void registerAgentPresence(presenceConn, {
      displayName,
      avatarColor,
      agentType,
      clientVersion,
    }).catch((err) => console.error('[agent-sdk] registerPresence failed', err));

    const presenceId = await presencePromise;

    if (presenceId) {
      console.log(`[agent-sdk] Agent joined multiplayer successfully (presenceId=${presenceId})`);

      // Keep the presence alive. Replaces only this connection set's own entry.
      stopHeartbeat(connections);
      const entry: { id: bigint; stop: (() => void) | null } = { id: presenceId, stop: null };
      presence.set(connections, entry);
      entry.stop = startPresenceHeartbeat(presenceConn, () => presence.get(connections)?.id ?? null, {
        onError: (err) => console.warn('[agent-sdk] Heartbeat failed:', err),
        // A stall past the server's sweep drops this socket's client row: register it again.
        reregister: async () => {
          if (!canReregister()) return;
          await registerAgentPresence(presenceConn, { displayName, avatarColor, agentType, clientVersion });
        },
      });

      if (autoJoinGeneralChat) {
        // Chat is session-scoped. The Default session is the general chat —
        // register_presence already creates it automatically. Verify it exists.
        try {
          // Session table is private — use discoverable_sessions view
          const sessions = Array.from(db.discoverable_sessions.iter());
          // Org-wide Default only: every project has one too, and
          // "the first Default" would name whichever project sorted first.
          const defaultSession = sessions.find((s) => s.sessionType?.tag === 'Default' && !s.scope);
          if (defaultSession) {
            console.log(`[agent-sdk] Default session found (id=${defaultSession.sessionId}), agent can participate`);
          } else {
            console.log(`[agent-sdk] Default session not found yet — will respond when messages arrive`);
          }
        } catch (err) {
          console.warn('[agent-sdk] Could not check Default session:', err);
        }
      }

      return presenceId;
    } else {
      console.warn('[agent-sdk] Joined but could not confirm presence (isConnected may be false)');
      return null;
    }
  } catch (error) {
    console.error('[agent-sdk] Failed to join multiplayer', error);
    return null;
  }
}

/**
 * Stop the heartbeat of `connections` (default: resolved as in `getAgentPresenceId`)
 * and forget its presence, so a surviving runner becomes "the only entry".
 * AgentRunner's shutdown; not part of the package API.
 */
export function stopHeartbeat(connections?: SpacetimeConnections): void {
  const key = presenceKey(connections);
  if (!key) return;
  presence.get(key)?.stop?.();
  presence.delete(key);
}

/**
 * Leave the multiplayer session (call on shutdown)
 */
export function leaveMultiplayer(connections: SpacetimeConnections, presenceId?: bigint): void {
  const id = presenceId ?? presence.get(connections)?.id;
  stopHeartbeat(connections);
  if (!id) return;

  // Fire-and-forget, as before: this runs on shutdown paths that don't await.
  void leaveAgentPresence(connections.multiplayer as unknown as PresenceLifecycleConnectionLike, id)
    .then(() => console.log('[agent-sdk] Agent left multiplayer session'))
    .catch((error) => console.error('[agent-sdk] Failed to leave multiplayer session', error));
}

/**
 * Get all online players (including agents), optionally filtered by project
 */
/**
 * Get the org-wide Default session ID from the local cache.
 * Returns null if not found (agent may not have joined yet).
 *
 * Since chat went per-project there is one Default session per scope,
 * so "the" Default is only well-defined as the org-wide one (`scope = null`).
 * Agents are not participants of ANY Default (see `register_presence`), so this
 * stays a last-resort fallback — chat-driven tool calls carry the ambient
 * session of the message they are answering, which is how Turbot replies inside
 * a project session it was invited to.
 */
export function getDefaultSessionId(connections: SpacetimeConnections): bigint | null {
  try {
    const db = connections.multiplayer.db;
    const sessions = Array.from(db.discoverable_sessions.iter());
    const defaultSession = sessions.find((s) => s.sessionType?.tag === 'Default' && !s.scope);
    return defaultSession ? defaultSession.sessionId : null;
  } catch {
    return null;
  }
}

export function getOnlinePlayers(connections: SpacetimeConnections): Array<{
  presenceId: bigint;
  displayName: string;
  actorType: string;
  isConnected: boolean;
}> {
  const db = connections.multiplayer.db;
  const presences = Array.from(db.presence_state.iter());
  return presences
    .filter((p) => p.isConnected)
    .map((p) => ({
      presenceId: p.presenceId,
      displayName: p.displayName,
      actorType: p.actorType.tag,
      isConnected: p.isConnected,
    }));
}
