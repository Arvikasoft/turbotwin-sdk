/**
 * Chat subscription: the incoming-message filters, the capture of the agent's
 * own message id, and the start pass that finds missed messages and dead
 * placeholders in the cache. The first two lived inside `BaseAgent` with no
 * direct test.
 *
 * The multiplayer connection is faked with a `my_chat_messages` table that keeps
 * its `onInsert` handlers, so a test can "insert" a row by calling `emit`.
 */
import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import {
  MISSED_CHAT_WINDOW_MICROS,
  captureOwnMessageId,
  chatContentMatches,
  deadPlaceholders,
  pickMissedMessages,
  subscribeToChatMessages,
} from '../chat-subscription.js';

type Handler = (ctx: unknown, msg: any) => void;

function fakeMultiplayer(myIdentity: unknown = { id: 'me', isEqual: (o: any) => o?.id === 'me' }) {
  const handlers = new Set<Handler>();
  const multiplayer: any = {
    identity: myIdentity,
    db: {
      my_chat_messages: {
        onInsert: (h: Handler) => {
          handlers.add(h);
        },
        removeOnInsert: (h: Handler) => {
          handlers.delete(h);
        },
      },
    },
  };
  const emit = (msg: any) => {
    for (const h of [...handlers]) h(undefined, msg);
  };
  return { multiplayer, emit, handlers };
}

const sender = (id: string) => ({ id, isEqual: (o: any) => o?.id === id });

describe('chatContentMatches', () => {
  it('matches identical content', () => {
    expect(chatContentMatches('hello', 'hello')).toBe(true);
  });

  it('does not match different short content', () => {
    expect(chatContentMatches('hello', 'hello!')).toBe(false);
  });

  it('matches long content on its first 64 characters (narration chunks get trimmed)', () => {
    const head = 'x'.repeat(64);
    expect(chatContentMatches(`${head}AAA`, `${head}BBB`)).toBe(true);
  });

  it('does not match long content whose first 64 characters differ', () => {
    expect(chatContentMatches('a'.repeat(80), `b${'a'.repeat(79)}`)).toBe(false);
  });

  it('does not prefix-match when one side is shorter than 64 characters', () => {
    expect(chatContentMatches('x'.repeat(63), `${'x'.repeat(63)}y`)).toBe(false);
  });
});

describe('subscribeToChatMessages', () => {
  beforeEach(() => {
    vi.spyOn(console, 'log').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.restoreAllMocks();
  });

  it('forwards a message from a user', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const onMessage = vi.fn();
    subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => true, onMessage });
    const msg = { sessionId: 7n, content: 'hi', senderActorType: { tag: 'User' }, senderIdentity: sender('u1') };
    emit(msg);
    expect(onMessage).toHaveBeenCalledTimes(1);
    expect(onMessage).toHaveBeenCalledWith(msg);
  });

  it('ignores the agent own messages', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const onMessage = vi.fn();
    subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => true, onMessage });
    emit({ sessionId: 7n, content: 'mine', senderActorType: { tag: 'User' }, senderIdentity: sender('me') });
    expect(onMessage).not.toHaveBeenCalled();
  });

  it('ignores messages from other agents', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const onMessage = vi.fn();
    subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => true, onMessage });
    emit({ sessionId: 7n, content: 'beep', senderActorType: { tag: 'Agent' }, senderIdentity: sender('other-agent') });
    expect(onMessage).not.toHaveBeenCalled();
  });

  it('forwards a message with no sender type (treated as unknown, not as an agent)', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const onMessage = vi.fn();
    subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => true, onMessage });
    emit({ sessionId: 7n, content: 'hi' });
    expect(onMessage).toHaveBeenCalledTimes(1);
  });

  it('drops messages while the agent is not running', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const onMessage = vi.fn();
    let running = false;
    subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => running, onMessage });
    const msg = { sessionId: 7n, content: 'hi', senderActorType: { tag: 'User' }, senderIdentity: sender('u1') };
    emit(msg);
    expect(onMessage).not.toHaveBeenCalled();
    running = true;
    emit(msg);
    expect(onMessage).toHaveBeenCalledTimes(1);
  });

  it('logs every received message, filtered or not, by length and never by content', () => {
    const { multiplayer, emit } = fakeMultiplayer();
    subscribeToChatMessages({ name: 'bot', multiplayer, isRunning: () => true, onMessage: vi.fn() });
    emit({ sessionId: 3n, content: 'abcd', senderActorType: { tag: 'Agent' } });
    const calls = vi.mocked(console.log).mock.calls;
    expect(calls.some((args) => args.some((a) => typeof a === 'string' && a.includes('len=4')))).toBe(true);
    expect(JSON.stringify(calls, (_k, v) => (typeof v === 'bigint' ? String(v) : v))).not.toContain('abcd');
  });

  it('the returned cleanup removes the handler', () => {
    const { multiplayer, emit, handlers } = fakeMultiplayer();
    const onMessage = vi.fn();
    const unsubscribe = subscribeToChatMessages({ name: 't', multiplayer, isRunning: () => true, onMessage });
    expect(handlers.size).toBe(1);
    unsubscribe();
    expect(handlers.size).toBe(0);
    emit({ sessionId: 7n, content: 'hi', senderActorType: { tag: 'User' } });
    expect(onMessage).not.toHaveBeenCalled();
  });
});

