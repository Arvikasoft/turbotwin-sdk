/**
 * Tests for TTS synthesis pipelining in `speakMessage`.
 *
 * Why: synthesis often takes longer than the clip it produces (for example
 * 4.0s of synthesis for 2.4s of audio, 6.0s for 1.6s). One sentence at a time
 * would leave a narrated step silent between every line, and a 7-sentence
 * beat would spend ~30s synthesizing.
 *
 * These drive the real `speakMessage` on an instance whose `resolveAudio` is
 * stubbed, so the assertions are about ORDERING and CONCURRENCY, not OpenAI.
 */
import { describe, it, expect, vi } from 'vite-plus/test';
import { AgentTts } from './agent-tts.js';

type Resolver = { resolve: () => void; sentence: string };

/**
 * Bare AgentTts with the network halves stubbed. `resolveAudio` is replaced by
 * a controllable fake so a test can decide exactly when each synthesis lands.
 *
 * Emission is captured at `callReducer` — the seam BOTH the old sequential
 * implementation and the pipelined one pass through — so these tests run
 * unmodified against either, and a failure means a real behavioural
 * difference rather than a missing method to stub.
 */
function makeTts(opts?: { failOn?: string[] }) {
  const tts = Object.create(AgentTts.prototype) as any;
  tts.agentName = 'test-agent';
  tts.config = { voice: 'nova', model: 'tts-1' };
  tts.onError = () => {};
  tts.delay = async () => {};
  tts.awaitPlaybackSlot = async () => 0;
  tts.reservePlaybackSlot = () => {};
  tts.emitFinalMarker = async () => {};

  const started: string[] = [];
  const emitted: number[] = [];
  const pending: Resolver[] = [];

  tts.resolveAudio = (_presenceId: bigint, sentence: string) => {
    started.push(sentence);
    if (opts?.failOn?.includes(sentence)) {
      return Promise.reject(new Error(`synthesis failed: ${sentence}`));
    }
    return new Promise((res) => {
      pending.push({
        sentence,
        resolve: () =>
          res({ source: 'openai', downloadUrl: 'https://blob/x', audioBytes: new Uint8Array(0), durationMs: 1000 }),
      });
    });
  };

  // Both implementations emit through callReducer with the index in the label:
  //   emitChatAudio(session=42, msg=7, idx=N)
  tts.callReducer = async (label: string) => {
    const m = /idx=(\d+)/.exec(label);
    if (m) emitted.push(Number(m[1]));
    return true;
  };
  tts.connections = { multiplayer: { reducers: {} } };

  /**
   * Let the pipeline advance as far as it can. Each `setImmediate` round drains
   * the whole microtask queue, so this does not depend on counting individual
   * awaits — several rounds cover a multi-sentence emit chain without being
   * sensitive to how many internal awaits each step happens to use.
   */
  const tick = async () => {
    for (let i = 0; i < 6; i++) await new Promise((r) => setImmediate(r));
  };

  return { tts, started, emitted, pending, tick };
}

const PARAMS = {
  presenceId: 1n,
  sessionId: 42n,
  messageId: 7n,
  playbackMode: 'emit-only' as const,
};

describe('speakMessage synthesis pipelining', () => {
  it('runs syntheses concurrently, bounded by the window', async () => {
    const { tts, started, pending, tick } = makeTts();
    void tts.speakMessage({ ...PARAMS, text: 'A. B. C. D. E. F. G.' });
    await tick();

    // One synthesis at a time would show 1 here; 3 proves concurrency and the bound.
    // Window is 3: seven sentences must NOT all fire at once (rate limits/cost).
    expect(started.length).toBe(3);
    expect(pending.length).toBe(3);
  });

  it('refills the window as each sentence is consumed', async () => {
    const { tts, started, pending, tick } = makeTts();
    void tts.speakMessage({ ...PARAMS, text: 'A. B. C. D. E.' });
    await tick();
    expect(started.length).toBe(3);

    pending[0]!.resolve();
    await tick();
    expect(started.length).toBe(4); // slot freed → next one starts

    pending[1]!.resolve();
    await tick();
    expect(started.length).toBe(5);
  });

  it('emits in strict index order even when synthesis finishes out of order', async () => {
    // sentenceIndex drives client playback order, so late-resolving sentence 0
    // must still be emitted before 1 and 2.
    const { tts, emitted, pending, tick } = makeTts();
    void tts.speakMessage({ ...PARAMS, text: 'A. B. C.' });
    await tick();

    pending[2]!.resolve(); // third finishes first
    await tick();
    expect(emitted).toEqual([]); // nothing emitted — still waiting on index 0

    pending[1]!.resolve();
    await tick();
    expect(emitted).toEqual([]);

    pending[0]!.resolve();
    await tick();
    expect(emitted).toEqual([0, 1, 2]);
  });

  it('a failed sentence is skipped without aborting the rest of the message', async () => {
    const { tts, emitted, pending, tick } = makeTts({ failOn: ['B.'] });
    void tts.speakMessage({ ...PARAMS, text: 'A. B. C.' });
    await tick();

    for (const p of pending) p.resolve();
    await tick();

    // B failed; A and C still delivered. The trainee loses one line, not the step.
    expect(emitted).toEqual([0, 2]);
  });

  it('a prefetched rejection does not become an unhandled rejection', async () => {
    // The catch must be attached when the promise is CREATED — while we are
    // awaiting an earlier index, a later prefetch that rejects would otherwise
    // take the process down (same hazard as the chat-ack crash).
    const seen: unknown[] = [];
    const onUnhandled = (r: unknown) => seen.push(r);
    process.on('unhandledRejection', onUnhandled);
    try {
      const { tts, pending, tick } = makeTts({ failOn: ['C.'] });
      void tts.speakMessage({ ...PARAMS, text: 'A. B. C.' });
      await tick();
      await new Promise((r) => setImmediate(r));
      await new Promise((r) => setImmediate(r));
      for (const p of pending) p.resolve();
      await tick();
    } finally {
      process.off('unhandledRejection', onUnhandled);
    }
    expect(seen).toEqual([]);
  });

  it('a single-sentence message still works', async () => {
    const { tts, started, emitted, pending, tick } = makeTts();
    void tts.speakMessage({ ...PARAMS, text: 'Only one sentence here.' });
    await tick();
    expect(started.length).toBe(1);

    pending[0]!.resolve();
    await tick();
    expect(emitted).toEqual([0]);
  });

  it('empty text emits nothing', async () => {
    const { tts, started } = makeTts();
    await tts.speakMessage({ ...PARAMS, text: '   ' });
    expect(started).toEqual([]);
  });
});
