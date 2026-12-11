/**
 * Base agent class for building TurboTwin agents
 *
 * Uses a two-phase tool selection pattern to minimize token usage:
 * 1. A cheap planner LLM selects relevant tools from a catalog
 * 2. The main LLM runs with only the selected tools bound
 */

import { AsyncLocalStorage } from 'node:async_hooks';
import { setMaxListeners } from 'node:events';
import {
  StateGraph,
  MessagesAnnotation,
  START,
  END,
  Annotation,
  MemorySaver,
  type LangGraphRunnableConfig,
} from '@langchain/langgraph';
import { ToolNode, toolsCondition } from '@langchain/langgraph/prebuilt';
import { ResponsesChatModel, type ReasoningEffort } from './responses-model.js';
import type { StructuredToolInterface } from '@langchain/core/tools';
import { HumanMessage, SystemMessage, AIMessage, ToolMessage, type BaseMessage } from '@langchain/core/messages';
import type { BaseCheckpointSaver } from '@langchain/langgraph-checkpoint';
import type { ChatMessageRow, OnDemandSubscription, SpacetimeConnections } from '@turbotwin/sdk';
import { WorkingMemory } from './working-memory.js';
import { ensureMemorySubscription, openCallerMemory, proveProject, renderMemory } from './tools/memory-tool.js';
import { getUserTokenManager, type IdentityLike, type UserTokenManager } from './user-tokens.js';
import { AgentTts, type SpeakMessageParams, type TtsPrewarmSummary } from './agent-tts.js';
import { SentenceBuffer, splitIntoSentences } from './sentence-buffer.js';
import { awaitReducer } from './tools/reducer-helpers.js';
import { writeTargetRefusal, writeTargets } from './tools/write-target.js';
import { repairHandoffCommands } from './handoff.js';
import { projectIdFromRoute, projectNameFromOrg } from './project-names.js';
import { estimateTokens, prepareMessages } from './message-history.js';
import { ThreadCompactor } from './thread-compaction.js';
import {
  DEFAULT_CHAT_PLACEHOLDER,
  UNFINISHED_REPLY_NOTE,
  chatContentMatches,
  isUnfinishedReply,
  captureOwnMessageId,
  deadPlaceholders,
  pickMissedMessages,
  subscribeToChatMessages,
  unfinishedTurnNote,
} from './chat-subscription.js';
import type { TtsConfig } from './tts-openai.js';

// These two helpers used to be declared in this file. Re-exported so base-agent's
// public surface is unchanged; do not drop as unused.
export { prepareMessages, repairDanglingToolCalls } from './message-history.js';

/**
 * Ambient context carried through an agent invocation (chat handler, tool call,
 * LLM stream). Lets tools target the session the current invocation belongs to
 * without having to plumb sessionId through every call site.
 */
export interface AgentCallContext {
  /** The chat session this invocation belongs to. */
  sessionId: bigint;
  /** The agent's presence ID, if available. */
  presenceId: bigint | null;
  /**
   * Identity of the user whose chat message triggered this invocation, if
   * known. Used by the user-token relay (`getCallerToken`) to request tokens
   * on behalf of the caller — never exposed to the LLM.
   */
  senderIdentity?: IdentityLike | null;
  /**
   * `/handoff <id>` commands a tool created this turn. The reply path makes the
   * final message quote each one exactly (`repairHandoffCommands`).
   */
  handoffCommands?: string[];
  /**
   * Set when this turn's wrap-up fell back to its note. The graph ended normally,
   * so nothing else tells the reply path to drop the text it already has.
   */
  unfinishedNote?: string;
  /**
   * `createdAt` (micros since the epoch) of the chat message that started this
   * invocation. A thread with no checkpoint is seeded from this session's chat
   * rows before it (`coldSeed`).
   */
  triggerAt?: bigint;
  /**
   * The asker's open project that `canReadProject` proved at this turn's start
   * (`proveProject`). The memory prompt, the handoff copy and the memory tool
   * read it for that project id only.
   */
  provenProjectId?: string;
  /**
   * The asker's own connection to the memory module, opened at this turn's
   * start in THE direct message with them (`openCallerMemory`). User notes are
   * read and written only over it.
   */
  callerMemory?: SpacetimeConnections;
  /**
   * The org connections of the agent that owns this invocation. Per-runner state
   * (presence id, user-token manager, edit watermarks) is keyed by this object, so
   * several runners in one process never read each other's. Optional: a context
   * built without it falls back to the process's only runner.
   */
  agentConnections?: SpacetimeConnections;
}

const agentContextStorage = new AsyncLocalStorage<AgentCallContext>();

/**
 * Returns the current agent invocation's context, or undefined if called
 * outside a `runInAgentContext` scope. Use this from custom tools to target
 * the session that triggered the current LLM call.
 */
export function getCurrentAgentContext(): AgentCallContext | undefined {
  return agentContextStorage.getStore();
}

/**
 * Run `fn` inside an agent context scope. All async work inside `fn`
 * (including tool calls made by the LLM) can observe the context via
 * `getCurrentAgentContext()`.
 */
export function runInAgentContext<T>(ctx: AgentCallContext, fn: () => Promise<T>): Promise<T> {
  return agentContextStorage.run(ctx, fn);
}

/**
 * Agent status for health reporting
 */
export interface AgentStatus {
  name: string;
  enabled: boolean;
  running: boolean;
  lastActivity: Date | null;
  eventsProcessed: number;
  errorsCount: number;
  /**
   * Number of turn stalls the stall watchdog flagged (`turnStallWarnMs`), 1 per
   * stall; a turn aborted at `turnDeadlineMs` counts once. Kept apart from
   * errorsCount: a stall is logged as an error but is not a failure the agent
   * hit, so it does not count toward the health label.
   */
  turnStalls?: number;
  /**
   * Number of chat turns that ended with no reply text, or only whitespace.
   * Kept apart from errorsCount because a chat user can cause one.
   */
  emptyReplies?: number;
  /** Number of times the per-turn tool-iteration circuit breaker tripped. */
  breakerTrips?: number;
  /** Number of times a thread hit its per-session token budget. */
  budgetHalts?: number;
  /** Per-thread estimated tokens spent (only present when a budget is configured). */
  sessionTokensSpent?: Record<string, number>;
  /** Configured per-session token budget, if any. */
  maxSessionTokens?: number;
}

/**
 * LLM configuration
 */
export interface LLMConfig {
  /** Model name (e.g., "gpt-5.4-mini", "gpt-5.4-nano") */
  model?: string;
  /**
   * Tool-selection planner + thread-compaction model. Defaults to
   * `gpt-5.4-nano`. This was a hardcoded literal with no config path, which made
   * it the one model in the system you could not change without a rebuild —
   * awkward, since it fires on every single turn and is therefore the
   * highest-call-count model we run.
   */
  plannerModel?: string;
  /**
   * @deprecated No-op. The Responses API is now the only transport — Chat
   * Completions rejects function tools whenever `reasoning_effort` is above
   * `none` (every model, not just 5.6), so keeping a second transport
   * bought nothing but a way to be silently pinned to no reasoning. Kept so
   * existing callers still compile; the value is ignored.
   */
  useResponsesApi?: boolean;
  /** Reasoning effort for the main model. Default `none` — see DEFAULT_MAIN_MODEL. */
  reasoningEffort?: ReasoningEffort;
  /** Stabilises prompt-cache routing (5.6 needs it for the improved matching). */
  promptCacheKey?: string;
  /**
   * Planner-based tool selection. Default `true`: with TOOL_SELECTION_THRESHOLD
   * or more tools, the planner picks what the main model may call each turn.
   * `false` binds EVERY tool (buildSimpleGraph), with no planner in front of
   * the main model. The planner model is still
   * constructed either way: it also runs thread compaction.
   */
  toolSelection?: boolean;
  /** API key for the LLM provider */
  apiKey: string;
  /**
   * Which key served `apiKey` above. CALLER-
   * DECLARED, never inferred — the SDK has no way to tell a BYOK key from a
   * platform key by looking at it, so whoever constructs this config must say
   * so explicitly. Recorded on every `onLlmUsage` delta this agent emits.
   * Undefined ⇒ `'platform'`, so existing callers are unaffected.
   */
  llmKeySource?: 'platform' | 'byok';
  /** Temperature (0-1) */
  temperature?: number;
  /** Max tokens for responses */
  maxTokens?: number;
}

/**
 * Base configuration for all agents
 */
export interface BaseAgentConfig {
  name: string;
  description: string;
  enabled: boolean;
  llm: LLMConfig;
  /**
   * Optional LangGraph checkpointer. Defaults to an in-process `MemorySaver`,
   * whose threads are dropped after IDLE_THREAD_TTL_MS without a turn. A thread
   * with no checkpoint (a restart, an evicted thread) is rebuilt from the mp chat
   * (`coldSeed`), so nothing durable is needed. A supplied checkpointer is
   * never evicted.
   */
  checkpointer?: BaseCheckpointSaver;
  /**
   * Max LangGraph recursion (super-step) limit per invocation. Default 50.
   * Lower for tightly-scoped agents (e.g. tour agents).
   */
  recursionLimit?: number;
  /**
   * Refuse a twin write whose target the person has not named or selected
   * (tools/write-target.ts): the model gets the refusal and asks. Default true: a
   * turn's orders come from chat. Set false only for an agent fed by its own rules
   * (a schedule, a connector), which has no person to name a twin.
   */
  guardWriteTargets?: boolean;
  /**
   * Per-session estimated-token budget. When a thread's cumulative estimated
   * token spend exceeds this at the start of a turn, the agent replies "I need
   * to pause" instead of invoking the model; before a turn's wrap-up, the turn
   * ends in its note with no model call. Undefined = no budget (existing behavior).
   */
  maxSessionTokens?: number;
  /**
   * Circuit breaker: max agent↔tools rounds within a single turn. When exceeded,
   * the turn ends with one tool-free model call that answers from what it has:
   * what it found, what it did not finish, any write, and a narrower question to
   * ask next. If that call fails or the budget is out, a note built from the
   * turn's tool calls answers instead. Default and upper limit:
   * floor((recursionLimit - 1) / 2) - 1, which is 23 at the default limit; a
   * larger value is clamped, because the graph would throw before it tripped.
   */
  maxToolIterationsPerTurn?: number;
  /**
   * Turn-stall watchdog, log-only: it never aborts a turn (turnDeadlineMs
   * does). It watches streamed turns (queryStream, and streamChatReply's
   * streaming path); the non-streaming fallback is not watched. When such a
   * turn produces no planner output, no model text token or whole message and
   * no tool result for this long, the agent logs a 'turn stalled' error line
   * naming the thread, the last graph node and any tool call that node asked
   * for, and adds 1 to turnStalls. While the stall lasts the line repeats every
   * interval, 10 lines at most, and the count stays at one per stall. The
   * first output after a stall logs one 'turn resumed' line with the silent
   * time. Must exceed the longest legitimate gap between outputs, such as the
   * slowest tool call, a reasoning model's think time before its first token,
   * or a long streamed tool-call argument (only text tokens and whole messages
   * count as output), or healthy turns count as stalls.
   * Default 0: off, and a turn arms no timer. An agent opts in with an interval
   * that fits its own tools, because no one value suits every agent built on
   * this SDK. Any value that is not a number from 1 to 2147483647 (about 24.8
   * days), Infinity included, is off too: setTimeout cannot honour those, and
   * the watch would fire nonstop.
   */
  turnStallWarnMs?: number;
  /**
   * Turn deadline: a chat turn still running this long after it started is
   * aborted through its AbortController, which also aborts the model request
   * in flight. The agent logs a 'turn aborted at the deadline' error line and
   * adds 1 to turnStalls, unless the stall watch already counted this stall.
   * streamChatReply then edits a note over the placeholder that names the
   * question, the tools the turn called and what to ask next (on the
   * non-streaming fallback it sends the note as a second message), and the
   * session's next message can run. Covers both paths. A tool call already
   * running is not cancelled. Default 0: off;
   * the same off values as turnStallWarnMs apply. Must exceed the longest
   * legitimate turn.
   */
  turnDeadlineMs?: number;
  /** Optional OpenAI TTS — gated by `enabled`; uses `emit_chat_audio` when on. */
  tts?: TtsConfig;
  /**
   * Called with REAL LLM token-usage deltas (`response.usage_metadata`,
   * accumulated across main/planner/compaction calls and drained once per
   * turn). Wire it to metering (org-module `record_agent_llm_usage`
   * → billing). Errors thrown by the hook are swallowed — metering must never
   * break a reply. Undefined = usage still tracked for the budget guard, but
   * never reported.
   */
  /**
   * Per-turn metering. Fires once per model, per turn — a turn that used the
   * main model AND the planner AND background compaction emits THREE deltas,
   * because they can be different models at different prices, which a meter
   * must weight separately.
   *
   * `model` is what the provider actually served (`response_metadata.model_name`),
   * not what we asked for. `cachedInputTokens` is a SUBSET of `inputTokens`.
   *
   * `keySource` mirrors `LLMConfig.llmKeySource` — caller-declared, never
   * inferred. `'platform'` when unset, so a consumer that never sets it gets
   * the same deltas as before the field existed.
   */
  onLlmUsage?: (delta: {
    model: string;
    inputTokens: number;
    cachedInputTokens: number;
    outputTokens: number;
    reasoningTokens: number;
    keySource: 'platform' | 'byok';
  }) => void;
  /**
   * Org-level AI credits gate: checked at the start of a turn, where `true`
   * short-circuits it with `AI_CREDITS_EXHAUSTED_REPLY` instead of calling the
   * LLM, and before its wrap-up, where `true` ends it in its note. Wire it to the org module's public `ai_budget_state`
   * (`over_budget`). Fail-open: undefined / throwing hook / no data ⇒ not
   * exhausted. Worst-case overshoot ≈ one turn (deltas land per turn).
   */
  isLlmBudgetExhausted?: () => boolean;
}

