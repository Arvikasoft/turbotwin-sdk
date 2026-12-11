/**
 * The Realtime branch of synthesizeOpenAiPcm: gpt-realtime-2.1-mini runs
 * only on the Realtime API, so a sentence becomes one WebSocket session whose
 * base64 audio deltas are joined into the same s16le 24 kHz PCM the
 * /v1/audio/speech path returns. Offline: a fake WebSocket replays the server.
 * The live checks (verbatim reading, real format, voices) run apart from
 * this suite, against the real API.
 */
import { describe, it, expect, vi, beforeEach, afterEach } from 'vite-plus/test';
import { makeTtsCacheKey, pcmDurationMs, realtimeTtsTimeoutMs, synthesizeOpenAiPcm } from '../tts-openai.js';

const KEY = 'sk-test-secret';
const CONFIG = { apiKey: KEY, model: 'gpt-realtime-2.1-mini', voice: 'marin' } as const;
const TEXT = '  Haul road 3 is   closed. ';
const NORMALIZED = 'Haul road 3 is closed.';

class FakeWebSocket {
  static last: FakeWebSocket;
  sent: { type: string; [k: string]: any }[] = [];
  closed = false;
  onopen?: () => void;
  onmessage?: (m: { data: string }) => void;
  onerror?: () => void;
  onclose?: (e: { code: number }) => void;
  constructor(
    public url: string,
    public init: { headers: Record<string, string> },
  ) {
    FakeWebSocket.last = this;
  }
  send(data: string): void {
    this.sent.push(JSON.parse(data));
  }
  close(): void {
    this.closed = true;
  }
  emit(event: object): void {
    this.onmessage?.({ data: JSON.stringify(event) });
  }
}

const SESSION_OK = {
  type: 'session.updated',
  session: { type: 'realtime', audio: { output: { format: { type: 'audio/pcm', rate: 24000 }, voice: 'marin' } } },
};
const audioDelta = (bytes: Buffer) => ({ type: 'response.output_audio.delta', delta: bytes.toString('base64') });
const done = (status: string) => ({ type: 'response.done', response: { status, usage: { output_tokens: 10 } } });

/** Start a synthesis, open the fake socket and replay `events`. */
function run(events: object[], config: typeof CONFIG = CONFIG) {
  const promise = synthesizeOpenAiPcm(config, TEXT);
  const ws = FakeWebSocket.last;
  ws.onopen?.();
  for (const event of events) ws.emit(event);
  return { promise, ws };
}

beforeEach(() => vi.stubGlobal('WebSocket', FakeWebSocket));
afterEach(() => {
  vi.restoreAllMocks();
  vi.unstubAllGlobals();
  vi.useRealTimers();
});

