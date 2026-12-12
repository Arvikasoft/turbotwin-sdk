/**
 * Agent TTS runtime — cache index, OpenAI synthesis, Spacetime emit/store/touch.
 */

import type { SpacetimeConnections } from '@turbotwin/sdk';
import { SentenceBuffer, splitIntoSentences } from './sentence-buffer.js';
import { awaitReducer } from './tools/reducer-helpers.js';
import {
  TTS_PCM_MIME,
  TTS_PROVIDER,
  TTS_SAMPLE_RATE,
  type SynthesizedAudio,
  type TtsConfig,
  makeTtsCacheKey,
  normalizeTtsText,
  stripMarkdownForSpeech,
  synthesizeOpenAiPcm,
  ttsVoiceForModel,
} from './tts-openai.js';

/**
 * How many sentences `speakMessage` synthesizes concurrently.
 *
 * Bounded rather than "all of them": a long narration beat can hold a dozen
 * sentences, and firing every OpenAI TTS call at once risks provider rate
 * limits and a cost spike on a message the trainee may skip past. Three keeps
 * at least one clip ready while the previous plays for the sentence lengths we
 * actually narrate, without a burst.
 *
 * Emission stays strictly ordered regardless of this value — only the
 * synthesis overlaps.
 */
const TTS_SYNTH_WINDOW = 3;

/**
 * Upper bound on the HEAD that checks a cached clip still exists (`AgentTts.probeBlob`).
 * Storage answers in tens of milliseconds; past this the answer is "unknown" and the
 * cached URL goes out as it did before the check, so a slow store delays a line by
 * this much at most.
 */
const BLOB_PROBE_TIMEOUT_MS = 3_000;

/**
 * How long a clip that answered the HEAD counts as present without asking again, so a
 * line that plays often costs one HEAD per window and not one per play. The price: a
 * clip deleted inside the window still goes out as a dead URL until the window ends.
 * A lifecycle rule deletes clips in a daily sweep, so that is a rare few minutes.
 */
const BLOB_VERIFIED_MS = 10 * 60_000;

/** Most clips that memo holds; past it the oldest verification is dropped. */
const BLOB_VERIFIED_MAX = 2_000;

/**
 * What the HEAD learned about a clip. `missing` only for a 404; every answer that
 * says nothing about the clip (403, 5xx, a network error, no answer in time) is `unknown`.
 */
type BlobState = 'present' | 'missing' | 'unknown';

export interface TtsMessageRef {
  presenceId: bigint;
  sessionId: bigint;
  messageId: bigint;
}

export interface SpeakMessageParams extends TtsMessageRef {
  text: string;
  /**
   * - `emit-only`: emit audio, return immediately (narration — camera moves pace the tour)
   * - `cap`: wait up to `playbackCapMs` (default) — Q&A / short replies
   * - `full`: wait full declared audio duration
   */
  playbackMode?: 'emit-only' | 'cap' | 'full';
  playbackCapMs?: number;
}

type ReducerCaller = (label: string, fn: () => Promise<void> | void) => Promise<boolean>;

/**
 * Resolved audio for one sentence. Either `downloadUrl` is set (client downloads
 * PCM from the `tts-audio` blob and `audioBytes` is empty) OR `audioBytes` carries
 * inline PCM and `downloadUrl` is '' (legacy inline cache row, or blob storage or
 * presign unavailable — inline fallback keeps playback working).
 */
interface ResolvedAudio {
  source: 'cache' | 'openai';
  downloadUrl: string;
  audioBytes: Uint8Array;
  durationMs: number;
}

/** Resolved metadata for one cached sentence (blob-backed rows carry empty bytes). */
export interface CachedAudioMeta {
  durationMs: number;
  /** true ⇒ legacy inline row (emit bytes); false ⇒ blob-backed (presign a URL). */
  hasInlineBytes: boolean;
  audioBytes: Uint8Array;
}

/** Outcome of a {@link AgentTts.prewarmTexts} batch. */
export interface TtsPrewarmSummary {
  texts: number;
  sentences: number;
  /** Sentences already in the cache (any tier) — no OpenAI call. */
  cached: number;
  /** Sentences synthesized by this batch. */
  synthesized: number;
  /**
   * Synthesized sentences whose blob offload failed — the audio was NOT
   * persisted to tts_cache (it will re-synthesize at playback after this
   * process exits; the process-warm cache still covers this boot).
   */
  notPersisted: number;
  /** Sentences whose synthesis threw (logged; the batch continues). */
  failed: number;
  /** Total known audio duration across cached + synthesized sentences. */
  audioMs: number;
}

/**
 * A tts_cache key is a sha256 hex digest (see makeTtsCacheKey). Validated before
 * it is interpolated into the on-demand SQL lookup — belt-and-suspenders even
 * though the value is internally derived.
 */
export function isTtsCacheKey(key: string): boolean {
  return /^[a-f0-9]{64}$/.test(key);
}