/** The main chat/tool-calling model. */
const DEFAULT_MAIN_MODEL = 'gpt-6-luna';

/**
 * Planner + compaction model. Once an agent binds TOOL_SELECTION_THRESHOLD or
 * more tools, it fires on EVERY turn (before the main model), so it is the
 * highest-call-count model in the system — and the cheapest by design.
 *
 * The main model never sees every tool. It sees core (getCoreToolNames) + up to
 * MAX_SELECTED_TOOLS of what this model picked. A tool the planner omits is one
 * the main model CANNOT call, no matter how good its description is — so a chain
 * the main model must run end to end belongs in core (DEFAULT_CORE_TOOL_NAMES).
 */
const DEFAULT_PLANNER_MODEL = 'gpt-5.4-nano';

/**
 * Reasoning effort for both models, sent EXPLICITLY rather than inherited: 5.4
 * models default to `none` on the wire but 5.6 models default to `medium`, so a
 * bare model swap would silently turn reasoning on.
 *
 * It also matters mechanically for the planner: reasoning tokens count against
 * `max_output_tokens`, and the planner's budget is 256, so any effort above
 * `none` can eat the whole budget and return an empty tool list.
 */
const DEFAULT_REASONING_EFFORT: ReasoningEffort = 'none';

/** Default LangGraph recursion limit per invocation. */
const DEFAULT_RECURSION_LIMIT = 50;

/**
 * A thread with no turn for this long loses its checkpoint (only the MemorySaver
 * BaseAgent built itself). Its next message rebuilds it from the mp chat.
 */
const IDLE_THREAD_TTL_MS = 24 * 60 * 60 * 1000;

/** Cold seed: at most this many chat rows, each cut to this many characters. */
const SEED_ROWS = 20;
const SEED_ROW_CHARS = 1_000;

/**
 * The most tool rounds a turn can run and still end on its own. The selecting
 * graph spends a step on the planner and two on each round, so its k-th model call
 * is step 2k, and LangGraph throws when a graph finishes exactly on its last step
 * even with the reply checkpointed: floor((limit - 1) / 2) is the last safe model
 * call. The wrap-up takes that call, which leaves one round less. Both graphs get
 * this bound; the simple one has a step to spare.
 */
const maxToolRounds = (recursionLimit: number): number => Math.max(0, Math.floor((recursionLimit - 1) / 2) - 1);

/** Default turn-stall watchdog interval: 0 = off, an agent opts in (see `turnStallWarnMs`). */
const DEFAULT_TURN_STALL_WARN_MS = 0;

/** Default turn deadline: 0 = off, an agent opts in (see `turnDeadlineMs`). */
const DEFAULT_TURN_DEADLINE_MS = 0;

/**
 * Ends a turn's pre-stream await when the turn's signal aborts, rejecting as an
 * aborted LangGraph run does (a bare "Abort"; the deadline flag says why). The
 * hung promise cannot be cancelled and keeps running; only the turn stops waiting.
 */
function abortable<T>(promise: Promise<T>, signal: AbortSignal): Promise<T> {
  return new Promise<T>((resolve, reject) => {
    const onAbort = () => reject(new Error('Abort'));
    signal.addEventListener('abort', onAbort, { once: true });
    // Handled before the aborted check: a step that rejects after the turn gave up
    // must not become an unhandled rejection, which can end the process.
    promise.then(resolve, reject).finally(() => signal.removeEventListener('abort', onAbort));
    if (signal.aborted) onAbort();
  });
}

/** A turn queryStream aborted at `turnDeadlineMs` or for a shutdown, already logged and counted. */
class TurnDeadlineError extends Error {
  constructor(
    message: string,
    readonly reason: 'deadline' | 'shutdown',
  ) {
    super(message);
  }
}

/**
 * Longest delay setTimeout honours. Node runs a longer one, Infinity, or one
 * under 1 ms after 1 ms instead, so the stall watch would fire nonstop.
 */
const MAX_TIMER_DELAY_MS = 2_147_483_647;

/** A timer option is on only for a delay setTimeout honours: 0 is the off switch, and so is any other value. */
const isTimerDelay = (ms: number): boolean => Number.isFinite(ms) && ms >= 1 && ms <= MAX_TIMER_DELAY_MS;

/**
 * 'turn stalled' lines one stall logs before the watch goes quiet until the
 * turn resumes. A turn that never resumes, such as one a restart left behind,
 * would otherwise log every interval for the life of the process.
 */
const MAX_STALL_LINES = 10;

/** After a drain runs out and aborts its turns: how long their "could not finish" edits get to land. */
const DRAIN_ABORT_GRACE_MS = 5_000;

/** Graceful reply when a session's token budget stops a turn before it starts. */
const GUARD_HALT_REPLY = 'I need to pause — this session hit its processing budget.';

/** The last call of a turn past its tool rounds: sent with it only, never stored in the thread. */
const WRAP_UP_INSTRUCTION =
  'You have used every tool step of this turn and cannot call any more tools. Answer the user now, in their language, ' +
  'from the tool results above only. Say what you found; what you did not finish; any change you made this turn, and ' +
  'if you cannot tell whether a change went through, say it may already be saved; then one specific, narrower question ' +
  'or next step the user can send to get the rest. Do not invent anything and do not say you will keep looking.';

/** Reply when the ORG's included AI credits allowance is exhausted. */
const AI_CREDITS_EXHAUSTED_REPLY =
  "This organization's included AI credits are used up for this period — upgrade the plan or add your own OpenAI key to keep going.";

/** Minimum tool count to trigger dynamic tool selection */
const TOOL_SELECTION_THRESHOLD = 15;

/**
 * How much of each tool's description the PLANNER sees when deciding whether the
 * main model may call it at all.
 *
 * Was 120, which cut mid-sentence and often mid-word: `spotlight_ui`'s real
 * description is 547 chars and the planner's copy ended at "...with a short mess",
 * losing both "Use this to SHOW the user where something is" and the targetId list,
 * so the planner almost never offered tools a system prompt mandated by name. The
 * main model got the full string; the model deciding whether it ever SEES the tool
 * got a fragment.
 *
 * 250 captures the "Use this to ..." relevance clause for every tool we ship. The
 * planner only needs enough to judge RELEVANCE — the main model still receives the
 * untruncated description — so this is deliberately not uncapped: the catalog
 * scales with tool count and goes out on every turn.
 */
const PLANNER_CATALOG_CHARS = 250;

/** Max tools to select per query (core tools + selected specialized tools) */
const MAX_SELECTED_TOOLS = 15;

/** TTL for cached tool selections in working memory (10 minutes) */
const TOOL_SELECTION_CACHE_TTL_MS = 10 * 60 * 1000;

/** Prefix for tool selection cache keys in working memory */
const TOOL_CACHE_PREFIX = '_tool_sel:';

/** Node name for the tool selection planner in the selecting graph */
const SELECT_TOOLS_NODE = 'select_tools';

/** Simple string hash for cache keys */
function simpleHash(str: string): string {
  let hash = 0;
  for (let i = 0; i < str.length; i++) {
    const char = str.charCodeAt(i);
    hash = (hash << 5) - hash + char;
    hash |= 0; // Convert to 32-bit integer
  }
  return hash.toString(36);
}

/**
 * Lightweight tool catalog entry — just name + description, no schema.
 * This is what the planner LLM sees (~10-20 tokens per tool).
 */
interface ToolCatalogEntry {
  name: string;
  description: string;
}

/**
 * Tools the base agent always binds (no planner selection needed); what
 * `BaseAgent.getCoreToolNames()` returns unless a subclass overrides it.
 */
export const DEFAULT_CORE_TOOL_NAMES: readonly string[] = Object.freeze([
  // Query tools — most common for knowledge agents
  'query_table',
  'search_tables',
  'get_table_info',
  'list_tables',
  'get_twin_info',
  'list_twins',
  // The clip note get_twin_info and query_table put on a collected property
  // (serializeForTool) names this tool: the other end of that chain.
  'query_collected_rows',
  // Reducer tools — needed for any write operations.
  //
  // All THREE steps of the write chain are core, deliberately. When
  // `get_reducer_info` was not, a write could be discovered (`search_reducers`,
  // core) and executed (`call_reducer`, core) while the parameter-schema lookup
  // BETWEEN them was left to the planner's discretion. Whenever the planner
  // left it out, the model called AddTwin with `{twinId}` and no `dtmi` and
  // reported success. Never split a required chain across the core boundary.
  'search_reducers',
  'get_reducer_info',
  'call_reducer',
]);

/**
 * State for the tool-selecting agent graph.
 * Extends MessagesAnnotation with a selectedTools field.
 */
const AgentState = Annotation.Root({
  ...MessagesAnnotation.spec,
  /** Tool names selected by the planner (empty = use all core tools) */
  selectedTools: Annotation<string[]>({
    reducer: (_prev, next) => next,
    default: () => [],
  }),
});

/**
 * One turn's system prompt, passed in the run config (`configurable.__turnPrompt`),
 * never stored in graph state. `base` is the static prompt, a stable cache prefix
 * across turns and threads; `tail` is the per-turn rest (null when `full` does not
 * start with `base`).
 */
interface TurnPrompt {
  base: string;
  tail: string | null;
  full: string;
}

const isType = (m: BaseMessage, type: string) => m?._getType?.() === type;

/**
 * Put the system prompt into the model input. Stored system messages are dropped
 * (a checkpoint written before the prompt left graph state still holds one per
 * turn). The base prompt goes first and the tail just before the last
 * HumanMessage. With no turn prompt (a direct `agent.invoke` caller that puts a
 * SystemMessage in its input) the last stored one goes first.
 */
function placeSystemPrompt(messages: BaseMessage[], turn: TurnPrompt | undefined): BaseMessage[] {
  const rest = messages.filter((m) => !isType(m, 'system'));
  if (!turn) {
    const last = messages.filter((m) => isType(m, 'system')).pop();
    return last ? [last, ...rest] : rest;
  }
  if (!turn.tail) return [new SystemMessage(turn.full), ...rest];
  let at = rest.length;
  while (at > 0 && !isType(rest[at - 1], 'human')) at--;
  at = at > 0 ? at - 1 : rest.length;
  return [new SystemMessage(turn.base), ...rest.slice(0, at), new SystemMessage(turn.tail), ...rest.slice(at)];
}

/** The subset of a `PlayerFocus` row the live-context block reads. */
export interface AskerFocus {
  currentRoute?: string | null;
  currentTab?: string | null;
  focusedTwinId?: string | null;
  focusedTwinDtmi?: string | null;
  selectedTwinIdsJson?: string | null;
}

/** `selected_twin_ids_json` is a free-text column (defaults to "[]") — never trust its shape. */
function parseSelectedTwinIds(json: unknown): string[] {
  if (typeof json !== 'string' || json.trim() === '') return [];
  try {
    const parsed: unknown = JSON.parse(json);
    if (!Array.isArray(parsed)) return [];
    return parsed.filter((id): id is string => typeof id === 'string' && id !== '');
  } catch {
    return [];
  }
}

/**
 * Render the "Asker Live Context (authoritative)" block from a PlayerFocus row.
 *
 * Exported and pure so a benchmark can grade the REAL string. A hand-copied block
 * silently goes stale the moment this one changes, and the benchmark then measures
 * a prompt nobody ships.
 *
 * A route is a WEB concept; the Unreal client writes none. This used to bail whenever
 * `currentRoute` was empty, which dropped the focused twin for every non-web caller —
 * a consumer's agent saw an empty live context. Bail only when nothing useful is present.
 *
 * `projectName` (the route's project, when the caller can name it) is stated next to
 * the numeric id, so the agent can say which project it answered from.
 */
