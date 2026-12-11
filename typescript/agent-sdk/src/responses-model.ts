/**
 * ResponsesChatModel — the OpenAI **Responses API** behind LangChain's chat-model
 * interface, so `BaseAgent` can use it without knowing.
 *
 * WHY THIS EXISTS (it is not "5.6 support"):
 *
 *   On /v1/chat/completions, function tools are rejected whenever
 *   `reasoning_effort` is set to anything but `none` — for EVERY model, not just
 *   5.6. Verified against the live API:
 *
 *     tools + no effort / none   -> tool call
 *     tools + medium             -> 400 "Function tools with
 *                                   reasoning_effort are not supported
 *                                   ... use /v1/responses"
 *
 *   So a tool-calling agent on Chat Completions is pinned to reasoning `none` —
 *   nobody chose that, the API forbids anything else there. Reasoning effort can
 *   be a large quality lever on some workloads, and this adapter is how a
 *   tool-calling agent gets access to it at all. GPT-5.6 is a passenger, not the
 *   reason.
 *
 * WHAT IT DELIBERATELY IS NOT:
 *   - Not Programmatic Tool Calling. PTC inverts the tool loop (the model writes
 *     JS that calls your tools), which would mean deleting LangGraph's ToolNode
 *     and rewriting `queryStream` — and `queryStream`'s
 *     `AsyncGenerator<string, string>` contract is what TTS sentence-splitting and
 *     the throttled chat-edit loop are built on. OpenAI's own guidance also says
 *     don't use PTC when one call suffices / results are small / each result
 *     changes the next decision — i.e. exactly Turbot.
 *   - Not a rewrite. It slots into the seam BaseAgent already has: the model is
 *     consumed as `{ invoke(msgs), bindTools(tools) }` (base-agent.ts runModelNode).
 *     LangGraph, the 58 tools, ToolNode, the checkpointer, the confirm gate, TTS,
 *     metering and AgentRunner are untouched.
 *
 * THE ONE NON-OBVIOUS REQUIREMENT: `_streamResponseChunks`.
 *   LangGraph's `streamMode: 'messages'` installs a streaming-preferring callback
 *   handler, and @langchain/core's `_generateUncached` then transparently reroutes
 *   `.invoke()` through `_streamResponseChunks` (chat_models.js:199-205). Omit it
 *   and token streaming silently dies — which kills TTS sentence-splitting, not
 *   just the typing effect. It is implemented below and must stay.
 */
import {
  BaseChatModel,
  type BaseChatModelCallOptions,
  type BaseChatModelParams,
} from '@langchain/core/language_models/chat_models';
import type { BaseMessage } from '@langchain/core/messages';
import { AIMessage, AIMessageChunk } from '@langchain/core/messages';
import { ChatGenerationChunk, type ChatResult } from '@langchain/core/outputs';
import type { CallbackManagerForLLMRun } from '@langchain/core/callbacks/manager';
import { convertToOpenAITool } from '@langchain/core/utils/function_calling';
import type { BindToolsInput } from '@langchain/core/language_models/chat_models';
import type { Runnable } from '@langchain/core/runnables';
import OpenAI from 'openai';

/** 5.6 adds `max`; 5.4 tops out at `xhigh`. `none` is the Chat-Completions-era default. */
export type ReasoningEffort = 'none' | 'low' | 'medium' | 'high' | 'xhigh' | 'max';

export interface ResponsesChatModelParams extends BaseChatModelParams {
  model: string;
  apiKey: string;
  /** Responses calls this `max_output_tokens` (Chat Completions: `max_completion_tokens`). */
  maxOutputTokens?: number;
  reasoningEffort?: ReasoningEffort;
  /**
   * Stabilises prompt-cache routing. On 5.6 OpenAI only applies the improved
   * cache matching when a key is present. Our agent's input:output ratio is ~170:1,
   * so cache hits are the dominant cost lever — set this per (agent, org).
   */
  promptCacheKey?: string;
  /** Only sent when set — reasoning models reject an explicit temperature. */
  temperature?: number;
  /**
   * Responses' spelling of Chat Completions' `response_format: {type:'json_object'}`.
   * Constructor-level, not a per-call `bind()`: v1 removed `Runnable.bind`, and the
   * JSON-mode callers want it on every call anyway.
   */
  jsonMode?: boolean;
}

