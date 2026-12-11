/**
 * Regression tests for the checkpointer thread-poison heal.
 *
 * LangGraph checkpoints at every super-step, so a turn interrupted between the
 * `agent` node (emitted `tool_calls`) and the `tools` node (appends results) —
 * a stream error, an abandoned queryStream, a recursion-limit throw, or the
 * process restarting mid-loop (common under the WS code=1006 reconnect churn,
 * and the window is ~60s wide for a Genie tool call) — durably persists an
 * AIMessage whose tool_calls have no following ToolMessage. OpenAI then 400s on
 * EVERY later turn on that thread until the 24h GC. `repairDanglingToolCalls`
 * heals on read by backfilling a stub ToolMessage per unanswered call id;
 * `prepareMessages` must run it BEFORE its tier-0 short-circuit.
 */
import { describe, it, expect } from 'vite-plus/test';
import { AIMessage, HumanMessage, ToolMessage } from '@langchain/core/messages';
import { repairDanglingToolCalls, prepareMessages } from '../base-agent.js';

const ai = (toolCalls: Array<{ id: string; name: string }>) =>
  new AIMessage({ content: '', tool_calls: toolCalls.map((tc) => ({ ...tc, args: {} })) });
const toolMsg = (id: string) => new ToolMessage({ tool_call_id: id, content: 'ok' });

/** Every assistant tool_call id must be answered by a following ToolMessage. */
function everyToolCallAnswered(messages: any[]): boolean {
  for (let i = 0; i < messages.length; i++) {
    const tcs = messages[i]?.tool_calls;
    if (!Array.isArray(tcs) || tcs.length === 0) continue;
    const answered = new Set<string>();
    for (let j = i + 1; j < messages.length; j++) {
      const t = messages[j]?._getType?.();
      if (t !== 'tool') break;
      answered.add(messages[j].tool_call_id);
    }
    if (!tcs.every((tc: any) => answered.has(tc.id))) return false;
  }
  return true;
}

describe('repairDanglingToolCalls', () => {
  it('backfills a stub for a dangling tool_call at the tail (the classic poison)', () => {
    const poisoned = [new HumanMessage('hi'), ai([{ id: 'call_1', name: 'genie' }])];
    expect(everyToolCallAnswered(poisoned)).toBe(false); // reproduce the invalid state

    const healed = repairDanglingToolCalls(poisoned);
    expect(everyToolCallAnswered(healed)).toBe(true);
    const stub = healed[healed.length - 1];
    expect(stub._getType()).toBe('tool');
    expect(stub.tool_call_id).toBe('call_1');
  });

  it('leaves a fully-answered group untouched (idempotent)', () => {
    const healthy = [new HumanMessage('hi'), ai([{ id: 'c1', name: 'f' }]), toolMsg('c1'), new AIMessage('done')];
    const out = repairDanglingToolCalls(healthy);
    expect(out).toEqual(healthy);
    expect(repairDanglingToolCalls(out)).toEqual(healthy); // running twice changes nothing
  });

  it('backfills only the MISSING id in a partially-answered group', () => {
    const partial = [
      ai([
        { id: 'c1', name: 'f' },
        { id: 'c2', name: 'g' },
      ]),
      toolMsg('c1'),
    ];
    const healed = repairDanglingToolCalls(partial);
    expect(everyToolCallAnswered(healed)).toBe(true);
    const stubs = healed.filter((m: any) => m._getType?.() === 'tool' && m.content?.includes('interrupted'));
    expect(stubs).toHaveLength(1);
    expect(stubs[0].tool_call_id).toBe('c2');
  });

  it('heals a dangling group that sits mid-history (followed by a human turn)', () => {
    const mid = [ai([{ id: 'c1', name: 'f' }]), new HumanMessage('are you there?'), new AIMessage('yes')];
    const healed = repairDanglingToolCalls(mid);
    expect(everyToolCallAnswered(healed)).toBe(true);
    // the stub is inserted right after the assistant tool_calls, before the human
    expect(healed[1]._getType()).toBe('tool');
    expect(healed[2]._getType()).toBe('human');
  });

  it('skips a tool_call with no usable id (cannot synthesize a matching result)', () => {
    const noId = [new AIMessage({ content: '', tool_calls: [{ id: '', name: 'f', args: {} }] })];
    const out = repairDanglingToolCalls(noId);
    expect(out).toHaveLength(1); // no stub appended
  });
});

describe('prepareMessages wiring', () => {
  it('heals a dangling tool_call even in the tier-0 (small history) path', async () => {
    // The bug: tier-0 returned the raw list, so the poison reached the model on
    // the common small-history turn. The repair must run before that return.
    const poisoned = [new HumanMessage('hi'), ai([{ id: 'call_1', name: 'genie' }])];
    const prepared = await prepareMessages(poisoned);
    expect(everyToolCallAnswered(prepared)).toBe(true);
  });
});