export function formatAskerLiveContext(focus: AskerFocus | undefined | null, projectName?: string | null): string | null {
  if (!focus?.currentRoute && !focus?.focusedTwinId) return null;

  const parts: string[] = [];
  if (focus.currentRoute) {
    parts.push(`is currently on route "${focus.currentRoute}"` + (focus.currentTab ? ` (tab: ${focus.currentTab})` : ''));
  }
  if (focus.focusedTwinId) {
    parts.push(
      `has focused twin: ${focus.focusedTwinId}` + (focus.focusedTwinDtmi ? ` (model: ${focus.focusedTwinDtmi})` : ''),
    );
  }
  // Selected twins are the scope for "these", "both of them", "compare them".
  const selected = parseSelectedTwinIds(focus.selectedTwinIdsJson);
  if (selected.length > 0) {
    parts.push(`has selected twin(s): ${selected.join(', ')}`);
  }

  const projectMatch = focus.currentRoute ? /\/project\/(\d+)/.exec(focus.currentRoute) : null;
  return (
    `The user you are replying to ${parts.join(', and ')}. ` +
    (projectMatch
      ? projectName
        ? `Their current project is "${projectName}" (NUMERIC id ${projectMatch[1]}). `
        : `Their current project is the one with NUMERIC id ${projectMatch[1]}. `
      : '') +
    'This is live ground truth from the presence system — it OVERRIDES any project, ' +
    'route, twin, or placeholder mentioned earlier in this conversation. Resolve ' +
    'pronouns and deictics ("it", "this truck", "these") against it before calling any tool.'
  );
}

/**
 * Base class for all TurboTwin agents
 */
export abstract class BaseAgent {
  protected readonly name: string;
  protected readonly description: string;
  protected readonly connections: SpacetimeConnections;
  /** User-token relay consumer (caches audience-scoped caller tokens). */
  protected readonly userTokens: UserTokenManager;
  /**
   * The telemetry value tables, subscribed only while an agent reads them
   * (see {@link ensureTelemetryValues}). Set by the AgentRunner that left them
   * out of its standing telemetry subscription; null when they are subscribed
   * all the time, or when the agent has no telemetry connection of its own.
   */
  private telemetryValues: OnDemandSubscription | null = null;
  /**
   * The main model. BaseAgent only ever consumes it through `bindTools()` +
   * `invoke()` (see runModelNode) — the seam that made swapping the transport a
   * one-file change instead of a rewrite.
   */
  protected readonly llm: ResponsesChatModel;
  protected readonly plannerLlm: ResponsesChatModel;
  protected readonly checkpointer: BaseCheckpointSaver;
  /** True when BaseAgent built the MemorySaver itself: only then are idle threads evicted. */
  private readonly ownsCheckpointer: boolean;
  /** Last turn end per thread (ms), for the idle sweep in endTurn. */
  private readonly lastTurnAt = new Map<string, number>();

  /** Configured LangGraph recursion limit per invocation. */
  protected readonly recursionLimit: number;
  private readonly guardWriteTargets: boolean;
  /** Configured per-session token budget (undefined = unbounded). */
  protected readonly maxSessionTokens?: number;
  /** Configured per-turn tool-iteration circuit-breaker ceiling. */
  protected readonly maxToolIterationsPerTurn: number;
  /** Configured turn-stall watchdog interval in ms (0 = off). */
  protected readonly turnStallWarnMs: number;
  /** Configured turn deadline in ms (0 = off). */
  protected readonly turnDeadlineMs: number;
  /** Estimated tokens spent per thread (only tracked when a budget is set). */
  private readonly sessionTokensSpent: Map<string, number> = new Map();
  /** Metering sink for real LLM usage deltas. */
  private readonly onLlmUsage?: (delta: {
    model: string;
    inputTokens: number;
    cachedInputTokens: number;
    outputTokens: number;
    reasoningTokens: number;
    keySource: 'platform' | 'byok';
  }) => void;
  /**
   * Which key this agent's `apiKey` is —
   * recorded on every `onLlmUsage` delta. Caller-declared via
   * `LLMConfig.llmKeySource`; defaults to `'platform'` so an agent that never
   * sets it behaves exactly as before.
   */
  private readonly llmKeySource: 'platform' | 'byok';
  /** Org-level AI credits gate — see BaseAgentConfig. */
  private readonly isLlmBudgetExhaustedHook?: () => boolean;
  /** Real token usage accumulated since the last per-turn drain. */
  /**
   * Pending metering, bucketed BY MODEL.
   *
   * One scalar pair would blend the main, planner and compaction models into a
   * single number, so a meter could not tell one model's tokens from another's,
   * though their prices differ. Model-aware billing is impossible without this
   * split; it is the prerequisite, not a detail.
   */
  /** What we asked for. Metering prefers the model the provider says it SERVED. */
  private readonly mainModelName: string;
  private readonly plannerModelName: string;

  private pendingLlmUsage = new Map<
    string,
    { inputTokens: number; cachedInputTokens: number; outputTokens: number; reasoningTokens: number }
  >();
  /** Count of stalled turns flagged by the stall watchdog (not part of errorsCount). */
  private turnStalls = 0;
  /** Count of chat turns that ended with no reply text (not part of errorsCount). */
  private emptyReplies = 0;
  /** Count of circuit-breaker trips (per-turn tool-iteration cap exceeded). */
  private breakerTrips = 0;
  /** Count of per-session token-budget halts. */
  private budgetHalts = 0;
  protected agent: any | null = null;

  /** All registered tools */
  private allTools: StructuredToolInterface[] = [];
  /** Tool lookup by name */
  private toolMap: Map<string, StructuredToolInterface> = new Map();
  /** Lightweight catalog for the planner (name + description only) */
  private toolCatalog: ToolCatalogEntry[] = [];
  /** Names of core tools that are always available (no selection needed) */
  private coreToolNames: Set<string> = new Set();
  /** Whether dynamic tool selection is active (enough tools to warrant it) */
  private useDynamicSelection: boolean = false;
  /** `LLMConfig.toolSelection` — false forces every tool bound (planner off). */
  private readonly toolSelection: boolean;
  /** In-process cache for tool selection results (question hash → tool names) */
  private toolSelectionCache: WorkingMemory = new WorkingMemory();
  /** Background compaction summaries per thread (thread-compaction.ts). */
  private readonly threads: ThreadCompactor;
  /**
   * Agent-node invocations within the current turn, keyed by thread id
   * (circuit-breaker counter). Per-thread so concurrent sessions on the single
   * event loop do not reset or inflate each other's count. Entries are cleared
   * by `endTurn` when a turn completes.
   */
  private turnIterations = new Map<string, number>();
  /**
   * Newest `createdAt` handed to `onChatMessage`, per session. On the instance,
   * so it survives the runner's stop()/start() on a reconnect: the start pass
   * never answers a message twice.
   */
  private chatDispatchedAt = new Map<string, bigint>();
  /** Dead placeholders are replaced once per process, before any turn can be in flight. */
  private chatPlaceholdersSwept = false;
  /** Set by drain(): no new chat turn starts, so the next instance answers it. */
  private draining = false;
  /** What drain() waits for: chat turns, and the work a subclass passes to track(). */
  private inFlight = new Set<Promise<unknown>>();
  /** Shutdown aborts of the turns now running (see armTurnDeadline), fired when a drain runs out. */
  private liveTurns = new Set<() => void>();

  protected enabled: boolean;
  protected running: boolean = false;
  protected lastActivity: Date | null = null;
  protected eventsProcessed: number = 0;
  protected errorsCount: number = 0;

  private readonly agentTts: AgentTts | null;

  constructor(agentConfig: BaseAgentConfig, connections: SpacetimeConnections) {
    this.name = agentConfig.name;
    this.description = agentConfig.description;
    this.enabled = agentConfig.enabled;
    this.connections = connections;
    // Attach the user-token relay consumer early so grants (including
    // unsolicited pushes) are received for the lifetime of the agent.
    this.userTokens = getUserTokenManager(connections);

    // Main LLM for agent reasoning and tool use. One transport only (Responses);
    // `llm.useResponsesApi` is a deprecated no-op.
    this.mainModelName = agentConfig.llm.model ?? DEFAULT_MAIN_MODEL;
    this.toolSelection = agentConfig.llm.toolSelection ?? true;
    this.llm = new ResponsesChatModel({
      model: this.mainModelName,
      apiKey: agentConfig.llm.apiKey,
      // Responses calls this max_output_tokens; the Chat-Completions name
      // (max_completion_tokens) is silently ignored there.
      maxOutputTokens: agentConfig.llm.maxTokens ?? 4096,
      reasoningEffort: agentConfig.llm.reasoningEffort ?? DEFAULT_REASONING_EFFORT,
      promptCacheKey: agentConfig.llm.promptCacheKey,
      // Only when explicitly set — reasoning models reject an explicit temperature.
      ...(agentConfig.llm.temperature !== undefined ? { temperature: agentConfig.llm.temperature } : {}),
    });

    // Cheap planner LLM for tool selection (~100 tokens output). Also the
    // compaction model. Overridable now that metering prices it separately.
    this.plannerModelName = agentConfig.llm.plannerModel ?? DEFAULT_PLANNER_MODEL;
    this.plannerLlm = new ResponsesChatModel({
      model: this.plannerModelName,
      apiKey: agentConfig.llm.apiKey,
      maxOutputTokens: 256,
      reasoningEffort: DEFAULT_REASONING_EFFORT,
    });

    // Conversation state. A supplied checkpointer is the caller's to manage.
    this.ownsCheckpointer = !agentConfig.checkpointer;
    this.checkpointer = agentConfig.checkpointer ?? new MemorySaver();
    // The planner LLM also summarizes. Arrows read `this` per call, so a spy on trackLlmUsage sees it.
    this.threads = new ThreadCompactor({
      name: this.name,
      checkpointer: this.checkpointer,
      summarize: (prompt) => this.plannerLlm.invoke([new HumanMessage(prompt)]),
      onUsage: (response) => this.trackLlmUsage(response, this.plannerModelName),
    });

    // Loop & cost guards (defaults preserve current behavior).
    this.recursionLimit = agentConfig.recursionLimit ?? DEFAULT_RECURSION_LIMIT;
    this.guardWriteTargets = agentConfig.guardWriteTargets ?? true;
    this.maxSessionTokens = agentConfig.maxSessionTokens;
    this.onLlmUsage = agentConfig.onLlmUsage;
    this.llmKeySource = agentConfig.llm.llmKeySource ?? 'platform';
    this.isLlmBudgetExhaustedHook = agentConfig.isLlmBudgetExhausted;
    this.maxToolIterationsPerTurn = Math.min(
      agentConfig.maxToolIterationsPerTurn ?? Infinity,
      maxToolRounds(this.recursionLimit),
    );
    this.turnStallWarnMs = agentConfig.turnStallWarnMs ?? DEFAULT_TURN_STALL_WARN_MS;
    this.turnDeadlineMs = agentConfig.turnDeadlineMs ?? DEFAULT_TURN_DEADLINE_MS;

    this.agentTts =
      agentConfig.tts?.enabled && agentConfig.tts.apiKey
        ? new AgentTts(
            agentConfig.name,
            agentConfig.tts,
            connections,
            (label, fn) => this.callReducer(label, fn),
            (err) => this.recordError(err),
          )
        : null;
  }

  /** Whether TTS is configured and enabled for this agent instance. */
  protected isTtsEnabled(): boolean {
    return this.agentTts != null;
  }

  /**
   * Index `tts_cache` after multiplayer is ready. Call from `start()` when TTS is enabled.
   */
  protected setupTtsCache(): void {
    this.agentTts?.setupCacheIndex();
  }

  /**
   * Synthesize and emit audio for an existing chat message (narration / one-shot chat).
   */
  protected async speakTextForMessage(params: SpeakMessageParams): Promise<void> {
    if (!this.agentTts) return;
    try {
      await this.agentTts.speakMessage(params);
    } catch (err) {
      console.error(`[agent-sdk] ${this.name} TTS: speak failed session=${params.sessionId} msg=${params.messageId}`, err);
      this.recordError(err);
    }
  }