describe('captureOwnMessageId', () => {
  beforeEach(() => {
    vi.useFakeTimers();
    vi.spyOn(console, 'log').mockImplementation(() => {});
    vi.spyOn(console, 'warn').mockImplementation(() => {});
  });
  afterEach(() => {
    vi.useRealTimers();
    vi.restoreAllMocks();
  });

  const params = (multiplayer: any, over: Record<string, unknown> = {}) => ({
    name: 't',
    multiplayer,
    sessionId: 7n,
    timeoutMs: 3000,
    contentMatches: chatContentMatches,
    ...over,
  });

  it('resolves with the id of our own echoed message and removes the listener', async () => {
    const { multiplayer, emit, handlers } = fakeMultiplayer();
    const p = captureOwnMessageId(params(multiplayer, { matchContent: 'hello' }));
    expect(handlers.size).toBe(1);
    emit({ sessionId: 7n, content: 'hello', senderIdentity: sender('me'), messageId: 42n });
    await expect(p).resolves.toBe(42n);
    expect(handlers.size).toBe(0);
  });

  it('skips other senders, other sessions and other content', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const p = captureOwnMessageId(params(multiplayer, { matchContent: 'hello' }));
    emit({ sessionId: 7n, content: 'hello', senderIdentity: sender('someone'), messageId: 1n });
    emit({ sessionId: 8n, content: 'hello', senderIdentity: sender('me'), messageId: 2n });
    emit({ sessionId: 7n, content: 'other', senderIdentity: sender('me'), messageId: 3n });
    emit({ sessionId: 7n, content: 'hello', senderIdentity: sender('me'), messageId: 4n });
    await expect(p).resolves.toBe(4n);
  });

  it('without matchContent the first own message in the session wins', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const p = captureOwnMessageId(params(multiplayer));
    emit({ sessionId: 7n, content: 'anything', senderIdentity: sender('me'), messageId: 9n });
    await expect(p).resolves.toBe(9n);
  });

  it('reads snake_case rows (sender_identity, message_id)', async () => {
    const { multiplayer, emit } = fakeMultiplayer();
    const p = captureOwnMessageId(params(multiplayer));
    emit({ sessionId: 7n, content: 'x', sender_identity: sender('me'), message_id: 11n });
    await expect(p).resolves.toBe(11n);
  });

  it('resolves null on timeout, warns and removes the listener', async () => {
    const { multiplayer, handlers } = fakeMultiplayer();
    const p = captureOwnMessageId(params(multiplayer, { timeoutMs: 500 }));
    await vi.advanceTimersByTimeAsync(500);
    await expect(p).resolves.toBeNull();
    expect(handlers.size).toBe(0);
    expect(console.warn).toHaveBeenCalledWith('[agent-sdk] t captureOwnMessageId: timed out after 500ms (session=7)');
  });

  it('never matches when the connection has no identity', async () => {
    const { multiplayer, emit } = fakeMultiplayer(null);
    const p = captureOwnMessageId(params(multiplayer, { timeoutMs: 100 }));
    emit({ sessionId: 7n, content: 'x', senderIdentity: sender('me'), messageId: 1n });
    await vi.advanceTimersByTimeAsync(100);
    await expect(p).resolves.toBeNull();
  });
});

const MIN = 60n * 1_000_000n;
const NOW = 1_000_000n * MIN;
// A fake identity: the helpers call only isEqual.
const me: any = sender('me');

/** A cached my_chat_messages row, `ago` micros before NOW. */
const chatRow = (ago: bigint, over: Record<string, unknown> = {}): any => ({
  messageId: 1n,
  sessionId: 7n,
  senderIdentity: sender('u1'),
  senderActorType: { tag: 'User' },
  content: 'how many trucks?',
  createdAt: { microsSinceUnixEpoch: NOW - ago },
  ...over,
});
const own = (ago: bigint, content: string, over: Record<string, unknown> = {}) =>
  chatRow(ago, { senderIdentity: me, senderActorType: { tag: 'Agent' }, content, ...over });

const pick = (rows: any[], dispatchedAt = new Map<string, bigint>()) => pickMissedMessages(rows, me, NOW, dispatchedAt);