/**
 * Build the on-demand `tts_cache` point-lookup query.
 *
 * MUST be `SELECT *` with no `LIMIT`: Spacetime's `conn.sql()` surface supports
 * only the restricted subscription-style subset — column projection
 * (`SELECT duration_ms, …`) and `LIMIT` are both rejected with
 * `Unsupported: SELECT …` (Spacetime uses `SAMPLE n`, not `LIMIT`). Every other query
 * in the SDK follows the `SELECT * FROM t WHERE …` idiom for this reason. The
 * original lookup shipped a projected `… LIMIT 1` query that passed against the
 * *HTTP* `/sql` endpoint (fuller SQL) but failed at runtime here, so the cache
 * never hit in prod. `cache_key` is unique, so an unbounded keyed lookup returns
 * at most one row — no `LIMIT` needed, and no risk of pulling the ~80MB table.
 */
export function buildTtsCacheLookupQuery(cacheKey: string): string {
  return `SELECT * FROM tts_cache WHERE cache_key = '${cacheKey}'`;
}

/**
 * Parse a `SELECT * FROM tts_cache WHERE cache_key=…` row into audio metadata.
 * Empty/absent `audio_bytes` ⇒ a blob-backed row (the audio lives in the
 * tts-audio blob store and is fetched via a presigned URL, not Spacetime).
 */
export function parseTtsCacheRow(rows: unknown[]): CachedAudioMeta | null {
  if (!rows || rows.length === 0) return null;
  const row = rows[0] as {
    duration_ms?: number;
    durationMs?: number;
    audio_bytes?: ArrayLike<number>;
    audioBytes?: ArrayLike<number>;
  };
  const raw = row.audio_bytes ?? row.audioBytes;
  const audioBytes =
    raw && (raw as ArrayLike<number>).length
      ? raw instanceof Uint8Array
        ? raw
        : new Uint8Array(raw as ArrayLike<number>)
      : new Uint8Array(0);
  return {
    durationMs: Number(row.duration_ms ?? row.durationMs ?? 0),
    hasInlineBytes: audioBytes.length > 0,
    audioBytes,
  };
}

export class AgentTts {
  private readonly cacheKeys = new Set<string>();
  /**
   * Process-local warm cache of resolved rows, keyed by cache key. Populated on
   * store and on a confirmed on-demand lookup, so a repeated sentence within one
   * agent process is served with zero SQL and zero synthesis.
   */
  private readonly cacheMeta = new Map<string, CachedAudioMeta>();
  /**
   * Cache key -> when a HEAD last found its clip in blob storage. Only a 2xx is
   * recorded (see `probeBlob`). Insertion order is verification order, which is what
   * lets `rememberBlob` drop the oldest entry once the memo is full.
   */
  private readonly blobVerifiedAt = new Map<string, number>();
  /** The synthesis running for each cache key (`synthesizeAndStore`); an entry leaves when its call settles. */
  private readonly inflightSynth = new Map<string, Promise<SynthesizedAudio & { offloaded: boolean }>>();
  private cacheSubscriptionCleanup: (() => void) | null = null;
  /** Per-session wall-clock time when the current TTS queue finishes playing in UE. */
  private readonly playbackUntilBySession = new Map<bigint, number>();

  /** One-shot guards so the blob-offload-unavailable fallback logs once, not per sentence. */
  private loggedNoUploadProc = false;
  private loggedNoDownloadProc = false;

  constructor(
    private readonly agentName: string,
    private readonly config: TtsConfig,
    private readonly connections: SpacetimeConnections,
    private readonly callReducer: ReducerCaller,
    private readonly onError: (err: unknown) => void,
  ) {
    // Every config path ends here, so a voice the model lacks is replaced in one place, never refused.
    this.config = { ...config, voice: ttsVoiceForModel(config.model, config.voice) };
  }

  /**
   * Strip the query string (the SAS signature is a short-lived bearer credential)
   * so a blob URL can be logged for debugging without leaking the token. Returns
   * origin + path only, or '-' for an empty/inline URL.
   */
  private static redactSas(url: string): string {
    if (!url) return '-';
    const q = url.indexOf('?');
    return q === -1 ? url : url.slice(0, q);
  }

  /**
   * Seed the warm cache index from a live `tts_cache` subscription IF one exists.
   *
   * IMPORTANT: the connection manager now EXCLUDES `tts_cache` from the agent's
   * multiplayer subscription (its `audio_bytes` column is ~80MB inline audio and
   * stalled startup ~43s). So in production this table is NOT subscribed — the
   * loop below yields zero rows and `onInsert` never fires. Cache hits are served
   * instead by the on-demand keyed lookup in `cacheLookup()`; this method stays
   * for the case where a consumer DOES subscribe a light `tts_cache` projection.
   */
  setupCacheIndex(): void {
    const { multiplayer } = this.connections;
    if (!multiplayer) return;

    const db = multiplayer.db as {
      tts_cache?: {
        iter: () => Iterable<{ cacheKey?: string; cache_key?: string }>;
        onInsert: (h: (ctx: unknown, row: unknown) => void) => void;
        removeOnInsert: (h: (ctx: unknown, row: unknown) => void) => void;
      };
    };

    if (!db.tts_cache) {
      // Expected in production: tts_cache is excluded from the subscription.
      console.log(`[agent-sdk] ${this.agentName} TTS: tts_cache not subscribed — using on-demand cache lookups`);
      return;
    }

    for (const row of db.tts_cache.iter()) {
      const key = row.cacheKey ?? row.cache_key;
      if (key) this.cacheKeys.add(key);
    }

    const onInsert = (_ctx: unknown, row: { cacheKey?: string; cache_key?: string }) => {
      const key = row.cacheKey ?? row.cache_key;
      if (key) this.cacheKeys.add(key);
    };

    db.tts_cache.onInsert(onInsert);
    this.cacheSubscriptionCleanup = () => {
      try {
        db.tts_cache!.removeOnInsert(onInsert);
      } catch {
        /* best effort */
      }
    };

    console.log(
      `[agent-sdk] ${this.agentName} TTS: cache index ready (${this.cacheKeys.size} subscribed keys; on-demand lookups otherwise)`,
    );
  }