  /**
   * Pre-warm the TTS cache for a batch of texts — synthesize-and-store only,
   * no audio is emitted to any session. Null when TTS is disabled. Never
   * throws: per-sentence failures are counted in the summary and a wholesale
   * failure resolves null, so callers can fire-and-forget from narration
   * setup paths. See {@link AgentTts.prewarmTexts}.
   */
  protected async prewarmTts(presenceId: bigint, texts: string[]): Promise<TtsPrewarmSummary | null> {
    if (!this.agentTts || texts.length === 0) return null;
    try {
      return await this.agentTts.prewarmTexts(presenceId, texts);
    } catch (err) {
      console.error(`[agent-sdk] ${this.name} TTS: prewarm failed`, err);
      this.recordError(err);
      return null;
    }
  }

  /** Tear down TTS listeners (call from agent `stop()`). */
  protected shutdownTts(): void {
    this.agentTts?.shutdown();
  }

  /**
   * Get the system prompt for this agent
   */
  protected abstract getSystemPrompt(): string;

  /**
   * Get the tools available to this agent
   */
  protected abstract getTools(): StructuredToolInterface[];

  /**
   * True when the asker may read project `projectId` (the project they have
   * open). Asked once at turn start, only when the org-module roles did not
   * prove it (an org-wide agent sees no project rosters); a `true` puts that
   * project's notes in the turn's prompt and handoff copy. Default: not proven.
   * A false or a throw keeps them out.
   */
  protected async canReadProject(_projectId: string): Promise<boolean> {
    return false;
  }

  /**
   * The asker's own connections holding the memory module, signed in with
   * their relayed token: the module shows a person's user notes only to that
   * person. Asked at turn start, only in THE direct message with the asker.
   * Default: none, so user notes are not available.
   */
  protected async callerMemoryConnections(): Promise<SpacetimeConnections | null> {
    return null;
  }

  /**
   * Core tools that are always bound to the LLM (no selection needed).
   * Override in subclasses to customize. These are the tools the agent
   * uses most frequently and should always be available.
   *
   * Return empty array to let the planner select all tools dynamically.
   */
  protected getCoreToolNames(): string[] {
    return [...DEFAULT_CORE_TOOL_NAMES];
  }

  /**
   * Initialize the agent - called by start()
   * Subclasses can pass additional tools (e.g. memory tools) via extraTools.
   */
  protected initialize(extraTools: StructuredToolInterface[] = []): void {
    const agentTools = this.getTools();
    this.allTools = [...agentTools, ...extraTools];
    ensureMemorySubscription(this.connections.memory);

    // Build tool lookup and catalog
    this.toolMap = new Map(this.allTools.map((t) => [t.name, t]));
    this.toolCatalog = this.allTools.map((t) => ({
      name: t.name,
      description: (t.description ?? '').slice(0, PLANNER_CATALOG_CHARS),
    }));
    this.coreToolNames = new Set(this.getCoreToolNames().filter((name) => this.toolMap.has(name)));

    // Only use dynamic selection if we have enough tools to justify it
    this.useDynamicSelection = this.toolSelection && this.allTools.length >= TOOL_SELECTION_THRESHOLD;

    if (this.useDynamicSelection) {
      this.agent = this.buildToolSelectingGraph();
      const specializedCount = this.allTools.length - this.coreToolNames.size;
      console.log(
        `[agent-sdk] Agent initialized: ${this.name} (${this.allTools.length} tools, ` +
          `${this.coreToolNames.size} core + ${specializedCount} on-demand)`,
      );
    } else {
      // Few enough tools — just use a simple graph with all tools bound
      this.agent = this.buildSimpleGraph(this.allTools);
      console.log(`[agent-sdk] Agent initialized: ${this.name} (${this.allTools.length} tools, all bound)`);
    }
  }

  /** AgentRunner: the value tables are not in the standing subscription, take them from `values`. */
  useTelemetryValuesOnDemand(values: OnDemandSubscription): void {
    this.telemetryValues = values;
  }

  /**
   * Subscribe the telemetry value tables of this agent's own telemetry
   * connection and wait for the rows; the subscription ends after some minutes
   * without a call. Every tool call does this first. Call it yourself before
   * you read `connections.telemetry.db` outside a tool (a trigger, a timer).
   * No-op when the tables are subscribed all the time, and for an org-scoped
   * agent (it reads the caller's project with one-off queries).
   */
  protected async ensureTelemetryValues(): Promise<void> {
    await this.telemetryValues?.ensure();
  }

  /**
   * ToolNode wrapped to log every call (name, args, outcome). Without it a turn
   * where the model claims a write it never made leaves no trace in the logs.
   */
  private loggedToolNode(tools: StructuredToolInterface[]) {
    const toolNode = new ToolNode(tools);
    const clip = (s: string) => (s.length > 200 ? `${s.slice(0, 200)}...` : s);
    return async (state: { messages: BaseMessage[] }, config?: LangGraphRunnableConfig) => {
      const calls = (state.messages[state.messages.length - 1] as AIMessage).tool_calls ?? [];
      const refused = this.refuseWrites(calls, state.messages);
      // Tools read telemetry values from the cache: have them there before any tool runs.
      if (this.telemetryValues) await this.telemetryValues.ensure();
      // ToolNode runs only the calls with no result yet, so a refused write never reaches its tool.
      const out = await toolNode.invoke(refused.length ? { messages: [...state.messages, ...refused] } : state, config);
      const ran: any[] = Array.isArray(out) ? out : (out?.messages ?? []);
      const results = [...refused, ...ran];
      for (const r of results) {
        if (!r?.tool_call_id) continue;
        const args = calls.find((c) => c.id === r.tool_call_id)?.args;
        const text = typeof r.content === 'string' ? r.content : JSON.stringify(r.content);
        console.log(
          `[agent-sdk] ${this.name} tool ${r.name} ${r.status === 'error' ? 'ERROR' : 'ok'} ` +
            `args=${clip(JSON.stringify(args ?? {}))} result=${clip(text)}`,
        );
      }
      return refused.length ? { messages: results } : out;
    };
  }

  /** A refusal ToolMessage for each call whose twin the asker has not named or selected. */
  private refuseWrites(calls: NonNullable<AIMessage['tool_calls']>, messages: BaseMessage[]): ToolMessage[] {
    if (!this.guardWriteTargets || !calls.some((c) => writeTargets(c).length > 0)) return [];
    let selected: string[] = [];
    try {
      const focus = this.askerFocus();
      selected = [
        ...parseSelectedTwinIds(focus?.selectedTwinIdsJson),
        ...(focus?.focusedTwinId ? [focus.focusedTwinId] : []),
      ];
    } catch {
      // No presence to read: only a name in the chat lets the write through.
    }
    return calls.flatMap((c) => {
      const refusal = writeTargetRefusal(c, messages, selected);
      return refusal ? [new ToolMessage({ tool_call_id: c.id ?? '', name: c.name, content: refusal })] : [];
    });
  }

  /**
   * Build a simple agent graph with all tools always bound.
   * Used when tool count is below the dynamic selection threshold.
   */
  private buildSimpleGraph(tools: StructuredToolInterface[]) {
    const toolNode = this.loggedToolNode(tools);
    const boundModel = this.llm.bindTools(tools);

    const callModel = (state: typeof MessagesAnnotation.State, config?: LangGraphRunnableConfig) =>
      this.runModelNode(() => boundModel, state.messages, config);

    const graph = new StateGraph(MessagesAnnotation)
      .addNode('agent', callModel)
      .addNode('tools', toolNode)
      .addEdge(START, 'agent')
      .addConditionalEdges('agent', toolsCondition)
      .addEdge('tools', 'agent');

    return graph.compile({ checkpointer: this.checkpointer });
  }

  /**
   * Build the tool-selecting agent graph.
   *
   * Flow:
   *   START → select_tools → agent → [tools ↔ agent loop] → END
   *
   * The select_tools node uses a cheap LLM to pick which specialized tools
   * are relevant, then the agent node binds only core + selected tools.
   */
  private buildToolSelectingGraph() {
    // Build the catalog string for the planner prompt (specialized tools only)
    const specializedCatalog = this.toolCatalog
      .filter((t) => !this.coreToolNames.has(t.name))
      .map((t) => `- ${t.name}: ${t.description}`)
      .join('\n');

    // ToolNode needs ALL tools registered so it can execute any that get called
    const toolNode = this.loggedToolNode(this.allTools);

    // --- Node: select_tools ---
    // Quick planner call to pick relevant specialized tools (with caching)
    const selectTools = async (state: typeof AgentState.State) => {
      // The latest user message, plus the one before it as context: a follow-up
      // like "and an hour ago?" names no tools on its own.
      const [lastUserMsg, prevUserMsg] = [...state.messages]
        .reverse()
        .filter((m) => m._getType?.() === 'human' || (m as any).constructor?.name === 'HumanMessage');
      const userText = typeof lastUserMsg?.content === 'string' ? lastUserMsg.content : 'general query';
      const prevText = typeof prevUserMsg?.content === 'string' ? prevUserMsg.content.slice(0, 300) : '';
      const questionText = prevText
        ? `User question: ${userText}\n(Previous user message, context only: ${prevText})`
        : `User question: ${userText}`;

      // Check working memory cache for a previous tool selection for this exact question
      const cacheKey = `${TOOL_CACHE_PREFIX}${simpleHash(questionText)}`;
      const cached = this.toolSelectionCache.get<string[]>(cacheKey);
      if (cached) {
        console.log(`[agent-sdk] ${this.name} planner picked (cached): ${cached.join(', ') || '(none)'}`);
        return { selectedTools: cached };
      }

      const plannerPrompt = `You are a tool selector. Given a user question, pick which specialized tools are needed.

ALWAYS-AVAILABLE tools (do not list these):
${[...this.coreToolNames].join(', ')}

SPECIALIZED tools (pick only what's needed, return tool names as comma-separated list):
${specializedCatalog}

Rules:
- Return ONLY a comma-separated list of tool names, nothing else
- Pick 2-7 tools maximum
- If unsure, pick more rather than fewer
- For general questions about twins/assets, pick twin and property tools
- For "what happened" or time questions, pick temporal tools
- For player/user awareness, pick multiplayer tools
- For remembering or learning, pick memory tools
- For "where is X" / "how do I find X" / "show me X" / "take me to X" — anything
  about the user's SCREEN: navigating, spotlighting, highlighting, or moving the
  camera — pick the UI, navigation and camera tools
- For creating, updating or deleting anything, pick the reducer tools: the write
  path needs the parameter-schema lookup, not just the call
- For a stream, sensor, reading, metric or value - current or past - pick the
  telemetry tools (get_recent_telemetry and the temporal tools)
- For who/what changed pick list_edits; for model or asset-type questions pick
  list_models; for what is connected to X pick get_twin_relationships; for alarms,
  alerts and KPIs pick the table tools (alert_event, alert_rule, computed_channel)
- Naming an always-available tool is harmless: it is filtered out

${questionText}`;

      const response = await this.plannerLlm.invoke([new HumanMessage(plannerPrompt)]);
      this.trackLlmUsage(response, this.plannerModelName);
      const content = typeof response.content === 'string' ? response.content : '';

      // Parse comma-separated tool names, filter to valid ones
      const selectedNames = content
        .split(',')
        .map((s) => s.trim().toLowerCase())
        .filter((s) => s.length > 0);

      // Match against actual tool names (case-insensitive)
      const toolNameLower = new Map(this.allTools.map((t) => [t.name.toLowerCase(), t.name]));
      const selected = selectedNames.map((n) => toolNameLower.get(n)).filter((n): n is string => n !== undefined);

      console.log(`[agent-sdk] ${this.name} planner picked: ${selected.join(', ') || '(none)'}`);

      // Cache the selection in working memory with TTL
      if (selected.length > 0) {
        this.toolSelectionCache.set(cacheKey, selected, { ttlMs: TOOL_SELECTION_CACHE_TTL_MS });
      }

      return { selectedTools: selected };
    };

    // --- Node: agent ---
    // Calls the main LLM with only core + selected tools bound
    const callAgent = (state: typeof AgentState.State, config?: LangGraphRunnableConfig) =>
      this.runModelNode(
        () => {
          const selectedSet = new Set(state.selectedTools);

          // Core tools are ALWAYS included — they're the agent's essential capabilities
          const coreTools = this.allTools.filter((t) => this.coreToolNames.has(t.name));

          // Planner-selected tools (capped to prevent bloat from over-selection)
          const selectedTools = this.allTools
            .filter((t) => !this.coreToolNames.has(t.name) && selectedSet.has(t.name))
            .slice(0, MAX_SELECTED_TOOLS);

          return this.llm.bindTools([...coreTools, ...selectedTools]);
        },
        state.messages,
        config,
      );

    // --- Conditional edge: should we call tools or finish? ---
    const shouldContinue = (state: typeof AgentState.State) => {
      const messages = state.messages;
      const lastMessage = messages[messages.length - 1] as AIMessage;
      if (lastMessage.tool_calls && lastMessage.tool_calls.length > 0) {
        return 'tools';
      }
      return END;
    };

    const graph = new StateGraph(AgentState)
      .addNode(SELECT_TOOLS_NODE, selectTools)
      .addNode('agent', callAgent)
      .addNode('tools', toolNode)
      .addEdge(START, SELECT_TOOLS_NODE)
      .addEdge(SELECT_TOOLS_NODE, 'agent')
      .addConditionalEdges('agent', shouldContinue)
      .addEdge('tools', 'agent');

    return graph.compile({ checkpointer: this.checkpointer });
  }

