import { HumanMessage, ToolMessage, trimMessages } from '@langchain/core/messages';

// ---------------------------------------------------------------------------
// Conversation History Management
// ---------------------------------------------------------------------------
//
// Graduated compaction strategy to stay well under the model's context limit
// (the main model's context window) while preserving conversation coherence.
//
// Tiers (by estimated token count of full history):
//   0 – 60k   : No pruning. Keep everything including tool results.
//   60k – 120k : Strip old tool call/result groups, keep last 3.
//                Truncate surviving tool results to 4000 chars.
//   120k – 200k: Strip ALL tool groups except last 2.
//                Truncate tool results to 2000 chars.
//                Inject compacted summary of older conversation turns.
//   200k+      : Aggressive — strip all tool groups except last 1.
//                Truncate to 1000 chars.
//                Inject compacted summary. Every human/AI turn is kept.
//   Then a final trim to 200k drops the oldest turns (system message kept).
//
// The tiers strip and cut EARLIER turns. The turn in progress keeps every tool
// group, and its results are cut only by the tier of its own size.
//
// Between messages, a background compaction task summarizes older turns
// using the cheap planner LLM, storing the summary per-thread. This runs
// asynchronously so the user never waits for it.
// (Implemented by ThreadCompactor in thread-compaction.ts.)

/** Max characters for tool results at each tier */
const TOOL_RESULT_LIMITS = [Infinity, 4000, 2000, 1000] as const;
/** Max tool groups to keep at each tier */
const TOOL_GROUP_LIMITS = [Infinity, 3, 2, 1] as const;
/** Token thresholds for tier boundaries */
const TIER_THRESHOLDS = [60_000, 120_000, 200_000] as const;
/** Hard ceiling — final trimMessages safety net */
const MAX_HISTORY_TOKENS = 200_000;
/** Background compaction triggers above this threshold */
export const COMPACTION_THRESHOLD = 80_000;

/**
 * Simple token counter: ~4 chars per token (OpenAI average).
 */
export function estimateTokens(msgs: Array<{ content: unknown }>): number {
  let total = 0;
  for (const msg of msgs) {
    const content = typeof msg.content === 'string' ? msg.content : JSON.stringify(msg.content ?? '');
    total += Math.ceil(content.length / 4);
  }
  return total;
}

/** Determine which tier the current token count falls in (0-3) */
function getTier(tokens: number): number {
  for (let i = 0; i < TIER_THRESHOLDS.length; i++) {
    if (tokens < TIER_THRESHOLDS[i]) return i;
  }
  return TIER_THRESHOLDS.length; // tier 3
}

/** Check if a message is a tool-related type */
function isToolMessage(msg: any): boolean {
  const t = msg?._getType?.() ?? msg?.constructor?.name ?? '';
  return t === 'tool' || t === 'ToolMessage' || t === 'ToolMessageChunk';
}

/**
 * Heal a durably-checkpointed history whose assistant `tool_calls` were never
 * answered — the thread-poison failure mode.
 *
 * LangGraph checkpoints at every super-step boundary, so a turn interrupted
 * between the `agent` node (which emitted `tool_calls`) and the `tools` node
 * (which appends the `ToolMessage` results) — a stream error, the caller
 * abandoning `queryStream`, a recursion-limit throw, or the process restarting
 * mid-loop (frequent under the WS code=1006 reconnect churn, and the window is
 * wide for a ~60s Genie tool call) — durably persists an `AIMessage` whose
 * `tool_calls` have no following results. OpenAI then rejects EVERY subsequent
 * turn on that thread ("assistant message with 'tool_calls' must be followed by
 * tool messages" / Responses "No tool output found for function call"), so the
 * session is bricked until the 24h checkpoint GC reaps it.
 *
 * We repair on read: for each unanswered `tool_call` id, append a stub
 * `ToolMessage`, so the assistant→tool sequence is always API-valid regardless
 * of where the interruption landed. Non-destructive (keeps the "assistant tried
 * to call X" turn) and idempotent (a fully-answered group is untouched). The
 * inert poison may remain in the checkpoint, but it never reaches the model.
 */
