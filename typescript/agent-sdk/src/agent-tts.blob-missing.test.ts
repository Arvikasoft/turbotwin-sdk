/**
 * Tests for `resolveAudio` when the blob behind a cache row is gone.
 *
 * A `tts_cache` row can outlive its blob: a storage lifecycle rule or a CAS GC run deletes the clip, not the row. The
 * multiplayer module's `get_tts_download_url` presigns the row's path without looking, so the agent handed the client a
 * URL that answers 404, the client skipped the sentence, and the line stayed silent for as long as the row lived.
 *
 * `resolveAudio` now sends a HEAD to the presigned URL before it hands the URL out:
 *   - 404: the clip is gone. The line is synthesized again and uploaded again (the upload's register call updates the
 *     existing row), and the client gets the new clip's URL.
 *   - 2xx: the clip is there. Served from the cache, as before.
 *   - anything else (403, 5xx, a network error, no answer in time) tells nothing about the clip. The URL stays and
 *     nothing is synthesized: a storage hiccup must not start a burst of paid re-synthesis.
 *
 * Like agent-tts.prewarm.test.ts, the network seams of an AgentTts (row lookup, presign, touch, synthesis) are
 * stubbed and `fetch` is replaced, so the assertions are about what storage is asked and what the client gets.
 * Unlike it, the instance comes from the real constructor, so the memo of clips found exists as in production: a
 * bare `Object.create(AgentTts.prototype)` instance skips the field initializers and has no `blobVerifiedAt`.
 */
import { afterEach, describe, expect, it, vi } from 'vite-plus/test';
import { AgentTts } from './agent-tts.js';
import { makeTtsCacheKey, TTS_PROVIDER } from './tts-openai.js';

const keyOf = (sentence: string) => makeTtsCacheKey(TTS_PROVIDER, 'tts-1', 'nova', sentence);
const SENTENCE = 'Mind the gap.';
const KEY = keyOf(SENTENCE);

/** The signature of a presigned URL is a bearer credential: no log line may carry it. ("notareal" is gitleaks' stopword.) */
const SIG = 'notareal-sas-signature';
/** The URL the module presigns for `key`; `n` tells the presigns of one key apart. */
const presigned = (key: string, n: number) =>
  `https://store.example/tts-audio/org/${key}?sv=2022-11-02&se=2026-10-20T12%3A00%3A00Z&sp=r&sig=${SIG}${n}`;
/** The same URL as the logs may show it: no query. */
const redacted = (key: string) => `https://store.example/tts-audio/org/${key}`;

type Head = (url: string, init: RequestInit) => Response | Promise<Response>;
function status(code: number): Head {
  return () => new Response(null, { status: code });
}
/** A fetch that fails the way undici does when the connection drops. */
const connectionReset: Head = () => {
  throw new TypeError('fetch failed', { cause: Object.assign(new Error('read ECONNRESET'), { code: 'ECONNRESET' }) });
};
/** A HEAD that is never answered; like fetch, it rejects when the signal aborts. */
const hang: Head = (_url, init) =>
  new Promise((_resolve, reject) => {
    init.signal?.addEventListener('abort', () => reject(init.signal!.reason));
  });

function makeTts(head: Head) {
  const tts = new AgentTts(
    'test-agent',
    { enabled: true, apiKey: 'test-key', model: 'tts-1', voice: 'nova' },
    {} as any,
    async () => true,
    () => {},
  ) as any;

  const heads: { url: string; init: RequestInit }[] = [];
  const touched: string[] = [];
  const synthesized: string[] = [];
  const presigns = new Map<string, number>();

  // The row exists and is blob-backed (the lookup is the seam resolveAudio and prewarmTexts share).
  tts.lookupCachedAudio = async () => ({ durationMs: 1200, hasInlineBytes: false, audioBytes: new Uint8Array(0) });
  tts.presignTtsDownloadUrl = async (_presenceId: bigint, key: string) => {
    const n = (presigns.get(key) ?? 0) + 1;
    presigns.set(key, n);
    return presigned(key, n);
  };
  tts.touchCache = async (_presenceId: bigint, key: string) => {
    touched.push(key);
  };
  tts.synthesizeAndStore = async (_presenceId: bigint, sentence: string) => {
    synthesized.push(sentence);
    return {
      cacheKey: keyOf(sentence),
      durationMs: 900,
      audioBytes: new Uint8Array(2),
      textPreview: sentence,
      offloaded: true,
    };
  };

  vi.stubGlobal('fetch', async (url: string, init: RequestInit) => {
    heads.push({ url, init });
    return head(url, init);
  });

  return { tts, heads, touched, synthesized };
}