  /**
   * Shared model-node body for both graphs: resolves the per-invocation thread id
   * from `config` (never a shared instance field - concurrent sessions interleave
   * across the awaits below and would corrupt each other's summary/budget), runs
   * the circuit breaker, injects the thread's compacted summary, invokes the
   * model, and records the thread's token spend. `buildBoundModel` is a thunk so
   * the breaker fires before any per-call tool work (e.g. the selecting graph's
   * tool binding) is done.
   */
  private async runModelNode(
    buildBoundModel: () => { invoke: (input: BaseMessage[]) => Promise<BaseMessage> },
    messages: BaseMessage[],
    config?: LangGraphRunnableConfig,
  ): Promise<{ messages: BaseMessage[] }> {
    const threadId = config?.configurable?.thread_id as string | undefined;
    // Circuit breaker: this turn has looped too many times, so it answers now.
    if (this.tripBreakerIfNeeded(threadId)) {
      return { messages: [await this.wrapUpTurn(messages, threadId, config)] };
    }
    return { messages: [await this.invokeMainModel(buildBoundModel(), messages, threadId, config)] };
  }

  /**
   * A turn's last model call, past its tool rounds: no tools bound, so it can only
   * answer, and the graph ends here with the answer in the thread. Every call in
   * `messages` has its result by now (this node runs after the tools node), and
   * prepareMessages heals one an earlier turn left open. Falls back to the
   * deterministic note when the budget is out or the call gives no text.
   */
  private async wrapUpTurn(
    messages: BaseMessage[],
    threadId: string | undefined,
    config?: LangGraphRunnableConfig,
  ): Promise<BaseMessage> {
    const note = () => {
      const text = unfinishedTurnNote('limit', messages);
      const context = getCurrentAgentContext();
      if (context) context.unfinishedNote = text;
      return new AIMessage(text);
    };
    if ((threadId && this.isOverTokenBudget(threadId)) || this.llmBudgetExhausted()) return note();
    try {
      const response = await this.invokeMainModel(this.llm, messages, threadId, config, WRAP_UP_INSTRUCTION);
      return response.text.trim() ? response : note();
    } catch (err) {
      // An abort is the turn's deadline or a shutdown: queryStream reports those.
      if (config?.signal?.aborted) throw err;
      console.error(`[agent-sdk] ${this.name} the wrap-up call failed`, err);
      this.recordError(err);
      return note();
    }
  }

  /**
   * One main-model call on a thread's history: prompt and summary in, usage and
   * token spend out. `instruction` goes last in this call's input only.
   */
  private async invokeMainModel(
    model: { invoke: (input: BaseMessage[]) => Promise<BaseMessage> },
    messages: BaseMessage[],
    threadId: string | undefined,
    config?: LangGraphRunnableConfig,
    instruction?: string,
  ): Promise<BaseMessage> {
    const summary = threadId ? this.threads.summary(threadId) : undefined;
    // Prompt first, then prepareMessages: the compaction summary goes after the first system message.
    const turnPrompt = config?.configurable?.__turnPrompt as TurnPrompt | undefined;
    const history = await prepareMessages(placeSystemPrompt(messages, turnPrompt), summary);
    const prepared = instruction ? [...history, new SystemMessage(instruction)] : history;
    const response = await model.invoke(prepared);
    // Track token spend for the per-session budget: real usage_metadata when
    // the provider reports it (also feeds the metering drain), else estimate.
    const realTokens = this.trackLlmUsage(response, this.mainModelName);
    if (threadId) {
      this.addTokenSpend(threadId, realTokens ?? estimateTokens([...prepared, response]));
    }
    return response;
  }

  /**
   * Live context for the user being replied to (the ambient chat sender):
   * their current route/tab from the mp presence system, injected into EVERY
   * turn's system prompt. Deterministic on purpose — page-awareness must not
   * depend on the model choosing to call get_player_context, because stale
   * conversation history repeatedly beat tool-call discipline here (the
   * "turbotwin-dev-_" placeholder saga: the model kept answering "what
   * project am I in" from poisoned history while the live focus row sat
   * unread in the local cache).
   */
  private askerLiveContext(): string | null {
    try {
      const focus = this.askerFocus();
      if (!focus) return null;
      const projectId = projectIdFromRoute(focus.currentRoute);
      return formatAskerLiveContext(focus, projectId ? projectNameFromOrg(this.connections, projectId) : null);
    } catch {
      return null;
    }
  }

  /** The ambient chat sender's freshest presence focus row: route, tab, focused and selected twins. */
  protected askerFocus(): AskerFocus | null {
    const senderHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase();
    if (!senderHex) return null;
    const mp = this.connections.multiplayer as any;
    if (!mp?.db) return null;
    const presences = (Array.from(mp.db.presence_state?.iter?.() ?? []) as any[]).filter(
      (p) => p.userIdentity?.toHexString?.()?.replace(/^0x/, '').toLowerCase() === senderHex,
    );
    if (presences.length === 0) return null;
    const ids = new Set(presences.map((p) => p.presenceId?.toString?.()));
    // Presence is one row per user, shared by every tab and client of theirs
    // (the webclient re-sends its route on chat send); a set and the freshest
    // lastUpdate only guard against a stale extra row.
    return (
      (Array.from(mp.db.my_player_focuses?.iter?.() ?? []) as any[])
        .filter((f) => ids.has(f.presenceId?.toString?.()))
        .sort((a, b) =>
          Number((b.lastUpdate?.microsSinceUnixEpoch ?? 0n) - (a.lastUpdate?.microsSinceUnixEpoch ?? 0n)),
        )[0] ?? null
    );
  }

  /**
   * The system prompt for one turn: the base prompt, then the per-turn
   * sections (live asker context, memory, time). Synchronous: subclasses
   * override it and call super; `_sessionId` is for them.
   */
  protected getSystemPromptWithMemory(_sessionId?: string): string {
    const basePrompt = this.getSystemPrompt();
    const sections: string[] = [];

    // Live asker context (mp presence/focus) — first, so it outranks history.
    const askerContext = this.askerLiveContext();
    if (askerContext) sections.push(`## Asker Live Context (authoritative)\n${askerContext}`);

    // Memory notes (org, the asker's project, the asker in a DM), read from the local cache.
    if (this.connections.memory) {
      const memory = renderMemory(this.connections);
      if (memory) sections.push(memory);
    }

    // Last, so the static base prompt stays a stable cached prefix.
    sections.push(`## Current time (UTC)\n${new Date().toISOString().slice(0, 16)}Z`);
    return `${basePrompt}\n\n${sections.join('\n\n')}`;
  }

  /**
   * Start the agent and subscribe to events
   */
  abstract start(): Promise<void>;

  /**
   * Stop the agent and clean up
   */
  abstract stop(): Promise<void>;

  /**
   * Work that needs no chat presence, such as listeners on project modules. The
   * runner calls it after connect and before it waits for an older instance to
   * finish its shutdown (up to 150 s on a redeploy), so this work is not held up
   * by that wait. start() still follows. Default: nothing.
   */
  async startEarly(): Promise<void> {}

  /**
   * Shutdown: take no new chat turn, then wait up to `ms` for the work in flight
   * (chat turns, and what track() holds). A turn still running then is aborted
   * and edits the "could not finish" note over its reply; a few seconds more let
   * that edit land. A message that arrives meanwhile, or waits in a queue, gets
   * no reply here: the next instance's start pass answers it.
   */
  async drain(ms: number): Promise<void> {
    this.draining = true;
    if (!this.inFlight.size) return;
    console.log(`[agent-sdk] ${this.name} draining ${this.inFlight.size} job(s), up to ${ms / 1000}s`);
    if (await settlesWithin(this.inFlight, ms)) return;
    console.warn(`[agent-sdk] ${this.name} drain ran out after ${ms / 1000}s: aborting ${this.liveTurns.size} turn(s)`);
    for (const abort of this.liveTurns) abort();
    await settlesWithin(this.inFlight, DRAIN_ABORT_GRACE_MS);
  }

  /**
   * Wait up to `ms` for the work in flight (chat turns, and what track() holds) to
   * settle. Unlike drain() it takes no state: the agent keeps answering afterwards.
   * Returns false when work was still running at the cap.
   */
  async waitIdle(ms: number): Promise<boolean> {
    if (!this.inFlight.size) return true;
    return settlesWithin(this.inFlight, ms);
  }

  /** Keep `work` in what drain() waits for, until it settles. Returns `work`. */
  protected track<T>(work: Promise<T>): Promise<T> {
    this.inFlight.add(work);
    const untrack = () => this.inFlight.delete(work);
    work.then(untrack, untrack);
    return work;
  }

  /**
   * Get current status for health reporting
   */
  getStatus(): AgentStatus {
    const status: AgentStatus = {
      name: this.name,
      enabled: this.enabled,
      running: this.running,
      lastActivity: this.lastActivity,
      eventsProcessed: this.eventsProcessed,
      errorsCount: this.errorsCount,
      turnStalls: this.turnStalls,
      emptyReplies: this.emptyReplies,
      breakerTrips: this.breakerTrips,
      budgetHalts: this.budgetHalts,
    };
    if (this.maxSessionTokens !== undefined) {
      status.maxSessionTokens = this.maxSessionTokens;
      status.sessionTokensSpent = Object.fromEntries(this.sessionTokensSpent);
    }
    return status;
  }

  // ---------------------------------------------------------------------------
  // Loop & Cost Guards
  // ---------------------------------------------------------------------------

  /**
   * Whether the given thread has exhausted its per-session token budget.
   * Always false when no budget is configured (existing behavior).
   */
  private isOverTokenBudget(threadId: string): boolean {
    if (this.maxSessionTokens === undefined) return false;
    return (this.sessionTokensSpent.get(threadId) ?? 0) >= this.maxSessionTokens;
  }

  /** Org AI credits gate — fail-open (a throwing hook never blocks a reply). */
  private llmBudgetExhausted(): boolean {
    // Bring-your-own key: a BYOK agent's usage is neither
    // billed nor counted against the org's included pool, so an exhausted
    // pool is not its problem — throttling it off capacity the org pays
    // OpenAI for directly is exactly the "escape hatch bills you for
    // escaping" inversion. The exhausted reply also advises "add your own
    // OpenAI key", advice a BYOK org has already taken. Server-side metering hard-gates the key source independently,
    // so a false 'byok' here skips only this advisory client-side check
    // while the usage still meters (and bills) as platform.
    if (this.llmKeySource === 'byok') return false;
    try {
      return this.isLlmBudgetExhaustedHook?.() ?? false;
    } catch {
      return false;
    }
  }

  /**
   * Add estimated token spend to a thread's running total (only when a budget
   * is configured, to avoid unbounded map growth otherwise).
   */
  private addTokenSpend(threadId: string, tokens: number): void {
    if (this.maxSessionTokens === undefined) return;
    const prev = this.sessionTokensSpent.get(threadId) ?? 0;
    this.sessionTokensSpent.set(threadId, prev + tokens);
  }

  /**
   * Reset the per-turn circuit-breaker counter at the start of a turn, scoped to
   * the turn's thread so a concurrent session's turn does not reset this one.
   */
  private beginTurn(threadId: string): void {
    this.turnIterations.set(threadId, 0);
  }

  /**
   * Clear a thread's per-turn counter when its turn completes, so the map does
   * not grow one entry per session over the process lifetime.
   */
  private endTurn(threadId: string): void {
    this.turnIterations.delete(threadId);
    this.drainLlmUsage();
    if (!this.ownsCheckpointer) return;
    // Lazy idle sweep of the in-process saver. sessionTokensSpent is kept: it is
    // the session budget. The sweep is O(threads) per turn end, which is cheap at the
    // thread counts one process holds.
    const now = Date.now();
    this.lastTurnAt.set(threadId, now);
    for (const [id, at] of this.lastTurnAt) {
      if (now - at <= IDLE_THREAD_TTL_MS || this.turnIterations.has(id) || this.threads.isCompacting(id)) continue;
      this.lastTurnAt.delete(id);
      this.threads.forget(id);
      this.checkpointer
        .deleteThread(id)
        .catch((err) => console.warn(`[agent-sdk] ${this.name} could not evict idle thread ${id}:`, err));
    }
  }