  /**
   * On-demand point lookup for a single `tts_cache` row by key.
   *
   * This is the fix for the TTS latency regression: because `tts_cache` is
   * excluded from the multiplayer subscription (see setupCacheIndex), the live
   * in-memory index is empty and every sentence missed the cache and re-
   * synthesized via OpenAI (2-5s/sentence). A keyed SQL query returns AT MOST ONE
   * row (never the ~80MB table), so a hit presigns a download URL instead of
   * re-synthesizing. Any failure returns null and falls through to synthesis
   * (the cache is self-healing), so a lookup fault never blocks speech.
   */
  private async cacheLookup(cacheKey: string): Promise<CachedAudioMeta | null> {
    if (!isTtsCacheKey(cacheKey)) return null;
    const conn = this.connections.multiplayer as unknown as
      | { sql?: (q: string) => Promise<{ tables?: Array<{ rows?: unknown[] }> }> }
      | undefined;
    if (!conn?.sql) return null;
    try {
      const res = await conn.sql(buildTtsCacheLookupQuery(cacheKey));
      return parseTtsCacheRow(res?.tables?.[0]?.rows ?? []);
    } catch (err) {
      console.warn(
        `[agent-sdk] ${this.agentName} TTS: cache lookup failed (${cacheKey.slice(0, 8)}…): ` +
          (err instanceof Error ? err.message : String(err)),
      );
      return null;
    }
  }

  shutdown(): void {
    this.cacheSubscriptionCleanup?.();
    this.cacheSubscriptionCleanup = null;
  }

  hasCacheKey(cacheKey: string): boolean {
    return this.cacheKeys.has(cacheKey);
  }

  /** Speak full message text (narration / one-shot sendChat). */
  async speakMessage(params: SpeakMessageParams): Promise<void> {
    // Speak the words, not the Markdown syntax. The chat message keeps its
    // Markdown for on-client rendering; only the synthesized audio is stripped.
    const spokenText = stripMarkdownForSpeech(params.text);
    const sentences = splitIntoSentences(spokenText);
    if (sentences.length === 0) {
      console.log(
        `[agent-sdk] ${this.agentName} TTS: skip empty text (session=${params.sessionId}, msg=${params.messageId})`,
      );
      return;
    }

    const preview = normalizeTtsText(spokenText).slice(0, 60);
    console.log(
      `[agent-sdk] ${this.agentName} TTS: speak message session=${params.sessionId} msg=${params.messageId} ` +
        `sentences=${sentences.length} preview="${preview}${spokenText.length > 60 ? '…' : ''}"`,
    );

    const queueWaitMs = await this.awaitPlaybackSlot(params.sessionId);

    // Resolve up to TTS_SYNTH_WINDOW sentences CONCURRENTLY, emit strictly in
    // order. OpenAI often takes longer to produce a clip than the clip lasts
    // (for example 4.0s of synthesis for 2.4s of audio, or 6.0s for 1.6s). One
    // sentence at a time would leave the listener in silence between lines;
    // a 7-sentence step would spend ~30s synthesizing before playback could
    // finish. Overlapping the calls hides that latency behind playback of the
    // sentences already delivered.
    //
    // Ordered emission is deliberate: `sentenceIndex` drives client playback
    // order, and emitFinalMarker must not land before its sentences.
    const resolved: (Promise<ResolvedAudio | null> | null)[] = new Array(sentences.length).fill(null);
    let started = 0;
    const startResolve = (): void => {
      if (started >= sentences.length) return;
      const idx = started++;
      // The catch is attached HERE, at creation, not at the await. A prefetched
      // synthesis that rejects while we are still awaiting an earlier index
      // would otherwise surface as an unhandled rejection and take the process
      // down (same hazard as the chat-ack crash).
      resolved[idx] = this.resolveAudio(params.presenceId, sentences[idx]!).catch((err: unknown) => {
        this.onError(err);
        console.warn(
          `[agent-sdk] ${this.agentName} TTS: sentence ${idx} failed to resolve — skipping ` +
            `(session=${params.sessionId} msg=${params.messageId})`,
        );
        return null;
      });
    };
    for (let k = 0; k < Math.min(TTS_SYNTH_WINDOW, sentences.length); k++) startResolve();

    let totalPlaybackMs = 0;
    for (let i = 0; i < sentences.length; i++) {
      const audio = await resolved[i]!;
      // Refill the window as each slot is consumed, so at most
      // TTS_SYNTH_WINDOW calls are ever in flight.
      startResolve();
      // A sentence that failed to synthesize is skipped rather than aborting
      // the rest of the message — the trainee loses one line, not the step.
      if (!audio) continue;
      totalPlaybackMs += await this.emitResolved({ ...params, sentence: sentences[i]!, sentenceIndex: i }, audio);
    }

    await this.emitFinalMarker(params, sentences.length);
    this.reservePlaybackSlot(params.sessionId, totalPlaybackMs);

    const mode = params.playbackMode ?? 'cap';
    const capMs = params.playbackCapMs ?? 1200;
    const extraWaitMs = mode === 'full' ? totalPlaybackMs : mode === 'cap' ? Math.min(totalPlaybackMs, capMs) : 0;

    if (extraWaitMs > 0) {
      await this.delay(extraWaitMs);
    }
    console.log(
      `[agent-sdk] ${this.agentName} TTS: message complete session=${params.sessionId} msg=${params.messageId} ` +
        `totalSentences=${sentences.length} playbackMode=${mode} queueWaitMs=${queueWaitMs} ` +
        `audioMs=${totalPlaybackMs} extraWaitMs=${extraWaitMs}`,
    );
  }

