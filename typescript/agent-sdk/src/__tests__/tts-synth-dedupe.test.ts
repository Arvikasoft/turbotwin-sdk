/**
 * Playback and the pre-warm can ask for the same cold sentence at the same time. A sampled voice model gives a
 * different take per call, so two calls pay twice and the stored duration can come from the other take. One
 * synthesis per cache key at a time: the second caller joins the first.
 */
import { afterEach, describe, expect, it, vi } from 'vite-plus/test';
import { AgentTts } from '../agent-tts.js';

function makeTts() {
  const tts = Object.create(AgentTts.prototype) as any;
  tts.agentName = 'test-agent';
  tts.config = { enabled: true, apiKey: 'sk-test', model: 'tts-1', voice: 'nova' };
  tts.cacheKeys = new Set<string>();
  tts.cacheMeta = new Map();
  tts.inflightSynth = new Map();
  tts.storeCache = async () => true;
  return tts;
}

describe('synthesizeAndStore', () => {
  afterEach(() => vi.unstubAllGlobals());

  it('synthesizes a sentence once when two callers ask at the same time', async () => {
    let calls = 0;
    vi.stubGlobal('fetch', async () => {
      calls++;
      await new Promise((r) => setTimeout(r, 10));
      return new Response(new Uint8Array(4800));
    });
    const tts = makeTts();
    const [a, b] = await Promise.all([
      tts.synthesizeAndStore(1n, 'Watch your step.'),
      tts.synthesizeAndStore(2n, 'Watch  your step. '),
    ]);
    expect(calls).toBe(1);
    expect(b).toBe(a);
  });

  it('synthesizes again after the first call settles, also after a failure', async () => {
    let calls = 0;
    vi.stubGlobal('fetch', async () => {
      calls++;
      return calls === 1 ? new Response('busy', { status: 503 }) : new Response(new Uint8Array(4800));
    });
    const tts = makeTts();
    await expect(tts.synthesizeAndStore(1n, 'Watch your step.')).rejects.toThrow(/503/);
    await tts.synthesizeAndStore(1n, 'Watch your step.');
    expect(calls).toBe(2);
  });
});