  /**
   * History for a thread with no checkpoint (first message, a restart, an
   * evicted thread): this session's chat rows before the message that started
   * the turn. [] when there is no trigger time (a direct caller), no
   * multiplayer connection, or the thread has a checkpoint (or the check throws).
   */
  private async coldSeed(threadId: string, sessionId: string | undefined): Promise<BaseMessage[]> {
    const triggerAt = getCurrentAgentContext()?.triggerAt;
    const mp = this.connections.multiplayer as any;
    if (triggerAt == null || sessionId == null || !mp?.db) return [];
    try {
      if (await this.checkpointer.getTuple({ configurable: { thread_id: threadId } })) return [];
    } catch {
      return [];
    }
    const me = mp.identity;
    const at = (m: { createdAt?: { microsSinceUnixEpoch?: bigint } }) => m.createdAt?.microsSinceUnixEpoch ?? 0n;
    const rows = (Array.from(mp.db.my_chat_messages?.iter?.() ?? []) as any[])
      .filter((m) => String(m.sessionId) === sessionId && at(m) < triggerAt)
      .filter((m) => {
        const text = typeof m.content === 'string' ? m.content.trim() : '';
        return !!text && !isUnfinishedReply(text) && !text.startsWith('[[');
      })
      // createdAt, never messageId: ids are not ordered across the cluster.
      .sort((a, b) => (at(a) < at(b) ? -1 : at(a) > at(b) ? 1 : 0))
      .slice(-SEED_ROWS);
    const agent = (m: { senderActorType?: { tag?: string } }) => m.senderActorType?.tag === 'Agent';
    const humans = new Set(rows.filter((m) => !agent(m)).map((m) => m.senderIdentity?.toHexString?.()));
    return rows.map((m) => {
      const text = m.content.slice(0, SEED_ROW_CHARS);
      if (agent(m) && me && m.senderIdentity?.isEqual?.(me)) return new AIMessage(text);
      // Another agent (a predecessor swapped out of this session, a second agent) is named context.
      if (agent(m)) return new HumanMessage(`${m.senderName}: ${text}`);
      return new HumanMessage(humans.size > 1 ? `${m.senderName}: ${text}` : text);
    });
  }

  /** One turn's system prompt, split so the base stays a stable cache prefix (see TurnPrompt). */
  private turnPrompt(sessionId?: string): TurnPrompt {
    const base = this.getSystemPrompt();
    const full = this.getSystemPromptWithMemory(sessionId);
    return { base, full, tail: full.startsWith(base) ? full.slice(base.length).trim() || null : null };
  }

  /**
   * Record a model response's real token usage (when the provider reports
   * `usage_metadata`) into the pending metering delta. Returns the call's
   * total tokens, or undefined when no real usage was reported (caller falls
   * back to the estimate for the budget guard).
   */
  private trackLlmUsage(response: unknown, fallbackModel: string): number | undefined {
    // @langchain/core v1 made these generic-inferred (`unknown` for a plain
    // AIMessage), so narrow ONCE here. Deliberately not `any`: this is the
    // AI credits metering path, and a silent shape drift under-meters every
    // customer with no error anywhere. The runtime shape is unchanged from v0.
    const msg = response as
      | {
          usage_metadata?: {
            input_tokens?: number;
            output_tokens?: number;
            input_token_details?: { cache_read?: number };
            output_token_details?: { reasoning?: number };
          };
          response_metadata?: { model_name?: string; model?: string };
        }
      | undefined;
    const usage = msg?.usage_metadata;
    if (!usage) return undefined;
    const inputTokens = usage.input_tokens ?? 0;
    const outputTokens = usage.output_tokens ?? 0;
    // langchain already populates these; we simply never read them before.
    const cachedInputTokens = usage.input_token_details?.cache_read ?? 0;
    const reasoningTokens = usage.output_token_details?.reasoning ?? 0;
    // Prefer what the provider says it SERVED over what we asked for — an alias
    // (`gpt-5.6` -> `gpt-5.6-sol`) or a silent upgrade would otherwise be metered
    // at the wrong weight.
    const model = msg?.response_metadata?.model_name ?? msg?.response_metadata?.model ?? fallbackModel;

    const bucket = this.pendingLlmUsage.get(model) ?? {
      inputTokens: 0,
      cachedInputTokens: 0,
      outputTokens: 0,
      reasoningTokens: 0,
    };
    bucket.inputTokens += inputTokens;
    bucket.cachedInputTokens += cachedInputTokens;
    bucket.outputTokens += outputTokens;
    bucket.reasoningTokens += reasoningTokens;
    this.pendingLlmUsage.set(model, bucket);

    return inputTokens + outputTokens;
  }

  /**
   * Hand the accumulated real-usage delta to the metering hook (once per turn,
   * from endTurn). Background compaction usage rides along with the next
   * turn's drain. Fail-open: a throwing hook is logged and the delta dropped —
   * metering must never break a reply.
   */
  private drainLlmUsage(): void {
    if (this.pendingLlmUsage.size === 0) return;
    const buckets = [...this.pendingLlmUsage.entries()];
    this.pendingLlmUsage = new Map();
    if (!this.onLlmUsage) return;
    for (const [model, u] of buckets) {
      if (u.inputTokens === 0 && u.outputTokens === 0) continue;
      try {
        this.onLlmUsage({ model, ...u, keySource: this.llmKeySource });
      } catch (err) {
        console.warn(`[agent-sdk] ${this.name} onLlmUsage hook failed:`, err);
      }
    }
  }

  /**
   * Called by the agent node each time the model is invoked within a turn.
   * Returns true if the circuit breaker has tripped (caller should halt).
   * Counts per thread so overlapping sessions do not inflate each other's count.
   */
  private tripBreakerIfNeeded(threadId?: string): boolean {
    const key = threadId ?? '__default__';
    const iterations = (this.turnIterations.get(key) ?? 0) + 1;
    this.turnIterations.set(key, iterations);
    if (iterations > this.maxToolIterationsPerTurn) {
      this.breakerTrips++;
      console.warn(
        `[agent-sdk] ${this.name} circuit breaker tripped: ${iterations} ` +
          `agent iterations exceeded maxToolIterationsPerTurn=${this.maxToolIterationsPerTurn} ` +
          `(thread=${key}, trips=${this.breakerTrips})`,
      );
      return true;
    }
    return false;
  }

  /**
   * Log-only stall watch for one streamed turn (see `turnStallWarnMs`).
   * `progress()` marks graph output (planner, model and tool output alike) and
   * restarts the clock. A silent stretch of `turnStallWarnMs` logs one
   * 'turn stalled' line, again every interval while it lasts (MAX_STALL_LINES
   * at most), and adds 1 to turnStalls once per stall. The first output after
   * a stall logs one 'turn resumed' line. `pause()` stops the clock while the
   * caller holds a token and `resume()` restarts it; `stop()` ends the watch.
   * The timer is unref'd where the runtime has unref, so a stuck turn never
   * keeps a process alive on its own.
   */
  private createStallWatch(threadId: string) {
    const intervalMs = this.turnStallWarnMs;
    let stopped = !isTimerDelay(intervalMs);
    let timer: NodeJS.Timeout | undefined;
    let fires = 0;
    let chunks = 0;
    let lastNode = 'none';
    // Tools the last node asked for: a hung tool call and a stalled model
    // stream both stop after the agent node, and this tells them apart.
    let calledTools: string[] = [];
    // When the current silence began: the last output, or the caller's next pull.
    let quietSince = Date.now();

    const pause = (): void => {
      clearTimeout(timer);
      timer = undefined;
    };
    const arm = (): void => {
      pause();
      if (stopped || fires >= MAX_STALL_LINES) return;
      timer = setTimeout(() => {
        // One count per stall; the repeated line carries the time so far.
        if (++fires === 1) this.turnStalls++;
        const tools = calledTools.length
          ? ` (tool call${calledTools.length > 1 ? 's' : ''}: ${calledTools.join(', ')})`
          : '';
        const last = fires === MAX_STALL_LINES ? '; no more stall lines until the turn resumes' : '';
        console.error(
          `[agent-sdk] ${this.name} turn stalled: no planner, model or tool output for ` +
            `${(fires * intervalMs) / 1000}s (thread=${threadId}, chunks=${chunks}, last node=${lastNode}${tools})${last}`,
        );
        arm();
      }, intervalMs);
      // Optional: where setTimeout returns a number (Deno, browsers) there is no unref.
      timer.unref?.();
    };
    /** Restart the clock: the silence is timed from now. */
    const resume = (): void => {
      quietSince = Date.now();
      arm();
    };
    /** `toolCalls` is the chunk's `tool_calls`, if any; anything else is ignored. */
    const progress = (node?: string, toolCalls?: unknown): void => {
      chunks++;
      if (fires > 0) {
        // Ends the stall's story in the log, so a slow step reads apart from a hang.
        const silentS = Math.round((Date.now() - quietSince) / 100) / 10;
        console.log(
          `[agent-sdk] ${this.name} turn resumed after ${silentS}s without output ` +
            `(thread=${threadId}, next output from ${node ?? 'unknown'})`,
        );
        fires = 0;
      }
      if (node && node !== lastNode) {
        lastNode = node;
        calledTools = [];
      }
      for (const call of Array.isArray(toolCalls) ? toolCalls : []) {
        // Model output: keep a name to identifier characters in the log line.
        const name = typeof call?.name === 'string' ? call.name.replace(/[^\w.-]/g, '_').slice(0, 64) : '';
        if (name && !calledTools.includes(name)) calledTools.push(name);
      }
      resume();
    };

    return {
      resume,
      pause,
      progress,
      /** True while the current stall has already been counted in turnStalls. */
      counted: (): boolean => fires > 0,
      stop(): void {
        stopped = true;
        pause();
      },
    };
  }

  /**
   * Arms the turn deadline (see `turnDeadlineMs`) on a turn's controller and
   * returns `hit()`, true once it aborted the turn, and `clear()`. The caller
   * logs and counts where the abort surfaces, so a deadline that fires as a
   * turn ends counts nothing. Unref'd like the stall watch.
   */
  private armTurnDeadline(controller: AbortController) {
    let hit = false;
    let shutdown = false;
    const timer = isTimerDelay(this.turnDeadlineMs)
      ? setTimeout(() => {
          hit = true;
          controller.abort();
        }, this.turnDeadlineMs)
      : undefined;
    timer?.unref?.();
    // A drain that runs out ends the turn the same way, with or without a deadline.
    const abortForShutdown = () => {
      hit = shutdown = true;
      controller.abort();
    };
    this.liveTurns.add(abortForShutdown);
    return {
      hit: () => hit,
      shutdown: () => shutdown,
      clear: () => {
        clearTimeout(timer);
        this.liveTurns.delete(abortForShutdown);
      },
    };
  }

  /**
   * Logs a turn the deadline aborted and counts it, unless the stall watch already
   * did (`counted`). A shutdown abort (`shutdown`) is logged as one, not counted.
   */
  private recordTurnDeadline(threadId: string, counted: boolean, shutdown: boolean): TurnDeadlineError {
    if (shutdown) {
      const what = `turn aborted for shutdown (thread=${threadId})`;
      console.error(`[agent-sdk] ${this.name} ${what}`);
      return new TurnDeadlineError(what, 'shutdown');
    }
    if (!counted) this.turnStalls++;
    const what = `turn aborted at the deadline after ${this.turnDeadlineMs / 1000}s (thread=${threadId})`;
    console.error(`[agent-sdk] ${this.name} ${what}`);
    return new TurnDeadlineError(what, 'deadline');
  }

  /**
   * The chat reply of a turn that failed: logs and counts the failure (a
   * TurnDeadlineError already is), and reads what the turn did from its checkpoint.
   * The recursion limit stays here as a last resort: the breaker normally ends the
   * turn first.
   */
  private async failedTurnNote(threadId: string, question: string, err: unknown): Promise<string> {
    const limit = /recursion limit/i.test((err as Error)?.message ?? '');
    if (!(err instanceof TurnDeadlineError)) {
      console.error(`[agent-sdk] ${this.name} streamChatReply: turn failed`, err);
      this.recordError(err);
    }
    let messages: BaseMessage[] | null = null;
    try {
      const state = await this.agent.getState({ configurable: { thread_id: threadId } });
      messages = state.values.messages ?? [];
    } catch (stateErr) {
      console.warn(`[agent-sdk] ${this.name} could not read the failed turn's thread ${threadId}:`, stateErr);
    }
    return unfinishedTurnNote(err instanceof TurnDeadlineError ? err.reason : limit ? 'limit' : 'error', messages, question);
  }