describe('pickMissedMessages', () => {
  it('picks a recent human message that has no reply', () => {
    const ask = chatRow(2n * MIN);
    expect(pick([ask])).toEqual([ask]);
  });

  it('skips a question the agent already answered', () => {
    expect(pick([chatRow(3n * MIN), own(2n * MIN, 'There are 12.')])).toEqual([]);
  });

  it('skips a question with a newer "..." placeholder (that turn started)', () => {
    expect(pick([chatRow(3n * MIN), own(2n * MIN, '...')])).toEqual([]);
  });

  it('picks a question that is newer than the last own row', () => {
    const ask = chatRow(2n * MIN, { content: 'and loaders?' });
    expect(pick([chatRow(10n * MIN), own(5n * MIN, 'There are 12.'), ask])).toEqual([ask]);
  });

  it('skips a message older than the window', () => {
    const edge = chatRow(MISSED_CHAT_WINDOW_MICROS);
    expect(pick([edge])).toEqual([edge]);
    expect(pick([chatRow(MISSED_CHAT_WINDOW_MICROS + 1n)])).toEqual([]);
    expect(pick([chatRow(20n * MIN)])).toEqual([]);
  });

  it("skips another agent's message, its own message, and an empty message", () => {
    expect(pick([chatRow(2n * MIN, { senderActorType: { tag: 'Agent' }, senderIdentity: sender('bot') })])).toEqual([]);
    expect(pick([chatRow(2n * MIN, { senderIdentity: me })])).toEqual([]);
    expect(pick([chatRow(2n * MIN, { content: '   ' })])).toEqual([]);
  });

  it('skips a message that is not newer than the last one dispatched in its session', () => {
    const ask = chatRow(2n * MIN);
    const at = ask.createdAt.microsSinceUnixEpoch;
    expect(pick([ask], new Map([['7', at]]))).toEqual([]);
    expect(pick([ask], new Map([['7', at + 1n]]))).toEqual([]);
    expect(pick([ask], new Map([['8', at]]))).toEqual([ask]);
    expect(pick([ask], new Map([['7', at - 1n]]))).toEqual([ask]);
  });

  it('picks only the newest message of a session, by send time and not by message id', () => {
    const newest = chatRow(2n * MIN, { messageId: 1n, content: 'b' });
    expect(pick([chatRow(4n * MIN, { messageId: 9n, content: 'a' }), newest])).toEqual([newest]);
  });

  it('picks one message per session', () => {
    const a = chatRow(2n * MIN, { sessionId: 7n });
    const b = chatRow(3n * MIN, { sessionId: 8n });
    expect(pick([a, b, own(1n * MIN, 'hi', { sessionId: 9n })])).toEqual([a, b]);
  });
});

describe('deadPlaceholders', () => {
  it('returns own "..." rows newest first, and ignores real replies and other senders', () => {
    const older = own(9n * MIN, '...', { messageId: 1n });
    const newer = own(3n * MIN, ' ... ', { messageId: 2n, sessionId: 8n });
    const rows = [older, own(5n * MIN, 'There are 12.', { sessionId: 9n }), chatRow(4n * MIN, { content: '...' }), newer];
    expect(deadPlaceholders(rows, me)).toEqual([newer, older]);
  });

  it('leaves a "..." that a later own row follows: the answer landed as a second message', () => {
    // streamChatReply's capture fallback keeps its "..." and sends the answer (or a halt reply) after it.
    expect(deadPlaceholders([chatRow(3n * MIN), own(2n * MIN, '...'), own(1n * MIN, 'There are 12.')], me)).toEqual([]);
    // The user asked again while that turn ran.
    const rows = [
      chatRow(4n * MIN),
      own(3n * MIN, '...'),
      chatRow(2n * MIN, { content: 'and loaders?' }),
      own(1n * MIN, '12.'),
    ];
    expect(deadPlaceholders(rows, me)).toEqual([]);
    // Only the last own row of a session can be dead.
    const last = own(1n * MIN, '...', { messageId: 3n });
    expect(
      deadPlaceholders([own(5n * MIN, '...', { messageId: 1n }), own(4n * MIN, '12.'), chatRow(2n * MIN), last], me),
    ).toEqual([last]);
  });

  it('caps the result', () => {
    const rows = Array.from({ length: 25 }, (_, i) =>
      own(BigInt(i + 1) * MIN, '...', { messageId: BigInt(i), sessionId: BigInt(i) }),
    );
    const dead = deadPlaceholders(rows, me);
    expect(dead).toHaveLength(20);
    expect(dead[0].messageId).toBe(0n);
    expect(deadPlaceholders(rows, me, 2).map((r) => r.messageId)).toEqual([0n, 1n]);
  });
});
