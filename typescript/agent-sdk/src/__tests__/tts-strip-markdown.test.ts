import { describe, expect, it } from 'vite-plus/test';
import { stripMarkdownForSpeech } from '../tts-openai.js';

describe('stripMarkdownForSpeech — markdown tables', () => {
  // A 5-row table synthesized verbatim makes a single 129-SECOND clip (6 MB,
  // cached) inside a ~190s reply. A table is for the eye; spoken it is unusable.
  const TABLE = [
    'Production for July:',
    '',
    '| month | ore_mined | waste_mined |',
    '|-------|-----------|-------------|',
    '| Jul   | 1,240,000 | 2,180,000   |',
    '',
    'Want me to schedule this monthly?',
  ].join('\n');

  it('THE BUG: drops table rows and keeps the surrounding prose', () => {
    const out = stripMarkdownForSpeech(TABLE);
    expect(out).toBe('Production for July: Want me to schedule this monthly?');
    expect(out).not.toContain('|');
    expect(out).not.toContain('ore_mined');
    expect(out).not.toContain('1,240,000');
  });

  it('drops the separator row in all its forms', () => {
    expect(stripMarkdownForSpeech('a\n|---|---|\nb')).toBe('a b');
    expect(stripMarkdownForSpeech('a\n|:--|--:|:-:|\nb')).toBe('a b');
    expect(stripMarkdownForSpeech('a\n---|---\nb')).toBe('a b');
  });

  it('drops rows whose cells are bold (runs before inline unwrapping)', () => {
    expect(stripMarkdownForSpeech('x\n| **Ore** | 1.2 Mt |\ny')).toBe('x y');
  });

  it('leaves prose containing a single pipe alone', () => {
    // One pipe is not a table — e.g. a command or an "either|or" phrase.
    expect(stripMarkdownForSpeech('run tail | grep')).toBe('run tail | grep');
    expect(stripMarkdownForSpeech('choose sql|genie')).toBe('choose sql|genie');
  });

  it('a table-only answer becomes empty rather than 129 seconds of audio', () => {
    const only = '| a | b |\n|---|---|\n| 1 | 2 |';
    expect(stripMarkdownForSpeech(only)).toBe('');
  });
});

describe('stripMarkdownForSpeech', () => {
  it('drops heading markers', () => {
    expect(stripMarkdownForSpeech('### What you are looking at')).toBe('What you are looking at');
    expect(stripMarkdownForSpeech('# Title')).toBe('Title');
  });

  it('unwraps bold / italic', () => {
    expect(stripMarkdownForSpeech('**Key fields**')).toBe('Key fields');
    expect(stripMarkdownForSpeech('a *very* good idea')).toBe('a very good idea');
    expect(stripMarkdownForSpeech('***crucial***')).toBe('crucial');
    expect(stripMarkdownForSpeech('__strong__ and _emph_')).toBe('strong and emph');
  });

  it('unwraps inline code and links', () => {
    expect(stripMarkdownForSpeech('the `twin` value')).toBe('the twin value');
    expect(stripMarkdownForSpeech('see [the docs](https://x.io/y)')).toBe('see the docs');
  });

  it('removes list bullets and blockquotes', () => {
    expect(stripMarkdownForSpeech('- first\n- second')).toBe('first second');
    expect(stripMarkdownForSpeech('> quoted line')).toBe('quoted line');
  });

  it('leaves snake_case identifiers intact', () => {
    expect(stripMarkdownForSpeech('use the total_beats field')).toBe('use the total_beats field');
  });

  it('handles a realistic multi-line Q&A answer', () => {
    const md = [
      '### What you are looking at: Haul Truck 777-06',
      '',
      '- **Key twin fields** available in the `digital twin`:',
      '- Maintain **standoff distance** (blind spots are large).',
    ].join('\n');
    const spoken = stripMarkdownForSpeech(md);
    expect(spoken).not.toMatch(/[#*`_>-]{2,}|^\s*[-#]/);
    expect(spoken).toContain('What you are looking at: Haul Truck 777-06');
    expect(spoken).toContain('Key twin fields available in the digital twin');
    expect(spoken).toContain('Maintain standoff distance');
  });

  it('leaves plain narration prose unchanged', () => {
    const prose = 'Watch the fleet in action. Eight Cat 777G haul trucks move ore.';
    expect(stripMarkdownForSpeech(prose)).toBe(prose);
  });
});