describe('synthesizeOpenAiPcm on a gpt-realtime model', () => {
  it('joins the audio deltas into PCM under the usual cache key', async () => {
    const a = Buffer.alloc(2400, 1);
    const b = Buffer.alloc(2400, 2);
    const { promise, ws } = run([
      SESSION_OK,
      audioDelta(a),
      { type: 'response.output_audio_transcript.delta', delta: NORMALIZED },
      audioDelta(b),
      done('completed'),
    ]);
    const out = await promise;

    expect(Buffer.from(out.audioBytes)).toEqual(Buffer.concat([a, b]));
    expect(out.durationMs).toBe(pcmDurationMs(4800));
    expect(out.cacheKey).toBe(makeTtsCacheKey('openai', 'gpt-realtime-2.1-mini', 'marin', TEXT));
    expect(out.textPreview).toBe(NORMALIZED);
    expect(ws.closed).toBe(true);

    expect(ws.url).toBe('wss://api.openai.com/v1/realtime?model=gpt-realtime-2.1-mini');
    expect(ws.init.headers.Authorization).toBe(`Bearer ${KEY}`);
    const [session, response] = ws.sent;
    expect(session).toMatchObject({
      type: 'session.update',
      session: { type: 'realtime', audio: { output: { format: { type: 'audio/pcm', rate: 24000 }, voice: 'marin' } } },
    });
    expect(response).toMatchObject({
      type: 'response.create',
      response: { conversation: 'none', output_modalities: ['audio'], input: [] },
    });
    expect(response.response.instructions.endsWith(`\n${NORMALIZED}`)).toBe(true);
  });

  it.each([
    ['warns when the transcript differs from the text, and keeps the clip', 'Sure! Haul road 3 is closed today.', 1],
    ['does not warn on a case and punctuation difference', 'haul road 3, is closed', 0],
  ])('%s', async (_label, said, warnings) => {
    const warn = vi.spyOn(console, 'warn').mockImplementation(() => {});
    const { promise } = run([
      SESSION_OK,
      audioDelta(Buffer.alloc(100)),
      { type: 'response.output_audio_transcript.delta', delta: said },
      done('completed'),
    ]);
    expect((await promise).audioBytes.length).toBe(100);
    expect(warn).toHaveBeenCalledTimes(warnings);
    if (warnings) expect(warn.mock.calls[0]![0]).toContain(`text="${NORMALIZED}" said="${said}"`);
  });

  it('rejects on a server error event, closes the socket and keeps the key out of the message', async () => {
    const { promise, ws } = run([{ type: 'error', error: { type: 'invalid_request_error', message: 'bad voice' } }]);
    const err = await promise.catch((e: Error) => e);
    expect(err).toBeInstanceOf(Error);
    expect((err as Error).message).toMatch(/bad voice/);
    expect((err as Error).message).not.toContain(KEY);
    expect(ws.closed).toBe(true);
  });

  it('rejects an unreadable server frame instead of throwing out of the listener', async () => {
    const promise = synthesizeOpenAiPcm(CONFIG, TEXT);
    const ws = FakeWebSocket.last;
    ws.onopen?.();
    expect(() => ws.onmessage?.({ data: 'not json' })).not.toThrow();
    await expect(promise).rejects.toThrow(/unreadable event/);
    expect(ws.closed).toBe(true);
  });

  it('rejects when the socket closes before response.done', async () => {
    const { promise, ws } = run([SESSION_OK, audioDelta(Buffer.alloc(100))]);
    ws.onclose?.({ code: 1006 });
    await expect(promise).rejects.toThrow(/closed \(1006\) before the response completed/);
  });

  it.each([
    ['no audio', [] as Buffer[]],
    ['an odd byte count', [Buffer.alloc(3)]],
  ])('rejects %s', async (_label, chunks) => {
    const { promise } = run([SESSION_OK, ...chunks.map(audioDelta), done('completed')]);
    await expect(promise).rejects.toThrow(/invalid PCM length/);
  });

  it.each(['failed', 'incomplete', 'cancelled'])('rejects a response that ends %s', async (status) => {
    const { promise } = run([SESSION_OK, audioDelta(Buffer.alloc(100)), done(status)]);
    await expect(promise).rejects.toThrow(new RegExp(`response ${status}`));
  });

  it.each([{ type: 'audio/pcm', rate: 16000 }, { type: 'audio/pcmu' }])(
    'rejects a session format other than PCM at 24 kHz (%o)',
    async (format) => {
      const { promise, ws } = run([
        { type: 'session.updated', session: { type: 'realtime', audio: { output: { format } } } },
      ]);
      await expect(promise).rejects.toThrow(/expected audio\/pcm at 24000 Hz/);
      expect(ws.closed).toBe(true);
    },
  );

  it('times out when the server never finishes', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    const { promise, ws } = run([SESSION_OK]);
    const settled = promise.catch((e: Error) => e);
    vi.advanceTimersByTime(realtimeTtsTimeoutMs(NORMALIZED));
    expect(((await settled) as Error).message).toMatch(/timed out/);
    expect(ws.closed).toBe(true);
  });

  it('gives a long sentence longer than 30 s before it times out', async () => {
    vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
    const promise = synthesizeOpenAiPcm(CONFIG, 'Haul road 3 is closed. '.repeat(28));
    const ws = FakeWebSocket.last;
    ws.onopen?.();
    ws.emit(SESSION_OK);
    vi.advanceTimersByTime(30_000);
    ws.emit(audioDelta(Buffer.alloc(100)));
    ws.emit(done('completed'));
    expect((await promise).audioBytes.length).toBe(100);
  });
});

describe('synthesizeOpenAiPcm on a speech model', () => {
  it('tts-1 still posts to /v1/audio/speech and opens no socket', async () => {
    const fetchMock = vi.fn(async () => new Response(new Uint8Array(480)));
    vi.stubGlobal('fetch', fetchMock);
    const ctor = vi.fn();
    vi.stubGlobal('WebSocket', ctor);

    const out = await synthesizeOpenAiPcm({ apiKey: KEY, model: 'tts-1', voice: 'nova' }, TEXT);

    expect(out.audioBytes.length).toBe(480);
    expect(ctor).not.toHaveBeenCalled();
    const [url, init] = fetchMock.mock.calls[0] as unknown as [string, RequestInit];
    expect(url).toBe('https://api.openai.com/v1/audio/speech');
    expect(JSON.parse(init.body as string)).toEqual({
      model: 'tts-1',
      input: NORMALIZED,
      voice: 'nova',
      response_format: 'pcm',
    });
  });
});