  /**
   * Stream path: push tokens, return completed sentences to queue (do not await OpenAI in caller loop).
   */
  drainStreamTokens(buffer: SentenceBuffer, chunk: string): string[] {
    return buffer.push(chunk);
  }

  flushStreamBuffer(buffer: SentenceBuffer): string[] {
    return buffer.flush(true);
  }

  queueSentence(inflight: Promise<number>[], params: TtsMessageRef, sentence: string, sentenceIndex: number): void {
    inflight.push(
      this.emitSentence({ ...params, sentence, sentenceIndex }).catch((err) => {
        this.onError(err);
        return 0;
      }),
    );
  }

  /**
   * Wait until prior audio for this session should have finished in UE.
   * Camera flyto delays between narration lines count toward this wait.
   */
  async awaitPlaybackSlot(sessionId: bigint): Promise<number> {
    const until = this.playbackUntilBySession.get(sessionId) ?? 0;
    const waitMs = Math.max(0, until - Date.now());
    if (waitMs > 0) {
      await this.delay(waitMs);
    }
    return waitMs;
  }

  /** Extend the session playback horizon after emitting audio. */
  reservePlaybackSlot(sessionId: bigint, durationMs: number): void {
    if (durationMs <= 0) return;
    const end = Date.now() + durationMs;
    const prev = this.playbackUntilBySession.get(sessionId) ?? 0;
    this.playbackUntilBySession.set(sessionId, Math.max(prev, end));
  }

  async finishStream(inflight: Promise<number>[], params: TtsMessageRef, totalSentences: number): Promise<void> {
    const results = await Promise.allSettled(inflight);
    let totalPlaybackMs = 0;
    for (const r of results) {
      if (r.status === 'fulfilled') totalPlaybackMs += r.value;
    }
    if (totalSentences > 0) {
      await this.emitFinalMarker(params, totalSentences);
      this.reservePlaybackSlot(params.sessionId, totalPlaybackMs);
      console.log(
        `[agent-sdk] ${this.agentName} TTS: stream complete session=${params.sessionId} msg=${params.messageId} ` +
          `totalSentences=${totalSentences} audioMs=${totalPlaybackMs}`,
      );
    }
  }

  private delay(ms: number): Promise<void> {
    return new Promise((resolve) => setTimeout(resolve, ms));
  }

  /** Resolve then emit. Used by the streaming path, which fires sentences
   *  concurrently and unordered; speakMessage pipelines the two halves itself. */
  private async emitSentence(params: TtsMessageRef & { sentence: string; sentenceIndex: number }): Promise<number> {
    const audio = await this.resolveAudio(params.presenceId, params.sentence);
    return this.emitResolved(params, audio);
  }

  /** Emit audio that has ALREADY been resolved (synthesized or cache-hit). */
  private async emitResolved(
    params: TtsMessageRef & { sentence: string; sentenceIndex: number },
    audio: ResolvedAudio,
  ): Promise<number> {
    const { presenceId, sessionId, messageId, sentence, sentenceIndex } = params;

    const ok = await this.callReducer(`emitChatAudio(session=${sessionId}, msg=${messageId}, idx=${sentenceIndex})`, () => {
      const reducers = this.connections.multiplayer!.reducers as {
        emitChatAudio: (args: Record<string, unknown>) => Promise<void>;
      };
      return reducers.emitChatAudio({
        presenceId,
        sessionId,
        messageId,
        sentenceIndex,
        totalSentences: 0,
        mimeType: TTS_PCM_MIME,
        sampleRate: TTS_SAMPLE_RATE,
        audioBytes: audio.audioBytes,
        durationMs: audio.durationMs,
        isFinal: false,
        downloadUrl: audio.downloadUrl,
      });
    });

    const snippet = normalizeTtsText(sentence).slice(0, 50);
    const delivery = audio.downloadUrl ? 'blob' : 'inline';
    console.log(
      `[agent-sdk] ${this.agentName} TTS: emit sentence session=${sessionId} msg=${messageId} ` +
        `idx=${sentenceIndex} source=${audio.source} delivery=${delivery} bytes=${audio.audioBytes.length} ` +
        `durationMs=${audio.durationMs} ok=${ok} url=${AgentTts.redactSas(audio.downloadUrl)} ` +
        `text="${snippet}${sentence.length > 50 ? '…' : ''}"`,
    );
    return ok ? Math.max(0, audio.durationMs) : 0;
  }

