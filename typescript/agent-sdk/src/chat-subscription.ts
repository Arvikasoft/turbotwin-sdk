import type { AIMessage, BaseMessage } from '@langchain/core/messages';
import type { ChatMessageRow, Identity, SpacetimeConnections } from '@turbotwin/sdk';

// ---------------------------------------------------------------------------
// Chat subscription
// ---------------------------------------------------------------------------
//
// The multiplayer-connection half of an agent's chat handling: listening for
// incoming `my_chat_messages` rows (with the common filters) and capturing the
// id of a message the agent itself just sent. BaseAgent keeps the overridable
// `subscribeToChatMessages` / `captureOwnMessageId` / `chatContentMatches`
// methods and delegates to the functions here. `pickMissedMessages` and
// `deadPlaceholders` pick what the start pass handles from the cached rows;
// `isUnfinishedReply` (exported) tells readers of the chat which agent rows
// hold no answer.

type Multiplayer = NonNullable<SpacetimeConnections['multiplayer']>;

/** Match echoed chat content to what we sent (exact or prefix for long narration chunks). */
export function chatContentMatches(sent: string, echoed: string): boolean {
  if (sent === echoed) return true;
  const minLen = Math.min(sent.length, echoed.length);
  if (minLen >= 64) {
    return sent.slice(0, 64) === echoed.slice(0, 64);
  }
  return false;
}

export interface SubscribeToChatMessagesParams {
  /** Agent name, for log lines. */
  name: string;
  multiplayer: Multiplayer;
  /** Messages that arrive while this returns false are dropped. */
  isRunning: () => boolean;
  /**
   * Called for each message that passes the filters (not our own identity,
   * not from another agent). A rejected promise is the caller's to handle.
   */
  onMessage: (msg: any) => void;
}

/**
 * Register an `onInsert` handler on `my_chat_messages` that logs every message
 * and forwards the ones that pass the default filters to `onMessage`.
 *
 * @returns A cleanup function to remove the subscription
 */
export function subscribeToChatMessages(params: SubscribeToChatMessagesParams): () => void {
  const { name, multiplayer, isRunning, onMessage } = params;

  const handler = (_ctx: unknown, msg: any) => {
    if (!isRunning()) return;

    const senderType = msg.senderActorType?.tag ?? 'unknown';
    console.log(
      `[agent-sdk] ${name} chat received: sender=${senderType}, session=${msg.sessionId}, len=${msg.content?.length ?? 0}`,
    );

    // Filter: ignore own messages
    const myIdentity = multiplayer.identity;
    if (myIdentity && msg.senderIdentity?.isEqual?.(myIdentity)) return;

    // Filter: ignore messages from other agents
    if (senderType === 'Agent') return;

    onMessage(msg);
  };

  (multiplayer.db as any).my_chat_messages.onInsert(handler);

  return () => {
    (multiplayer.db as any).my_chat_messages.removeOnInsert(handler);
  };
}

/** The text `streamChatReply` sends first and then edits into the answer. */
export const DEFAULT_CHAT_PLACEHOLDER = '...';

// The Turbot health check keeps a copy of these two texts (its UNFINISHED and
// UNFINISHED_PREFIX) and counts them as a dead reply: change them together.
const UNFINISHED_PREFIX = 'I could not finish this answer';

/**
 * Replaces this agent's "..." placeholders that no turn will finish (first
 * start only): the process that ran the turn is gone, so nothing says what it did.
 */
export const UNFINISHED_REPLY_NOTE = `${UNFINISHED_PREFIX}. Please ask again.`;

/** An agent message that holds no answer: the "..." placeholder, or a note that replaced one. */
export function isUnfinishedReply(text: string): boolean {
  const t = text.trim();
  return t === DEFAULT_CHAT_PLACEHOLDER || t.startsWith(UNFINISHED_PREFIX);
}

/** Why a turn ended with no answer. */
export type UnfinishedReason = 'limit' | 'deadline' | 'shutdown' | 'error';

const UNFINISHED_BECAUSE: Record<UnfinishedReason, string> = {
  limit: 'I ran out of steps for one turn',
  deadline: 'I ran out of time',
  shutdown: 'I was restarted',
  error: 'an error stopped me',
};