export interface ResponsesCallOptions extends BaseChatModelCallOptions {
  /** Chat-Completions-shaped tools from `convertToOpenAITool`; flattened below. */
  tools?: ReturnType<typeof convertToOpenAITool>[];
}

/** Carries the model's own reasoning items across a tool round-trip. See `toResponsesInput`. */
const REASONING_KEY = '__responses_reasoning';

type AnyItem = any;

export class ResponsesChatModel extends BaseChatModel<ResponsesCallOptions> {
  private readonly client: OpenAI;
  readonly model: string;
  private readonly maxOutputTokens: number;
  private readonly reasoningEffort?: ReasoningEffort;
  private readonly promptCacheKey?: string;
  private readonly temperature?: number;
  private readonly jsonMode: boolean;

  constructor(params: ResponsesChatModelParams) {
    super(params);
    this.client = new OpenAI({ apiKey: params.apiKey });
    this.model = params.model;
    this.maxOutputTokens = params.maxOutputTokens ?? 4096;
    this.reasoningEffort = params.reasoningEffort;
    this.promptCacheKey = params.promptCacheKey;
    this.temperature = params.temperature;
    this.jsonMode = params.jsonMode ?? false;
  }

  _llmType(): string {
    return 'openai-responses';
  }

  /**
   * Convert the tools once and pin them as call options, so
   * `llm.bindTools(tools).invoke(msgs)` works exactly as base-agent expects.
   *
   * `withConfig`, not `bind`: @langchain/core v1 deleted `Runnable.bind`.
   * Same semantics — `options.tools` still arrives in `_generate`.
   */
  override bindTools(
    tools: BindToolsInput[],
    kwargs?: Partial<ResponsesCallOptions>,
  ): Runnable<BaseMessage[], AIMessageChunk, ResponsesCallOptions> {
    return this.withConfig({
      tools: tools.map((t) => convertToOpenAITool(t)),
      ...kwargs,
    } as Partial<ResponsesCallOptions>) as unknown as Runnable<BaseMessage[], AIMessageChunk, ResponsesCallOptions>;
  }

  // -------------------------------------------------------------------------
  // Request building
  // -------------------------------------------------------------------------

  /** Chat-Completions tool shape (externally tagged) -> Responses shape (internally tagged). */
  private toResponsesTools(options: this['ParsedCallOptions']): AnyItem[] | undefined {
    if (!options.tools?.length) return undefined;
    return options.tools.map((t) => ({
      type: 'function',
      name: t.function.name,
      description: t.function.description,
      parameters: t.function.parameters,
      // Attempted-strict is the Responses default and rejects our looser zod
      // schemas (optional fields without explicit null unions). Keep prior behavior.
      strict: false,
    }));
  }

  /**
   * LangChain messages -> Responses `input` items.
   *
   * The subtle part is REASONING CONTINUITY. We run `store: false` (history lives
   * in our own LangGraph checkpointer, not on OpenAI's servers), and with
   * `store: false` the model's reasoning does NOT persist between requests. Inside
   * a single agent turn we make several requests — model, tool, model, tool — so
   * without replaying the reasoning items the model forgets why it called the tool
   * between issuing the call and seeing the result. That would gut the very lever
   * this adapter exists to unlock.
   *
   * So on the way out we stash the raw reasoning items on the AIMessage
   * (`additional_kwargs[REASONING_KEY]`, which the checkpointer already persists)
   * and re-emit them here, before their function_call. `include:
   * ['reasoning.encrypted_content']` on the request is what makes them replayable.
   */
  private toResponsesInput(messages: BaseMessage[]): AnyItem[] {
    const input: AnyItem[] = [];

    for (const msg of messages) {
      const type = msg._getType();
      const text = typeof msg.content === 'string' ? msg.content : JSON.stringify(msg.content);

      if (type === 'system') {
        input.push({ role: 'system', content: text });
        continue;
      }
      if (type === 'human') {
        input.push({ role: 'user', content: text });
        continue;
      }
      if (type === 'tool') {
        const tm = msg as any;
        input.push({
          type: 'function_call_output',
          call_id: tm.tool_call_id,
          output: text,
        });
        continue;
      }
      if (type === 'ai') {
        const ai = msg as AIMessage;

        // Reasoning first — it must precede the function_call it produced.
        const reasoning = (ai.additional_kwargs?.[REASONING_KEY] ?? []) as AnyItem[];
        for (const r of reasoning) input.push(r);

        if (text) input.push({ role: 'assistant', content: text });

        for (const tc of ai.tool_calls ?? []) {
          input.push({
            type: 'function_call',
            call_id: tc.id,
            name: tc.name,
            arguments: JSON.stringify(tc.args ?? {}),
          });
        }
        continue;
      }
    }
    return input;
  }