  private async emitFinalMarker(params: TtsMessageRef, totalSentences: number): Promise<void> {
    const { presenceId, sessionId, messageId } = params;
    const ok = await this.callReducer(`emitChatAudio(final session=${sessionId}, msg=${messageId})`, () => {
      const reducers = this.connections.multiplayer!.reducers as {
        emitChatAudio: (args: Record<string, unknown>) => Promise<void>;
      };
      return reducers.emitChatAudio({
        presenceId,
        sessionId,
        messageId,
        sentenceIndex: totalSentences,
        totalSentences,
        mimeType: TTS_PCM_MIME,
        sampleRate: TTS_SAMPLE_RATE,
        audioBytes: new Uint8Array(0),
        durationMs: 0,
        isFinal: true,
        downloadUrl: '',
      });
    });
    console.log(
      `[agent-sdk] ${this.agentName} TTS: emit final session=${sessionId} msg=${messageId} ` +
        `totalSentences=${totalSentences} ok=${ok}`,
    );
  }

  /**
   * Resolve a sentence's cached row through all three tiers: warm process cache
   * → subscribed table (only if a consumer subscribes tts_cache) → on-demand
   * keyed SQL lookup (the real path, since tts_cache is excluded from the
   * subscription — the keyed lookup is what restored cache hits after the
   * subscription exclusion killed the in-memory index). A hit warms the
   * process tiers. Shared by the playback path (resolveAudio) and the pre-warm
   * path (prewarmTexts) so they can never disagree about what counts as cached.
   */
  private async lookupCachedAudio(cacheKey: string): Promise<CachedAudioMeta | null> {
    const cached = this.cacheMeta.get(cacheKey) ?? this.findCacheRow(cacheKey) ?? (await this.cacheLookup(cacheKey));
    if (cached) {
      this.cacheMeta.set(cacheKey, cached);
      this.cacheKeys.add(cacheKey);
    }
    return cached;
  }

  /**
   * Synthesize one sentence via OpenAI and persist it to tts_cache (blob
   * offload), warming the process caches either way. Shared by resolveAudio and
   * prewarmTexts — the pre-warm exists precisely so playback later hits what
   * this stored, so the two paths must store identically.
   *
   * One call per cache key at a time: playback and the pre-warm can both reach
   * the same cold sentence, and a second call would pay again and could store
   * the duration of a different take. The second caller joins the first.
   */
  private synthesizeAndStore(presenceId: bigint, sentence: string): Promise<SynthesizedAudio & { offloaded: boolean }> {
    const cacheKey = makeTtsCacheKey(TTS_PROVIDER, this.config.model, this.config.voice, sentence);
    let inflight = this.inflightSynth.get(cacheKey);
    if (!inflight) {
      inflight = this.synthesizeAndStoreOnce(presenceId, sentence).finally(() => this.inflightSynth.delete(cacheKey));
      this.inflightSynth.set(cacheKey, inflight);
    }
    return inflight;
  }

  private async synthesizeAndStoreOnce(
    presenceId: bigint,
    sentence: string,
  ): Promise<SynthesizedAudio & { offloaded: boolean }> {
    const snippet = normalizeTtsText(sentence).slice(0, 50);
    console.log(
      `[agent-sdk] ${this.agentName} TTS: OpenAI synthesize voice=${this.config.voice} ` +
        `text="${snippet}${sentence.length > 50 ? '…' : ''}"`,
    );
    const synthesized = await synthesizeOpenAiPcm(this.config, sentence);
    const offloaded = await this.storeCache(presenceId, synthesized, sentence);
    this.cacheKeys.add(synthesized.cacheKey);
    // Warm the process cache so a repeat of this sentence skips both SQL and synthesis.
    this.cacheMeta.set(synthesized.cacheKey, {
      durationMs: synthesized.durationMs,
      hasInlineBytes: !offloaded,
      audioBytes: offloaded ? new Uint8Array(0) : synthesized.audioBytes,
    });
    console.log(
      `[agent-sdk] ${this.agentName} TTS: stored cache key=${synthesized.cacheKey.slice(0, 12)}… ` +
        `bytes=${synthesized.audioBytes.length} durationMs=${synthesized.durationMs} offloaded=${offloaded}`,
    );
    return { ...synthesized, offloaded };
  }