afterEach(() => {
  vi.unstubAllGlobals();
  vi.useRealTimers();
  vi.restoreAllMocks();
});

describe('resolveAudio: the blob behind a cache row is gone', () => {
  it("a 404 on the HEAD means the clip is gone: the line is synthesized again and gets the new clip's URL", async () => {
    const { tts, heads, touched, synthesized } = makeTts(status(404));

    const audio = await tts.resolveAudio(1n, SENTENCE);

    // The client gets the NEW clip's URL (the second presign), not the dead one (the first).
    expect(audio).toEqual({
      source: 'openai',
      downloadUrl: presigned(KEY, 2),
      audioBytes: new Uint8Array(0),
      durationMs: 900,
    });
    // Synthesized again; the row is not touched (the upload's register call bumps it).
    expect(synthesized).toEqual([SENTENCE]);
    expect(touched).toEqual([]);
    // One HEAD, to the very URL the module presigned for the row.
    expect(heads).toHaveLength(1);
    expect(heads[0]!.url).toBe(presigned(KEY, 1));
    expect(heads[0]!.init.method).toBe('HEAD');
  });

  it('a 200 means the clip is there: it is served from the cache and the row is touched', async () => {
    const { tts, heads, touched, synthesized } = makeTts(status(200));

    const audio = await tts.resolveAudio(1n, SENTENCE);

    expect(heads).toHaveLength(1);
    expect(heads[0]!.url).toBe(presigned(KEY, 1));
    expect(heads[0]!.init.method).toBe('HEAD');
    expect(synthesized).toEqual([]);
    expect(touched).toEqual([KEY]);
    expect(audio).toEqual({
      source: 'cache',
      downloadUrl: presigned(KEY, 1),
      audioBytes: new Uint8Array(0),
      durationMs: 1200,
    });
  });

  const inconclusive: [string, Head][] = [
    ['a 503', status(503)],
    ['a 500', status(500)],
    ['a 403 (clock skew, an expired SAS)', status(403)],
    ['a network error', connectionReset],
  ];
  it.each(inconclusive)('%s tells nothing about the clip: the URL stays and nothing is synthesized', async (_name, head) => {
    const { tts, heads, touched, synthesized } = makeTts(head);

    const audio = await tts.resolveAudio(1n, SENTENCE);

    expect(heads).toHaveLength(1); // the question was asked
    expect(synthesized).toEqual([]);
    expect(touched).toEqual([KEY]);
    expect(audio).toMatchObject({ source: 'cache', downloadUrl: presigned(KEY, 1) });
  });

  it('a HEAD that is never answered is cut off after a few seconds, and the URL stays', async () => {
    vi.useFakeTimers();
    const { tts, touched, synthesized } = makeTts(hang);

    let audio: unknown;
    const play = tts.resolveAudio(1n, SENTENCE).then((a: unknown) => (audio = a));
    await vi.advanceTimersByTimeAsync(1_000);
    expect(audio).toBeUndefined(); // storage gets at least a second to answer
    await vi.advanceTimersByTimeAsync(9_000);
    await play;

    expect(audio).toMatchObject({ source: 'cache', downloadUrl: presigned(KEY, 1) });
    expect(synthesized).toEqual([]);
    expect(touched).toEqual([KEY]);
  });

  it('a legacy inline row has no blob: storage is not asked', async () => {
    const { tts, heads, touched } = makeTts(status(404));
    tts.lookupCachedAudio = async () => ({ durationMs: 700, hasInlineBytes: true, audioBytes: new Uint8Array([1, 2]) });

    const audio = await tts.resolveAudio(1n, SENTENCE);

    expect(heads).toEqual([]);
    expect(touched).toEqual([KEY]);
    expect(audio).toMatchObject({ source: 'cache', downloadUrl: '' });
  });

  it('a failed presign falls through to synthesis, with no URL to ask storage about', async () => {
    const { tts, heads, synthesized } = makeTts(status(404));
    tts.presignTtsDownloadUrl = async () => null;

    const audio = await tts.resolveAudio(1n, SENTENCE);

    expect(heads).toEqual([]);
    expect(synthesized).toEqual([SENTENCE]);
    expect(audio).toMatchObject({ source: 'openai', downloadUrl: '' }); // inline bytes: no URL to hand out
  });
});

