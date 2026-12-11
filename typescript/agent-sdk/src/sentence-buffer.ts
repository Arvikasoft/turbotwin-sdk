/**
 * Accumulates streamed or batched text and splits on sentence boundaries (v1).
 * Split rule: `(?<=[.!?])\s+` (a sentence ends at . ! or ? followed by whitespace).
 */

const SENTENCE_SPLIT = /(?<=[.!?])\s+/;

export class SentenceBuffer {
  private buffer = '';

  /** Append a text chunk (e.g. LLM token). Returns complete sentences ready to speak. */
  push(chunk: string): string[] {
    if (!chunk) return [];
    this.buffer += chunk;
    return this.drainComplete();
  }

  /**
   * Flush remaining text. When `final` is true, emits the tail even without trailing punctuation.
   */
  flush(final = false): string[] {
    const out = this.drainComplete();
    if (final && this.buffer.trim()) {
      const tail = this.buffer.trim();
      this.buffer = '';
      out.push(tail);
    }
    return out;
  }

  private drainComplete(): string[] {
    const parts = this.buffer.split(SENTENCE_SPLIT);
    if (parts.length <= 1) return [];

    const complete = parts
      .slice(0, -1)
      .map((p) => p.trim())
      .filter((p) => p.length > 0);

    this.buffer = parts[parts.length - 1] ?? '';
    return complete;
  }
}

/** Split a complete message into sentences (no streaming buffer). */
export function splitIntoSentences(text: string): string[] {
  const normalized = text.trim();
  if (!normalized) return [];
  return normalized
    .split(SENTENCE_SPLIT)
    .map((s) => s.trim())
    .filter((s) => s.length > 0);
}
