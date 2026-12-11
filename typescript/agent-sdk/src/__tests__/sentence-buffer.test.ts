import { describe, expect, it } from 'vite-plus/test';
import { SentenceBuffer, splitIntoSentences } from '../sentence-buffer.js';

describe('SentenceBuffer', () => {
  it('splits on period followed by space', () => {
    const buf = new SentenceBuffer();
    expect(buf.push('Hello world. Next sentence.')).toEqual(['Hello world.']);
    expect(buf.flush(true)).toEqual(['Next sentence.']);
  });

  it('splits on ! and ?', () => {
    expect(splitIntoSentences('Ready? Yes! Let us go.')).toEqual(['Ready?', 'Yes!', 'Let us go.']);
  });

  it('flush(true) emits tail without terminal punctuation', () => {
    const buf = new SentenceBuffer();
    buf.push('No ending yet');
    expect(buf.flush(true)).toEqual(['No ending yet']);
  });

  it('returns empty for whitespace-only flush', () => {
    const buf = new SentenceBuffer();
    buf.push('   \n ');
    expect(buf.flush(true)).toEqual([]);
  });
});
