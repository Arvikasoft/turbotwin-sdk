import type { BaseMessage } from '@langchain/core/messages';
import type { BaseCheckpointSaver } from '@langchain/langgraph-checkpoint';
import { estimateTokens, COMPACTION_THRESHOLD } from './message-history.js';

// ---------------------------------------------------------------------------
// Background Conversation Compaction
// ---------------------------------------------------------------------------
//
// The per-thread compaction summaries and the background task that writes
// them. BaseAgent owns one ThreadCompactor: it calls `maybeCompact` after each
// streamed reply, reads `summary` for prepareMessages, and `forget`s a thread
// its idle sweep evicts (never one that `isCompacting`).

export interface ThreadCompactorDeps {
  /** Agent name, for log lines. */
  name: string;
  checkpointer: BaseCheckpointSaver;
  /** One call to the summarizing model (the agent's planner LLM). */
  summarize: (prompt: string) => Promise<BaseMessage>;
  /** Meter the summarizer's response. */
  onUsage: (response: unknown) => void;
}

export class ThreadCompactor {
  /** Compacted conversation summaries per thread (threadId → summary) */
  private readonly summaries = new Map<string, string>();
  /** Threads currently being compacted (prevent concurrent compaction) */
  private readonly compacting = new Set<string>();

  constructor(private readonly deps: ThreadCompactorDeps) {}

  /** The thread's compacted summary, if one was written. */
  summary(threadId: string): string | undefined {
    return this.summaries.get(threadId);
  }

  isCompacting(threadId: string): boolean {
    return this.compacting.has(threadId);
  }

  /** Drop the thread's summary (its checkpoint was evicted). */
  forget(threadId: string): void {
    this.summaries.delete(threadId);
  }

  /**
   * Check if a thread's history needs compaction and run it in the background.
   * Uses the cheap planner LLM to summarize older conversation turns.
   * The summary is stored per-thread and injected by prepareMessages on
   * subsequent invocations.
   */
  maybeCompact(threadId: string): void {
    // Don't compact if already compacting this thread
    if (this.compacting.has(threadId)) return;

    // Get the thread's message history from the checkpointer
    // MemorySaver stores state in memory — access it via the graph
    this.getThreadMessages(threadId)
      .then((messages) => {
        if (!messages) return;
        const tokens = estimateTokens(messages);
        if (tokens < COMPACTION_THRESHOLD) return;

        console.log(`[agent-sdk] ${this.deps.name} thread ${threadId}: ${tokens} tokens, triggering background compaction`);

        this.compacting.add(threadId);
        this.compactThread(threadId, messages)
          .catch((err) => console.warn(`[agent-sdk] ${this.deps.name} compaction failed:`, err))
          .finally(() => this.compacting.delete(threadId));
      })
      .catch(() => {
        /* best effort */
      });
  }

  /**
   * Get messages for a thread from the checkpointer.
   */
  private async getThreadMessages(threadId: string): Promise<any[] | null> {
    try {
      const checkpoint = await this.deps.checkpointer.get({ configurable: { thread_id: threadId } });
      const values = checkpoint?.channel_values as Record<string, unknown> | undefined;
      const messages = values?.messages;
      return Array.isArray(messages) ? messages : null;
    } catch {
      return null;
    }
  }

  /**
   * Summarize older conversation turns and store the summary.
   * Keeps the last 6 human/AI turns as-is, summarizes everything before that.
   */
  private async compactThread(threadId: string, messages: any[]): Promise<void> {
    // Separate conversation messages (human + AI text) from tool messages
    const conversationMsgs = messages.filter((m) => {
      const t = m?._getType?.() ?? m?.constructor?.name ?? '';
      return t === 'human' || t === 'ai' || t === 'HumanMessage' || t === 'AIMessage';
    });

    // Keep the last 6 conversation turns, summarize everything before
    const KEEP_RECENT = 6;
    if (conversationMsgs.length <= KEEP_RECENT) return; // Nothing old enough to summarize

    const oldMessages = conversationMsgs.slice(0, conversationMsgs.length - KEEP_RECENT);

    // Build a condensed transcript for the summarizer
    const transcript = oldMessages
      .map((m) => {
        const role = m?._getType?.() === 'human' || m?.constructor?.name === 'HumanMessage' ? 'User' : 'Assistant';
        const content = typeof m.content === 'string' ? m.content : JSON.stringify(m.content);
        // Cap individual messages in the transcript
        return `${role}: ${content.slice(0, 500)}`;
      })
      .join('\n');

    // Skip if the transcript is tiny (not worth summarizing)
    if (transcript.length < 500) return;

    const summaryPrompt = `Summarize this conversation concisely. Preserve:
- Key facts, decisions, and user preferences
- Entity names, IDs, and specific values mentioned
- Current task context and progress
- Any instructions the user gave

Conversation:
${transcript.slice(0, 12000)}

Write a concise summary (max 500 words):`;

    try {
      const response = await this.deps.summarize(summaryPrompt);
      this.deps.onUsage(response);
      const summary = typeof response.content === 'string' ? response.content : '';

      if (summary.length > 50) {
        this.summaries.set(threadId, summary);
        console.log(
          `[agent-sdk] ${this.deps.name} compacted thread ${threadId}: ` +
            `${oldMessages.length} old turns → ${summary.length} char summary`,
        );
      }
    } catch (err) {
      console.warn(`[agent-sdk] ${this.deps.name} compaction LLM call failed:`, err);
    }
  }
}