// A restart or a fault says nothing about the question's size, so only a turn that
// ran out of steps or time is told to ask for less.
const ASK_NARROWER = 'Ask for a narrower part of it next, such as one twin or one property.';
const ASK_AGAIN = 'You can send the same question again.';
const UNFINISHED_NEXT: Record<UnfinishedReason, string> = {
  limit: ASK_NARROWER,
  deadline: ASK_NARROWER,
  shutdown: ASK_AGAIN,
  error: ASK_AGAIN,
};

// Reads and view-only actions. Anything else counts as a possible write, an agent's own
// tools included: a needless "may already be saved" costs a glance, a missing one a
// duplicate change. It goes by the tool's name, so a write tool must not take a read
// prefix (get_, list_, ...): such a tool would count as a read here.
const NO_WRITE_TOOL =
  /^(get_|list_|search_|query_|find_|read_|verify_|whats_in_|fly_|look_at_|follow_|orbit_|navigate_|highlight_|spotlight_|select_|clear_selection$|stop_camera$|render_view$)/;
const NOTE_QUESTION_CHARS = 120;
const NOTE_TOOLS_SHOWN = 4;

/**
 * The reply of a turn that could not answer, built only from what it really did:
 * the question, the tools it called, whether one of them may have written, and
 * what to ask next. `messages` is the thread's history, or null when it could not
 * be read. `question` defaults to the history's last human message.
 */
export function unfinishedTurnNote(reason: UnfinishedReason, messages: BaseMessage[] | null, question?: string): string {
  const textOf = (m?: BaseMessage) => (typeof m?.content === 'string' ? m.content : '');
  const lastHuman = messages?.filter((m) => m._getType() === 'human').at(-1);
  const asked = question ?? textOf(lastHuman);
  // A turn that failed before its first checkpoint: that last message is an earlier turn's.
  const turn = lastHuman && textOf(lastHuman) === asked ? messages!.slice(messages!.indexOf(lastHuman) + 1) : [];

  // Calls, not results: a call with no result may still be running.
  const counts = new Map<string, number>();
  for (const m of turn) {
    for (const call of (m as AIMessage).tool_calls ?? []) counts.set(call.name, (counts.get(call.name) ?? 0) + 1);
  }
  const tools = [...counts].sort((a, b) => b[1] - a[1]);

  const folded = asked.replace(/\s+/g, ' ').trim();
  const clipped = folded.length > NOTE_QUESTION_CHARS ? `${folded.slice(0, NOTE_QUESTION_CHARS)}...` : folded;
  const about = clipped ? ` while working on "${clipped}"` : '';
  const opening = `${UNFINISHED_PREFIX}: ${UNFINISHED_BECAUSE[reason]}${about}.`;
  if (messages && tools.length === 0) {
    return `${opening} I had not run any tools yet, so you can send the same question again.`;
  }

  const parts = [opening];
  if (tools.length > 0) {
    const shown = tools
      .slice(0, NOTE_TOOLS_SHOWN)
      .map(([name, n]) => `${name.replaceAll('_', ' ')} (${n} ${n === 1 ? 'time' : 'times'})`);
    const more = tools.length > NOTE_TOOLS_SHOWN ? ` and ${tools.length - NOTE_TOOLS_SHOWN} more` : '';
    parts.push(`By then I had used ${shown.join(', ')}${more}.`);
  }
  if (!messages || tools.some(([name]) => !NO_WRITE_TOOL.test(name))) {
    parts.push('A change from this turn may already be saved, so check it before you ask for it again.');
  }
  parts.push(UNFINISHED_NEXT[reason]);
  return parts.join(' ');
}

/**
 * How old a missed message can be and still get an answer at start. A fixed
 * 15 min bounds the burst of answers after a long outage; an older question
 * is stale by then.
 */
export const MISSED_CHAT_WINDOW_MICROS = 15n * 60n * 1_000_000n;

// createdAt, never messageId: ids are not ordered across the cluster.
const sentAt = (m: ChatMessageRow): bigint => m.createdAt.microsSinceUnixEpoch;

/**
 * The messages the agent missed while it was not listening: per session, the
 * newest human message (not `me`, not another agent, not empty) that is newer
 * than every row of `me` in that session (a reply or a "..." placeholder),
 * at most MISSED_CHAT_WINDOW_MICROS old, and newer than the last message
 * dispatched in that session (`dispatchedAt`, keyed by String(sessionId)).
 * At most one row per session.
 */