export function repairDanglingToolCalls(messages: any[]): any[] {
  const out: any[] = [];
  for (let i = 0; i < messages.length; i++) {
    const msg = messages[i];
    out.push(msg);
    const toolCalls = msg?.tool_calls;
    if (!Array.isArray(toolCalls) || toolCalls.length === 0) continue;

    // Emit the contiguous following ToolMessages and note which call ids they answer.
    const answered = new Set<string>();
    let j = i + 1;
    for (; j < messages.length && isToolMessage(messages[j]); j++) {
      out.push(messages[j]);
      const id = messages[j]?.tool_call_id;
      if (typeof id === 'string') answered.add(id);
    }

    // Backfill a stub result for any tool_call id left unanswered (the poison).
    for (const tc of toolCalls) {
      const id = tc?.id;
      if (typeof id === 'string' && id.length > 0 && !answered.has(id)) {
        out.push(
          new ToolMessage({
            tool_call_id: id,
            content: '[interrupted — no tool result was recorded for this call]',
          }),
        );
      }
    }
    i = j - 1; // skip the ToolMessages already emitted
  }
  return out;
}

/**
 * Prepare messages for the LLM with graduated compaction.
 *
 * @param messages - Full message history from checkpointer
 * @param compactedSummary - Previously generated summary of older turns (if any)
 */
export async function prepareMessages(rawMessages: any[], compactedSummary?: string): Promise<any[]> {
  // Heal any dangling tool_calls FIRST — before the tier-0 short-circuit — so an
  // interrupted turn's poison never reaches the model even when history is small
  // (the common case, which otherwise returns the raw list untouched).
  const messages = repairDanglingToolCalls(rawMessages);

  const rawTokens = estimateTokens(messages);
  const tier = getTier(rawTokens);

  // Tier 0: everything fits, no pruning needed
  if (tier === 0) return messages;

  const maxToolGroups = TOOL_GROUP_LIMITS[tier];
  const maxToolChars = TOOL_RESULT_LIMITS[tier];

  // Step 1: Identify tool groups (AI-with-tool_calls + following ToolMessages)
  const toolGroups: Array<{ aiIndex: number; toolIndices: number[] }> = [];
  for (let i = 0; i < messages.length; i++) {
    if (messages[i]?.tool_calls?.length > 0) {
      const group: number[] = [];
      for (let j = i + 1; j < messages.length; j++) {
        if (isToolMessage(messages[j])) group.push(j);
        else break;
      }
      if (group.length > 0) toolGroups.push({ aiIndex: i, toolIndices: group });
    }
  }

  // The turn in progress (after the last question) keeps every round: a round it
  // cannot see, it runs again, and ends at the step limit saying it found nothing.
  const turnStart = messages.map((m) => m?._getType?.()).lastIndexOf('human');
  const turnToolChars = TOOL_RESULT_LIMITS[getTier(estimateTokens(messages.slice(turnStart + 1)))];

  // Determine which tool groups to strip
  const stripIndices = new Set<number>();
  const groupsToStrip = toolGroups
    .slice(0, Math.max(0, toolGroups.length - maxToolGroups))
    .filter((g) => g.aiIndex < turnStart);
  for (const g of groupsToStrip) {
    stripIndices.add(g.aiIndex);
    for (const idx of g.toolIndices) stripIndices.add(idx);
  }

  // Step 2: Build filtered list with truncated tool results
  const filtered: any[] = [];

  // Inject compacted summary after the system message if we have one and are in tier 2+
  let summaryInjected = false;

  for (let i = 0; i < messages.length; i++) {
    if (stripIndices.has(i)) continue;

    const msg = messages[i];

    // Inject summary after the first system message
    if (!summaryInjected && compactedSummary && tier >= 2) {
      const msgType = msg?._getType?.() ?? '';
      if (msgType === 'system' || msgType === 'SystemMessage') {
        filtered.push(msg);
        filtered.push(new HumanMessage(`[Earlier conversation summary — reference as needed]\n${compactedSummary}`));
        summaryInjected = true;
        continue;
      }
    }

    // Truncate large tool results
    const toolChars = i > turnStart ? turnToolChars : maxToolChars;
    if (isToolMessage(msg) && typeof msg.content === 'string' && msg.content.length > toolChars) {
      const truncated = msg.content.slice(0, toolChars) + `\n... [truncated — ${msg.content.length} chars total]`;
      try {
        filtered.push(new msg.constructor({ ...msg, content: truncated }));
      } catch {
        filtered.push(msg);
      }
      continue;
    }

    filtered.push(msg);
  }

  // Step 3: Final token budget trim as safety net
  return trimMessages(filtered, {
    maxTokens: MAX_HISTORY_TOKENS,
    tokenCounter: estimateTokens,
    strategy: 'last',
    includeSystem: true,
    startOn: 'human',
  });
}
