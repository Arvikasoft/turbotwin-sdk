/**
 * Characterization tests for tiers 1-3 of `prepareMessages`: which tool groups
 * survive, how far a surviving tool result is cut, where the compaction summary
 * goes, and the final 200k-token trim. Tier 0 and the dangling-tool-call repair
 * are in prepare-messages-repair.test.ts.
 *
 * Token counts use `estimateTokens` (one token per 4 characters), so a history
 * is sized into a tier by the length of its tool results.
 */
import { describe, it, expect } from 'vite-plus/test';
import { AIMessage, HumanMessage, SystemMessage, ToolMessage } from '@langchain/core/messages';
import { estimateTokens, prepareMessages } from '../message-history.js';

const SUMMARY = 'Earlier the user asked about pump P-101.';
const SUMMARY_PREFIX = '[Earlier conversation summary — reference as needed]\n';

/**
 * [system?, (question, AI tool call, tool result, answer) x groups, last question].
 * Tool result `i` is `toolChars` long and starts with `r<i> `.
 */
function history(toolChars: number, { groups = 6, system = true } = {}): any[] {
  const out: any[] = system ? [new SystemMessage('SYS')] : [];
  for (let i = 0; i < groups; i++) {
    out.push(
      new HumanMessage(`q${i}`),
      new AIMessage({ content: '', tool_calls: [{ id: `call_${i}`, name: 'lookup', args: {} }] }),
      new ToolMessage({ tool_call_id: `call_${i}`, name: 'lookup', content: `r${i} `.padEnd(toolChars, 'x') }),
      new AIMessage(`a${i}`),
    );
  }
  out.push(new HumanMessage('last'));
  return out;
}

const ofType = (msgs: any[], type: string) => msgs.filter((m) => m._getType() === type);
const toolCallIds = (msgs: any[]) =>
  msgs.filter((m) => m.tool_calls?.length > 0).flatMap((m) => m.tool_calls.map((tc: any) => tc.id));
const summaries = (msgs: any[]) => msgs.filter((m) => typeof m.content === 'string' && m.content.startsWith(SUMMARY_PREFIX));
const truncated = (i: number, total: number, limit: number) =>
  `r${i} `.padEnd(total, 'x').slice(0, limit) + `\n... [truncated — ${total} chars total]`;

describe('prepareMessages tier boundaries', () => {
  /** history(40) padded in its first question so it estimates to exactly `tokens`. */
  function sized(tokens: number): any[] {
    const msgs = history(40);
    const pad = (tokens - estimateTokens(msgs)) * 4;
    msgs[1] = new HumanMessage('q0'.padEnd(2 + pad, 'p'));
    expect(estimateTokens(msgs)).toBe(tokens);
    return msgs;
  }

  it.each([
    [59_999, 6],
    [60_000, 3],
    [119_999, 3],
    [120_000, 2],
    [199_999, 2],
    [200_000, 1],
  ])('at %i tokens keeps %i tool groups', async (tokens, groups) => {
    expect(toolCallIds(await prepareMessages(sized(tokens)))).toHaveLength(groups);
  });

  it('returns a history under 60k tokens untouched, even with a summary or an AI greeting first', async () => {
    const under = sized(59_999);
    expect(await prepareMessages(under, SUMMARY)).toEqual(under);
    const greeting = [new AIMessage('Hi, I am Turbot.'), new HumanMessage('hello')];
    expect(await prepareMessages(greeting)).toEqual(greeting);
  });
});

describe('prepareMessages tier 1 (60k-120k tokens)', () => {
  const TOOL_CHARS = 60_000; // 6 x 15k tokens = about 90k

  it('keeps the last 3 tool groups and strips each older group whole', async () => {
    const out = await prepareMessages(history(TOOL_CHARS));
    expect(toolCallIds(out)).toEqual(['call_3', 'call_4', 'call_5']);
    expect(ofType(out, 'tool').map((m) => m.tool_call_id)).toEqual(['call_3', 'call_4', 'call_5']);
    // Every question and every text answer survives.
    expect(ofType(out, 'human')).toHaveLength(7);
    expect(ofType(out, 'ai').filter((m) => m.content !== '')).toHaveLength(6);
  });

  it('cuts a surviving result to 4000 characters, still a ToolMessage with its call id and name', async () => {
    const out = await prepareMessages(history(TOOL_CHARS));
    const tools = ofType(out, 'tool');
    expect(tools.map((m) => m.content)).toEqual([3, 4, 5].map((i) => truncated(i, TOOL_CHARS, 4000)));
    for (const [n, m] of tools.entries()) {
      expect(m).toBeInstanceOf(ToolMessage);
      expect(m.tool_call_id).toBe(`call_${n + 3}`);
      expect(m.name).toBe('lookup');
    }
  });

  it('does not inject the summary', async () => {
    expect(summaries(await prepareMessages(history(TOOL_CHARS), SUMMARY))).toHaveLength(0);
  });

  it('never cuts a tool result whose content is not a string', async () => {
    const msgs = history(TOOL_CHARS);
    const blocks = [{ type: 'text', text: 'y'.repeat(TOOL_CHARS) }];
    msgs[msgs.length - 3] = new ToolMessage({ tool_call_id: 'call_5', name: 'lookup', content: blocks });
    const out = await prepareMessages(msgs);
    expect(ofType(out, 'tool').at(-1).content).toEqual(blocks);
  });
});