  /**
   * Record successful event processing
   */
  protected recordActivity(): void {
    this.lastActivity = new Date();
    this.eventsProcessed++;
  }

  /**
   * Record an error
   */
  protected recordError(error: unknown): void {
    this.errorsCount++;
    console.error(`[agent-sdk] Agent error: ${this.name}`, error);
  }

  // ---------------------------------------------------------------------------
  // Reducer Calls
  // ---------------------------------------------------------------------------

  /**
   * Call a reducer, awaiting its result and handling errors.
   *
   * SpacetimeDB reducer calls return Promises that reject on server errors
   * (e.g. SenderError for closed sessions). Bare `reducers.foo(...)` without
   * `await` silently swallows these rejections. All reducer calls in agents
   * should go through this method.
   *
   * The wait is bounded (`awaitReducer`): a call whose socket drops is never
   * answered, and an unbounded await there wedged the chat turn — and every
   * later message queued behind it in that session.
   *
   * @param label - Human-readable label for logging (e.g. "sendChatMessage")
   * @param fn - The reducer call to execute
   * @returns true if the call succeeded, false if it failed
   */
  protected async callReducer(label: string, fn: () => Promise<void> | void): Promise<boolean> {
    try {
      await awaitReducer(fn, label);
      return true;
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      console.error(`[agent-sdk] ${this.name} reducer failed (${label}): ${msg}`);
      this.recordError(err);
      return false;
    }
  }

  // ---------------------------------------------------------------------------
  // User Token Relay
  // ---------------------------------------------------------------------------

  /**
   * Resolve a fresh, audience-scoped auth token for the user whose message
   * triggered the current invocation (ambient `AgentCallContext`).
   * Cache-get-or-request via the user-token relay. Returns null outside an
   * agent context or when no client answers within the timeout.
   *
   * Never log or surface the returned value — feed it to tools via argument
   * injection (`withInjectedArgs`), not via LLM-visible parameters.
   */
  protected async getCallerToken(audience: string, timeoutMs?: number): Promise<string | null> {
    const ctx = getCurrentAgentContext();
    if (!ctx?.senderIdentity) return null;
    return this.userTokens.getOrRequestUserToken(
      ctx.senderIdentity,
      ctx.sessionId,
      audience,
      timeoutMs,
      ctx.presenceId ?? undefined,
    );
  }

  // ---------------------------------------------------------------------------
  // Chat Helpers
  // ---------------------------------------------------------------------------

  /**
   * Send a chat message via the multiplayer module.
   *
   * Awaits the reducer promise so SenderError (closed session, etc.) is caught
   * and logged instead of becoming an unhandled rejection.
   *
   * Calls the agent-gated `send_agent_chat_message` reducer, which records the
   * message's presentation tag (`options.tag`, default Standard). `Caption`
   * marks the message eligible for an on-screen subtitle on clients; the tag
   * never affects whether the message is voiced (TTS stays independent).
   *
   * @returns true if the message was sent, false on error or no connection
   */
  protected async sendChat(
    presenceId: bigint,
    sessionId: bigint,
    content: string,
    options?: {
      skipTts?: boolean;
      ttsPlayback?: SpeakMessageParams['playbackMode'];
      ttsPlaybackCapMs?: number;
      tag?: 'Standard' | 'Caption';
    },
  ): Promise<boolean> {
    const { multiplayer } = this.connections;
    if (!multiplayer) {
      console.warn(`[agent-sdk] ${this.name} sendChat: no multiplayer connection`);
      return false;
    }

    // Guard: check if session is still active before sending.
    // Sessions can be closed remotely while the agent still holds a cached ID.
    try {
      const db = multiplayer.db as any;
      const sessions = Array.from(db.discoverable_sessions.iter()) as any[];
      const session = sessions.find((s: any) => s.sessionId === sessionId);
      if (!session) {
        console.warn(`[agent-sdk] ${this.name} sendChat: session ${sessionId} not found (may be closed)`);
        return false;
      }
      if (session.status?.tag === 'Closed') {
        console.warn(`[agent-sdk] ${this.name} sendChat: session ${sessionId} is closed, skipping`);
        return false;
      }
    } catch {
      // View not available — proceed and let the reducer validate
    }

    const wantTts = Boolean(this.agentTts && content.trim() && !options?.skipTts && content !== DEFAULT_CHAT_PLACEHOLDER);
    const capturePromise = wantTts ? this.captureOwnMessageId(sessionId, content) : Promise.resolve(null);

    const ok = await this.callReducer(`sendAgentChatMessage(session=${sessionId})`, () =>
      (multiplayer.reducers as any).sendAgentChatMessage({
        presenceId,
        sessionId,
        content,
        tag: { tag: options?.tag ?? 'Standard' },
      }),
    );

    if (ok && wantTts) {
      const messageId = await capturePromise;
      if (messageId != null) {
        console.log(
          `[agent-sdk] ${this.name} TTS: queued after sendChat session=${sessionId} msg=${messageId} len=${content.length}`,
        );
        await this.speakTextForMessage({
          presenceId,
          sessionId,
          messageId,
          text: content,
          playbackMode: options?.ttsPlayback,
          playbackCapMs: options?.ttsPlaybackCapMs,
        });
      } else {
        console.warn(
          `[agent-sdk] ${this.name} sendChat: TTS skipped — could not capture messageId ` +
            `(session=${sessionId}, len=${content.length})`,
        );
      }
    }

    return ok;
  }

  /**
   * Subscribe to incoming chat messages on the multiplayer connection.
   *
   * Handles common filtering (ignore own messages, ignore agent messages) and
   * logs every received message for debuggability. Calls `onChatMessage()` for
   * messages that pass the filter.
   *
   * One tick later (so the caller's `start()` finishes first) a start pass reads
   * the rows the subscription already holds, which never fire `onInsert`: the
   * newest unanswered human message per session from the last 15 minutes goes
   * to `onChatMessage` (it arrived while the agent was down, deploying or
   * reconnecting). On the first start in a process the pass also replaces a
   * "..." placeholder that is still this agent's last message in its session
   * (its turn died with the process) with a short note.
   *
   * @returns A cleanup function to remove the subscription
   */
  protected subscribeToChatMessages(): (() => void) | null {
    const { multiplayer } = this.connections;
    if (!multiplayer) return null;

    const dispatch = (msg: ChatMessageRow) => {
      const key = String(msg.sessionId);
      const at = msg.createdAt?.microsSinceUnixEpoch;
      if (at != null && at > (this.chatDispatchedAt.get(key) ?? -1n)) this.chatDispatchedAt.set(key, at);
      // Enter an agent context carrying the sender's identity so the
      // user-token relay (getCallerToken) can resolve the caller ambiently
      // from anywhere in the handling chain (tools, MCP wrappers).
      runInAgentContext(
        {
          sessionId: msg.sessionId,
          presenceId: null,
          senderIdentity: msg.senderIdentity ?? null,
          triggerAt: at,
          agentConnections: this.connections,
        },
        () => this.onChatMessage(msg.sessionId, msg.content, msg),
      ).catch((err) => {
        this.recordError(err);
      });
    };

    const unsubscribe = subscribeToChatMessages({
      name: this.name,
      multiplayer,
      isRunning: () => this.running && !this.draining,
      onMessage: dispatch,
    });
    const timer = setTimeout(() => this.answerMissedChat(multiplayer, dispatch), 0);
    return () => {
      clearTimeout(timer);
      unsubscribe();
    };
  }

  /** The start pass of `subscribeToChatMessages`, over the rows already in the cache. */
  private answerMissedChat(
    multiplayer: NonNullable<SpacetimeConnections['multiplayer']>,
    dispatch: (msg: ChatMessageRow) => void,
  ): void {
    const me = multiplayer.identity;
    if (!this.running || !me) return;
    try {
      const rows = Array.from(multiplayer.db.my_chat_messages?.iter?.() ?? []);
      if (!this.chatPlaceholdersSwept) {
        this.chatPlaceholdersSwept = true;
        const dead = deadPlaceholders(rows, me);
        if (dead.length) console.log(`[agent-sdk] ${this.name} replacing ${dead.length} dead "..." placeholder(s)`);
        // editChat never rejects (callReducer records the error).
        for (const row of dead) void this.editChat(row.messageId, UNFINISHED_REPLY_NOTE);
      }
      for (const row of pickMissedMessages(rows, me, BigInt(Date.now()) * 1000n, this.chatDispatchedAt)) {
        console.log(`[agent-sdk] ${this.name} answering missed message (session=${row.sessionId})`);
        dispatch(row);
      }
    } catch (err) {
      // A throw in a timer callback would take the process down.
      this.recordError(err);
    }
  }

  /**
   * Called when a chat message passes the default filters (not self, not agent).
   * Override in subclasses to handle incoming messages.
   *
   * The default implementation does nothing.
   */
  protected async onChatMessage(_sessionId: bigint, _content: string, _rawMessage: unknown): Promise<void> {}

  /**
   * Edit an existing chat message via the multiplayer module.
   *
   * @returns true if the edit succeeded, false on error
   */
  protected async editChat(messageId: bigint, content: string): Promise<boolean> {
    const { multiplayer } = this.connections;
    if (!multiplayer) return false;

    return this.callReducer(`editChatMessage(${messageId})`, () =>
      (multiplayer.reducers as any).editChatMessage({ messageId, content }),
    );
  }

  /** Match echoed chat content to what we sent (exact or prefix for long narration chunks). */
  protected chatContentMatches(sent: string, echoed: string): boolean {
    return chatContentMatches(sent, echoed);
  }

  /**
   * Capture the messageId of a message we just sent by watching my_chat_messages.onInsert.
   * Registers a temporary one-shot listener, returns the messageId when our own
   * message echoes back, or null on timeout.
   *
   * @param sessionId - Session to match against
   * @param matchContent - If provided, also match on message content (more precise in busy sessions)
   * @param timeoutMs - How long to wait (default 3000ms)
   */
  protected captureOwnMessageId(sessionId: bigint, matchContent?: string, timeoutMs = 3000): Promise<bigint | null> {
    const { multiplayer } = this.connections;
    if (!multiplayer) return Promise.resolve(null);

    return captureOwnMessageId({
      name: this.name,
      multiplayer,
      sessionId,
      matchContent,
      timeoutMs,
      contentMatches: (sent, echoed) => this.chatContentMatches(sent, echoed),
    });
  }

  /**
   * Stream an LLM response to a chat session with real-time message updates.
   *
   * Flow:
   *  1. Send a "..." placeholder message
   *  2. Capture its messageId via onInsert echo
   *  3. Stream LLM tokens via queryStream(), editing the message every `throttleMs`
   *  4. Final edit with complete response
   *
   * Falls back to a non-streaming full response if messageId capture fails.
   *
   * @param presenceId - Agent's presence ID
   * @param sessionId - Chat session ID
   * @param question - The user's message to respond to
   * @param options - Throttle interval and placeholder text
   * @returns The full accumulated response
   */
  protected async streamChatReply(
    presenceId: bigint,
    sessionId: bigint,
    question: string,
    options?: { throttleMs?: number; placeholder?: string },
  ): Promise<string> {
    // Preserve the sender identity captured by subscribeToChatMessages (if
    // any) so getCallerToken keeps working inside the streaming scope. The
    // trigger time seeds a cold thread, so only for the session it came from.
    // Draining: a queued turn that has not started stays for the next instance's start pass.
    if (this.draining) return '';
    const ambient = getCurrentAgentContext();
    const senderIdentity = ambient?.senderIdentity ?? null;
    const triggerAt = ambient?.sessionId === sessionId ? ambient.triggerAt : undefined;
    return this.track(
      runInAgentContext(
        { sessionId, presenceId, senderIdentity, handoffCommands: [], triggerAt, agentConnections: this.connections },
        () => this.streamChatReplyImpl(presenceId, sessionId, question, options),
      ),
    );
  }