  /**
   * Warm the tts_cache for a batch of texts WITHOUT emitting audio to any
   * session: each text is markdown-stripped and sentence-split exactly like
   * playback (speakMessage), then every uncached sentence is synthesized once
   * and stored. After a successful pass, playing these texts is all cache hits
   * — no 2-6s per-sentence OpenAI gaps mid-narration.
   *
   * Deliberately SEQUENTIAL and in input order: pre-warm runs in the background
   * while a trainee is starting out, so the sentences they will hear first are
   * warmed first, and a long orientation never bursts dozens of concurrent
   * OpenAI calls. Per-sentence failures are counted and logged, never thrown —
   * an uncached sentence just synthesizes at playback like today. Idempotent
   * and cheap when warm: every hit is at most one keyed SQL lookup.
   */
  async prewarmTexts(presenceId: bigint, texts: string[]): Promise<TtsPrewarmSummary> {
    const summary: TtsPrewarmSummary = {
      texts: texts.length,
      sentences: 0,
      cached: 0,
      synthesized: 0,
      notPersisted: 0,
      failed: 0,
      audioMs: 0,
    };
    for (const text of texts) {
      for (const sentence of splitIntoSentences(stripMarkdownForSpeech(text))) {
        summary.sentences++;
        const cacheKey = makeTtsCacheKey(TTS_PROVIDER, this.config.model, this.config.voice, sentence);
        try {
          const cached = await this.lookupCachedAudio(cacheKey);
          if (cached) {
            summary.cached++;
            summary.audioMs += cached.durationMs;
            continue;
          }
          const stored = await this.synthesizeAndStore(presenceId, sentence);
          summary.synthesized++;
          if (!stored.offloaded) summary.notPersisted++;
          summary.audioMs += stored.durationMs;
        } catch (err) {
          summary.failed++;
          console.warn(
            `[agent-sdk] ${this.agentName} TTS: prewarm failed for one sentence ` +
              `(${cacheKey.slice(0, 8)}…): ${err instanceof Error ? err.message : String(err)}`,
          );
        }
      }
    }
    console.log(
      `[agent-sdk] ${this.agentName} TTS: prewarm done — ${summary.sentences} sentence(s) ` +
        `from ${summary.texts} text(s): ${summary.cached} cached, ${summary.synthesized} synthesized ` +
        `(${summary.notPersisted} not persisted), ${summary.failed} failed, ~${summary.audioMs}ms audio`,
    );
    return summary;
  }

  private async resolveAudio(presenceId: bigint, sentence: string): Promise<ResolvedAudio> {
    const cacheKey = makeTtsCacheKey(TTS_PROVIDER, this.config.model, this.config.voice, sentence);

    const cached = await this.lookupCachedAudio(cacheKey);
    if (cached) {
      if (cached.hasInlineBytes) {
        // Legacy inline cache row: no blob to point at, so emit the bytes
        // inline (the client falls back to inline playback).
        await this.touchCache(presenceId, cacheKey);
        return {
          source: 'cache',
          downloadUrl: '',
          audioBytes: cached.audioBytes,
          durationMs: cached.durationMs,
        };
      }
      // Blob-backed row: hand the client a presigned download URL instead of
      // shipping bytes through Spacetime. A failed presign, or a clip that storage no
      // longer has, falls through to re-synthesis (the cache is self-healing).
      let url = await this.presignTtsDownloadUrl(presenceId, cacheKey);
      // The row can outlive its blob: the module presigns the row's path
      // without looking, and a client whose download fails skips the sentence. So ask
      // storage first. A gone clip is synthesized and uploaded again below; that
      // upload's registerTtsCacheBlob updates the row that is still there, so the row
      // is not touched here. The process-local copy of the row stays too: the row is
      // still there, only its clip is gone.
      if (url && (await this.probeBlob(cacheKey, url)) === 'missing') {
        console.warn(
          `[agent-sdk] ${this.agentName} TTS: cached clip is gone from blob storage ` +
            `(key=${cacheKey.slice(0, 8)}… url=${AgentTts.redactSas(url)}) - synthesizing it again`,
        );
        url = null;
      }
      if (url) {
        await this.touchCache(presenceId, cacheKey);
        return {
          source: 'cache',
          downloadUrl: url,
          audioBytes: new Uint8Array(0),
          durationMs: cached.durationMs,
        };
      }
    }

    const synthesized = await this.synthesizeAndStore(presenceId, sentence);

    // If the audio landed in blob, presign a download URL and emit that; otherwise
    // (blob storage unavailable / inline fallback / presign failed) emit inline bytes.
    if (synthesized.offloaded) {
      const url = await this.presignTtsDownloadUrl(presenceId, synthesized.cacheKey);
      if (url) {
        return {
          source: 'openai',
          downloadUrl: url,
          audioBytes: new Uint8Array(0),
          durationMs: synthesized.durationMs,
        };
      }
    }
    return {
      source: 'openai',
      downloadUrl: '',
      audioBytes: synthesized.audioBytes,
      durationMs: synthesized.durationMs,
    };
  }

