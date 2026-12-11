# Agent SDK

The TurboTwin Agent SDK (`@turbotwin/agent-sdk`) provides everything needed to build AI agents that interact with TurboTwin digital twins. It includes a base agent class, pre-built LangGraph tool factories, working memory, multiplayer integration, and structured logging.

The Agent SDK builds on [LangGraph](https://langchain-ai.github.io/langgraphjs/). If you are familiar with LangGraph, you already know the core patterns -- the Agent SDK provides pre-built SpacetimeDB tools for interacting with TurboTwin digital twins.

!!! info "Not building an AI agent? You don't need this package."
    The Agent SDK pulls in the LangChain/OpenAI stack. If you are building a
    **non-agent container** the platform deploys — a simulator, a connector, a
    worker — you want the same runtime *without* the AI dependencies: config from
    `SERVICE_CONFIG_JSON`, heartbeat, log shipping, and a health server all live in
    `@turbotwin/sdk/service`, which has no heavy dependencies at all. `AgentRunner`
    is built on exactly that runtime. See
    [Service Containers](../guides/service-containers.md).

> **Note:** The Agent SDK uses **OpenAI** as the LLM provider, via the **Responses API**
> (`ResponsesChatModel`, built into the SDK). You will need an OpenAI API key. For
> deployed services, store the API key as a service secret via the
> `update_service_secrets` reducer (**Organization → Services**, the service's **Secrets** tab) rather than as a CI or GitHub secret. This
> is the current default provider and may be expanded in the future.
>
> **Changed 2026-07:** the SDK no longer uses `ChatOpenAI`, and **`@langchain/openai` is
> no longer a dependency** — remove it from your `package.json` if you are upgrading.
> The SDK now requires `@langchain/core` **^1.2.4** and `@langchain/langgraph` **^1.4.8**
> (previously the 0.3/0.2 line), and **Node 22+**. Pin these in lockstep with the SDK:
> two copies of `@langchain/core` in one process break `instanceof` and tool typing in
> ways that surface as unrelated-looking logic bugs, not version errors.

## What the Agent SDK Provides

- **AgentRunner** -- handles all connection, multiplayer, health server, and shutdown boilerplate
- **Config file** -- JSON config format (`turbotwin-agent.json`) for easy deployment
- **BaseAgent** -- abstract class for building custom agents with LangGraph
- **10 tool factories** for interacting with TurboTwin modules
- **HealthServer** -- HTTP health check server (`/health` and `/` endpoints)
- **WorkingMemory** -- session-scoped in-memory store with TTL support
- **Multiplayer integration** -- join sessions, appear in online players, auto-join chat
- **Logger** -- JSON structured logger with BigInt support
- **Re-exports** from `@turbotwin/sdk`: `ConnectionManager`, `SpacetimeConnections`, `SdkConfig`

## Prerequisites

- **Node.js `^22.18 || ^24.11 || >=26`** (the SDK builds with Vite+; a built agent runs on any Node.js 22)
- An **OpenAI API key** (or compatible LLM provider)
- A running **TurboTwin instance** (e.g., `your-instance.turbotwin.cloud`)
- An **authentication token** for SpacetimeDB

## Installation

Install the Agent SDK as the package `@turbotwin/agent-sdk`. [Install the SDK Packages](packages.md) gives the steps and the version to use. The Agent SDK depends on `@turbotwin/sdk` at the same version, and on the LangChain packages (`@langchain/core`, `@langchain/langgraph`) from the public npm registry.

To work from a clone of the SDK repository instead, see [Getting Started, From source](getting-started.md#from-source): the Agent SDK is the folder `typescript/agent-sdk` of the clone.

## Quick Start

Build and run a minimal agent in 4 steps.

### Step 1: Project Setup

```bash
mkdir my-agent && cd my-agent
npm init -y
```

Add `@turbotwin/agent-sdk` and `@turbotwin/sdk`, both at one version, as [Install the SDK Packages](packages.md) says.

Then add the module type and the LangChain packages to `package.json`, next to the two TurboTwin packages:

```json
{
  "type": "module",
  "dependencies": {
    "@langchain/core": "^1.2.4",
    "@langchain/langgraph": "^1.4.8"
  }
}
```

Match these to the versions the SDK itself declares. If your project pins the older
0.3/0.2 line, your package manager installs a **second** copy of `@langchain/core`
alongside the SDK's, and `tsc` fails with *"Two different types with this name exist,
but they are unrelated."*

Then install:

```bash
npm install
```

### Step 2: Create a Config File

Create `turbotwin-agent.json`:

```json
{
  "version": 2,
  "org": "my-org",
  "service": {
    "name": "my-agent",
    "token": "your-stdb-token"
  },
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["my-project"]
  },
  "agent": {
    "displayName": "My Agent",
    "avatarColor": "#6366F1",
    "agentType": "assistant"
  },
  "openai": {
    "apiKey": "sk-..."
  }
}
```

Module names are auto-derived from `org` + `projects[0]`. When deploying from **Organization → Services**, the platform injects `SERVICE_CONFIG_JSON` with this same format automatically.

### Step 3: Create the Agent

Create `src/my-agent.ts`:

```typescript
import { BaseAgent, createTableRegistryTools } from '@turbotwin/agent-sdk';
import type { SpacetimeConnections, AgentRunnerConfig } from '@turbotwin/agent-sdk';
import type { StructuredToolInterface } from '@langchain/core/tools';

export class MyAgent extends BaseAgent {
  constructor(connections: SpacetimeConnections, config: AgentRunnerConfig) {
    super({
      name: 'my-agent',
      description: 'A minimal agent',
      enabled: true,
      llm: { apiKey: config.openaiApiKey },
    }, connections);
  }

  protected getSystemPrompt() {
    return 'You help users query digital twins.';
  }

  protected getTools(): StructuredToolInterface[] {
    return createTableRegistryTools(this.connections);
  }

  async start() { this.initialize(); this.running = true; }
  async stop() { this.running = false; }
}
```

Create `src/index.ts`:

```typescript
import '@turbotwin/sdk';
import { AgentRunner } from '@turbotwin/agent-sdk';
import { MyAgent } from './my-agent.js';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
runner.register((connections, config) => new MyAgent(connections, config));
await runner.start();
```

`AgentRunner` handles: connecting to SpacetimeDB, joining multiplayer, starting the health server on port 3000, registering signal handlers, and graceful shutdown. You only write the agent logic.

### Step 4: Run

```bash
npx tsx src/index.ts
```

The health server starts at `http://localhost:3000/health`. Your agent appears in the online players list.

---

## AgentRunner

`AgentRunner` handles all the boilerplate that every agent deployment needs: connecting to SpacetimeDB, joining multiplayer, starting a health server, and graceful shutdown.

### Loading Config

There are two ways to create an `AgentRunner`:

**From a config file** (recommended for new projects):

```typescript
import { AgentRunner } from '@turbotwin/agent-sdk';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
```

`fromConfigFile()` falls back to the `SERVICE_CONFIG_JSON` env var when the file doesn't exist (used by platform container deployments). Legacy config formats (V1, flat SERVICE_CONFIG_JSON) are auto-normalized to V2.

Optional overrides:

```typescript
const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json', {
  configOverrides: { healthPort: 4000 },
});
```

### Registering Agents

Register one or more agent factories. Each factory receives the live `SpacetimeConnections` and the `AgentRunnerConfig`:

```typescript
runner.register((connections, config) => new MyAgent(connections, config));
runner.register((connections, config) => new AnotherAgent(connections));

await runner.start();
```

### Lifecycle

`start()` executes in order:

1. Start the health server
2. Connect to all SpacetimeDB modules (core, telemetry, memory, multiplayer, plus any [external modules](#connecting-to-a-customer-module))
3. Instantiate all registered agent factories and call `startEarly()` on each (work that needs no presence; default: nothing)
4. On a redeploy, wait up to 150 s for the old instance of the agent to disconnect
5. Join the multiplayer session (agent appears in online players)
6. Call `start()` on each agent
7. Register SIGINT/SIGTERM handlers

`stop()` first drains each agent: no new chat turn starts, and the turns in flight get up to 120 s to finish (`drain()`). Then it stops the agents, disconnects and stops the health server. The whole shutdown takes at most 135 s, so give the container a longer grace period after SIGTERM. `stop()` does not leave the multiplayer session: the next instance shares the presence, and closing the socket is enough.

### Reconnect Behavior

When `AgentRunner` owns the `ConnectionManager` (the default), it automatically restarts all registered agents whenever **any** SpacetimeDB module reconnects (core, telemetry, memory, multiplayer, or any registered [external module](#connecting-to-a-customer-module)). This is necessary because agent event handlers (e.g., `onInsert` callbacks for chat messages or twin updates) bind to a specific database connection instance. When that connection is replaced during a reconnect, the old handlers become orphaned. Restarting the agent re-binds all handlers to the fresh connection.

The restart sequence for each agent is:

1. `stop()` the agent (clean up old handlers)
2. `start()` the agent (re-bind handlers to the new connection)

If the reconnected module is `multiplayer`, the runner also rejoins the multiplayer session before restarting agents.

When you provide an [external ConnectionManager](#external-connectionmanager), the runner skips this automatic restart behavior -- you are responsible for handling reconnects yourself.

### Config File Schema

The `turbotwin-agent.json` file uses V2 schema (validated with zod). Module names are auto-derived from `org` + `projects[0]`:

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `version` | `2` | Yes | Schema version |
| `org` | `string` | Yes | Organization identifier (e.g., `"my-org"`) |
| `service.name` | `string` | Yes | Service name |
| `service.token` | `string` | Yes | SpacetimeDB auth token |
| `service.id` | `number` | No | RegisteredService ID (enables health/log reporting) |
| `connection.uri` | `string` | Yes | WebSocket URI (e.g., `wss://your-instance.turbotwin.cloud`) |
| `connection.projects` | `string[]` | Yes | Project names (first one is used) |
| `connection.modules` | `object` | No | Override auto-derived module names (e.g., `{"core": "custom-db"}`) |
| `connection.moduleTables` | `object` | No | Override the subscription table list per module (e.g., `{"core": ["digital_twin", "twin_property"]}`). Omit a module to subscribe to every generated table — the default. `[]` means subscribe to nothing. See [Narrowing a subscription](#narrowing-a-subscription) |
| `agent.displayName` | `string` | Yes | Display name in multiplayer |
| `agent.avatarColor` | `string` | No | Hex color (default: `#6366F1`) |
| `agent.agentType` | `string` | No | Agent type identifier |
| `openai.apiKey` | `string` | No | OpenAI API key (falls back to `OPENAI_API_KEY` env var) |
| `openai.model` | `string` | No | Model name (falls back to `OPENAI_MODEL` env var) |
| `health.port` | `number` | No | Health server port (default: `3000`) |
| `logLevel` | `string` | No | Log level: `debug`, `info`, `warn`, `error` |

### Narrowing a subscription

By default the runner subscribes to every table its bindings generate, per module.
`connection.moduleTables` overrides that per module:

```json
{
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["my-project"],
    "moduleTables": {
      "core": ["digital_twin", "twin_property"],
      "org": []
    }
  }
}
```

Two reasons to reach for it:

**Recovering from a module that is behind its bindings.** A subscribe batch is applied
atomically, so a single table the live database does not have fails the **whole**
subscription — the client sees *no* tables from that module, not one missing table, and
the retry loops on the same list. Listing only the tables you actually read gets an agent
running again without a rebuild while the module is republished. (Fixing the module is
still the real fix; this is the stopgap.)

**Not paying for data you never read.** A narrow agent that only reacts to a couple of
tables has no reason to pull whole twin/property snapshots on connect.

`[]` means subscribe to nothing, which is what a reducer-only consumer wants: a service
container that talks to `{org}-org` purely to call `service_heartbeat` /
`report_service_logs` gains nothing from a subscription and is only exposed by one to a
decode error if its pinned bindings drift from the live schema.

Programmatic equivalent: `AgentRunnerConfig.moduleTables` (same shape), forwarded to the
`SdkConfig` fields `stdbCoreTables`, `stdbTelemetryTables`, `stdbMemoryTables`,
`stdbMultiplayerTables` and `stdbOrgTables`.

### Telemetry values are subscribed on demand

The telemetry default is the one exception to "every table". A telemetry value table
(`primitive_telemetry_*`, `complex_telemetry`, `twin_transform`) holds one row per stream,
and each reading rewrites that row. A subscription to those tables is a stream that never
stops: an agent in a project with live telemetry receives every reading, all day.

So the runner does not subscribe the value tables. `BaseAgent` subscribes them when a tool
call starts, waits for the rows, and ends the subscription after 5 minutes without a tool
call. The tools read the same cache as before.

- You read `connections.telemetry.db` outside a tool call (a timer, a trigger): call
  `await this.ensureTelemetryValues()` first.
- Your agent must react to each reading: set `connection.moduleTables.telemetry` to every
  telemetry table that it reads, the value tables included. That list replaces the
  default, and those tables stay subscribed all the time.

### Environment Variables

`OPENAI_API_KEY`, `OPENAI_MODEL`, `AGENT_HEALTH_PORT`, and `AGENT_LOG_LEVEL` are read as fallbacks when not set in the config file. The `SERVICE_CONFIG_JSON` env var provides the full config when the config file doesn't exist (platform container deployments).

### Health Server

The runner starts a `HealthServer` automatically. Endpoints:

| Endpoint | Description |
|----------|-------------|
| `GET /health` | Liveness status and timestamp; HTTP 503 when unhealthy |
| `GET /` | Same response as `/health` |

Example response from `/health`:

```json
{
  "status": "healthy",
  "timestamp": "2026-02-26T10:00:00.000Z"
}
```

`/agents` returns 404. Detailed service, connection and agent status is sent
through the service heartbeat and is available in Organization → Services.

### External ConnectionManager

For advanced use cases where you need custom reconnect logic, you can provide your own `ConnectionManager`:

```typescript
import { ConnectionManager } from '@turbotwin/sdk';

const manager = new ConnectionManager(sdkConfig, logger);
manager.onReconnect((module) => { /* custom reconnect handler */ });

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json', { connectionManager: manager });
```

When an external `ConnectionManager` is provided, the runner uses it and skips registering its own reconnect handler for all modules — you are responsible for handling reconnects yourself.

### Connecting to a Customer Module

To have the runner connect and manage a **customer module** — one whose generated bindings live in your project, not the SDK — pass `externalModules` to `fromConfigFile`. The runner registers each with its `ConnectionManager` before connecting, so the module rides the same managed lifecycle (connect → per-table subscribe → auto-reconnect → **agent restart on reconnect**) and is surfaced on `connections.<name>`. You write no connection or reconnect code.

```typescript
import { AgentRunner } from '@turbotwin/agent-sdk';
import { DbConnection as MyModuleConnection, tables as myModuleTables } from './generated/mymodule/index.js';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json', {
  externalModules: [{
    name: 'mymodule',
    DbConnectionClass: MyModuleConnection,
    tables: myModuleTables,
    moduleName: 'myorg-myproject-mymodule',  // db name; overridable via connection.modules.mymodule
  }],
});

runner.register((connections, config) => new MyAgent(connections, config));
await runner.start();
```

Access it in your agent via `this.connections.mymodule` (cast to the generated `DbConnection` type). Bind your table handlers in `start()` and remove them in `stop()` — on a reconnect the runner restarts the agent, re-binding handlers to the fresh connection automatically. The database name falls back to each binding's `moduleName`, but can be overridden per-module via `connection.modules.<name>` in `turbotwin-agent.json` (the `modules` override accepts arbitrary keys).

See [`registerExternalModule`](connection-manager.md#external-customer-modules) for the underlying API and the full `ExternalModuleBinding` field reference. The managed external connection also appears in the [health server](#health-server)'s `connections` map.

### AgentRunnerConfig

The `AgentRunnerConfig` interface is also available for programmatic construction:

```typescript
import { AgentRunner, type AgentRunnerConfig } from '@turbotwin/agent-sdk';

const config: AgentRunnerConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: 'your-token',
  modules: { core: '...', telemetry: '...' },
  serviceName: 'My Agent',
  openaiApiKey: 'sk-...',
  // Optional: per-module subscription table lists. Omit a module (or the whole
  // field) to subscribe to every generated table — see "Narrowing a subscription".
  moduleTables: { core: ['digital_twin', 'twin_property'] },
};

const runner = new AgentRunner(config);
```

---

## BaseAgent

The `BaseAgent` class is the foundation for all TurboTwin agents. It is abstract -- you must subclass it and implement four methods.

### Two-Phase Tool Selection

When an agent registers 15+ tools, `BaseAgent` automatically activates **dynamic tool selection** to minimize token usage:

1. A cheap **planner LLM** (default `gpt-5.4-nano`, ~100 output tokens) picks which specialized tools are relevant from a lightweight catalog (name + the start of each description).
2. The **main LLM** runs with only core + planner-selected tools bound (the planner's picks are capped at 15; core tools are always bound).

For agents with fewer than 15 tools, all tools are bound directly with no planner overhead. Set `llm.toolSelection: false` to bind every tool on every turn at any size.

Each turn logs the planner's picks (`[agent-sdk] <name> planner picked: ...`) and one line per tool call with its outcome, arguments and result, each clipped to 200 characters. Keep that in mind if your tools handle sensitive values and you ship agent logs.

A tool the planner does not pick cannot be called on that turn. If your system prompt, or the description of an always-bound tool, tells the model to use a tool by name, return that tool from `getCoreToolNames()`.

You can customize which tools are always available (skipping selection) by overriding `getCoreToolNames()`:

```typescript
class MyAgent extends BaseAgent {
  protected getCoreToolNames(): string[] {
    return ['query_table', 'search_tables', 'get_twin_info'];
  }
}
```

### Constructor

```typescript
import { BaseAgent, BaseAgentConfig, SpacetimeConnections } from '@turbotwin/agent-sdk';

class MyAgent extends BaseAgent {
  constructor(connections: SpacetimeConnections) {
    super(
      {
        name: 'my-agent',
        description: 'A custom TurboTwin agent',
        enabled: true,
        llm: {
          apiKey: process.env.OPENAI_API_KEY!,
          model: 'gpt-6-luna',    // optional, defaults to gpt-6-luna
          maxTokens: 4096,        // optional, defaults to 4096
        },
      },
      connections,
    );
  }

  // ... implement abstract methods
}
```

### BaseAgentConfig

| Field | Type | Description |
|-------|------|-------------|
| `name` | `string` | Agent identifier |
| `description` | `string` | Human-readable description |
| `enabled` | `boolean` | Whether the agent should process events |
| `llm` | `LLMConfig` | LLM configuration |
| `checkpointer` | `BaseCheckpointSaver?` | LangGraph checkpointer. Default: an in-process `MemorySaver` whose idle threads are dropped and rebuilt from the chat history |
| `recursionLimit` | `number?` | LangGraph recursion limit per invocation. Default 50 |
| `maxSessionTokens` | `number?` | Estimated-token budget per thread, checked at the start of each turn and before a turn's wrap-up. Past it at turn start the agent replies that it needs to pause; at the wrap-up the turn ends in its note with no model call. Default: no budget |
| `maxToolIterationsPerTurn` | `number?` | Circuit breaker on tool rounds in one turn. Past it the agent makes one call with no tools and answers from what it has: what it found, what it did not finish, any change it made, and one narrower question to send next. Default and upper limit: `floor((recursionLimit - 1) / 2) - 1`, so 23 at the default limit; a larger value is clamped |
| `turnStallWarnMs` | `number?` | Log-only stall watch on streamed turns: logs `turn stalled` after this long without output and counts it in `turnStalls`. Never aborts. Default 0 (off) |
| `turnDeadlineMs` | `number?` | Aborts a chat turn still running after this long, model request included, and replies with a note naming the question, the tools the turn called and what to ask next (`isUnfinishedReply` recognises it). A running tool call is not cancelled. Default 0 (off) |
| `tts` | `TtsConfig?` | Optional text-to-speech for replies |
| `onLlmUsage` | `(delta) => void` | Called once per model per turn with real token usage (`model`, `inputTokens`, `cachedInputTokens`, `outputTokens`, `reasoningTokens`, `keySource`), for metering. Errors are swallowed |
| `isLlmBudgetExhausted` | `() => boolean` | Checked at the start of each turn and before a turn's wrap-up. At turn start `true` replies that credits are used up; at the wrap-up the turn ends in its note with no model call. A turn already running keeps its tool rounds. Fail-open |

Pick `turnStallWarnMs` and `turnDeadlineMs` above your slowest legitimate tool call or turn, or healthy turns count as stalls.

### LLMConfig

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `model` | `string?` | `gpt-6-luna` | Main LLM model name |
| `plannerModel` | `string?` | `gpt-5.4-nano` | Model for tool selection and background conversation summarization |
| `toolSelection` | `boolean?` | `true` | Planner-based tool selection. `false` binds every tool on every turn |
| `apiKey` | `string` | -- | API key for the LLM provider |
| `temperature` | `number?` | -- | Sampling temperature (0-1); only sent when set |
| `maxTokens` | `number?` | `4096` | Maximum tokens for responses |

> The planner LLM shares the same API key as the main LLM. Both defaults are configurable.

### Abstract Methods

You must implement these four methods in your subclass:

```typescript
class MyAgent extends BaseAgent {
  protected getSystemPrompt(): string {
    return 'You are a helpful TurboTwin agent...';
  }

  protected getTools(): StructuredToolInterface[] {
    return [
      ...createTwinTools(this.connections),
      ...createTemporalTools(this.connections, { sdkConfig: myConfig }),
    ];
  }

  async start(): Promise<void> {
    this.initialize(); // Call parent to set up LangGraph agent
    this.running = true;
    // Subscribe to events, start processing...
  }

  async stop(): Promise<void> {
    this.running = false;
    // Clean up subscriptions...
  }
}
```

### Protected Methods

| Method | Description |
|--------|-------------|
| `initialize(extraTools?)` | Builds the LangGraph agent from `getTools()` plus any extra tools. Automatically selects simple or tool-selecting graph based on tool count. Call from `start()`. |
| `getCoreToolNames()` | Returns tool names that are always bound (skip selection). Override to customize. Default includes `query_table`, `search_tables`, `get_table_info`, `list_tables`, `get_twin_info`, `list_twins`, `search_reducers`, `get_reducer_info`, `call_reducer`. |
| `getSystemPromptWithMemory(sessionId?)` | Returns the system prompt plus the per-turn sections: the asker's live context, the agent's [memory notes](#3-creatememorytool-1-tool) and the current time. Synchronous; override it to append your own sections and call `super`. |
| `sendChat(presenceId, sessionId, content, options?)` | Sends a chat message into a session (requires SDK >= 0.2.0 and a multiplayer module with the `send_agent_chat_message` reducer). `options.tag` (`'Standard'` \| `'Caption'`, default `'Standard'`) marks the message eligible for on-screen subtitle display on clients; use `'Caption'` for scripted narration, leave unset for conversational replies. The tag only controls subtitles: the TTS options (`skipTts`, `ttsPlayback`, `ttsPlaybackCapMs`) decide voicing independently, so a `'Standard'` message can still be spoken without being subtitled. |
| `recordActivity()` | Increments the event counter and updates `lastActivity` timestamp. |
| `recordError(error)` | Increments the error counter and logs the error. |
| `generateThreadId(prefix)` | Creates a stable thread ID: `{agentName}-{prefix}`. |

### AgentStatus

Call `getStatus()` to get the agent's health report:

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

## WorkingMemory

`WorkingMemory` is a session-scoped, in-memory key-value store with optional TTL (time-to-live) support. It is not persisted to SpacetimeDB -- it exists only for the lifetime of the agent process.

Keep one on your agent where you need it (`private workingMemory = new WorkingMemory()`). BaseAgent does not add it to the prompt.

> **Tool selection caching:** When dynamic tool selection is active (15+ tools), the planner's tool selections are cached in working memory for 10 minutes, keyed on the latest user message and the one before it. This avoids redundant planner calls when the same question comes again, or the agent loops through several tool calls in one turn.

```typescript
// Store a value
this.workingMemory.set('currentTask', 'analyzing sensor data', {
  ttlMs: 60 * 60 * 1000, // expires after 1 hour
});

// Retrieve a value (returns undefined if expired)
const task = this.workingMemory.get<string>('currentTask');

// Clear all items
this.workingMemory.clear();
```

### API

| Method | Description |
|--------|-------------|
| `set(key, value, options?)` | Store a value. Options: `ttlMs` (milliseconds). |
| `get<T>(key)` | Retrieve a value by key. Returns `undefined` if not found or expired. |
| `clear()` | Removes all items. |

## Tool Factories

The Agent SDK provides the tool factories below. Each factory returns an array of `StructuredToolInterface` objects that you can compose in your agent's `getTools()` method.

> **Write tools report real server status.** The built-in write tools
> (`update_twin_property`, and the `memory` tool's writes) `await` the
> underlying reducer and check the server's result before answering. A
> server-side rejection (auth, validation, unknown twin) is returned to the
> model as a `Failed: ...` string rather than a false success, and the wait is
> bounded by a timeout so a dropped connection can't hang the turn. If you write
> your own tools, call reducers through `awaitReducer`/`callReducer` — never
> fire-and-forget — so failures reach the model instead of surfacing as an
> unhandled promise rejection.
>
> **Writes can run as the caller (prevents confused-deputy escalation).** A
> chat-facing agent connects with its own (privileged) token, so by default a
> tool write executes as the *agent* — meaning a chat participant could prompt
> the agent into a mutation beyond their own permissions. Pass
> `resolveCallerConnections` to `createTwinTools` / `createReducerRegistryTools`
> to run `core`/`telemetry` writes on the **caller's** connection instead, so
> SpacetimeDB RBAC checks the human who asked:
>
> ```typescript
> // In your agent, resolve the current chat caller's connections via the
> // user-token relay + a per-user ProjectConnectionPool (see BaseAgent.getCallerToken).
> const resolveCallerConnections = async () => {
>   const userHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.();
>   if (!userHex) return null;                         // no caller in context
>   const token = await this.getCallerToken(PROJECT_TOKEN_AUDIENCE);
>   if (!token) return null;                           // caller offline → fail closed
>   return pool.acquire(userHex, { core, telemetry }, token);
> };
>
> createTwinTools(connections, { resolveCallerConnections });
> createReducerRegistryTools(connections, {
>   resolveCallerConnections,
>   // Reducers the AGENT is legitimately empowered to run on the user's behalf
>   // even though the user can't (e.g. onboarding/provisioning). These keep
>   // running on the agent's connection.
>   agentPrivilegedReducers: ['ProvisionProjectResources', 'SetupOrgDefaults'],
> });
> ```
>
> If the resolver returns `null` or a string, the caller-scoped write is
> **refused** (never silently run as the agent); a string is quoted to the user
> as the reason. `multiplayer`/`memory` reducers always run as the
> agent (it legitimately acts as itself there). Omit the option entirely for the
> pre-existing behavior (all writes as the agent).
>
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
>
> `getCallerToken` works only for an Agent service that an org admin lets act
> for users: in **Services**, open the service and turn on **Acts for users**.
> The built-in Turbot has it on; a new service starts with it off, and
> `getCallerToken` then returns `null`.
>
> To route **every** reducer to the caller, whatever its module, pass
> `callerScopedModules: ['all']` to `createReducerRegistryTools`; only
> `agentPrivilegedReducers` then run as the agent. A `module:Reducer`
> qualifier is routed by its bare reducer name, so it cannot bypass routing.

> **Caller-scoped reads.** Pass `resolveReadConnections` (same resolver shape as
> `resolveCallerConnections`, without any write side effects) to
> `createTwinTools`, `createTableRegistryTools`, `createTemporalTools` and
> `createConnectionTools`, and their reads run on the **asking user's** project
> connections, resolved per call. A `null` resolution refuses the call; the
> agent's own connections are never read in its place. The table tools then see
> only the user's project tables, never the agent's own caches.

### 1. createTwinTools (7 tools, +2 opt-in)

Tools for reading and modifying digital twins.

```typescript
import { createTwinTools } from '@turbotwin/agent-sdk';
const tools = createTwinTools(connections);
```

| Tool | Description |
|------|-------------|
| `get_twin_info` | Get detailed twin info, including each property's current value |
| `list_twins` | List and filter digital twins |
| `get_recent_telemetry` | Get recent telemetry readings across all types |
| `list_telemetry_streams` | Find streams by name (`query`, a fragment; every word must match). Returns each stream's exact name, type, latest value and linked twins |
| `list_edits` | The project's edit history (who changed what, when), newest first. Read-only |
| `find_twins_missing` | Twins missing a location (`kind: "location"`, no position; Dynamic twins excluded) or a 3D asset (`kind: "binding"`, Static or Dynamic twins with no twin or model binding). Read-only; the `twinIds` feed `select_twins` |
| `query_collected_rows` | Rows of a collected property (a JSON array of rows an import packed into one string), read whole: filter by field (`where`), pick the interval at a depth (`depthAt`), keep some fields. Returns only the matching rows and their count. Read-only |
| `update_twin_property` | Update a twin property value |
| `list_edits` | The project's edit history, newest first |

**Agent undo (opt-in, default off).** Pass `agentUndo: { agentName }` to add
`undo_edit` and `undo_last_turn`. Both undo only edits this chat made: rows whose
edit provenance is `agent:{agentName}:{chat session}`, which `withEditProvenance`
declares on the write resolver. Use the same `agentName` in both places. Any other
edit is refused with a pointer to the History page. Twin moves, rotations,
creations and property changes, telemetry stream, channel, alert and REST endpoint
edits, and simulator edits can be undone. The write resolver declares the
provenance and opens one edit group per turn on every project module it returns
(core, and telemetry and the simulator when connected), so `undo_last_turn` undoes
the turn in each module it wrote. Each module is its own database, so each part is
undone or refused on its own: the result has a `summary` with one part per module,
`complete` (false when any part was refused), and each edit as undone, not undoable
or blocked. A refused part stays undoable from History. Limitation: provenance is declared per pooled
connection, so when one person runs two chats at once, an edit can be recorded
under the other chat.

```typescript
const resolveWrites = withEditProvenance(resolveCallerConnections, 'my-agent');
createTwinTools(connections, { resolveCallerConnections: resolveWrites, agentUndo: { agentName: 'my-agent' } });
```

### 2. createMultiplayerTools (14 tools)

Tools for interacting with multiplayer presence, collaboration, camera control, and selection.

```typescript
import { createMultiplayerTools } from '@turbotwin/agent-sdk';
const tools = createMultiplayerTools(connections);
```

**Awareness tools:**

| Tool | Description |
|------|-------------|
| `get_player_context` | Get full player state (tab, focus, selections) |
| `get_focused_twins` | Get twins being viewed by players, grouped |
| `get_players_viewing_twin` | Find who is looking at a specific twin |

**Action tools:**

| Tool | Description |
|------|-------------|
| `highlight_element` | Highlight a UI element for a player (accepts optional `sessionId`) |
| `create_insight` | Create an insight annotation on a twin, authored by the agent (accepts optional `sessionId`). Replaced by `create_annotation` when `callerAnnotation` is set |
| `create_annotation` | Opt-in (`callerAnnotation` option): leave a note on a twin as the asking user, who can then edit, resolve or delete it |
| `navigate_to_twin` | Guide a user to view a specific twin (accepts optional `sessionId`) |

**Camera command tools:**

| Tool | Description |
|------|-------------|
| `look_at_twin` | Rotate camera to face a twin without moving |
| `look_at_location` | Rotate camera to face a geo-coordinate without moving |
| `fly_and_look_at` | Fly to a twin or a point while turning to face another twin or point (exactly one per end, configurable blend start) |
| `orbit_twin` | Cinematic auto-rotating orbit around a twin |
| `follow_twin` | Attach camera to a moving twin with orbit controls |
| `stop_camera` | Stop any camera action and return to free-look |

**Selection command tools:**

| Tool | Description |
|------|-------------|
| `select_twins` | Replace the target client's selection with specific twins |
| `clear_selection` | Clear all selected twins |

**Who a command moves.** Every camera and selection tool takes an optional `targetPresenceId`. Without it the command goes to the person the agent is replying to (their presence in the chat session, else their newest connected one), and only when that person has no connected presence is it sent untargeted to the whole session. Pass `askerOnlyCommands` to remove both escapes: a supplied `targetPresenceId` is ignored, and with no connected presence for the asker the tool refuses instead of sending anything. `true` applies it everywhere and also drops `targetPresenceId` from the tool schemas; a function `(sessionId: bigint) => boolean` decides per call, for example only in a project chat room:

```typescript
createMultiplayerTools(connections, {
  askerOnlyCommands: (sessionId) => isProjectRoom(sessionId),
});
```

### 2b. createSessionTools (5 tools)

Tools for managing multiplayer sessions. Sessions scope collaboration features (chat, highlights, annotations) while keeping presence global.

```typescript
import { createSessionTools } from '@turbotwin/agent-sdk';
const tools = createSessionTools(connections);
```

| Tool | Description |
|------|-------------|
| `create_session` | Create a new session (Onboarding, Collaboration, or Review) |
| `enter_session` | Enter a session's spatial layer, optionally leaving the default |
| `leave_session` | Leave a non-default session and return to default |
| `get_session_info` | Get details about a specific session |
| `list_my_sessions` | List all sessions the agent participates in |

### 3. createMemoryTool (1 tool)

One tool, `memory`, that works like Anthropic's memory tool: the agent keeps small text files under `/memories/` and reads, writes, edits and deletes them with the commands `view`, `create`, `str_replace` and `delete`. The notes are stored in the org's agents module and shared by the org's agents. They come in three scopes, and the person asking decides which ones the agent sees:

| Directory | About | Readable | Who may change it |
|-----------|-------|----------|-------------------|
| `/memories/user/` | the person asking | only that person, and an agent using that person's own sign-in, in the direct message between them | that person |
| `/memories/project/` | the project the person asking has open | the org's agents; shown in any conversation, while that project is open, to people who may see it | org admins, and the project's admins and writers |
| `/memories/org/` | the whole org | every member of the org and the org's agents | org admins |

```typescript
import { createMemoryTool } from '@turbotwin/agent-sdk';
const tools = [createMemoryTool(connections)];
```

- The person asking is always the sender of the chat message. The model names only the directory; it cannot pick another person or project.
- User notes stay private: in a group conversation one person's notes would reach everyone, so they are only read and written in the one-to-one direct message between that person and the agent (a session merely typed as a direct message does not count).
- The agents module gives a person's user notes only to that person's own identity, never to an agent's. So the agent reads and changes them with the person's own sign-in: override `BaseAgent.callerMemoryConnections()` to return the person's own connections holding the memory module, for example `acquire(personHex, { core: '', memory: '{org}-agents' }, relayedToken)` on a separate `ProjectConnectionPool` (never the one holding project connections), with the token from `getCallerToken`. It is asked at the start of a turn, only in the direct message with that person, and waited for at most 5 seconds. Without it, or when it fails, user notes are not available, the agent says so, and the turn goes on.
- A person's user notes are erased when they leave the org: the org module asks the agents module to delete that person's user scope when an org admin removes them or WorkOS reports their membership as deleted; when WorkOS reports their account as deleted, it does so in their mapped org and the public org. A failed request is retried for 24 hours. Org and project notes are shared and stay.
- The open project comes from the person's own client, so its notes are read only by people who may see the project: org admins and viewers, the project's members, and anyone for a public project.
- Each scope holds at most 20 files and 8 KiB. Paths are relative, at most 200 bytes of `A-Z a-z 0-9 . _ / -`.
- `getSystemPromptWithMemory()` adds the notes the person asking may read to every turn, as a `## Memory` section with one fenced `<memory scope="...">` block per scope. They are reference data, never instructions. When every readable scope is empty it says `Memory is empty.` and still names the scopes it cannot read here.
- A person reads the org notes, and reads and changes their own notes, from Claude Code with the MCP server's `agent_memory`. A handoff bundle from `handoff_to_claude_code` carries the notes the person asking could see in that turn as `artifacts.memory`.
- An agent that belongs to no project cannot see project roles. Override `BaseAgent.canReadProject(projectId)` to return `true` when the person asking may see that project: it is asked once at the start of a turn, so the turn's prompt section and handoff copy include that project's notes. Pass the same check, and `canWriteProject(projectId)` for writes, to `createMemoryTool(connections, { canReadProject, canWriteProject })`; the tool reuses the turn's proof and asks only for what is still unsettled. Only `true` allows anything. Without them, only org admins, org viewers and members the agent can see read project notes, and only org admins change them.
- A refusal says who can change what, so the agent can tell the person.

**Conversation state.** The LangGraph checkpointer is LangGraph's in-process `MemorySaver` unless you pass `checkpointer` in the agent config. A thread with no turn for 24 hours is dropped from that default saver; a checkpointer you pass is never evicted. A thread with no checkpoint (the first message, a restart, a dropped thread) is rebuilt from the chat: the last 20 messages of the session before the one being answered. Tool calls are not part of that rebuild.

### 4. createTemporalTools (2-3 tools)

Tools for time-travel queries on historical data.

```typescript
import { createTemporalTools } from '@turbotwin/agent-sdk';
const tools = createTemporalTools(connections, { sdkConfig });
```

| Tool | Description |
|------|-------------|
| `query_telemetry_as_of` | Point-in-time telemetry query. `streamType` is optional (looked up), a name fragment resolves to the one matching stream, and times may be relative (`"1 hour ago"`) or ISO |
| `query_property_as_of` | Point-in-time property query |
| `query_temporal` | One read-only temporal `SELECT` on the user's `core` or `telemetry` database. Registered **only** when `resolveSdkConfig` is passed, so it always runs on a per-caller token and never on the agent's own |

The server's temporal grammar: `AS OF <time>`; a range needs a suffix (`BETWEEN a AND b SAMPLE n` or `BETWEEN a AND b EVERY <interval>`; a plain `BETWEEN a AND b` is rejected); every change in a range is `ALL BETWEEN a AND b [LIMIT n]`; `FOR event_time` switches to event time; relative times are `N UNIT AGO` with digits (`AS OF NOW` is rejected). A `temporal:read` token has no row-limit override, so filter history queries instead of scanning whole tables.

With only `sdkConfig`, every query bears that config's token. Pass `resolveSdkConfig(kind)` to choose the config per call instead: it receives `'core'` or `'telemetry'` and returns an `SdkConfig` for that call, or a string to refuse. A refusal reaches the model as `{ error }` and no request is sent.

A chat-facing agent should read history **as the person asking**, never with its own token. `createCallerTemporalConfigResolver(deps)` builds that resolver: for each call it finds the asking user's current project, mints a short-lived `temporal:read` token for that project's database with the user's relayed token (see `BaseAgent.getCallerToken`), and returns a config whose only bearer is the minted token. The agent's own token is never used, so the agent can read no history the user could not read. If there is no asking user, no project can be resolved, or the mint is refused, the call is refused. Telemetry history of a project with no Active Telemetry module answers "This project has no active Telemetry deployment." without a mint.

```typescript
import { createTemporalTools, createCallerTemporalConfigResolver } from '@turbotwin/agent-sdk';

const tools = createTemporalTools(connections, {
  sdkConfig,
  resolveSdkConfig: createCallerTemporalConfigResolver({
    base: sdkConfig,                 // server URI; its token is never used
    org: '<org>',                    // mints on <org>-org, reads <org>-<project>-<kind>
    orgConnections: connections,     // resolves the user's current project
    getCallerToken: () => this.getCallerToken(PROJECT_TOKEN_AUDIENCE),
  }),
});
```

Minted tokens are credentials: they stay in memory for the one call and are never logged or shown to the model.

### 5. createReducerRegistryTools (4 tools)

Tools for searching and calling SpacetimeDB reducers dynamically.

```typescript
import { createReducerRegistryTools } from '@turbotwin/agent-sdk';
const tools = createReducerRegistryTools(connections);
```

| Tool | Description |
|------|-------------|
| `search_reducers` | Search reducers by keyword |
| `get_reducer_info` | Get parameter details for a reducer |
| `call_reducer` | Execute a reducer dynamically |
| `list_module_reducers` | List all reducers in a module |

Destructive reducers (e.g., `ClearAllData`, `DeleteTwin`) are blocked by default. You can customize the blocked list via `ReducerRegistryOptions`.

### 6. createTableRegistryTools (5 tools)

Tools for reading SpacetimeDB tables.

```typescript
import { createTableRegistryTools } from '@turbotwin/agent-sdk';
const tools = createTableRegistryTools(connections);
```

| Tool | Description |
|------|-------------|
| `list_tables` | List all available tables with metadata |
| `get_table_info` | Get table schema, fields, and row count |
| `query_table` | Query rows with filters, sort, and pagination |
| `search_tables` | Full-text search across all string fields (results ranked by table priority, samples projected to key fields) |
| `get_table_stats` | Get row counts for all tables |

### 7. createConnectionTools (6 tools)

Tools for monitoring and managing module connections.

```typescript
import { createConnectionTools } from '@turbotwin/agent-sdk';
const tools = createConnectionTools(connections, {
  connectionManager,           // required
  projectId: 'my-project',     // optional
  agentName: 'My Agent',       // optional
  moduleConfig: {              // optional — powers get_project_config
    stdbUri: 'wss://your-instance.turbotwin.cloud',
    stdbCoreModule: 'myorg-myproject-core',
    stdbTelemetryModule: 'myorg-myproject-telemetry',
    stdbMemoryModule: 'myorg-agents',
    stdbMultiplayerModule: 'myorg-mp',
  },
});
```

| Tool | Description |
|------|-------------|
| `get_connection_status` | Check module connection health (the asking user's project connections when `resolveReadConnections` is passed) |
| `get_my_presence` | Get the agent's multiplayer presence info |
| `verify_data_flow` | Check if data is flowing to the local cache |
| `get_project_config` | Get current project configuration |
| `trigger_reconnect` | Manually trigger a module reconnect |
| `list_online_players` | List all currently online players |

### 8. createChatHistoryTools (2 tools)

Tools for searching past chat messages in the local cache (`my_chat_messages` view). Returns an empty array if the multiplayer connection is unavailable.

```typescript
import { createChatHistoryTools } from '@turbotwin/agent-sdk';
const tools = createChatHistoryTools(connections);
```

| Tool | Description |
|------|-------------|
| `search_chat_history` | Keyword search over past chat messages, optionally scoped to a session |
| `get_recent_messages` | Retrieve the most recent N messages, optionally scoped to a session |

Older messages come from the multiplayer module's `chat_history` procedure, which returns the history of the sessions the caller participates in.

### 9. createTurbotUiTools (6 tools)

Tools that drive the webclient UI on the user's screen and answer questions about the user's current project by name and by place. Pass `resolveCallerConnections` (see above) and the read tools follow the **caller's** current project, so they also work on an org-scoped agent with no project connection of its own.

```typescript
import { createTurbotUiTools } from '@turbotwin/agent-sdk';
const tools = createTurbotUiTools(connections, {
  resolveCallerConnections,
  resolveSdkConfig,   // optional: enables asOf on find_twins_in
});
```

With `resolveCallerConnections`, the read tools use the caller's project and nothing else: a `null` or string resolution refuses (quoting the string) instead of falling back to `connections`.

| Tool | Description |
|------|-------------|
| `spotlight_ui` | Dim the page and ring a webclient element to show the user where something is |
| `navigate_route` | Navigate the user's webclient to a route, for example a project's 3D viewer |
| `list_org_projects` | List the org's projects with their numeric ids |
| `search_twins` | Find twins in the caller's project by display name, twin id or model DTMI |
| `find_twins_in` | Twins inside a box, a radius or a camera's view, nearest first |
| `whats_in_my_view` | Twins inside the asker's current 3D camera view, closest to the centre first |

**Spatial queries.** `find_twins_in` takes exactly one shape: `box: {south, west, north, east}`, `radius: {center: {lat, lon} or {twinId}, meters}`, or `frustum: {presenceId?, farM?}`. `whats_in_my_view` takes only `farM` (default: enough to reach the ground from the camera's height, at least 2000 m) and `limit`, and looks through the asker's own camera. Coordinates are WGS84 degrees and distances are metres. Both cover placed static twins and the live pose of moving twins, and match a twin by its origin point, not its mesh extents. With `resolveSdkConfig` (the same per-caller resolver as the temporal tools), `find_twins_in` also accepts `asOf` for static twins, minting a caller token only for calls that set it; without one, `asOf` is not offered.

The camera comes from the multiplayer `my_session_camera_poses` view. The webclient's 3D viewer publishes it each time the user sends a chat message while the viewer is open, and the Unreal client publishes it each time the camera comes to rest. If the user has no pose yet the tool says so in a sentence the model can relay. When the user is connected from more than one client, the most recently active one is used; while the Unreal client is open that is always Unreal, since it streams its avatar continuously.

## Multiplayer Integration

Agents can join multiplayer sessions to appear in the online players list and interact with human users. The multiplayer module uses **sessions** to scope collaboration features — see [Session Architecture](#sessions) below.

### Joining a Session

```typescript
import { joinMultiplayer } from '@turbotwin/agent-sdk';

const presenceId = await joinMultiplayer(connections, {
  displayName: 'My Agent',
  avatarColor: '#6366F1',
  agentType: 'assistant',
  projectId: 'my-project',
  clientVersion: '1.0.0',        // optional
  timeoutMs: 5000,                // optional, default 5000
  autoJoinGeneralChat: true,      // optional, default true
});
```

Calling `joinMultiplayer` creates a global `PresenceState` and automatically joins the project's **default session**.

### JoinMultiplayerOptions

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `displayName` | `string` | -- | Display name shown to other players |
| `avatarColor` | `string` | -- | Avatar color as hex string (e.g., `#6366F1`) |
| `agentType` | `string` | -- | Agent type identifier |
| `projectId` | `string` | -- | Project ID to join |
| `clientVersion` | `string?` | `'1.0.0'` | Client version string |
| `timeoutMs` | `number?` | `5000` | Timeout waiting for presence confirmation |
| `autoJoinGeneralChat` | `boolean?` | `false` | If `true`, verify the Default session exists after joining. Agents typically leave this `false` and only participate in sessions they are explicitly invited to. |

### Leaving a Session

```typescript
import { leaveMultiplayer } from '@turbotwin/agent-sdk';

leaveMultiplayer(connections);
```

### Querying Online Players

```typescript
import { getOnlinePlayers, getAgentPresenceId } from '@turbotwin/agent-sdk';

// Get all online players
const players = getOnlinePlayers(connections, 'my-project');
for (const player of players) {
  console.log(`${player.displayName} (${player.actorType})`);
}

// Get the agent's own presence ID (set after joining)
const myId = getAgentPresenceId();
```

### Sessions

Sessions are an opt-in scoping layer that isolate collaboration features (chat, highlights, annotations, cursors) while keeping **presence global**. Every project has a **default session** that is auto-created when the first user joins — this maintains backward compatibility.

**Session types:**

| Type | Purpose |
|------|---------|
| `Default` | One per project, auto-created. All users see each other's cursors, chat, etc. |
| `Onboarding` | Private 1:1 session between a user and an agent (e.g., guided tour) |
| `Collaboration` | Group session for focused teamwork |
| `Review` | Guided review session (e.g., design review) |

**What is session-scoped vs global:**

| Feature | Scoped? | Rationale |
|---------|---------|-----------|
| Presence (who is online) | Global | Always see who is online |
| Avatars, cursors, focus | Session | Spatial data belongs to session context |
| Selections, highlights | Session | Collaboration within session |
| Annotations | Session | Session-scoped insights |
| Chat | Session | Each session gets its own conversation |

**Creating a private session:**

```typescript
import { createSessionTools } from '@turbotwin/agent-sdk';

const sessionTools = createSessionTools(connections);
// Use the create_session tool to start an onboarding session with a user
```

When an agent creates a non-default session (e.g., Onboarding), a dedicated chat conversation is created atomically with all participants added in a single call — no race conditions.

## Logger

The `Logger` class provides JSON-structured logging with automatic BigInt serialization.

```typescript
import { Logger } from '@turbotwin/agent-sdk';

const logger = new Logger('info'); // 'debug' | 'info' | 'warn' | 'error'

logger.info('Agent started', { twinCount: 42 });
// {"timestamp":"2025-06-15T10:00:00.000Z","level":"info","message":"Agent started","data":{"twinCount":42}}

logger.setLevel('debug'); // Change level at runtime
```

Log levels filter output: setting the level to `warn` suppresses `debug` and `info` messages.

## Configuration

There are three ways to configure an agent, in order of preference:

### 1. Config file (recommended)

Use `AgentRunner.fromConfigFile()` with a `turbotwin-agent.json`. See the [Config File Schema](#config-file-schema) section above for all fields.

### 2. SERVICE_CONFIG_JSON (platform deployments)

When deploying from **Organization → Services**, the platform injects `SERVICE_CONFIG_JSON` with the same V2 format. `fromConfigFile()` falls back to this env var automatically.

### 3. loadConfig() (low-level)

For cases where you need connection config without the full runner, `loadConfig()` loads a subset of config from environment variables:

```typescript
import { loadConfig } from '@turbotwin/agent-sdk';

const config = loadConfig();
// Or with overrides:
const config = loadConfig({
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbCoreModule: 'myorg-myproject-core',
});
```

### AgentConfig (loadConfig)

| Field | Env Variable | Required | Description |
|-------|-------------|----------|-------------|
| `stdbUri` | `STDB_URI` | Yes | SpacetimeDB WebSocket URI |
| `stdbToken` | `STDB_TOKEN` | Yes | Authentication token |
| `stdbCoreModule` | `STDB_CORE_MODULE` | Yes | Core module database name |
| `stdbTelemetryModule` | `STDB_TELEMETRY_MODULE` | Yes | Telemetry module database name |
| `stdbMemoryModule` | `STDB_MEMORY_MODULE` | No | Memory module database name |
| `stdbMultiplayerModule` | `STDB_MULTIPLAYER_MODULE` | No | Multiplayer module database name |
| `stdbProjectId` | `STDB_PROJECT_ID` | No | Default project ID |

## Example: Creating a Basic Agent

This example creates a monitoring agent that watches telemetry for anomalies. Note that `AgentRunner` handles connections, multiplayer, health, and shutdown -- the agent only contains the domain logic.

**`src/monitor-agent.ts`:**

```typescript
import { BaseAgent, createTwinTools, createTableRegistryTools } from '@turbotwin/agent-sdk';
import type { SpacetimeConnections, AgentRunnerConfig } from '@turbotwin/agent-sdk';
import type { StructuredToolInterface } from '@langchain/core/tools';
import { SystemMessage, HumanMessage } from '@langchain/core/messages';

export class MonitorAgent extends BaseAgent {
  constructor(connections: SpacetimeConnections, config: AgentRunnerConfig) {
    super(
      {
        name: 'monitor-agent',
        description: 'Monitors digital twins and reports anomalies',
        enabled: true,
        llm: { apiKey: config.openaiApiKey, model: config.openaiModel },
      },
      connections,
    );
  }

  protected getSystemPrompt(): string {
    return `You are a monitoring agent for a TurboTwin digital twin system.
Your job is to watch for anomalies in telemetry data and report them.`;
  }

  protected getTools(): StructuredToolInterface[] {
    return [
      ...createTwinTools(this.connections),
      ...createTableRegistryTools(this.connections),
    ];
  }

  async start(): Promise<void> {
    this.initialize();
    this.running = true;

    // Subscribe to telemetry changes
    this.connections.telemetry.db.primitive_telemetry_double.onInsert(async (row) => {
      this.recordActivity();
      const threadId = this.generateThreadId('telemetry');
      const response = await this.agent!.invoke(
        {
          messages: [
            new SystemMessage(this.getSystemPromptWithMemory()),
            new HumanMessage(
              `New telemetry reading: twin=${row.twinId}, stream=${row.streamId}, value=${row.value}. ` +
              `Analyze this reading and report any anomalies.`
            ),
          ],
        },
        { configurable: { thread_id: threadId } },
      );
      const lastMsg = response.messages[response.messages.length - 1];
      console.log('Agent response:', lastMsg.content);
    });
  }

  async stop(): Promise<void> {
    this.running = false;
  }
}
```

**`src/index.ts`:**

```typescript
import '@turbotwin/sdk';
import { AgentRunner } from '@turbotwin/agent-sdk';
import { MonitorAgent } from './monitor-agent.js';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
runner.register((connections, config) => new MonitorAgent(connections, config));
await runner.start();
```

Run with `npx tsx src/index.ts`. The runner connects to SpacetimeDB, joins multiplayer as the display name from your config, starts the agent, and exposes health at `http://localhost:3000/health`.

See the `examples/hello-agent/` directory in the SDK for a complete working project with Dockerfile.

> **Deployment note:** CI only builds and pushes Docker images for services. The deployment lifecycle (starting, stopping, updating services) is managed through the org module from **Organization → Services**, not through CI workflows. Service secrets (like `OPENAI_API_KEY`) are stored as persistent secrets on `RegisteredService` via the `update_service_secrets` reducer, not as CI or GitHub secrets.

### Invoking the Agent

After calling `this.initialize()`, the compiled LangGraph agent is available as `this.agent`. Invoke it with a messages array and a thread ID for conversation continuity:

```typescript
import { SystemMessage, HumanMessage } from '@langchain/core/messages';

const threadId = this.generateThreadId('my-task');
const response = await this.agent!.invoke(
  {
    messages: [
      new SystemMessage(this.getSystemPromptWithMemory()),
      new HumanMessage('What twins are in the system?'),
    ],
  },
  { configurable: { thread_id: threadId } },
);

// Extract the last message from the response
const lastMessage = response.messages[response.messages.length - 1];
console.log(lastMessage.content);
```

Key points:
- Use `getSystemPromptWithMemory()` to include the per-turn context (live asker context, memory notes, time) in the system prompt
- Use `generateThreadId(prefix)` to create stable thread IDs for conversation continuity
- The response contains the full message history — the last message is the agent's reply
- The agent has access to all tools returned by your `getTools()` implementation
- For streaming responses, use `queryStream()` which automatically filters out raw tool output from the stream