  private async streamChatReplyImpl(
    presenceId: bigint,
    sessionId: bigint,
    question: string,
    options?: { throttleMs?: number; placeholder?: string },
  ): Promise<string> {
    const throttleMs = options?.throttleMs ?? 200;
    const placeholder = options?.placeholder ?? DEFAULT_CHAT_PLACEHOLDER;

    // Start listening for our own message echo BEFORE sending, so we don't
    // miss the onInsert event. Match on placeholder content for precision.
    const capturePromise = this.captureOwnMessageId(sessionId, placeholder);

    // Send placeholder (listener is already watching)
    console.log(`[agent-sdk] ${this.name} streamChatReply: sending placeholder to session=${sessionId}`);
    const sent = await this.sendChat(presenceId, sessionId, placeholder, { skipTts: true });
    if (!sent) {
      // sendChat failed (e.g. closed session) — don't stream
      return '';
    }

    const messageId = await capturePromise;
    if (!messageId) {
      console.warn(
        `[agent-sdk] ${this.name} streamChatReply: could not capture messageId, editing placeholder not possible`,
      );
      // Placeholder is already visible. Stream the response and edit it in
      // as a best-effort — but we can't, so just send a second message.
      // Use the non-streaming path to avoid unnecessary overhead.
      if (!this.agent) return '';
      const threadId = this.generateThreadId(sessionId.toString());

      // Per-session token budget: short-circuit instead of invoking the model.
      if (this.isOverTokenBudget(threadId)) {
        this.budgetHalts++;
        console.warn(
          `[agent-sdk] ${this.name} session budget halt: thread=${threadId} ` +
            `spent=${this.sessionTokensSpent.get(threadId) ?? 0} budget=${this.maxSessionTokens} ` +
            `(halts=${this.budgetHalts})`,
        );
        await this.sendChat(presenceId, sessionId, GUARD_HALT_REPLY);
        this.recordActivity();
        return GUARD_HALT_REPLY;
      }

      // Org AI credits allowance: exhausted ⇒ clear upgrade/BYOK message.
      if (this.llmBudgetExhausted()) {
        await this.sendChat(presenceId, sessionId, AI_CREDITS_EXHAUSTED_REPLY);
        this.recordActivity();
        return AI_CREDITS_EXHAUSTED_REPLY;
      }

      this.beginTurn(threadId);
      const invokeController = new AbortController();
      setMaxListeners(50, invokeController.signal);
      // No stall watch here (invoke reports no progress): the deadline covers this path.
      const deadline = this.armTurnDeadline(invokeController);
      let result;
      try {
        // Before the turn prompt: it reads the proof from the context.
        const signal = invokeController.signal;
        await abortable(
          proveProject(this.connections, (id) => this.canReadProject(id)),
          signal,
        );
        await abortable(
          openCallerMemory(this.connections, () => this.callerMemoryConnections()),
          signal,
        );
        const seed = await abortable(this.coldSeed(threadId, sessionId.toString()), signal);
        result = await this.agent.invoke(
          { messages: [...seed, new HumanMessage(question)] },
          {
            recursionLimit: this.recursionLimit,
            configurable: { thread_id: threadId, __turnPrompt: this.turnPrompt(sessionId.toString()) },
            signal: invokeController.signal,
          },
        );
      } catch (err) {
        const failure = deadline.hit() ? this.recordTurnDeadline(threadId, false, deadline.shutdown()) : err;
        const note = await this.failedTurnNote(threadId, question, failure);
        // The placeholder's id is unknown here, so its "..." stays, as it does for an answer.
        await this.sendChat(presenceId, sessionId, note);
        return note;
      } finally {
        deadline.clear();
        invokeController.abort();
        this.endTurn(threadId);
      }
      const msgs = result.messages;
      const reply = repairHandoffCommands(
        typeof msgs[msgs.length - 1].content === 'string'
          ? msgs[msgs.length - 1].content
          : JSON.stringify(msgs[msgs.length - 1].content),
        getCurrentAgentContext()?.handoffCommands,
      );
      if (reply) await this.sendChat(presenceId, sessionId, reply);
      if (!reply || !reply.trim()) this.recordEmptyReply(sessionId, null, reply);
      this.recordActivity();
      return reply;
    }

    // Stream with throttled, non-blocking edits.
    // Fire-and-forget with a concurrency guard: skip if an edit is already
    // in-flight so the stream keeps flowing at LLM speed, not edit-RTT speed.
    let accumulated = '';
    let lastEditTime = 0;
    let editInFlight = false;
    let streamFailed = false;

    const ttsBuffer = this.agentTts ? new SentenceBuffer() : null;
    const ttsInflight: Promise<number>[] = [];
    let ttsSentenceIndex = 0;
    const ttsParams = { presenceId, sessionId, messageId };

    if (this.agentTts) {
      await this.agentTts.awaitPlaybackSlot(sessionId);
    }

    try {
      for await (const token of this.queryStream(question, sessionId.toString())) {
        accumulated += token;
        const now = Date.now();
        if (now - lastEditTime >= throttleMs && !editInFlight) {
          editInFlight = true;
          lastEditTime = now;
          const snapshot = accumulated;
          void this.editChat(messageId, snapshot).finally(() => {
            editInFlight = false;
          });
        }

        if (this.agentTts && ttsBuffer) {
          for (const sentence of this.agentTts.drainStreamTokens(ttsBuffer, token)) {
            this.agentTts.queueSentence(ttsInflight, ttsParams, sentence, ttsSentenceIndex++);
          }
        }
      }
      const note = getCurrentAgentContext()?.unfinishedNote;
      if (note) {
        streamFailed = true;
        accumulated = note;
      }
    } catch (err) {
      streamFailed = true;
      // The note replaces any partial text, so every reader counts the turn as unanswered.
      accumulated = await this.failedTurnNote(this.generateThreadId(sessionId.toString()), question, err);
    }

    accumulated = repairHandoffCommands(accumulated, getCurrentAgentContext()?.handoffCommands);
    // Final edit with complete response (must await to ensure it lands)
    if (accumulated) {
      await this.editChat(messageId, accumulated);
    }
    // A failed stream is already counted above.
    if (!streamFailed && !accumulated.trim()) {
      this.recordEmptyReply(sessionId, messageId, accumulated);
    }

    if (this.agentTts && ttsBuffer && messageId) {
      // A failed turn speaks its note; the partial sentence its stream left goes unsaid.
      const rest = streamFailed ? splitIntoSentences(accumulated) : this.agentTts.flushStreamBuffer(ttsBuffer);
      for (const sentence of rest) {
        this.agentTts.queueSentence(ttsInflight, ttsParams, sentence, ttsSentenceIndex++);
      }
      if (ttsSentenceIndex > 0) {
        console.log(
          `[agent-sdk] ${this.name} TTS: stream queued ${ttsSentenceIndex} sentence(s) session=${sessionId} msg=${messageId}`,
        );
      }
      await this.agentTts.finishStream(ttsInflight, ttsParams, ttsSentenceIndex);
    }

    this.recordActivity();
    return accumulated;
  }

  /**
   * A turn that ended without reply text: count it in emptyReplies and log it,
   * so it is not silent. With no text at all the placeholder stays as the whole
   * reply. A reply of only whitespace was still sent or edited in as it was;
   * the user sees a blank message.
   */
  private recordEmptyReply(sessionId: bigint, messageId: bigint | null, reply: string): void {
    this.emptyReplies++;
    const what = reply ? 'a reply of only whitespace' : 'no reply text, so the placeholder stays';
    console.error(
      `[agent-sdk] ${this.name} streamChatReply: turn ended with ${what} ` +
        `(session=${sessionId}, msg=${messageId ?? 'none'})`,
    );
  }

  /**
   * Stream a query to the agent, yielding token deltas as they arrive.
   * Returns the full accumulated response.
   * @param sessionId - Session ID for thread isolation (one LangGraph thread per session)
   */
  async *queryStream(question: string, sessionId?: string): AsyncGenerator<string, string> {
    if (!this.agent) throw new Error('Agent not initialized');

    // If we're already inside an agent context (e.g. called from streamChatReply),
    // keep it. Otherwise, if the caller passed a numeric sessionId, enter a fresh
    // context so ambient-session-aware tools work in direct queryStream callers.
    if (!getCurrentAgentContext() && sessionId) {
      try {
        agentContextStorage.enterWith({
          sessionId: BigInt(sessionId),
          presenceId: null,
          agentConnections: this.connections,
        });
      } catch {
        // sessionId was not a numeric string — skip ambient context
      }
    }

    const threadId = this.generateThreadId(sessionId ?? 'default');

    // Per-session token budget: short-circuit before invoking the model.
    if (this.isOverTokenBudget(threadId)) {
      this.budgetHalts++;
      console.warn(
        `[agent-sdk] ${this.name} session budget halt: thread=${threadId} ` +
          `spent=${this.sessionTokensSpent.get(threadId) ?? 0} budget=${this.maxSessionTokens} ` +
          `(halts=${this.budgetHalts})`,
      );
      yield GUARD_HALT_REPLY;
      return GUARD_HALT_REPLY;
    }

    // Org AI credits allowance: exhausted ⇒ clear upgrade/BYOK message.
    if (this.llmBudgetExhausted()) {
      yield AI_CREDITS_EXHAUSTED_REPLY;
      return AI_CREDITS_EXHAUSTED_REPLY;
    }

    this.beginTurn(threadId);
    const controller = new AbortController();
    setMaxListeners(50, controller.signal);
    const stall = this.createStallWatch(threadId);
    const deadline = this.armTurnDeadline(controller);

    let accumulated = '';
    try {
      // Armed before the await: LangGraph's stream() returns only once the graph
      // has produced its first chunk, so a turn with no output hangs in there.
      stall.resume();
      // The system prompt rides in the run config, never in graph state (runModelNode places it).
      // Proven first: the turn prompt reads the proof from the context.
      await abortable(
        proveProject(this.connections, (id) => this.canReadProject(id)),
        controller.signal,
      );
      await abortable(
        openCallerMemory(this.connections, () => this.callerMemoryConnections()),
        controller.signal,
      );
      const seed = await abortable(this.coldSeed(threadId, sessionId), controller.signal);
      const stream = await this.agent.stream(
        { messages: [...seed, new HumanMessage(question)] },
        {
          streamMode: 'messages',
          recursionLimit: this.recursionLimit,
          configurable: { thread_id: threadId, __turnPrompt: this.turnPrompt(sessionId) },
          signal: controller.signal,
        },
      );

      for await (const chunk of stream) {
        const [message, metadata] = chunk as [any, any];
        // Every chunk is progress, the planner and tool output filtered below included.
        stall.progress(metadata?.langgraph_node, message?.tool_calls);
        // Only yield AI message tokens — skip ToolMessage results which contain
        // raw JSON tool output that should never be sent to the user.
        const msgType = message?._getType?.() ?? message?.constructor?.name ?? '';
        if (msgType === 'tool' || msgType === 'ToolMessage' || msgType === 'ToolMessageChunk') continue;
        // Skip any chunk with tool_calls — even if it also has text content,
        // that text is the tool name/args leaking into the stream, not the actual reply.
        if (message?.tool_calls?.length > 0) continue;
        // Skip tool selection node output (planner choosing tools, not agent response)
        if (metadata?.langgraph_node === SELECT_TOOLS_NODE) continue;
        if (message?.content && typeof message.content === 'string') {
          accumulated += message.content;
          // The caller's time with a token is not a stall.
          stall.pause();
          yield message.content;
          stall.resume();
        }
      }
    } catch (err) {
      // LangGraph rejects an aborted run with a bare "Abort": the flag says why.
      if (deadline.hit()) throw this.recordTurnDeadline(threadId, stall.counted(), deadline.shutdown());
      throw err;
    } finally {
      deadline.clear();
      stall.stop();
      controller.abort();
      this.endTurn(threadId);
    }

    this.recordActivity();

    // Trigger background compaction if history is getting large
    this.threads.maybeCompact(threadId);

    return accumulated;
  }

  /**
   * Generate a stable thread ID for a session or conversation
   */
  protected generateThreadId(sessionId: string): string {
    return `${this.name}-session-${sessionId}`;
  }

  /**
   * The LangGraph checkpoint thread id for the CURRENT invocation, derived
   * from the ambient session id. Tiny accessor added for the handoff tool:
   * it needs a back-link to the source
   * conversation's thread without duplicating the `generateThreadId` format.
   * Undefined outside an agent invocation or when no session is in scope.
   */
  protected getCurrentThreadId(): string | undefined {
    const sessionId = getCurrentAgentContext()?.sessionId;
    return sessionId != null ? this.generateThreadId(sessionId.toString()) : undefined;
  }
}

/** True when every promise in `work` settled within `ms`. */
async function settlesWithin(work: Iterable<Promise<unknown>>, ms: number): Promise<boolean> {
  let timer: NodeJS.Timeout | undefined;
  const timeout = new Promise<false>((resolve) => {
    timer = setTimeout(() => resolve(false), ms);
  });
  try {
    return await Promise.race([Promise.allSettled([...work]).then(() => true as const), timeout]);
  } finally {
    clearTimeout(timer);
  }
}