export function pickMissedMessages(
  rows: Iterable<ChatMessageRow>,
  me: Identity,
  nowMicros: bigint,
  dispatchedAt: ReadonlyMap<string, bigint>,
): ChatMessageRow[] {
  const lastOwn = new Map<string, bigint>();
  const lastAsk = new Map<string, ChatMessageRow>();
  for (const m of rows) {
    const key = String(m.sessionId);
    if (m.senderIdentity.isEqual(me)) {
      if (sentAt(m) > (lastOwn.get(key) ?? -1n)) lastOwn.set(key, sentAt(m));
    } else if (m.senderActorType.tag !== 'Agent' && m.content.trim()) {
      const prev = lastAsk.get(key);
      if (!prev || sentAt(m) > sentAt(prev)) lastAsk.set(key, m);
    }
  }
  return [...lastAsk].flatMap(([key, m]) =>
    sentAt(m) > (lastOwn.get(key) ?? -1n) &&
    nowMicros - sentAt(m) <= MISSED_CHAT_WINDOW_MICROS &&
    sentAt(m) > (dispatchedAt.get(key) ?? -1n)
      ? [m]
      : [],
  );
}

/**
 * The agent's own "..." placeholders that no turn will finish, newest first:
 * per session, the agent's newest row when it is still "...". An own row after a
 * "..." means the process outlived that turn: the capture fallback of
 * `streamChatReply`, its budget halt and its credits reply keep their "..." and
 * send the answer as a second message. Turns run one at a time per session.
 *
 * Three limits. A start edits at most `limit` placeholders (the rest wait for the
 * next start); only the default "..." placeholder is recognised, not a custom
 * `streamChatReply` placeholder; and only the last own row of a session counts,
 * so a dead "..." that another row of the agent followed stays as it was.
 */
export function deadPlaceholders(rows: Iterable<ChatMessageRow>, me: Identity, limit = 20): ChatMessageRow[] {
  const lastOwn = new Map<string, ChatMessageRow>();
  for (const m of rows) {
    if (!m.senderIdentity.isEqual(me)) continue;
    const prev = lastOwn.get(String(m.sessionId));
    if (!prev || sentAt(m) > sentAt(prev)) lastOwn.set(String(m.sessionId), m);
  }
  return [...lastOwn.values()]
    .filter((m) => m.content.trim() === DEFAULT_CHAT_PLACEHOLDER)
    .sort((a, b) => (sentAt(a) < sentAt(b) ? 1 : sentAt(a) > sentAt(b) ? -1 : 0))
    .slice(0, limit);
}

export interface CaptureOwnMessageIdParams {
  /** Agent name, for log lines. */
  name: string;
  multiplayer: Multiplayer;
  /** Session to match against. */
  sessionId: bigint;
  /** If provided, also match on message content (more precise in busy sessions). */
  matchContent?: string;
  /** How long to wait before giving up. */
  timeoutMs: number;
  /** Content comparison; BaseAgent passes its overridable `chatContentMatches`. */
  contentMatches: (sent: string, echoed: string) => boolean;
}

/**
 * Capture the messageId of a message we just sent by watching my_chat_messages.onInsert.
 * Registers a temporary one-shot listener, returns the messageId when our own
 * message echoes back, or null on timeout.
 */
export function captureOwnMessageId(params: CaptureOwnMessageIdParams): Promise<bigint | null> {
  const { name, multiplayer, sessionId, matchContent, timeoutMs, contentMatches } = params;

  const db = multiplayer.db as any;
  const myIdentity = multiplayer.identity;

  return new Promise((resolve) => {
    const timeout = setTimeout(() => {
      try {
        db.my_chat_messages.removeOnInsert(handler);
      } catch {
        /* best effort */
      }
      console.warn(`[agent-sdk] ${name} captureOwnMessageId: timed out after ${timeoutMs}ms (session=${sessionId})`);
      resolve(null);
    }, timeoutMs);

    const handler = (_ctx: unknown, msg: any) => {
      const senderIdentity = msg.senderIdentity ?? msg.sender_identity;
      const msgContent = msg.content ?? '';
      if (
        myIdentity &&
        senderIdentity?.isEqual?.(myIdentity) &&
        msg.sessionId === sessionId &&
        (matchContent === undefined || contentMatches(matchContent, msgContent))
      ) {
        clearTimeout(timeout);
        try {
          db.my_chat_messages.removeOnInsert(handler);
        } catch {
          /* best effort */
        }
        const id = msg.messageId ?? msg.message_id;
        console.log(`[agent-sdk] ${name} captureOwnMessageId: captured messageId=${id}`);
        resolve(id);
      }
    };

    db.my_chat_messages.onInsert(handler);
  });
}
