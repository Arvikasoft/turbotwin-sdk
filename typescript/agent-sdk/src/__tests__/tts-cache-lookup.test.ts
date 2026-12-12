import { describe, expect, it } from 'vite-plus/test';
import { buildTtsCacheLookupQuery, isTtsCacheKey, parseTtsCacheRow } from '../agent-tts.js';
import { makeTtsCacheKey } from '../tts-openai.js';

/**
 * Regression: `tts_cache` is excluded from the multiplayer subscription (its
 * audio_bytes column is ~80MB and stalled startup), so the in-memory cache index
 * was always empty and every sentence re-synthesized via OpenAI (2-5s). The fix
 * resolves a cached row with an on-demand KEYED SQL lookup instead. These cover
 * the three pure pieces that logic hinges on: the query SHAPE (Spacetime's `conn.sql`
 * subset), the SQL-injection guard on the key, and parsing the single returned
 * row into blob-backed vs inline audio meta.
 */

describe('isTtsCacheKey', () => {
  it('accepts a real makeTtsCacheKey digest (64 lowercase hex)', () => {
    const key = makeTtsCacheKey('openai', 'tts-1', 'nova', 'Welcome to the mine.');
    expect(key).toMatch(/^[a-f0-9]{64}$/);
    expect(isTtsCacheKey(key)).toBe(true);
  });

  it('rejects anything that is not a 64-char lowercase hex string', () => {
    expect(isTtsCacheKey('')).toBe(false);
    expect(isTtsCacheKey('a'.repeat(63))).toBe(false);
    expect(isTtsCacheKey('a'.repeat(65))).toBe(false);
    expect(isTtsCacheKey('A'.repeat(64))).toBe(false); // digests are lowercase
    expect(isTtsCacheKey('g'.repeat(64))).toBe(false); // non-hex
    // The reason it exists: the key is interpolated into SQL — reject injection.
    expect(isTtsCacheKey("' OR '1'='1")).toBe(false);
    expect(isTtsCacheKey(`${'a'.repeat(64)}'; DROP TABLE tts_cache;--`)).toBe(false);
  });
});

describe('buildTtsCacheLookupQuery', () => {
  const key = 'a'.repeat(64);

  it('filters by the exact cache_key, with SELECT * and no LIMIT', () => {
    // The prod regression: `SELECT duration_ms, audio_bytes …` was rejected with
    // `Unsupported`. conn.sql() only supports `SELECT *`, and it rejects LIMIT
    // (Spacetime uses SAMPLE, not LIMIT). Keep both rules when this string changes.
    expect(buildTtsCacheLookupQuery(key)).toBe(`SELECT * FROM tts_cache WHERE cache_key = '${key}'`);
  });
});

describe('parseTtsCacheRow', () => {
  it('returns null for no rows (cache miss)', () => {
    expect(parseTtsCacheRow([])).toBeNull();
    expect(parseTtsCacheRow(undefined as unknown as unknown[])).toBeNull();
  });

  it('parses a blob-backed row (empty audio_bytes) as a presign candidate', () => {
    const meta = parseTtsCacheRow([{ duration_ms: 2525, audio_bytes: [] }]);
    expect(meta).toEqual({ durationMs: 2525, hasInlineBytes: false, audioBytes: new Uint8Array(0) });
  });

  it('parses a legacy inline row (non-empty audio_bytes) as inline playback', () => {
    const meta = parseTtsCacheRow([{ duration_ms: 700, audio_bytes: [1, 2, 3, 4] }])!;
    expect(meta.durationMs).toBe(700);
    expect(meta.hasInlineBytes).toBe(true);
    expect(Array.from(meta.audioBytes)).toEqual([1, 2, 3, 4]);
  });

  it('tolerates camelCase field names and string durations', () => {
    const meta = parseTtsCacheRow([{ durationMs: '1588', audioBytes: new Uint8Array([9]) }])!;
    expect(meta.durationMs).toBe(1588);
    expect(meta.hasInlineBytes).toBe(true);
  });

  it('treats a missing audio_bytes column as blob-backed, not inline', () => {
    const meta = parseTtsCacheRow([{ duration_ms: 1000 }])!;
    expect(meta.hasInlineBytes).toBe(false);
    expect(meta.audioBytes.length).toBe(0);
  });
});
