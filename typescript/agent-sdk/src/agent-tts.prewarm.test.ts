/**
 * Tests for `prewarmTexts` — the orientation narration pre-warm pass.
 *
 * Context: cold TTS synthesis takes 2-6s per sentence, so without a pre-warm
 * the first listener of an orientation hears silence between narrated lines. The pre-warm synthesizes every authored sentence
 * into tts_cache ahead of playback; these tests pin the contract that makes
 * that work: identical text processing to `speakMessage` (markdown strip +
 * sentence split + the same cache key), no emission, no batch-aborting
 * failures, and an accurate summary.
 *
 * Same harness style as agent-tts.test.ts: a bare instance with the network
 * seams stubbed. Synthesis is captured at `synthesizeAndStore` — the seam the
 * playback path (resolveAudio) also goes through, so "prewarm stores what
 * playback will look up" holds by construction.
 */
import { describe, it, expect } from 'vite-plus/test';
import { AgentTts } from './agent-tts.js';
import { makeTtsCacheKey, TTS_PROVIDER } from './tts-openai.js';

function makePrewarmTts(opts?: { cachedKeys?: string[]; failOn?: string[]; offloadFails?: boolean }) {
  const tts = Object.create(AgentTts.prototype) as any;
  tts.agentName = 'test-agent';
  tts.config = { voice: 'nova', model: 'tts-1' };
  tts.onError = () => {};
  tts.cacheKeys = new Set<string>();
  tts.cacheMeta = new Map();

  const cachedSet = new Set(opts?.cachedKeys ?? []);
  const lookedUp: string[] = [];
  const synthesized: string[] = [];

  tts.findCacheRow = () => null;
  tts.cacheLookup = async (cacheKey: string) => {
    lookedUp.push(cacheKey);
    return cachedSet.has(cacheKey) ? { durationMs: 500, hasInlineBytes: false, audioBytes: new Uint8Array(0) } : null;
  };
  tts.synthesizeAndStore = async (_presenceId: bigint, sentence: string) => {
    if (opts?.failOn?.includes(sentence)) throw new Error(`synthesis failed: ${sentence}`);
    synthesized.push(sentence);
    const cacheKey = makeTtsCacheKey(TTS_PROVIDER, 'tts-1', 'nova', sentence);
    // Mirror the real seam: warm the process cache so repeats within the batch hit.
    tts.cacheMeta.set(cacheKey, {
      durationMs: 1000,
      hasInlineBytes: false,
      audioBytes: new Uint8Array(0),
    });
    return {
      cacheKey,
      durationMs: 1000,
      audioBytes: new Uint8Array(2),
      textPreview: sentence,
      offloaded: !opts?.offloadFails,
    };
  };

  return { tts, lookedUp, synthesized };
}

const key = (sentence: string) => makeTtsCacheKey(TTS_PROVIDER, 'tts-1', 'nova', sentence);

describe('prewarmTexts', () => {
  it('synthesizes every uncached sentence, split exactly like playback', async () => {
    const { tts, synthesized } = makePrewarmTts();
    const summary = await tts.prewarmTexts(1n, ['First line. Second line.', 'Third line.']);

    expect(synthesized).toEqual(['First line.', 'Second line.', 'Third line.']);
    expect(summary).toEqual({
      texts: 2,
      sentences: 3,
      cached: 0,
      synthesized: 3,
      notPersisted: 0,
      failed: 0,
      audioMs: 3000,
    });
  });

  it('strips markdown before splitting — same spoken text as speakMessage', async () => {
    // If prewarm hashed the RAW markdown it would store keys playback never
    // looks up: speakMessage strips markdown first, so the pre-warm must too.
    const text = '### Welcome\n- **Safety** first.';
    const { tts, synthesized } = makePrewarmTts();
    await tts.prewarmTexts(1n, [text]);

    // The sentences playback resolves for the same text, on a bare instance.
    const spoken: string[] = [];
    const player = Object.create(AgentTts.prototype) as any;
    player.agentName = 'test-agent';
    player.onError = () => {};
    player.awaitPlaybackSlot = async () => 0;
    player.emitFinalMarker = async () => {};
    player.reservePlaybackSlot = () => {};
    player.delay = async () => {};
    player.resolveAudio = async (_presenceId: bigint, sentence: string) => {
      spoken.push(sentence);
      return null;
    };
    await player.speakMessage({ presenceId: 1n, sessionId: 42n, messageId: 7n, playbackMode: 'emit-only', text });

    expect(synthesized.length).toBeGreaterThan(0);
    expect(synthesized).toEqual(spoken);
    for (const s of synthesized) {
      expect(s).not.toMatch(/[#*]/);
    }
  });

  it('skips sentences already in the cache (no re-synthesis)', async () => {
    const { tts, synthesized } = makePrewarmTts({ cachedKeys: [key('Already cached.')] });
    const summary = await tts.prewarmTexts(1n, ['Already cached. Brand new.']);

    expect(synthesized).toEqual(['Brand new.']);
    expect(summary.cached).toBe(1);
    expect(summary.synthesized).toBe(1);
    expect(summary.audioMs).toBe(1500); // 500 cached + 1000 synthesized
  });

  it('a repeated sentence across texts is synthesized once (warm-cache hit)', async () => {
    const { tts, synthesized } = makePrewarmTts();
    const summary = await tts.prewarmTexts(1n, ['Watch your step.', 'Watch your step.']);

    expect(synthesized).toEqual(['Watch your step.']);
    expect(summary.synthesized).toBe(1);
    expect(summary.cached).toBe(1);
  });

  it('a failing sentence is counted and the batch continues', async () => {
    const { tts, synthesized } = makePrewarmTts({ failOn: ['Bad line.'] });
    const summary = await tts.prewarmTexts(1n, ['Good one. Bad line. Good two.']);

    expect(synthesized).toEqual(['Good one.', 'Good two.']);
    expect(summary.failed).toBe(1);
    expect(summary.synthesized).toBe(2);
  });

  it('counts synthesized-but-not-persisted when the blob offload fails', async () => {
    const { tts } = makePrewarmTts({ offloadFails: true });
    const summary = await tts.prewarmTexts(1n, ['One line.']);

    expect(summary.synthesized).toBe(1);
    expect(summary.notPersisted).toBe(1);
  });

  it('never emits: no reducer calls, no playback-slot bookkeeping', async () => {
    const { tts } = makePrewarmTts();
    // These seams are unset on the bare instance — any emission attempt would
    // throw (callReducer/awaitPlaybackSlot are not functions). Completing the
    // batch proves the pre-warm path touches neither.
    const summary = await tts.prewarmTexts(1n, ['Line one. Line two.']);
    expect(summary.synthesized).toBe(2);
    // prewarmTexts counts a per-sentence throw into `failed`, so a swallowed
    // emission attempt shows up here.
    expect(summary.failed).toBe(0);
  });

  it('empty and whitespace-only texts produce no work', async () => {
    const { tts, synthesized } = makePrewarmTts();
    const summary = await tts.prewarmTexts(1n, ['', '   ']);
    expect(synthesized).toEqual([]);
    expect(summary.sentences).toBe(0);
  });
});