describe('prepareMessages tier 2 (120k-200k tokens)', () => {
  const TOOL_CHARS = 100_000; // 6 x 25k tokens = about 150k

  it('keeps the last 2 tool groups, cut to 2000 characters', async () => {
    const out = await prepareMessages(history(TOOL_CHARS));
    expect(toolCallIds(out)).toEqual(['call_4', 'call_5']);
    expect(ofType(out, 'tool').map((m) => m.content)).toEqual([4, 5].map((i) => truncated(i, TOOL_CHARS, 2000)));
  });

  it('puts the summary directly after the first system message, once', async () => {
    // A turn prompt leaves a second system message near the end (placeSystemPrompt).
    const msgs = history(TOOL_CHARS);
    msgs.splice(msgs.length - 1, 0, new SystemMessage('TAIL'));
    const out = await prepareMessages(msgs, SUMMARY);
    expect(out[0].content).toBe('SYS');
    expect(out[1]).toBeInstanceOf(HumanMessage);
    expect(out[1].content).toBe(SUMMARY_PREFIX + SUMMARY);
    expect(summaries(out)).toHaveLength(1);
    expect(ofType(out, 'system').map((m) => m.content)).toEqual(['SYS', 'TAIL']);
    expect(out.at(-2).content).toBe('TAIL');
  });

  it('injects no summary into a history without a system message', async () => {
    expect(summaries(await prepareMessages(history(TOOL_CHARS, { system: false }), SUMMARY))).toHaveLength(0);
  });
});

describe('prepareMessages tier 3 (200k+ tokens)', () => {
  const TOOL_CHARS = 172_000; // 6 x 43k tokens = about 258k

  it('keeps the last tool group cut to 1000 characters, the summary, and every human and AI turn', async () => {
    const out = await prepareMessages(history(TOOL_CHARS), SUMMARY);
    expect(toolCallIds(out)).toEqual(['call_5']);
    expect(ofType(out, 'tool').map((m) => m.content)).toEqual([truncated(5, TOOL_CHARS, 1000)]);
    expect(out[1].content).toBe(SUMMARY_PREFIX + SUMMARY);
    // No cap on turns at this tier: 7 questions plus the summary, 6 answers.
    expect(ofType(out, 'human')).toHaveLength(8);
    expect(ofType(out, 'ai').filter((m) => m.content !== '')).toHaveLength(6);
  });

  it('trims text over 200k tokens from the front, keeping the system message and starting on a question', async () => {
    // 30 turns of 10k tokens each and no tool calls: only the final trim can cut it.
    const msgs = [
      new SystemMessage('SYS'),
      ...Array.from({ length: 30 }, (_, i) => {
        const content = `${i} `.padEnd(40_000, 'x');
        return i % 2 === 0 ? new HumanMessage(content) : new AIMessage(content);
      }),
    ];
    const out = await prepareMessages(msgs);
    expect(out.length).toBeLessThan(msgs.length);
    expect(estimateTokens(out)).toBeLessThanOrEqual(200_000);
    expect(out[0].content).toBe('SYS');
    expect(out[1]).toBeInstanceOf(HumanMessage);
    expect(out.at(-1)).toEqual(msgs.at(-1));
  });
});

describe('prepareMessages keeps the turn in progress', () => {
  /** history() plus a turn in progress: its `rounds` tool calls, each result `chars` long and starting `t<i> `. */
  function midTurn(rounds: number, chars: number, oldChars = 60_000): any[] {
    const out = history(oldChars);
    for (let i = 0; i < rounds; i++) {
      out.push(
        new AIMessage({ content: '', tool_calls: [{ id: `turn_${i}`, name: 'lookup', args: {} }] }),
        new ToolMessage({ tool_call_id: `turn_${i}`, name: 'lookup', content: `t${i} `.padEnd(chars, 'x') }),
      );
    }
    return out;
  }
  const turnResults = (msgs: any[]) => ofType(msgs, 'tool').filter((m) => m.tool_call_id.startsWith('turn_'));

  it.each([[60_000], [150_000], [250_000]])(
    'a long thread (old results of %i chars) drops the old rounds, not this turn’s, and does not cut them',
    async (oldChars) => {
      const out = await prepareMessages(midTurn(8, 6_000, oldChars));
      expect(turnResults(out).map((m) => m.tool_call_id)).toEqual(Array.from({ length: 8 }, (_, i) => `turn_${i}`));
      expect(turnResults(out).every((m) => m.content.length === 6_000)).toBe(true);
      expect(ofType(out, 'tool').some((m) => m.tool_call_id.startsWith('call_'))).toBe(false);
    },
  );

  it('a turn over 60k tokens by itself cuts its own results, and keeps every one and each one’s start', async () => {
    const out = await prepareMessages(midTurn(8, 40_000));
    expect(turnResults(out)).toHaveLength(8);
    turnResults(out).forEach((m, i) => expect(m.content).toBe(truncated(i, 40_000, 4_000).replace(`r${i} `, `t${i} `)));
  });
});