  private findCacheRow(cacheKey: string): {
    audioBytes: Uint8Array;
    durationMs: number;
    textPreview: string;
    /** false ⇒ blob-backed row (empty bytes + blob_path) — fetch via presign. */
    hasInlineBytes: boolean;
  } | null {
    const { multiplayer } = this.connections;
    if (!multiplayer) return null;

    const db = multiplayer.db as {
      tts_cache?: {
        iter: () => Iterable<{
          cacheKey?: string;
          cache_key?: string;
          audioBytes?: Uint8Array;
          audio_bytes?: Uint8Array;
          durationMs?: number;
          duration_ms?: number;
          textPreview?: string;
          text_preview?: string;
        }>;
      };
    };

    if (!db.tts_cache) return null;

    for (const row of db.tts_cache.iter()) {
      const key = row.cacheKey ?? row.cache_key;
      if (key !== cacheKey) continue;
      const bytes = row.audioBytes ?? row.audio_bytes;
      const audioBytes = bytes
        ? bytes instanceof Uint8Array
          ? bytes
          : new Uint8Array(bytes as ArrayLike<number>)
        : new Uint8Array(0);
      return {
        audioBytes,
        durationMs: row.durationMs ?? row.duration_ms ?? 0,
        textPreview: row.textPreview ?? row.text_preview ?? '',
        hasInlineBytes: audioBytes.length > 0,
      };
    }
    return null;
  }

  /** Call a multiplayer procedure and unwrap the `{success,data,error}` envelope. */
  private async callProcedure<T>(label: string, fn: () => Promise<string>): Promise<T | null> {
    try {
      // Bounded like callReducer: a procedure on a dropped socket is never answered.
      const raw = await awaitReducer(fn, label);
      const env = JSON.parse(raw) as { success: boolean; data?: T; error?: string };
      if (!env.success) {
        console.warn(`[agent-sdk] ${this.agentName} TTS: ${label} -> ${env.error ?? 'unknown error'}`);
        return null;
      }
      return env.data ?? null;
    } catch (err) {
      this.onError(err);
      return null;
    }
  }

  /** PUT audio bytes to a presigned blob URL (Azure block blob). */
  private async putBlob(url: string, bytes: Uint8Array): Promise<boolean> {
    try {
      const resp = await fetch(url, {
        method: 'PUT',
        headers: { 'x-ms-blob-type': 'BlockBlob', 'Content-Type': TTS_PCM_MIME },
        // Not the raw Uint8Array: since TS 5.7 typed arrays are generic over their
        // buffer and `Uint8Array<ArrayBufferLike>` is not a `BodyInit` (it might be
        // SharedArrayBuffer-backed). `.slice()` is typed to return an ArrayBuffer-
        // backed copy, so `.buffer` is a plain ArrayBuffer. One memcpy of a
        // sentence of PCM, which is noise next to the HTTP PUT that follows.
        body: bytes.slice().buffer,
      });
      if (!resp.ok) {
        console.warn(`[agent-sdk] ${this.agentName} TTS: blob PUT failed HTTP ${resp.status}`);
        return false;
      }
      return true;
    } catch (err) {
      this.onError(err);
      return false;
    }
  }

  /**
   * Is the clip that a cache row points at still in blob storage?
   *
   * A row outlives its clip when a storage lifecycle rule (or anything else) deletes
   * the clip. `get_tts_download_url` presigns the row's path without looking, and a
   * client whose download fails skips the sentence, so a gone clip used to mean a
   * silent line for as long as the row lived. One HEAD to the URL about to be handed
   * out settles it: Get Blob Properties, which the read SAS allows and which does not
   * count as a read for the lifecycle rule's last-access clock.
   *
   * Only a 404 says `missing`. Every other answer that is not a 2xx (403 from clock
   * skew or an expired SAS, 5xx, a network error, no answer within
   * BLOB_PROBE_TIMEOUT_MS) says nothing about the clip, so the result is `unknown` and
   * the caller keeps the URL as it did before this check existed. Re-synthesizing on
   * every storage hiccup would turn an outage into a burst of paid OpenAI calls. Only
   * `present` is remembered, for BLOB_VERIFIED_MS.
   *
   * Never logs the URL's query (the SAS) or a fetch error's message (undici quotes
   * the URL in some).
   */
  private async probeBlob(cacheKey: string, url: string): Promise<BlobState> {
    const verifiedAt = this.blobVerifiedAt.get(cacheKey);
    if (verifiedAt !== undefined && Date.now() - verifiedAt < BLOB_VERIFIED_MS) return 'present';

    const abort = new AbortController();
    const timer = setTimeout(() => abort.abort(), BLOB_PROBE_TIMEOUT_MS);
    try {
      const resp = await fetch(url, { method: 'HEAD', signal: abort.signal });
      if (resp.status === 404) return 'missing';
      if (resp.ok) {
        this.rememberBlob(cacheKey);
        return 'present';
      }
      console.warn(
        `[agent-sdk] ${this.agentName} TTS: blob HEAD for ${cacheKey.slice(0, 8)}… answered HTTP ${resp.status}, keeping the URL`,
      );
    } catch (err) {
      const why = abort.signal.aborted
        ? `no answer within ${BLOB_PROBE_TIMEOUT_MS}ms`
        : `failed (${AgentTts.describeFetchError(err)})`;
      console.warn(`[agent-sdk] ${this.agentName} TTS: blob HEAD for ${cacheKey.slice(0, 8)}… ${why}, keeping the URL`);
    } finally {
      clearTimeout(timer);
    }
    return 'unknown';
  }