describe('resolveAudio: the memo of clips found', () => {
  it('a line that plays again inside the window costs no second HEAD, and each play still touches the row', async () => {
    const { tts, heads, touched } = makeTts(status(200));

    await tts.resolveAudio(1n, SENTENCE);
    await tts.resolveAudio(1n, SENTENCE);
    const third = await tts.resolveAudio(1n, SENTENCE);

    expect(heads).toHaveLength(1);
    expect(touched).toEqual([KEY, KEY, KEY]);
    // The memo only skips the question: every play still gets a fresh presigned URL.
    expect(third).toMatchObject({ source: 'cache', downloadUrl: presigned(KEY, 3) });
  });

  it('is per line, and the clip is looked at again once the window has passed', async () => {
    vi.useFakeTimers();
    const { tts, heads } = makeTts(status(200));

    await tts.resolveAudio(1n, SENTENCE);
    await tts.resolveAudio(1n, 'Another line.');
    expect(heads.map((h) => h.url)).toEqual([presigned(KEY, 1), presigned(keyOf('Another line.'), 1)]);

    await vi.advanceTimersByTimeAsync(5 * 60_000);
    await tts.resolveAudio(1n, SENTENCE);
    expect(heads).toHaveLength(2); // five minutes on: still remembered

    await vi.advanceTimersByTimeAsync(6 * 60_000);
    await tts.resolveAudio(1n, SENTENCE);
    expect(heads).toHaveLength(3); // eleven minutes on: asked again
  });

  it('remembers neither a 404 nor an inconclusive answer: the next play asks again', async () => {
    let answer = 503;
    const { tts, heads } = makeTts(() => new Response(null, { status: answer }));

    await tts.resolveAudio(1n, SENTENCE); // 503: unknown
    answer = 404;
    await tts.resolveAudio(1n, SENTENCE); // 404: gone, synthesized again
    answer = 200;
    const audio = await tts.resolveAudio(1n, SENTENCE); // 200: there, so the third play is a cache hit

    expect(heads).toHaveLength(3);
    expect(audio).toMatchObject({ source: 'cache' });
    await tts.resolveAudio(1n, SENTENCE);
    expect(heads).toHaveLength(3); // and only a 200 is remembered
  });

  it('holds a bounded number of lines: the oldest verification goes first', async () => {
    const { tts, heads } = makeTts(status(200));

    for (let i = 0; i < 2_100; i++) await tts.resolveAudio(1n, `Line ${i}.`);
    expect(heads).toHaveLength(2_100);

    await tts.resolveAudio(1n, 'Line 2099.'); // the newest is still remembered
    expect(heads).toHaveLength(2_100);
    await tts.resolveAudio(1n, 'Line 0.'); // the oldest was pushed out
    expect(heads).toHaveLength(2_101);
  });
});

describe('resolveAudio: logging', () => {
  it('names the gone clip without its query, and never writes a SAS, not even from a fetch error that quotes the URL', async () => {
    const logged: string[] = [];
    for (const level of ['log', 'info', 'warn', 'error'] as const) {
      vi.spyOn(console, level).mockImplementation((...args: unknown[]) => {
        logged.push(args.map(String).join(' '));
      });
    }

    for (const head of [
      status(404),
      status(503),
      (url: string) => {
        // undici quotes the URL when it cannot be used, query included.
        throw new TypeError(`Failed to parse URL from ${url}`);
      },
    ] as Head[]) {
      const { tts } = makeTts(head);
      await tts.resolveAudio(1n, SENTENCE);
    }

    // The gone clip is named by origin and path, so an operator can find it ...
    expect(logged.some((line) => line.includes(redacted(KEY)))).toBe(true);
    // ... and nothing carries the signature or the query.
    for (const line of logged) {
      expect(line).not.toContain(SIG);
      expect(line).not.toContain('sig=');
      expect(line).not.toContain('?sv=');
    }
  });
});
