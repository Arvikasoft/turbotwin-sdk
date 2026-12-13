# TurboTwin Agent SDK

`@turbotwin/agent-sdk` is a TypeScript framework for building AI agents that operate within the TurboTwin digital twin platform. It provides a base agent class, pre-built LangGraph tool factories, multiplayer session management, a tiered memory system, and temporal query support -- everything needed to create agents that can read, write, and collaborate within a TurboTwin project.

Built on [LangGraph](https://github.com/langchain-ai/langgraphjs) and [SpacetimeDB](https://spacetimedb.com/), agents connect to the same real-time database infrastructure as human users.

> **Building a container that isn't an AI agent?** This package pulls in the
> LangChain/OpenAI stack. A simulator, connector, or worker wants the same runtime
> *without* it: `SERVICE_CONFIG_JSON` parsing, `ServiceRuntime` (heartbeat + log
> shipping), and `HealthServer` all live in **`@turbotwin/sdk/service`**, which has no
> heavy dependencies. `AgentRunner` is built on that runtime. See the
> [service container guide](https://www.turbotwin.cloud/docs/guides/service-containers/).

---

## Table of Contents

- [Quick Start](#quick-start)
- [AgentRunner](#agentrunner)
  - [Config File](#config-file)
  - [Environment Variables](#environment-variables-runner)
  - [External ConnectionManager](#external-connectionmanager)
  - [Health Server](#health-server)
  - [Health Reporting](#health-reporting)
- [BaseAgent API](#baseagent-api)
- [Tool Factories](#tool-factories)
  - [createTwinTools](#createtwintools)
  - [createMultiplayerTools](#createmultiplayertools)
  - [createSessionTools](#createsessiontools)
  - [createMemoryTool](#creatememorytool)
  - [createTemporalTools](#createtemporaltools)
  - [createReducerRegistryTools](#createreducerregistrytools)
  - [createTableRegistryTools](#createtableregistrytools)
  - [createConnectionTools](#createconnectiontools)
  - [createChatHistoryTools](#createchathistorytools)
  - [createTurbotUiTools](#createturbotuitools)
- [Chat Integration](#chat-integration)
- [User Token Relay](#user-token-relay)
- [Memory](#memory)
- [Working Memory](#working-memory)
- [Logger](#logger)
- [Service Token Registration](#service-token-registration)
- [Deployment Options](#deployment-options)
- [Configuration Reference](#configuration-reference)
- [Contributing](#contributing)
- [API Reference](#api-reference)

---

## Quick Start

### 1. Install dependencies

Add `@turbotwin/agent-sdk` and `@turbotwin/sdk`, both at one version.
[Install the SDK Packages](https://www.turbotwin.cloud/docs/typescript/packages/)
says where the packages come from and which version to use.

> Note: TurboTwin is invite-only. An agent connects to a TurboTwin platform
> account (request access), so it needs that account's instance URL and a
> service token before it can run.

### 2. Create an agent by extending BaseAgent

```typescript
// src/my-agent.ts
import { BaseAgent, createTwinTools, createMultiplayerTools } from '@turbotwin/agent-sdk';
import type { StructuredToolInterface } from '@langchain/core/tools';
import type { SpacetimeConnections, AgentRunnerConfig } from '@turbotwin/agent-sdk';

export class MyAgent extends BaseAgent {
  constructor(connections: SpacetimeConnections, config: AgentRunnerConfig) {
    super({
      name: 'my-agent',
      description: 'A helpful digital twin assistant',
      enabled: true,
      llm: { apiKey: config.openaiApiKey, model: config.openaiModel },
    }, connections);
  }

  protected getSystemPrompt(): string {
    return 'You are a helpful digital twin assistant. You can inspect twins and read telemetry.';
  }

  protected getTools(): StructuredToolInterface[] {
    return [
      ...createTwinTools(this.connections),
      ...createMultiplayerTools(this.connections),
    ];
  }

  async start(): Promise<void> {
    this.initialize();
    this.running = true;
  }

  async stop(): Promise<void> {
    this.running = false;
  }
}
```

### 3. Use AgentRunner to handle all boilerplate

```typescript
// src/index.ts
import '@turbotwin/sdk';
import { AgentRunner } from '@turbotwin/agent-sdk';
import { MyAgent } from './my-agent.js';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');

runner.register((connections, config) => new MyAgent(connections, config));

await runner.start();
```

`AgentRunner` handles: Spacetime connections, multiplayer join, health server, signal handlers, and graceful shutdown.

### 4. Configure via `turbotwin-agent.json`

Create a config file (or let the platform inject one via `SERVICE_CONFIG_JSON`):

```json
{
  "version": 2,
  "org": "my-org",
  "service": {
    "name": "my-agent",
    "token": "eyJ..."
  },
  "connection": {
    "uri": "wss://<your-instance>",
    "projects": ["my-project"]
  },
  "agent": {
    "displayName": "My Agent",
    "agentType": "assistant"
  }
}
```

Without a module map, the runner derives database names from `org` and the first project. To select specific databases, list them in `connection.modules`.

When deploying via the Admin UI, the platform injects `SERVICE_CONFIG_JSON` with this same format. The entrypoint writes it to `turbotwin-agent.json` automatically.

### 5. Deploy via the Admin UI

Deployment is managed through the org module Admin UI (**Admin > Services**). The platform provisions a service token, injects `SERVICE_CONFIG_JSON` into the container, and auto-injects service secrets (like `OPENAI_API_KEY`) stored on the `RegisteredService`. See [Deployment Options](#deployment-options) for details.

---

## AgentRunner

`AgentRunner` eliminates the ~300 lines of connection/multiplayer/health/shutdown boilerplate that every agent deployment needs. It handles:

1. **Connecting** to Spacetime modules via `ConnectionManager`
2. **Joining multiplayer** so the agent appears in the online players list
3. **Instantiating agents** from registered factory functions
4. **Starting/stopping** all agents in order
5. **Health server** on a configurable port (`/health` and `/` endpoints)
6. **Signal handling** (SIGINT/SIGTERM for graceful shutdown)

### Config File

Use `AgentRunner.fromConfigFile()` to load a `turbotwin-agent.json`:

```typescript
const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
```

Falls back to `SERVICE_CONFIG_JSON` env var if the file doesn't exist (used by platform container deployments).

**Schema** (V2):

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `version` | `2` | Yes | Schema version |
| `org` | `string` | Yes | Organization identifier (e.g., `"my-org"`) |
| `service.name` | `string` | Yes | Service name |
| `service.token` | `string` | Yes | Spacetime auth token |
| `service.id` | `number` | No | RegisteredService ID (enables health/log reporting) |
| `connection.uri` | `string` | Yes | WebSocket URI (e.g., `wss://<your-instance>`) |
| `connection.projects` | `string[]` | Yes | Project names (first one is used) |
| `connection.modules` | `object` | No | Target databases for this agent |
| `agent.displayName` | `string` | Yes | Display name in multiplayer |
| `agent.avatarColor` | `string` | No | Hex color (default: `#6366F1`) |
| `agent.agentType` | `string` | No | Agent type identifier |
| `openai.apiKey` | `string` | No | OpenAI API key (falls back to `OPENAI_API_KEY` env var) |
| `openai.model` | `string` | No | Model name (falls back to `OPENAI_MODEL` env var) |
| `health.port` | `number` | No | Health server port (default: 3000) |
| `logLevel` | `string` | No | Log level: debug/info/warn/error |

**Module name auto-derivation** from `org` + `projects[0]`:

| Module | Convention | Example |
|--------|-----------|---------|
| core | `{org}-{project}-core` | `my-org-demo-core` |
| telemetry | `{org}-{project}-telemetry` | `my-org-demo-telemetry` |
| memory | `{org}-agents` | `my-org-agents` |
| multiplayer | `{org}-mp` | `my-org-mp` |
| org | `{org}-org` | `my-org-org` |

telemetry is opened only when the org's `module_deployment` lists it Active for the project (a new project has Core only). memory is the org's shared `{org}-agents`.

When you supply `connection.modules`, include every built-in database your agent needs. For example, use `{ "core": "custom-db-name", "multiplayer": "my-org-mp" }` to read twins and chat. Org stays available for heartbeats unless you set `"org": ""`.

**Example:**

```json
{
  "version": 2,
  "org": "my-org",
  "service": {
    "name": "my-agent",
    "token": "eyJ...",
    "id": 42
  },
  "connection": {
    "uri": "wss://<your-instance>",
    "projects": ["my-project"]
  },
  "agent": {
    "displayName": "My Agent",
    "agentType": "assistant"
  }
}
```

### Environment Variables

`OPENAI_API_KEY`, `OPENAI_MODEL`, `AGENT_HEALTH_PORT`, and `AGENT_LOG_LEVEL` are read as fallbacks when not set in the config file. All other config comes from the config file.

`configOverrides` can be passed to `fromConfigFile()` to override individual values programmatically.

### External ConnectionManager

If you need to manage the `ConnectionManager` yourself (e.g., for custom reconnect handlers), pass it as an option:

```typescript
import { ConnectionManager } from '@turbotwin/sdk';

const connectionManager = new ConnectionManager(sdkConfig, logger);
connectionManager.onReconnect((module) => { /* custom handler */ });

const runner = AgentRunner.fromEnv({ connectionManager });
```

When an external `ConnectionManager` is provided, the runner uses it instead of creating its own and skips registering its own multiplayer reconnect handler.

### Health Server

The runner starts a `HealthServer` automatically. Endpoints:

| Endpoint | Response |
|----------|----------|
| `GET /health` | `{ status, timestamp }`; HTTP 503 when unhealthy |
| `GET /` | Same response as `/health` |

`/agents` returns 404. Detailed service, connection and agent status is sent
through the service heartbeat and shown in Admin → Services.

You can also use `HealthServer` standalone:

```typescript
import { HealthServer } from '@turbotwin/agent-sdk';

const server = new HealthServer(() => ({ status: 'healthy', ... }));
server.start(3000);
```

### Health Reporting

When `serviceId` is configured (via `service.id` in the config file or `STDB_SERVICE_ID` env var), `AgentRunner` automatically reports health status to the org module by calling `service_heartbeat` every 60 seconds. The heartbeat includes:

- Connection status for each Spacetime module
- Agent status (healthy/starting)
- Multiplayer presence state
- Per-agent metrics (events processed, error count, last activity)

This data appears in the **Admin > Services** dashboard, enabling real-time monitoring of all deployed agents and connectors.

The runner also pushes service logs every 30 seconds via the `report_service_logs` reducer. Logs are captured from a 30-second ring buffer (managed by `initLogCapture`), giving the Admin UI near-real-time visibility into agent output without requiring external log infrastructure.

The org module connection is auto-derived as `{org}-org`. If `serviceId` is not set or the org module is not connected, health and log reporting are silently disabled.

---

## BaseAgent API

`BaseAgent` is the abstract base class for all TurboTwin agents. It wires up the LLM, the LangGraph checkpointer, memory and the Spacetime connections.

### Two-Phase Tool Selection

When an agent registers 15+ tools, `BaseAgent` automatically activates **dynamic tool selection** to minimize token usage:

1. A cheap **planner LLM** (`gpt-5.4-nano`, ~100 output tokens) picks which specialized tools are relevant for the current query from a lightweight catalog (name + first `PLANNER_CATALOG_CHARS` of the description).
2. The **main LLM** runs with only the selected tools bound (core tools + planner-selected tools, capped at 15).

For agents with fewer than 15 tools, all tools are bound directly with no planner overhead. Set `LLMConfig.toolSelection: false` to turn the planner off at any size: every tool is bound on every turn (the planner model is still built, because it also runs thread compaction).

#### 🔴 A tool the planner omits is a tool your agent CANNOT call

This is the single most important consequence of the design, and it is easy to
miss because it fails silently — the agent answers in prose as though it acted.

**If your system prompt instructs the model to use a specific tool by name, that
tool MUST be in `getCoreToolNames()`.** Otherwise the instruction is a no-op on
every turn the planner happens not to select it, and you will see it as "the
agent said it did it and nothing happened".

This is not hypothetical. Tools a system prompt named but left out of core were
almost never offered by the planner, and the tasks that needed them failed on
every main model. A more capable main model does not help, because it cannot
call a tool it was never given.

Corollaries worth internalising:

- **Never split a required tool chain across the core boundary.** Turbot's write
  path is `search_reducers` → `get_reducer_info` → `call_reducer`. The two ends
  were core and the middle was not, so the model discovered a reducer and invoked
  it without its parameter schema.
- **Core tools that cannot succeed are worse than absent.** "Always available" is
  exactly what makes a model reach for something first. If a tool exists but
  always errors in your deployment shape, override `getCoreToolNames()` to remove
  it. (`KnowledgeAgent` used to drop the table tools when org-scoped; now
  they read the asking user's project via `resolveReadConnections`,
  so they work there and are core again.)
- **Core is never capped.** `MAX_SELECTED_TOOLS` bounds only the planner's
  additions, so promoting a tool to core displaces nothing.

### Conversation History Management

Long conversations accumulate tool call results (table queries, API responses) that can exceed the model's context window. `BaseAgent` applies **graduated compaction** automatically:

| Tier | Token Range | Behavior |
|------|-------------|----------|
| 0 | 0 – 60k | No pruning. Everything kept as-is. |
| 1 | 60k – 120k | Strip old tool call/result groups (keep last 3). Truncate surviving tool results to 4,000 chars. |
| 2 | 120k – 200k | Strip tool groups (keep last 2). Truncate to 2,000 chars. Inject compacted conversation summary. |
| 3 | 200k+ | Aggressive — keep 1 tool group, truncate to 1,000 chars. Summary + final trim to 200k. |

**Background summarization**: After each response, if the thread exceeds 80k tokens, a background task summarizes older conversation turns using the cheap planner LLM (`gpt-5.4-nano`). The summary is stored per-thread and injected into subsequent requests. The user never waits for this.

**What's preserved**:
- System prompt (always present, never trimmed). It is not stored in the thread: each turn passes it in the run config, the static `getSystemPrompt()` first (a stable prompt-cache prefix) and the per-turn rest of `getSystemPromptWithMemory()` just before the newest message
- Memory notes — injected via `getSystemPromptWithMemory()` (see [Memory](#memory))
- Last 6 conversation turns (human + AI) — kept in full before summarization
- Chat history in Spacetime — always available via `search_chat_history` tool

**Thread state.** The checkpointer is LangGraph's in-process `MemorySaver` unless you pass `checkpointer`. A thread with no turn for 24 h is dropped (only from the saver BaseAgent built). A thread with no checkpoint (first message, a restart, a dropped thread) is rebuilt from the chat: the last 20 messages of that session before the one being answered (each cut to 1,000 characters, without tool calls). A supplied checkpointer is never evicted. A message that arrived while the agent was down is answered on start if it is under 15 minutes old (see `subscribeToChatMessages`).

### Streaming Chat

`streamChatReply()` handles the full streaming lifecycle:

1. Send a `"..."` placeholder message
2. Capture its `messageId` via `onInsert` echo
3. Stream LLM tokens with **non-blocking throttled edits** (fire-and-forget with concurrency guard — the stream flows at LLM speed, not edit round-trip speed)
4. Final `await editChat()` to ensure complete response lands

Falls back to a non-streaming response if `messageId` capture fails.

**A write needs a twin the person named or selected.** The tool node refuses `update_twin_property` and `call_reducer` on a twin that is not focused or selected, not named in the last 3 turns or the agent's last reply, not the one hit of a search for the person's words, and not created in those turns. The tool does not run, and the model reads a refusal it turns into a question. Set `guardWriteTargets: false` only for an agent fed by its own rules, with no person to name a twin.

**A turn that fails or reaches its step limit ends in a reply.** Past `maxToolIterationsPerTurn` tool rounds (at most `floor((recursionLimit - 1) / 2) - 1`, so 23 at the default limit; a larger value is clamped, because the graph would throw before it tripped) the agent makes one model call with no tools, which answers from what it has: what it found, what it did not finish, any change it made, and one narrower question to send next. It counts in `breakerTrips`. If that call fails, returns no text or the budget is out, a note built from the turn answers instead. Any other failure of the turn (a model error, the recursion limit, `turnDeadlineMs`, a shutdown) replaces partial text with the same note, on both paths: "I could not finish this answer: I ran out of time while working on "...". By then I had used get twin info (12 times). Ask for a narrower part of it next, such as one twin or one property." After a shutdown or an error it says the same question can be sent again instead. When a tool ran that may have written (any tool not named as a read or a view action), it adds that a change may already be saved. `isUnfinishedReply` reads the note as no answer. `queryStream` called directly still rejects on a failure, and when a wrap-up falls back it yields the note after whatever text came first. A turn that ends normally with no text keeps its placeholder and counts in `emptyReplies`.

`queryStream()` filters out tool call chunks and planner output to prevent tool names from leaking into the streamed text:

```typescript
async *queryStream(
  question: string,
  sessionId?: string,
): AsyncGenerator<string, string>;
// Yields token deltas as they arrive. Returns the accumulated full response.
// If sessionId is a numeric string and no ambient agent context is active,
// enters a fresh context so session-aware tools (camera commands, session-scoped
// highlights) resolve their session correctly.
```

### Rolling Deploy Deduplication

During container rolling updates, old and new agent instances overlap. `AgentRunner` prevents duplicate responses with a two-sided protocol:

- **New instance**: After it connects, waits up to 150 s for the old instance to close its socket before it joins multiplayer and starts its agents. A replacement reuses the service identity and so its presence row, so the old instance shows as a `presence_client` socket on that row that is not the new one's. Proceeds with a warning at the cap. Work that needs no presence (`BaseAgent.startEarly()`) starts before this wait.
- **Old instance**: On SIGTERM it drains: it takes no new chat turn and waits up to 120 s for the turns in flight (`BaseAgent.drain()`; a subclass adds other work with `track()`). A turn still running then ends with the "could not finish" note. It does not call `leave_session`, which would mark the shared presence offline; closing its socket cleans up that connection only. The whole shutdown is capped at 135 s, so the orchestrator's grace period after SIGTERM must be longer. A message that arrived during the drain is answered by the new instance's start pass.
- **Abnormal overlap**: if both are live anyway (the wait timed out, or a stray replica), the old instance sees the new socket on its presence row, or a new agent presence with the same `displayName`, and shuts down.

### Tuning Constants

All of the knobs that drive BaseAgent behavior live as module-level `const` declarations: the tool-selection ones in `src/base-agent.ts`, the history-compaction ones (`COMPACTION_THRESHOLD`, `TIER_THRESHOLDS`, `TOOL_RESULT_LIMITS`, `TOOL_GROUP_LIMITS`, `MAX_HISTORY_TOKENS`) in `src/message-history.ts`. They are not exposed as config options — change them by forking the SDK. Listed here so behavior is predictable without reading source.

| Constant | Value | Purpose |
|----------|-------|---------|
| `TOOL_SELECTION_THRESHOLD` | `15` | Agents with fewer tools bind everything directly; at this count or above, dynamic tool selection activates. |
| `PLANNER_CATALOG_CHARS` | `250` | How much of each tool's description the PLANNER sees when deciding whether the main model may call it. Was `120`, which cut mid-word and made several tools effectively unreachable — see "A tool the planner omits" above. The main model always receives the untruncated description. |
| `MAX_SELECTED_TOOLS` | `15` | Cap on tools bound per query when dynamic selection is active (core tools + planner-selected, deduped). |
| `TOOL_SELECTION_CACHE_TTL_MS` | `10 * 60 * 1000` (10 min) | How long a planner's tool selection is cached in working memory before it is recomputed. |
| `COMPACTION_THRESHOLD` | `80_000` tokens | Above this, a background task summarizes older turns using the planner LLM. Never blocks the user. |
| `TIER_THRESHOLDS` | `[60_000, 120_000, 200_000]` | Boundaries between compaction tiers 0 / 1 / 2 / 3. |
| `TOOL_RESULT_LIMITS` | `[∞, 4000, 2000, 1000]` chars | Max characters per tool result at each tier. |
| `TOOL_GROUP_LIMITS` | `[∞, 3, 2, 1]` | Number of tool call/result groups kept at each tier (oldest stripped first). |
| `MAX_HISTORY_TOKENS` | `200_000` | Hard ceiling — final `trimMessages` safety net applied at tier 3. |
| Main LLM | `LLMConfig.model` (default `"gpt-6-luna"`) | User-configurable. |
| Planner LLM | `LLMConfig.plannerModel` (default `"gpt-5.4-nano"`) | Used for both dynamic tool selection and background summarization. Shares the same API key as the main LLM. |

### Constructor

```typescript
constructor(agentConfig: BaseAgentConfig, connections: SpacetimeConnections)
```

| Parameter | Type | Description |
|-----------|------|-------------|
| `agentConfig.name` | `string` | Unique agent name |
| `agentConfig.description` | `string` | Human-readable description |
| `agentConfig.enabled` | `boolean` | Whether the agent should run |
| `agentConfig.llm.apiKey` | `string` | OpenAI API key |
| `agentConfig.llm.model` | `string?` | Model name (default: `"gpt-6-luna"` — see the Main LLM row under [Tuning Constants](#tuning-constants)) |
| `agentConfig.llm.plannerModel` | `string?` | Planner/compaction model (default: `"gpt-5.4-nano"`) |
| `agentConfig.llm.reasoningEffort` | `string?` | Main-model reasoning effort (default: `"none"`) |
| `agentConfig.llm.temperature` | `number?` | Temperature 0-1 (only sent when explicitly set) |
| `agentConfig.llm.maxTokens` | `number?` | Max response tokens (default: `4096`) |
| `agentConfig.llm.toolSelection` | `boolean?` | Planner-based tool selection (default: `true`). `false` binds every tool on every turn. |
| `agentConfig.llm.useResponsesApi` | `boolean?` | **Deprecated no-op.** Ignored — see below. |
| `agentConfig.turnStallWarnMs` | `number?` | Log-only watchdog for a streamed turn (`queryStream`, and `streamChatReply`'s streaming path; its non-streaming fallback is not watched). A turn with no planner, model or tool output for this long logs `turn stalled` (with the last graph node and any tool call it asked for) and counts once in `turnStalls` (not `errorsCount`); the line repeats every interval while the stall lasts, 10 lines at most. The first output after a stall logs one `turn resumed` line with the silent time. It never aborts the turn. Default `0`: off, and a turn arms no timer. Set an interval in ms to turn it on (Turbot uses `180000`, 3 min). Any value outside 1 to 2147483647 ms (about 24.8 days), such as `Infinity`, is off too. Must exceed your slowest tool call, reasoning time or streamed tool-call argument (only text tokens and whole messages count as output), or healthy turns count as stalls. |
| `agentConfig.turnDeadlineMs` | `number?` | Turn deadline, on both paths of `streamChatReply` and on `queryStream`. A turn still running this long after it started is aborted, together with its model request, and logs `turn aborted at the deadline`. It counts once in `turnStalls` (not `errorsCount`, and not twice when the stall watch already counted the stall). `streamChatReply` edits a note over the placeholder that names the question, the tools the turn called and what to ask next (the non-streaming fallback sends it as a second message), so `isUnfinishedReply` reads the turn as unanswered, and the session's next message runs. `queryStream` called directly rejects. A tool call already running is not cancelled. Default `0`: off. The same off values as `turnStallWarnMs` apply. Must exceed your longest legitimate turn (Turbot uses `360000`, 6 min). |

The constructor also creates a planner LLM (`gpt-5.4-nano`) used for tool selection. The planner shares the same API key as the main LLM.

**One transport.** Both LLMs are `ResponsesChatModel` (OpenAI Responses API). `ChatOpenAI` and the `@langchain/openai` dependency are gone; `useResponsesApi` is kept only so existing configs still compile. Chat Completions rejects function tools whenever `reasoning_effort` is above `none`, so a second transport bought nothing but a way to be silently pinned to no reasoning. Reasoning effort is still `none` for chat — that is a measured choice, not a transport limit.

### Abstract Methods (you must implement)

| Method | Signature | Description |
|--------|-----------|-------------|
| `getSystemPrompt()` | `(): string` | Return the system prompt for the agent |
| `getTools()` | `(): StructuredToolInterface[]` | Return the LangGraph tools the agent can use |
| `start()` | `(): Promise<void>` | Start the agent, subscribe to events |
| `stop()` | `(): Promise<void>` | Stop the agent, clean up resources |

### Protected Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `initialize(extraTools?)` | `(extraTools?: StructuredToolInterface[]): void` | Build the LangGraph agent from `getTools()` plus any extra tools. Automatically selects simple or tool-selecting graph based on tool count. Call this in your `start()` method. |
| `getCoreToolNames()` | `(): string[]` | Return names of tools that are **always** bound, bypassing tool selection. Default: `query_table`, `search_tables`, `get_table_info`, `list_tables`, `get_twin_info`, `list_twins`, `search_reducers`, `get_reducer_info`, `call_reducer`. **Override this for every tool your system prompt names** — spread `super.getCoreToolNames()` and add yours, or filter out defaults that cannot work in your deployment shape. Names that don't resolve to a registered tool are dropped, so listing a tool you don't bind is harmless. |
| `getSystemPromptWithMemory(sessionId?)` | `(sessionId?: string): string` | `getSystemPrompt()` plus the per-turn sections: the asker's live context, [memory](#memory) and the current time. Synchronous; override it to append your own sections and call `super`. `queryStream` / `streamChatReply` call it every turn. |
| `callReducer(label, fn)` | `(label: string, fn: () => Promise<void> \| void): Promise<boolean>` | Call a Spacetime reducer, awaiting the result and catching errors. All reducer calls should go through this to avoid unhandled promise rejections. Returns `true` on success. The wait is bounded at 15 s: a call that gets no answer (for example, the connection dropped mid-call) returns `false` instead of hanging, although the server may still have applied it. |
| `sendChat(presenceId, sessionId, content, options?)` | `(presenceId: bigint, sessionId: bigint, content: string, options?: { skipTts?, ttsPlayback?, ttsPlaybackCapMs?, tag? }): Promise<boolean>` | Send a chat message via the multiplayer module with proper error handling. Returns `true` if sent. Calls the agent-gated `send_agent_chat_message` reducer (requires mp with that reducer, SDK >= 0.2.0); `options.tag` (`'Standard'` \| `'Caption'`, default `'Standard'`) marks the message caption-eligible on clients. The tag only controls subtitles, never whether audio is emitted. |
| `editChat(messageId, content)` | `(messageId: bigint, content: string): Promise<boolean>` | Edit an existing chat message. Returns `true` if the edit succeeded. |
| `subscribeToChatMessages()` | `(): (() => void) \| null` | Subscribe to incoming chat messages with built-in filtering (ignores own messages and agent messages) and logging. Returns a cleanup function. On start it also answers the newest unanswered human message per session from the last 15 minutes (a message that arrived while the agent was down or reconnecting), and on the first start in a process it replaces a "..." placeholder that is still this agent's last message in a session (its turn died with the process) with a short note. `isUnfinishedReply(text)` is true for the placeholder, that note and the note of a failed turn. |
| `onChatMessage(sessionId, content, rawMessage)` | `(sessionId: bigint, content: string, rawMessage: unknown): Promise<void>` | Override this to handle incoming chat messages. Called by `subscribeToChatMessages` after filtering. |
| `streamChatReply(presenceId, sessionId, question, options?)` | `(...): Promise<string>` | Send a "..." placeholder, stream LLM tokens with throttled edits, final edit. Falls back to non-streaming if messageId capture fails. A turn that ends with no reply text (the placeholder stays as the reply) or with a reply of only whitespace logs an error and counts in `emptyReplies` (not `errorsCount`, which Admin > Services reads for its red health label: a chat user can cause an empty reply). Options: `throttleMs` (default 200), `placeholder` (default "..."). |
| `captureOwnMessageId(sessionId, timeoutMs?)` | `(sessionId: bigint, timeoutMs?: number): Promise<bigint \| null>` | Watch for our own sent message echoing back via onInsert. Returns the messageId or null on timeout (default 3s). |
| `getCallerToken(audience, timeoutMs?)` | `(audience: string, timeoutMs?: number): Promise<string \| null>` | Resolve a fresh, audience-scoped auth token for the user whose chat message triggered the current invocation (via the [user token relay](#user-token-relay)). Cache-get-or-request; null outside an agent context or on timeout (default 10s). Never log the value. |
| `recordActivity()` | `(): void` | Increment event counter and update `lastActivity` timestamp |
| `recordError(error)` | `(error: unknown): void` | Increment error counter and log |
| `generateThreadId(prefix)` | `(prefix: string): string` | Generate a stable thread ID for LangGraph conversation memory |

### Public Methods

| Method | Signature | Description |
|--------|-----------|-------------|
| `getStatus()` | `(): AgentStatus` | Returns current status for health check endpoints |

### AgentStatus Interface

```typescript
interface AgentStatus {
  name: string;
  enabled: boolean;
  running: boolean;
  lastActivity: Date | null;
  eventsProcessed: number;
  errorsCount: number;
  /** Stalled turns the watchdog flagged (1 per stall). Not part of errorsCount. */
  turnStalls?: number;
  /** Chat turns that ended with no reply text, or only whitespace. Not part of errorsCount. */
  emptyReplies?: number;
}
```

### Protected Properties

| Property | Type | Description |
|----------|------|-------------|
| `connections` | `SpacetimeConnections` | Live connections to core, telemetry, memory, and multiplayer modules |
| `llm` | `ResponsesChatModel` | Main LLM instance (default: `gpt-6-luna` — see the Main LLM row under [Tuning Constants](#tuning-constants)) |
| `plannerLlm` | `ResponsesChatModel` | Planner LLM for tool selection (default: `gpt-5.4-nano`) |
| `checkpointer` | `BaseCheckpointSaver` | LangGraph thread state (`MemorySaver` unless `checkpointer` is passed) |
| `userTokens` | `UserTokenManager` | User-token relay consumer (see [User Token Relay](#user-token-relay)) |
| `agent` | `CompiledStateGraph \| null` | The compiled LangGraph agent (set after `initialize()`) |

---

## Tool Factories

Each factory function takes a `SpacetimeConnections` object (and optional config) and returns an array of LangGraph `StructuredToolInterface` instances. Compose them in your `getTools()` implementation.

> **Built-in write tools surface real reducer status.** `update_twin_property`
> and the `memory` tool's writes `await` their reducer through the internal
> `awaitReducer` helper (same await-and-catch contract as `callReducer` above,
> plus a bounded timeout) and return a `Failed: ...` message when the server
> rejects the write — the model is never told a write succeeded when it didn't.
> Follow the same rule in custom tools: route reducer calls through
> `callReducer`/`awaitReducer`, never fire-and-forget.
>
> **Caller-scoped writes (confused-deputy protection).** By default a
> tool write runs as the *agent's* privileged identity, so a chat participant
> could prompt the agent into a mutation beyond their own RBAC. Pass
> `resolveCallerConnections` to `createTwinTools` / `createReducerRegistryTools`
> to run `core`/`telemetry` writes on the **caller's** connection (via the
> user-token relay + a per-user `ProjectConnectionPool`) so the server checks the
> human's role. Refuses (fail-closed) when the caller can't be resolved; never
> falls back to the agent. Use `agentPrivilegedReducers` to keep specific
> reducers on the agent connection — the onboarding/provisioning carve-out for
> operations the agent may perform that the user cannot. Backward-compatible:
> omit the options for the previous all-writes-as-agent behavior.

> **Following the caller's open project.** `createProjectResolverWithReason({ pool, orgConnections, org })`
> returns a resolver that maps the asking user to their open `/project/<id>/...`
> page and returns `{ connections, project, projectId }` (connections on the
> user's relayed token), or a string that says why it cannot: no asking user,
> not on a project page (after giving a navigation in the same turn a few
> seconds to land), a project it cannot see, no token from the browser, or a
> failed connection. It never throws. The connections hold the project's core,
> and its telemetry, simulator and connector only when the org module's
> `module_deployment` has an Active row for them (a new project has Core only)
> and the pool opens that module. Hand it to the tools as
> `async () => { const r = await resolve(); return typeof r === 'string' ? r : r.connections; }`.
> A `CallerConnectionResolver` may return that string: write tools refuse and
> quote it, and read tools refuse with `callerReadRefusal(reason)`.
> `createProjectResolver` is the same resolver with `null` for every miss.

### createTwinTools

Tools for reading and writing digital twins and telemetry data.

```typescript
import { createTwinTools } from '@turbotwin/agent-sdk';

const tools = createTwinTools(connections);
```

| Option | Type | Description |
|--------|------|-------------|
| `resolveCallerConnections` | `CallerConnectionResolver?` | Runs `update_twin_property` on the caller's connection (see above). |
| `resolveReadConnections` | `CallerConnectionResolver?` | Runs every READ tool on the asking user's project connections, resolved per call. A string or `null` refuses the call: a string is quoted as the reason (`callerReadRefusal`), `null` asks the user to open a project. The static `connections` are never read. Pass the plain resolver, not a write resolver that records edit provenance. Omit it to read `connections` as before. |

**Tools provided:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `get_twin_info` | `twinId: string` | Get a digital twin by ID with its model type and its properties, including their current values |
| `list_twins` | `dtmi?: string`, `limit?: number` (default `20`) | List digital twins, optionally filtered by DTMI |
| `get_recent_telemetry` | `limit?: number` (default `20`), `streamName?: string`, `includeComplex?: boolean` (default `true`) | Get recent telemetry readings across all types (double, float, integer, long, string, bool, short, byte, transform, complex) |
| `list_telemetry_streams` | `query?: string` (name fragment; every word must match), `limit?: number` (default `50`) | Find telemetry streams by name. Each result carries the exact stream name, its type (e.g. `Double`), its latest value and the twins it is linked to: everything the history tools need |
| `list_edits` | `limit?: number` (default `20`, max `100`), `actor?: string` (substring match) | The project's edit history (who changed what, when), newest first. Read-only |
| `find_twins_missing` | `kind: 'location' \| 'binding'`, `limit?: number` (default `50`, max `200`) | Twins missing a location or a 3D asset, each with its location mode. Read-only; the `twinIds` feed `select_twins` |
| `query_collected_rows` | `twinId: string`, `property: string`, `where?: {field, op, value}[]` (`op` `eq`, `lt`, `lte`, `gt`, `gte`, `contains`), `depthAt?: number`, `fields?: string[]`, `limit?: number` (default `50`, max `200`) | Rows of a collected property (a JSON array of row objects that an import packed into one string), read whole: only the matching rows plus their count. `depthAt` keeps the interval with `from <= depthAt < to` (from/to fields such as `from_m`/`to_m`). Read-only |
| `update_twin_property` | `twinId: string`, `propertyName: string`, `propertyValue: string` (plain text with no added quotes; an object or list as JSON) | Update a property value on a digital twin |

**Example: Querying a twin**

```typescript
// The LLM calls get_twin_info with { twinId: "pump-001" }
// Returns: { twinId, dtmi, modelDisplayName, propertyCount, properties: [{ name, value, ... }] }

// The LLM calls list_telemetry_streams with { query: "pump pressure" }
// Returns each matching stream's exact name, type, latest value and linked twins
```

### createMultiplayerTools

Tools for multiplayer awareness, camera control, and selection — understanding what users are viewing and directing their attention.

```typescript
import { createMultiplayerTools } from '@turbotwin/agent-sdk';

const tools = createMultiplayerTools(connections);
```

Presence is org-wide (no project filtering). Agents skip the Default session and only participate in sessions they're explicitly invited to.

**Awareness tools:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `get_player_context` | `includeInactive?: boolean` (default `false`) | Get what each player is currently viewing (tab, focused twin, selected items, graph position) |
| `get_focused_twins` | — | Get twins that players are viewing, grouped by twin |
| `get_players_viewing_twin` | `twinId: string` | Get all players viewing a specific twin |

**Action tools:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `highlight_element` | `elementId: string`, `elementType: 'Twin' \| 'Relationship' \| 'TelemetryStream' \| 'Annotation' \| 'GraphNode' \| 'GraphEdge' \| 'Viewport3DObject'`, `message?: string`, `durationSecs?: number` (default `10`), `sessionId?: string` | Highlight a UI element to draw user attention |
| `create_insight` | `twinId: string`, `content: string`, `insightType: 'Anomaly' \| 'Warning' \| 'Info' \| 'Recommendation'`, `sessionId?: string` | Create a persistent insight annotation on a twin, authored by the agent (users cannot delete it). Not registered when `callerAnnotation` is set |
| `create_annotation` | `twinId: string`, `content: string`, `annotationType?: 'Comment' \| 'Question' \| 'Issue' \| 'Suggestion'` (default `Comment`) | Opt-in via `createMultiplayerTools(conns, { callerAnnotation: { stdbUri, multiplayerDb, getCallerToken, resolveReadConnections } })`. Leaves a twin-anchored note **as the asking user** (their relayed token over HTTP `/call`, their own presence), in the chat session the request came from, so they can edit, resolve or delete it. Refuses, without writing, when the chat session, the user's project, the twin, their presence or their token cannot be resolved |
| `navigate_to_twin` | `twinId: string`, `message?: string`, `sessionId?: string` | Send a navigation suggestion to guide users to a specific twin |

**Camera command tools:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `look_at_twin` | `twinId: string`, `durationSecs?: number` (default `0.5`), `targetPresenceId?: string` | Rotate camera to face a twin without moving |
| `look_at_location` | `latitude: number`, `longitude: number`, `altitude?: number` (meters, default: terrain), `durationSecs?: number` (default `0.5`), `targetPresenceId?: string` | Rotate camera to face a WGS84 coordinate without moving |
| `fly_and_look_at` | `flyTwinId?: string` or `flyLocation?: { latitude, longitude, altitude? }`, `lookAtTwinId?: string` or `lookAtLocation?: { latitude, longitude, altitude? }` (exactly one per end; `altitude` in metres above sea level, default `0`), `durationSecs?: number` (default `5`), `blendStart?: number` (0.0–1.0, default `0.0`), `targetPresenceId?: string` | Fly to a twin or point while turning to face another twin or point, ending on that pose (camera at the fly end, facing the look end) |
| `orbit_twin` | `twinId: string`, `distance?: number` (cm, `0` = project default), `pitch?: number` (deg, default `30`), `rotateSpeed?: number` (deg/s, default `20`), `durationSecs?: number` (`0`/omit = indefinite), `targetPresenceId?: string` | Cinematic auto-rotating orbit around a twin |
| `follow_twin` | `twinId: string`, `distance?: number` (cm, `0` = use twin radius), `pitch?: number` (deg, default `30`), `targetPresenceId?: string` | Attach camera to a moving twin with user orbit controls |
| `stop_camera` | `targetPresenceId?: string` | Stop any camera action (flight, orbit, follow) and return to free-look |

**Selection command tools:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `select_twins` | `twinIds: string[]`, `targetPresenceId?: string` | Replace the target client's selection with specific twins |
| `clear_selection` | `targetPresenceId?: string` | Clear all selected twins |

All camera and selection tools accept an optional `targetPresenceId` to target a specific player. Omitting it targets the asker (their presence in the command's session, else their newest connected presence); only when the asker has no connected presence does the command go untargeted to the whole session. `createMultiplayerTools(conns, { askerOnlyCommands })` closes both: a supplied `targetPresenceId` is ignored, and an asker with no connected presence gets a refusal and nothing is sent. `true` applies everywhere and drops `targetPresenceId` from the schemas; a function `(sessionId: bigint) => boolean` is asked per call on the resolved session (for example, true only in a project chat room), and the schemas keep the field. `sessionId` is auto-resolved in priority order: explicit tool argument → ambient agent context (the session the current chat came from) → default session.

**Example: Highlighting an anomaly**

```typescript
// The LLM calls highlight_element with:
// { elementId: "pump-001", elementType: "Twin", message: "Unusual vibration detected", durationSecs: 15 }
```

**Example: Guided tour with camera commands**

```typescript
// Fly to a pump while looking at a sensor
// { flyTwinId: "pump-07", lookAtTwinId: "sensor-42", durationSecs: 5, blendStart: 0.3 }

// Cinematic orbit around a building
// { twinId: "building-01", rotateSpeed: 15, durationSecs: 20 }

// Stop the orbit when done narrating
// stop_camera: {}
```

### createSessionTools

Tools for managing multiplayer **sessions** — scoped collaboration layers (tours, reviews, 1:1 onboardings) that isolate chat, highlights, selections, and annotations while keeping presence global. Every project auto-creates a `Default` session that backward-compatible clients share.

```typescript
import { createSessionTools } from '@turbotwin/agent-sdk';

const tools = createSessionTools(connections);
```

**Tools provided (6):**

| Tool | Parameters | Description |
|------|------------|-------------|
| `create_session` | `presenceId: string`, `scope?: string` (e.g. project name; `null` = org-wide), `sessionType: 'Default' \| 'Onboarding' \| 'Collaboration' \| 'Review' \| 'DirectMessage'`, `title?: string`, `participantIdentities?: string[]` (hex), `metadataJson?: string` | Create a new session with participants added atomically (no race conditions). Access is always `Private` from this tool. |
| `enter_session` | `presenceId: string`, `sessionId: string`, `keepDefault?: boolean` (default `false`) | Enter a session's spatial layer. Optionally keep the Default session active alongside. |
| `leave_session` | `presenceId: string`, `sessionId: string` | Step out of a non-default session. The membership and the chat history stay. An agent goes to no session, not to the org lobby. |
| `quit_session` | `presenceId: string`, `sessionId: string` | Stop being a member of a session. Refused for a Default session, a direct message, a managed session that is not closed, and the last owner of a session that is not closed. |
| `get_session_info` | `sessionId: string` | Get session metadata and participant list from the local cache (`discoverable_sessions` + `my_session_participants`). |
| `list_my_sessions` | — | List every session the agent is currently a participant in. |

**Example: Start a private onboarding**

```typescript
// create_session: { presenceId: "12345", sessionType: "Onboarding", title: "Welcome Tour", participantIdentities: ["<user-hex-identity>"] }
// Returns: session created. The agent can then call enter_session and start issuing camera commands scoped to it.
```

### createMemoryTool

One tool, `memory`, shaped like Anthropic's memory tool: small text files under `/memories/`, stored in the `{org}-agents` module and shared by the org's agents. The asker is always the chat sender, and which notes the agent sees depends on who asks and where:

| Directory | About | Readable | Who may change it |
|-----------|-------|----------|-------------------|
| `/memories/user/` | the person asking | only that person, and an agent using their own sign-in in the 1:1 direct message between them | that person |
| `/memories/project/` | the project the asker has open (from presence) | the org's agents; shown in any conversation, while that project is open, with proof the asker may see it | org admins, and the project's admins and writers |
| `/memories/org/` | the whole org | every member of the org and the org's agents | org admins |

```typescript
import { createMemoryTool } from '@turbotwin/agent-sdk';

const tools = [createMemoryTool(this.connections)]; // the live object: a reconnect swaps its fields
```

| Command | Parameters | Returns |
|---------|------------|---------|
| `view` | `path?` | `/memories` lists every directory with its availability and file sizes; a directory lists its files; a file shows numbered lines |
| `create` | `path`, `file_text` | `File created successfully at: {path}` (replaces an existing file) |
| `str_replace` | `path`, `old_str`, `new_str?` | the edited lines; refuses when `old_str` is missing or not unique |
| `delete` | `path` | `Successfully deleted {path}` |

- The model names only the directory. Scope ids come from the agent context: the sender's identity, and their open project (`currentRouteForUser` + `projectIdFromRoute`). No sender, no memory.
- User notes need THE direct message between the asker and this agent: the session's server-set `canonicalKey` must be `dm:<hex>:<hex>` of the two (mp `send_direct_message`). Any member can create a session typed `DirectMessage` with anyone in it, so the type alone opens nothing; in a group session one person's notes would reach the others.
- The module's `my_memory_files` gives a `user:` scope only to that person's own identity, and `write_memory_file` / `delete_memory_file` change it only for them. So user notes go only over the asker's own connection: at turn start, in that DM, `openCallerMemory` asks `BaseAgent.callerMemoryConnections()` for the asker's connections holding the memory module (Turbot: a second `ProjectConnectionPool` acquired with `{ core: '', memory: '{org}-agents' }` and the relayed `turbot:project` token, no table batch), waits at most 5 s for its `my_memory_files` subscription, and keeps it on the turn's context as `callerMemory`. The prompt section, the handoff copy and the tool read user rows only from it, never from the agent's connection. No override (the default), a null, a throw or a timeout: user notes say they open only with the person's own sign-in, which the agent could not use for this message, and the turn goes on.
- The asker's route is their client's own claim, so project notes need proof of access: the org module's rule (`admin_user` OrgAdmin or OrgViewer, a row in the agent's `my_project_users`, or an `isPublic` project). Project write rights come from OrgAdmin and ProjectAdmin/ProjectWriter rows. An org-wide agent has no project rosters, so it overrides `BaseAgent.canReadProject(projectId)`, which `proveProject` asks once at turn start (before the turn prompt) and keeps on the turn's context as `provenProjectId` for that project only; the prompt section, the handoff copy and the tool read it. It also passes `createMemoryTool(connections, { canReadProject, canWriteProject })`: the tool asks them only for what the rows and the turn's proof did not settle. Only `true` allows anything; a false, a throw or a move to another project keeps the notes out. Turbot reads the asker's `module_user` row on their own connection to that project: any row reads, `Writer` writes. Without them, only org admins change project notes.
- Paths are checked against the module's rules before any lookup: relative, at most 200 bytes of `[A-Za-z0-9._/-]`, no empty, `.` or `..` segment. Each scope holds at most 20 files and 8 KiB; a full scope returns `memory full: merge or delete notes (...)`.
- Refusals are plain sentences that say who can change what. The module's `write_memory_file` / `delete_memory_file` / `erase_user_memory` reducers are blocked in `call_reducer`, so the tool is the only path for agents.
- Outside an agent, a person reads the org notes and reads and changes their own user notes through the MCP server's `agent_memory`; the module allows a person nothing else. Both run `@turbotwin/sdk`'s `runMemoryCommand`.
- `handoff_to_claude_code` (`createHandoffTools`) puts the notes the asker can read in that turn into the bundle as `artifacts.memory`, one `{ scope, path, content }` per note, so the resumed Claude Code session keeps them.
- Org and project notes come from the agent's own `my_memory_files` subscription, user notes from the asker's. On a server whose agents module predates it, that one subscription fails and the tool answers `Memory is not available on this server yet.`; nothing else breaks.

### createTemporalTools

Tools for time-travel queries -- looking up historical values of telemetry and properties.

```typescript
import { createTemporalTools } from '@turbotwin/agent-sdk';

const tools = createTemporalTools(connections, { sdkConfig });
```

| Option | Type | Description |
|--------|------|-------------|
| `sdkConfig` | `SdkConfig` | SDK config with the server URI, module names and bearer for temporal queries |
| `resolveSdkConfig` | `(kind: 'core' \| 'telemetry') => Promise<SdkConfig \| string>` | Optional per-call config, used instead of `sdkConfig`. Returning a string refuses the call: the tool returns it to the model as `{ error }` and sends no request. Passing it also registers `query_temporal` (below). |
| `resolveReadConnections` | `CallerConnectionResolver?` | Resolves stream-name fragments and stream types on the asking user's project connections, per call, instead of the static `connections`. |

**Reading history as the asking user.** A chat-facing agent should never read history with its own token. `createCallerTemporalConfigResolver(deps)` returns a `resolveSdkConfig` that, for each call, finds the asking user's current project, mints a short-lived `temporal:read` token for that project's database with the user's relayed token (see [User Token Relay](#user-token-relay)), and returns a config whose only bearer is the minted token. The agent's own token is never used, so the agent can read no history the user could not read. No asking user, no resolvable project, or a refused mint all refuse the call, and telemetry history of a project with no Active Telemetry module answers "This project has no active Telemetry deployment." without a mint.

```typescript
import { createTemporalTools, createCallerTemporalConfigResolver } from '@turbotwin/agent-sdk';

const tools = createTemporalTools(connections, {
  sdkConfig,
  resolveSdkConfig: createCallerTemporalConfigResolver({
    base: sdkConfig,                 // server URI; its token is never used
    org: '<org>',                    // mints on <org>-org, reads <org>-<project>-<kind>
    orgConnections: connections,     // resolves the user's current project
    getCallerToken: () => this.getCallerToken(PROJECT_TOKEN_AUDIENCE),
    // staticModules: { core, telemetry } for an agent fixed to one project
  }),
});
```

Minted tokens are credentials: they stay in memory for the one call and are never logged or shown to the model.

**Tools provided:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `query_telemetry_as_of` | `streamName?: string`, `streamId?: string`, `streamType?: string`, `timeAgo: string` (e.g. `"1 hour ago"`, `"24 hours ago"` or an ISO timestamp) | Query a telemetry stream value at a point in time. Pass either `streamName` or `streamId`. A name fragment is resolved to the one matching stream (several matches are listed back rather than guessed), and the type is looked up when `streamType` is omitted. Covers every primitive telemetry type. |
| `query_property_as_of` | `twinId: string`, `propertyName: string`, `timeAgo: string` | Query a twin property value at a point in time |
| `query_temporal` | `module: 'core' \| 'telemetry'`, `sql: string` | Run one read-only temporal `SELECT` against the asking user's project database. **Registered only when `resolveSdkConfig` is passed**: it always runs on a per-caller token and is never built on the agent's own token. |

**Example: Historical telemetry lookup**

```typescript
// The LLM calls query_telemetry_as_of with:
// { streamName: "temperature", timeAgo: "6 hours ago" }
```

Temporal grammar the server accepts (`query_temporal`): `AS OF <time>`; a range needs a suffix, so a plain `BETWEEN a AND b` is rejected: use `BETWEEN a AND b SAMPLE n` or `BETWEEN a AND b EVERY <interval>`; every change in a range is `ALL BETWEEN a AND b [LIMIT n]`; `FOR event_time` switches to event time; relative times are `N UNIT AGO` with digits (`AS OF NOW` is rejected). A `temporal:read` token carries no row-limit override, so filter history queries (for example by stream) instead of scanning a whole table.

> Note: Temporal is always on. Every database answers `AS OF` from the moment it is published; there is no publish flag.

### createReducerRegistryTools

Meta-tools for dynamically discovering and calling any Spacetime reducer. Instead of loading 200+ individual tools into the LLM context, these four tools let the agent search, inspect, and call reducers on demand.

```typescript
import { createReducerRegistryTools } from '@turbotwin/agent-sdk';

const tools = createReducerRegistryTools(connections);
```

**Tools provided:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `search_reducers` | `query: string`, `module?: 'core' \| 'telemetry' \| 'memory' \| 'multiplayer'`, `limit?: number` (default `10`) | Search reducers by keyword (e.g. `"create twin"`, `"telemetry stream"`) |
| `get_reducer_info` | `name: string` | Get detailed parameter information for a specific reducer |
| `call_reducer` | `reducerName: string`, `params: object \| string` (object or JSON string) | Execute any reducer by name with parameters |
| `list_module_reducers` | `module: 'core' \| 'telemetry' \| 'memory' \| 'multiplayer'` | List all reducers in a module grouped by category |

Pass `resolveCallerConnections` to run writes as the caller (see [Tool Factories](#tool-factories)). `callerScopedModules` picks the modules routed to the caller (default `core` + `telemetry`); `callerScopedModules: ['all']` routes **every** call to the caller, including modules the registry cannot name, and only `agentPrivilegedReducers` stay on the agent. A `module:Reducer` qualifier is routed and confirm-gated by its bare reducer name, so it cannot bypass either.

You can pass a shared `ReducerRegistry` instance as the optional second argument (e.g. to share a planner-warmed catalog across multiple agents) — otherwise a fresh one is constructed internally.

**Example: Dynamic reducer discovery and call**

```typescript
// Step 1: LLM calls search_reducers({ query: "create twin" })
// Returns: [{ name: "AddTwin", module: "core", summary: "...", params: [...] }]

// Step 2: LLM calls get_reducer_info({ name: "AddTwin" })
// Returns: { name: "AddTwin", parameters: [{ name: "twinId", type: "string" }, ...] }

// Step 3: LLM calls call_reducer({ reducerName: "AddTwin", params: { twinId: "new-pump", dtmi: "dtmi:com:example:Pump;1" } })
```

### createTableRegistryTools

Meta-tools for dynamically querying any table in the local Spacetime cache. Complements the reducer registry by providing read access across all modules.

```typescript
import { createTableRegistryTools } from '@turbotwin/agent-sdk';

const tools = createTableRegistryTools(connections);
// Or read the asking user's project instead of the agent's own caches:
const callerTools = createTableRegistryTools(connections, { resolveReadConnections });
```

With `resolveReadConnections`, every call queries the asking user's project core + telemetry only, never the agent's own org, multiplayer or memory caches. A string or `null` refuses the call (a string is quoted as the reason).

**Tools provided:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `list_tables` | `module?: 'core' \| 'telemetry' \| 'memory' \| 'multiplayer'` | List all available tables (optionally filtered by module) |
| `get_table_info` | `tableName: string` (camelCase, e.g. `"digitalTwin"`) | Get schema, fields, indexes, and row count for a table |
| `query_table` | `tableName: string`, `filterField?: string`, `filterValue?: string`, `limit?: number` (default `50`) | Query rows from any table with optional field filtering |
| `search_tables` | `query: string`, `modules?: ('core' \| 'telemetry' \| 'memory' \| 'multiplayer')[]`, `limit?: number` (default `10`) | Full-text search across all tables (results ranked by table priority, samples projected to key fields) |
| `get_table_stats` | `module?: 'core' \| 'telemetry' \| 'memory' \| 'multiplayer'` | Get row counts for all tables |

**Example: Exploring tables**

```typescript
// LLM calls list_tables({ module: "core" })
// Returns: { tables: ["digitalTwin", "dtdlInterface", "twinProperty", ...], count: 15 }

// LLM calls query_table({ tableName: "digitalTwin", filterField: "dtmi", filterValue: "dtmi:com:example:Pump;1", limit: 10 })
```

### createConnectionTools

Tools for the agent to introspect its own connection health, presence status, and project configuration.

```typescript
import { createConnectionTools } from '@turbotwin/agent-sdk';

const tools = createConnectionTools(connections, {
  projectId: 'my-project',
  connectionManager: myConnectionManager,
  agentName: 'My Agent',
  moduleConfig: {
    stdbUri: 'wss://<your-instance>',
    stdbCoreModule: 'myorg-myproject-core',
    stdbTelemetryModule: 'myorg-myproject-telemetry',
    stdbMemoryModule: 'myorg-agents',
    stdbMultiplayerModule: 'myorg-mp',
  },
});
```

| Option | Type | Description |
|--------|------|-------------|
| `connectionManager` | `ConnectionManager` | SDK ConnectionManager instance for status and reconnect |
| `agentName` | `string?` | Agent display name for tool descriptions |
| `moduleConfig` | `object?` | Module names/URIs for the `get_project_config` tool |
| `resolveReadConnections` | `CallerConnectionResolver?` | Check the asking user's project connections (per call) instead of the agent's own, so an org-scoped agent does not report "0 loaded tables" for a module it never connected |

**Tools provided:**

| Tool | Parameters | Description |
|------|------------|-------------|
| `get_connection_status` | — | Check connection state for all Spacetime modules (connected, reconnect attempts, backoff, sample row count per module) |
| `get_my_presence` | — | Verify the agent is visible in the online players list (uses `presence_state`, not `my_presence` view) |
| `verify_data_flow` | — | Check that key tables (`digital_twin`, `presence_state`, `my_handoff_bundles`, …) have rows in the local cache |
| `get_project_config` | — | Get the current project and module configuration (requires `moduleConfig` option) |
| `trigger_reconnect` | `moduleName?: string` (one of `core`, `telemetry`, `memory`, `multiplayer`; omit to reconnect all) | Manually trigger reconnection attempt(s) |
| `list_online_players` | — | List all online players and agents, grouped by `Player` / `Agent` actor type |

### createChatHistoryTools

Tools for searching and retrieving chat messages from the local cache (`my_chat_messages` view). Useful when the agent needs to recall earlier parts of a conversation without scanning server-side history.

```typescript
import { createChatHistoryTools } from '@turbotwin/agent-sdk';

const tools = createChatHistoryTools(connections);
```

Returns an empty array if the multiplayer connection is unavailable.

**Tools provided (2):**

| Tool | Parameters | Description |
|------|------------|-------------|
| `search_chat_history` | `query: string`, `sessionId?: string` (filter to one session), `limit?: number` (default `20`) | Case-insensitive keyword search over past chat messages. Returns the last N matches formatted as `[HH:MM:SS] Sender: content`. |
| `get_recent_messages` | `sessionId?: string`, `count?: number` (default `20`) | Return the most recent N messages, useful for catching up on conversation context. |

These tools read only from the local cache. Older messages come from the multiplayer module's `chat_history` procedure, which returns the history of the sessions the caller participates in.

### createTurbotUiTools

Tools that let the agent drive the **webclient UI** on the user's screen, and answer questions about the user's current project by name and by place. `spotlight_ui` and `navigate_route` are emitted as `agent_highlight_element` directives with `ui:<id>` / `route:<path>` element ids that the webclient interprets, scoped to the ambient chat session. Pass `resolveCallerConnections` and the read tools follow the **caller's** current project, so they also work on an org-scoped agent with no project connection of its own.

```typescript
import { createTurbotUiTools } from '@turbotwin/agent-sdk';

const tools = createTurbotUiTools(connections, {
  resolveCallerConnections,
  resolveSdkConfig,   // optional: enables asOf on find_twins_in (per-caller token)
});
```

With `resolveCallerConnections` the read tools use the caller's project and nothing else: a string or `null` resolution refuses (quoting the string) instead of falling back to the static `connections`.

**Tools provided (6):**

| Tool | Parameters | Description |
|------|------------|-------------|
| `spotlight_ui` | `targetId: string` (e.g. `nav-connector`, `viewer-layers`), `message?: string` | Dim the page and ring a webclient element (a sidebar item, or the 3D viewer's Layers button) to show the user where something is. Target ids mirror the web client's spotlight targets; an unknown id is refused. The web client does not confirm a spotlight, so the result never says the user saw it. |
| `navigate_route` | `path: string` (e.g. `/project/<id>/graph`), `message?: string` | Navigate the user's webclient to a react-router path (project pages live under `/project/<projectId>/<page>`). |
| `list_org_projects` | none | List the org's projects with their numeric ids, to turn a project name into a `/project/<id>/...` route. |
| `search_twins` | `query: string`, `limit?: number` (default `20`) | Find twins in the caller's project by display name, twin id or model DTMI fragment. |
| `find_twins_in` | exactly one of `box`, `radius`, `frustum`; `limit?: number` (default `50`), `includeDynamic?: boolean` (default `true`); `asOf?: string` only with `resolveSdkConfig` | Twins inside a geographic area, nearest first. See [Spatial queries](#spatial-queries). |
| `whats_in_my_view` | `farM?: number` (default `2000`), `limit?: number` (default `50`) | Twins inside the asker's current 3D camera view, closest to the centre of the screen first. |

#### Spatial queries

`find_twins_in` and `whats_in_my_view` share one handler, exported from `@turbotwin/sdk` as `findTwinsIn` and `whatsInMyView` and also registered on the MCP server.

- **Shapes.** `find_twins_in` takes exactly one: `box: {south, west, north, east}`, `radius: {center: {lat, lon} or {twinId}, meters}`, or `frustum: {presenceId?, farM?}`, a camera's current view. `whats_in_my_view` is the frustum bound to the asker's own camera, as a named tool because a planner picks a name far more reliably than a nested shape.
- **Units.** Coordinates are WGS84 decimal degrees and distances are metres. Headings are compass bearings (0 = north, clockwise) and pitch is negative looking down.
- **Sources.** Static twins come from the core `twin_position` table. Moving (`Dynamic`) twins come from their latest `twin_transform` pose in telemetry; one with no live pose yet is listed at its seed position with `source: "seed"`. Twins that were never placed are never returned.
- **Origin points.** A twin matches by its origin point, not its mesh extents, so a long asset whose origin is outside the area is not returned.
- **The camera.** The view comes from the multiplayer `my_session_camera_poses` view, matched to the chat sender's identity through `presence_state`. The webclient's 3D viewer publishes its pose each time the user sends a chat message while the viewer is open; the Unreal client publishes it each time the camera comes to rest. With no pose the tool replies with a sentence the model can relay to the user.
- **Several clients.** When the asker has more than one connected presence with a pose, the one with the newest `avatar_state.last_update` wins. The Unreal client refreshes that timestamp continuously while it streams its avatar, so an open Unreal session is always the camera used.
- **Results.** Each twin carries `twinId`, `displayName`, `dtmi`, position, `distanceM` and `bearingDeg`; frustum results add `offAxisDeg` (0 = dead centre) and are sorted by it. A twin whose elevation is exactly `0` is treated as having none and is tested against the horizontal field of view only; the reply's note says how many.
- **History.** With `resolveSdkConfig`, `find_twins_in` accepts `asOf` for static twins and reads their past positions on a per-caller token, minted only for calls that set `asOf`. Without it this surface offers no `asOf` (schema and description both drop it). The MCP server's `find_twins_in` accepts `asOf` too.

---

## Chat Integration

Agents participate in real-time chat through the multiplayer module. The typical pattern is:

### 1. Join the multiplayer session

```typescript
import { joinMultiplayer } from '@turbotwin/agent-sdk';

const presenceId = await joinMultiplayer(connections, {
  displayName: 'My Agent',
  avatarColor: '#6366F1',
  agentType: 'assistant',
  // Agents don't join the Default session (team chat).
  // They only participate in sessions they're explicitly invited to.
});
```

### 2. Subscribe to incoming chat messages

`BaseAgent` provides built-in chat infrastructure. In your `start()` method:

```typescript
// SDK handles filtering (self, agents) and logs every message
this.unsubscribeChat = this.subscribeToChatMessages();
```

Override `onChatMessage()` to handle incoming messages:

```typescript
protected async onChatMessage(sessionId: bigint, content: string): Promise<void> {
  const presenceId = getAgentPresenceId();
  if (!presenceId) return;

  // Option A: Streaming reply (placeholder → edit → final)
  await this.streamChatReply(presenceId, sessionId, content);

  // Option B: Simple non-streaming reply
  // const reply = await myQuery(content);
  // await this.sendChat(presenceId, sessionId, reply);
}
```

Clean up in `stop()`:

```typescript
this.unsubscribeChat?.();
this.unsubscribeChat = null;
```

### 3. Fetch chat history via temporal SQL

For messages older than what is in the local cache, use temporal queries on the multiplayer module:

```sql
SELECT * FROM chat_message
  BETWEEN '2026-01-01T00:00:00Z' AND '2026-02-25T00:00:00Z'
  WHERE conversation_id = 42
  SAMPLE 100
```

### 4. Leave on shutdown

```typescript
import { leaveMultiplayer } from '@turbotwin/agent-sdk';

leaveMultiplayer(connections);
```

---

## User Token Relay

Agents run under a shared service identity, but some downstream services
(e.g. a data warehouse reached through a customer MCP server) must execute with the **calling
user's** real permissions. The user token relay requests a fresh,
audience-scoped auth token from the user's connected clients over the
existing multiplayer connection — no new HTTP service, no app-level code on
the client side (the webclient connection layer auto-responds).


### How it works

1. A tool needs the caller's token → `getCallerToken("databricks")`.
2. Cache miss → the SDK calls the `request_user_token` reducer (agent-gated
   server-side; the target user must be a session participant with a
   connected presence).
3. The user's client SDK (webclient `userTokenResponder.ts`) auto-answers
   with a fresh WorkOS JWT via `grant_user_token` — the granting
   `user_identity` is always the reducer caller server-side, so grants are
   unforgeable.
4. The grant lands in the private `user_token_grant` table and reaches only
   the addressed agent through the `my_user_token_grants` view (server-side
   `agent_identity == sender` filter — no other connection can read it). The
   SDK caches it in-memory keyed `(userIdentity, audience)` with TTL
   eviction. Multiple answering clients are fine — the freshest
   `expires_at_ms` wins; a re-grant replaces the row.

The chat pipeline carries the message sender's identity ambiently
(`AgentCallContext.senderIdentity`, set by `subscribeToChatMessages` and
preserved through `streamChatReply`), so tools resolve the caller without
any explicit plumbing.

### Consuming a token from a tool

Inside a `BaseAgent` subclass, `this.getCallerToken(audience)` is usually all
you need. For MCP tools, inject the token so it is **never visible to the
LLM** as a fillable parameter:

```typescript
import { createMcpTools, withInjectedArgs, getCallerToken } from '@turbotwin/agent-sdk';

const { tools } = await createMcpTools(spec);
const wrapped = tools.map((t) =>
  t.name.endsWith('execute_sql')
    ? withInjectedArgs(t, () => ({ stdb_workos_token: getCallerToken('databricks') }))
    : t,
);
```

`withInjectedArgs(tool, inject, opts?)` strips the injected keys from the
LLM-visible tool schema (Zod or JSON schema) and merges them in at invoke
time; injected values may be promises and are awaited. Keys are discovered
by probing `inject()` once at wrap time — pass `opts.keys` to skip the probe.

### Lower-level API

```typescript
import { getUserTokenManager } from '@turbotwin/agent-sdk';

const mgr = getUserTokenManager(connections);            // per-process, lazy
mgr.getUserToken(userIdentity, 'databricks');            // sync cache read or null
await mgr.requestUserToken(userIdentity, sessionId, 'databricks', 10_000); // round trip
await mgr.getOrRequestUserToken(userIdentity, sessionId, 'databricks');    // cache-get-or-request
```

### Rules

- **Never log or echo token values** — not in tool results, not in debug output.
- Tokens are short-lived (webclient JWTs live minutes). Consumers that exchange
  them for downstream tokens (e.g. Databricks ~15 min) must cache the
  exchanged token **per `(user, tenant)`** — never globally.
- `request_user_token` is rejected for non-agent callers, offline targets,
  and non-participants; `grant_user_token` rejects empty/oversized (>8 KiB)
  tokens, past expiries, and non-agent addressees.

---

## Memory

Two kinds of state, neither of them a second copy of the chat:

- **Conversation state** is the LangGraph thread (see [Thread state](#conversation-history-management)). It is rebuilt from the chat when it is missing, so it needs no durable store.
- **Memory** is the notes the agent keeps with the [`memory` tool](#creatememorytool), in three scopes: user, project and org. `getSystemPromptWithMemory()` adds them to every turn as a `## Memory` section, one block per scope the asker may read, each fenced as `<memory scope="...">…</memory>` reference data (a closing tag inside a note is neutralised). A scope the asker cannot read here says so: `(no project open)`, `(only shown in a direct message)`, or user notes `(not open in this message: ...)` when the asker's own connection did not open. When every readable scope is empty it says `Memory is empty.` and still names the scopes it cannot read here.

The section appears only when the agent has a `memory` connection. It is built from the local cache, so the prompt stays synchronous.

For older chat beyond the local cache, query the multiplayer module with temporal SQL (`BETWEEN t1 AND t2 WHERE sender_identity = XX`, or the `search_chat_history` tool).

---

## Working Memory

`WorkingMemory` is a session-scoped, in-memory key-value store with optional TTL.

```typescript
import { WorkingMemory } from '@turbotwin/agent-sdk';

const wm = new WorkingMemory();

// Store a value
wm.set('key', { any: 'value' });

// Store with a TTL
wm.set('ephemeral', 'data', { ttlMs: 60_000 }); // auto-expires after 60 seconds

// Retrieve (returns undefined if expired or missing)
const val = wm.get<string>('ephemeral');

// Clear all
wm.clear();
```

An expired item is dropped when it is next read.

> **Tool selection caching**: When dynamic tool selection is active (15+ tools), `BaseAgent` caches the planner's tool selection results in `WorkingMemory` with a 10-minute TTL. This avoids redundant planner calls when the same query shape is repeated within a session.

---

## Logger

A structured JSON logger that handles BigInt serialization.

```typescript
import { Logger } from '@turbotwin/agent-sdk';

const log = new Logger('info');  // 'debug' | 'info' | 'warn' | 'error'

log.info('Agent started', { name: 'my-agent', tools: 12 });
// {"timestamp":"2026-02-25T10:30:00.000Z","level":"info","message":"Agent started","data":{"name":"my-agent","tools":12}}

log.debug('Skipped (below info level)');  // not printed
log.setLevel('debug');
log.debug('Now visible');  // printed
```

---

## Service Token Registration

Agents authenticate to Spacetime using a service token. This token is provisioned by an org administrator through the Admin UI.

### Registration flow

1. **Admin registers a service** in **Admin > Services**, specifying the service name, type, and target modules.
2. **Platform provisions a token** with Writer access to the relevant project databases.
3. **Service secrets** (like `OPENAI_API_KEY`) are stored on the `RegisteredService` and auto-injected into the container environment at deploy time. There is no need to pass them through CI workflows or manage them separately.
4. **On deploy**, the platform injects `SERVICE_CONFIG_JSON` containing the token, connection URI, identity, and target module mappings.

### Token properties

| Property | Value |
|----------|-------|
| Access level | Writer on its project's modules (its target modules at once, the rest within the hour), and on the org's multiplayer and agent-memory modules when its target modules include **Multiplayer** and **AgentMemory** |
| Scope | Its own project's modules (an org-scoped agent with no project: Reader on every project's core) |
| Lifetime | 90 days; the platform renews the token of a container it runs about 7 days before expiry |
| Rotation | Revocable and rotatable in **Admin > Services** |
| Identity | Server-minted. It changes on **Rotate Token** (and, rarely, on a renewal the platform could not complete for the same identity), so key your own state on the service name, not the identity |

---

## Deployment Options

### Admin UI (recommended -- managed hosting)

Deployment is managed through the org module Admin UI. The platform handles config injection, secret management, and health monitoring.

1. **Register your image** in **Admin > Images** with the container registry URL (e.g., `registry.example.com/agents/myorg/my-agent:v1`).
2. **Register a service** in **Admin > Services** to provision a service token and identity. Service secrets (like `OPENAI_API_KEY`) are stored on the `RegisteredService` and auto-injected into the container at deploy time -- no need to manage them separately.
3. **Deploy** by selecting your image and service -- the platform creates a container with `SERVICE_CONFIG_JSON` injected automatically.
4. **Health probes** are configured on the health port (default 3000 for agents, 8080 for connectors).

The deployed container connects to Spacetime, joins multiplayer, and begins heartbeat reporting without any manual configuration.

### Docker Container (local / self-hosted)

```dockerfile
FROM node:22-slim

WORKDIR /app
COPY package*.json ./
RUN npm ci --production
COPY dist/ dist/
COPY entrypoint.sh ./

EXPOSE 3000
CMD ["./entrypoint.sh"]
```

Pass `SERVICE_CONFIG_JSON` as an environment variable (the entrypoint writes it to `turbotwin-agent.json`):

```bash
docker run -p 3000:3000 \
  -e SERVICE_CONFIG_JSON='{"version":2,"org":"my-org","service":{"name":"my-agent","token":"..."},"connection":{"uri":"wss://<your-instance>","projects":["my-project"]},"agent":{"displayName":"My Agent","agentType":"agent"}}' \
  -e OPENAI_API_KEY="$OPENAI_API_KEY" \
  my-agent:latest
```

### Local Development

```bash
npm install && npm run build
node dist/index.js
```

---

## Configuration Reference

All configuration is done through `turbotwin-agent.json` (or `SERVICE_CONFIG_JSON` env var). The following env vars are read as fallbacks for fields not specified in the config file:

| Variable | Default | Description |
|----------|---------|-------------|
| `OPENAI_API_KEY` | -- | OpenAI API key (fallback for `openai.apiKey`) |
| `OPENAI_MODEL` | -- | OpenAI model name (fallback for `openai.model`) |
| `AGENT_HEALTH_PORT` | `3000` | Health server port (fallback for `health.port`) |
| `AGENT_LOG_LEVEL` | `info` | Log level (fallback for `logLevel`) |
| `SERVICE_CONFIG_JSON` | -- | Platform-injected config (used when config file doesn't exist) |

---

## Contributing

The package is built from the TurboTwin repository. To report a problem or ask
for a feature, contact TurboTwin.

---

## API Reference

### Exports

```typescript
// Core
export { BaseAgent, type AgentStatus, type BaseAgentConfig, type LLMConfig } from './base-agent';
export { Logger, type LogLevel } from './logger';
export { WorkingMemory } from './working-memory';

// AgentRunner
export { AgentRunner, type AgentRunnerConfig, type AgentFactory, type AgentRunnerOptions } from './agent-runner';
export { HealthServer, type HealthStatus } from './health-server';
export { loadConfigFile, loadConfigFileOrEnv, configToRunnerConfig, type TurboTwinAgentConfig } from './config-file';

// Log Capture
export { initLogCapture, stopLogCapture, getLogSnapshot, getLogLines, type LogLine } from './log-capture';

// Multiplayer
export { joinMultiplayer, leaveMultiplayer, getAgentPresenceId, getOnlinePlayers, type JoinMultiplayerOptions } from './multiplayer';

// User token relay
export { UserTokenManager, getUserTokenManager, getCallerToken, type IdentityLike } from './user-tokens';

// Tool factories
export {
  createTwinTools,
  createMultiplayerTools,
  createSessionTools,
  createMemoryTool,
  createTemporalTools,
  createReducerRegistryTools,
  createTableRegistryTools,
  createConnectionTools,
  createChatHistoryTools,
  createTurbotUiTools,
  withInjectedArgs,
} from './tools';

// Re-exported from @turbotwin/sdk
export { ConnectionManager, type SpacetimeConnections, type SdkConfig } from '@turbotwin/sdk';
```

### JoinMultiplayerOptions

```typescript
interface JoinMultiplayerOptions {
  displayName: string;         // Name shown to other players
  avatarColor: string;         // Hex color (e.g., "#6366F1")
  agentType: string;           // Agent type identifier
  projectId?: string;          // Optional metadata (not passed to reducer)
  clientVersion?: string;      // Client version (default: "1.0.0")
  timeoutMs?: number;          // Presence confirmation timeout (default: 5000)
  autoJoinGeneralChat?: boolean; // Verify Default session exists (default: false for agents)
}
```

### Peer Dependencies

| Package | Version | Purpose |
|---------|---------|---------|
| `@turbotwin/sdk` | same version as this package | Spacetime connections, temporal queries, registries |
| `@langchain/core` | `^1.2.4` | Tool interface, base classes |
| `@langchain/langgraph` | `^1.4.8` | React agent, checkpointer |
| `openai` | `^7.2.0` | Responses API client (requires Node 22+) |
| `zod` | `^3.23.0` | Tool parameter schemas |

Floors are hard, not advisory: **LangChain 1.x and `openai` 7.x**, and `engines.node >= 22`
(openai v7's real floor). `@langchain/openai` is **no longer a dependency** — drop it from
consumers too. Keep `@langchain/core` on the *same* version as this package: two copies in
one tree make `instanceof` checks silently miss, which surfaces as tools that never bind
rather than as an error.