  /** Record that a HEAD just found this key's clip; drop the oldest entry once the memo is full. */
  private rememberBlob(cacheKey: string): void {
    // Delete first so the key moves to the end: a Map iterates in insertion order.
    this.blobVerifiedAt.delete(cacheKey);
    this.blobVerifiedAt.set(cacheKey, Date.now());
    if (this.blobVerifiedAt.size > BLOB_VERIFIED_MAX) {
      const oldest = this.blobVerifiedAt.keys().next().value;
      if (oldest !== undefined) this.blobVerifiedAt.delete(oldest);
    }
  }

  /** What to log about a failed fetch: its name and its cause's code, never its message (that can quote the URL). */
  private static describeFetchError(err: unknown): string {
    if (!(err instanceof Error)) return typeof err;
    const code = (err.cause as { code?: unknown } | undefined)?.code;
    return typeof code === 'string' ? `${err.name} ${code}` : err.name;
  }

  /**
   * Presign a short-lived `tts-audio` blob GET for a blob-backed cache entry and
   * return the URL for the client to download. Null on any failure (missing
   * procedure, legacy-inline row, storage error). The URL's SAS is short-lived
   * (see the module's `SAS_TTL_SECS`) — it is meant for imminent playback.
   */
  private async presignTtsDownloadUrl(presenceId: bigint, cacheKey: string): Promise<string | null> {
    const procs = this.connections.multiplayer?.procedures as
      | { getTtsDownloadUrl?: (a: { presenceId: bigint; cacheKey: string }) => Promise<string> }
      | undefined;
    if (!procs?.getTtsDownloadUrl) {
      if (!this.loggedNoDownloadProc) {
        this.loggedNoDownloadProc = true;
        console.warn(
          `[agent-sdk] ${this.agentName} TTS: getTtsDownloadUrl procedure not on {org}-mp — ` +
            `blob-backed audio cannot be presigned; emitting inline instead`,
        );
      }
      return null;
    }

    const dl = await this.callProcedure<{ url: string }>(`getTtsDownloadUrl(${cacheKey.slice(0, 8)}…)`, () =>
      procs.getTtsDownloadUrl!({ presenceId, cacheKey }),
    );
    return dl?.url ?? null;
  }

  private async touchCache(presenceId: bigint, cacheKey: string): Promise<void> {
    await this.callReducer(`touchTtsCacheEntry(${cacheKey.slice(0, 8)}…)`, () => {
      const reducers = this.connections.multiplayer!.reducers as {
        touchTtsCacheEntry: (args: { presenceId: bigint; cacheKey: string }) => Promise<void>;
      };
      return reducers.touchTtsCacheEntry({ presenceId, cacheKey });
    });
  }

  /**
   * Persist freshly-synthesized audio by uploading the bytes to a presigned URL
   * and storing a `blob_path` pointer. There is no inline fallback: the module
   * rejects a non-empty `audioBytes` outright, so when the offload is
   * unavailable (blob storage not configured, or the `{org}-mp` module lacking the
   * procedures) the audio simply isn't cached and re-synthesizes next time.
   *
   * Returns `true` when the audio was offloaded to blob (so the caller can
   * presign a download URL for the client), `false` when it wasn't cached.
   */
  private async storeCache(presenceId: bigint, audio: SynthesizedAudio, sentence: string): Promise<boolean> {
    const textPreview = audio.textPreview || sentence.slice(0, 200);
    const procs = this.connections.multiplayer?.procedures as
      | { getTtsUploadUrl?: (a: { presenceId: bigint; cacheKey: string }) => Promise<string> }
      | undefined;

    if (!procs?.getTtsUploadUrl && !this.loggedNoUploadProc) {
      this.loggedNoUploadProc = true;
      console.warn(
        `[agent-sdk] ${this.agentName} TTS: getTtsUploadUrl procedure not on {org}-mp — ` +
          `blob offload disabled; storing all audio inline in tts_cache`,
      );
    }

    if (procs?.getTtsUploadUrl) {
      const up = await this.callProcedure<{ url: string; blob_path: string }>(
        `getTtsUploadUrl(${audio.cacheKey.slice(0, 8)}…)`,
        () => procs.getTtsUploadUrl!({ presenceId, cacheKey: audio.cacheKey }),
      );
      if (up?.url && up.blob_path && (await this.putBlob(up.url, audio.audioBytes))) {
        const ok = await this.callReducer(`registerTtsCacheBlob(${audio.cacheKey.slice(0, 8)}…)`, () => {
          const reducers = this.connections.multiplayer!.reducers as {
            registerTtsCacheBlob: (args: Record<string, unknown>) => Promise<void>;
          };
          return reducers.registerTtsCacheBlob({
            presenceId,
            cacheKey: audio.cacheKey,
            provider: TTS_PROVIDER,
            model: this.config.model,
            voice: this.config.voice,
            textPreview,
            mimeType: TTS_PCM_MIME,
            sampleRate: TTS_SAMPLE_RATE,
            blobPath: up.blob_path,
            durationMs: audio.durationMs,
          });
        });
        if (ok) return true; // offloaded to blob — done
        // else the orphan blob is reaped by the container's tts-audio lifecycle rule
      }
    }

    return false; // not cached — re-synthesized on the next identical request
  }
}