  private buildRequest(messages: BaseMessage[], options: this['ParsedCallOptions']): AnyItem {
    const req: AnyItem = {
      model: this.model,
      input: this.toResponsesInput(messages),
      max_output_tokens: this.maxOutputTokens,
      // We own conversation state (the LangGraph checkpointer). Never let OpenAI
      // hold it: `store: true` would silently create a second, divergent history.
      store: false,
      include: ['reasoning.encrypted_content'],
    };
    const tools = this.toResponsesTools(options);
    if (tools) req.tools = tools;
    if (this.reasoningEffort) req.reasoning = { effort: this.reasoningEffort };
    if (this.promptCacheKey) req.prompt_cache_key = this.promptCacheKey;
    if (this.temperature !== undefined) req.temperature = this.temperature;
    if (this.jsonMode) req.text = { format: { type: 'json_object' } };
    return req;
  }

  // -------------------------------------------------------------------------
  // Response parsing
  // -------------------------------------------------------------------------

  private usageFrom(response: AnyItem) {
    const u = response?.usage;
    return {
      input_tokens: u?.input_tokens ?? 0,
      output_tokens: u?.output_tokens ?? 0,
      total_tokens: u?.total_tokens ?? (u?.input_tokens ?? 0) + (u?.output_tokens ?? 0),
      input_token_details: { cache_read: u?.input_tokens_details?.cached_tokens ?? 0 },
      output_token_details: { reasoning: u?.output_tokens_details?.reasoning_tokens ?? 0 },
    };
  }

  /**
   * Responses reports truncation as `status:'incomplete'` +
   * `incomplete_details.reason`. Map that one case onto Chat Completions'
   * `'length'`, which is what callers already branch on (e.g. to report
   * "output truncated at the completion-token cap").
   */
  private finishReasonFrom(response: AnyItem): string | undefined {
    return response?.incomplete_details?.reason === 'max_output_tokens' ? 'length' : response?.status;
  }

  private aiMessageFrom(response: AnyItem): AIMessage {
    let text = '';
    const toolCalls: { name: string; args: Record<string, unknown>; id: string; type: 'tool_call' }[] = [];
    const reasoning: AnyItem[] = [];

    for (const item of response.output ?? []) {
      if (item.type === 'message') {
        for (const part of item.content ?? []) {
          if (part.type === 'output_text') text += part.text ?? '';
        }
      } else if (item.type === 'function_call') {
        let args: Record<string, unknown> = {};
        try {
          args = JSON.parse(item.arguments || '{}');
        } catch {
          /* malformed args surface as an empty object; the tool will complain usefully */
        }
        toolCalls.push({ name: item.name, args, id: item.call_id, type: 'tool_call' });
      } else if (item.type === 'reasoning') {
        reasoning.push(item);
      }
    }

    return new AIMessage({
      content: text,
      tool_calls: toolCalls,
      usage_metadata: this.usageFrom(response),
      additional_kwargs: reasoning.length ? { [REASONING_KEY]: reasoning } : {},
      response_metadata: { model_name: response.model, finish_reason: this.finishReasonFrom(response) },
    });
  }

  // -------------------------------------------------------------------------
  // BaseChatModel hooks
  // -------------------------------------------------------------------------

  async _generate(
    messages: BaseMessage[],
    options: this['ParsedCallOptions'],
    _runManager?: CallbackManagerForLLMRun,
  ): Promise<ChatResult> {
    // The call signal is the only bound on a stalled request: the client's own
    // timeout ends once the response headers arrive.
    const response = (await this.client.responses.create(this.buildRequest(messages, options) as never, {
      signal: options.signal,
    })) as AnyItem;

    const message = this.aiMessageFrom(response);
    return {
      generations: [{ text: typeof message.content === 'string' ? message.content : '', message }],
      llmOutput: { tokenUsage: this.usageFrom(response) },
    };
  }

  /**
   * Token streaming. LOAD-BEARING — see the file header: LangGraph's messages mode
   * reroutes `.invoke()` through this, so if it is missing or wrong, TTS stops
   * receiving sentence-sized deltas and goes silent.
   */
  async *_streamResponseChunks(
    messages: BaseMessage[],
    options: this['ParsedCallOptions'],
    runManager?: CallbackManagerForLLMRun,
  ): AsyncGenerator<ChatGenerationChunk> {
    const stream = await this.client.responses.create(
      { ...(this.buildRequest(messages, options) as object), stream: true } as never,
      { signal: options.signal },
    );

    // call_id per output_index, so argument deltas can be attributed to their call.
    const callIds = new Map<number, { id: string; name: string }>();
    const reasoning: AnyItem[] = [];

    for await (const rawEvent of stream as unknown as AsyncIterable<AnyItem>) {
      const event = rawEvent;

      if (event.type === 'response.output_text.delta') {
        const delta = event.delta ?? '';
        if (!delta) continue;
        await runManager?.handleLLMNewToken(delta);
        yield new ChatGenerationChunk({
          text: delta,
          message: new AIMessageChunk({ content: delta }),
        });
        continue;
      }

      if (event.type === 'response.output_item.added' && event.item?.type === 'function_call') {
        callIds.set(event.output_index, { id: event.item.call_id, name: event.item.name });
        // Emit the call's identity immediately, with empty args. Concatenating
        // AIMessageChunks merges these with the argument deltas below into one
        // complete tool_call, which is what LangGraph's toolsCondition reads.
        yield new ChatGenerationChunk({
          text: '',
          message: new AIMessageChunk({
            content: '',
            tool_call_chunks: [
              {
                name: event.item.name,
                args: '',
                id: event.item.call_id,
                index: event.output_index,
                type: 'tool_call_chunk',
              },
            ],
          }),
        });
        continue;
      }

      if (event.type === 'response.function_call_arguments.delta') {
        const call = callIds.get(event.output_index);
        yield new ChatGenerationChunk({
          text: '',
          message: new AIMessageChunk({
            content: '',
            tool_call_chunks: [
              {
                name: call?.name,
                args: event.delta ?? '',
                id: call?.id,
                index: event.output_index,
                type: 'tool_call_chunk',
              },
            ],
          }),
        });
        continue;
      }

      if (event.type === 'response.output_item.done' && event.item?.type === 'reasoning') {
        reasoning.push(event.item);
        continue;
      }

      // `response.incomplete` is the truncation terminal — without it a turn cut
      // off at max_output_tokens would emit NO usage chunk and go unmetered.
      if (event.type === 'response.completed' || event.type === 'response.incomplete') {
        // Final chunk carries usage + the reasoning items to replay next request.
        yield new ChatGenerationChunk({
          text: '',
          message: new AIMessageChunk({
            content: '',
            usage_metadata: this.usageFrom(event.response),
            additional_kwargs: reasoning.length ? { [REASONING_KEY]: reasoning } : {},
            response_metadata: {
              model_name: event.response?.model,
              finish_reason: this.finishReasonFrom(event.response),
            },
          }),
        });
        continue;
      }

      if (event.type === 'error') {
        throw new Error(`Responses stream error: ${event.message ?? JSON.stringify(event)}`);
      }
    }
  }
}
