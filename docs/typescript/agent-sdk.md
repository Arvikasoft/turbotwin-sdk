# Agent SDK

Build a LangGraph agent that reads twin data, joins a multiplayer session or helps someone explore a project. The [quick start](#quick-start) gets an agent online. The [monitoring example](#example-creating-a-basic-agent) shows how to trigger a model call when a reading changes.

!!! tip "Building a simulator, connector or worker?"
    Use [`@turbotwin/sdk/service`](../guides/service-containers.md) for configuration, heartbeat, log delivery and health checks without the AI dependencies. `AgentRunner` uses the same runtime.

## What the Agent SDK Provides

| Task | Start with |
|---|---|
| Connect to modules, join multiplayer and manage shutdown | [`AgentRunner`](#agentrunner) |
| Define the agent's instructions and tools | [`BaseAgent`](#baseagent) and [tool factories](#tool-factories) |
| Keep temporary state in your process | [`WorkingMemory`](#workingmemory) |
| Share notes across turns | [`createMemoryTool`](#3-creatememorytool-1-tool) |
| Monitor the process | [Health server](#health-server) and [`Logger`](#logger) |

The package also exports `ConnectionManager`, `SpacetimeConnections` and `SdkConfig` from `@turbotwin/sdk`.

## Prerequisites

- Node.js `^22.18 || ^24.11 || >=26` to build the SDK. A built agent runs on Node.js 22.
- A TurboTwin project, your instance's WebSocket URL and a service token for the organization.
- An OpenAI API key. The SDK's `ResponsesChatModel` uses the Responses API.

## Installation

Follow [Install the SDK Packages](packages.md) to add `@turbotwin/agent-sdk` and `@turbotwin/sdk` at exactly the same version. If you [build from source](getting-started.md#from-source), the Agent SDK lives in `typescript/agent-sdk`.

When upgrading from `ChatOpenAI`, remove `@langchain/openai` if your app no longer uses it. Check `npm ls @langchain/core` for duplicate versions. Two copies can break tool type checks and `instanceof`.

## Quick Start

You'll create a service, give it read tools and verify its health. This example starts the agent without a chat listener. To run a turn, see [Invoking the Agent](#invoking-the-agent).

### Step 1: Project Setup

```bash
mkdir my-agent && cd my-agent
npm init -y
mkdir src
```

In this directory, [install the SDK and Agent SDK](packages.md) at the same version. Merge these fields into `package.json`. Keep the existing TurboTwin dependencies. Use the LangChain versions your installed SDK declares.

```json
{
  "type": "module",
  "dependencies": {
    "@langchain/core": "^1.2.4",
    "@langchain/langgraph": "^1.4.8"
  }
}
```

```bash
npm install
npm install --save-dev tsx
```

### Step 2: Create a Config File

Create a local `turbotwin-agent.json` and exclude it from version control before adding your service token. Replace the organization, project and server URI. Set `OPENAI_API_KEY` through your local secret manager.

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
  }
}
```

Without a module map, the runner derives database names from `org` and the first entry in `connection.projects`. When you deploy from **Organization → Services**, the platform provides `SERVICE_CONFIG_JSON` in this format. Set `OPENAI_API_KEY` in the service's **Secrets** tab.

### Step 3: Create the Agent

In `src/my-agent.ts`, define the agent’s role and give it tools to inspect tables.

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

In `src/index.ts`, register the class with the runner.

```typescript
import '@turbotwin/sdk';
import { AgentRunner } from '@turbotwin/agent-sdk';
import { MyAgent } from './my-agent.js';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
runner.register((connections, config) => new MyAgent(connections, config));
await runner.start();
```

### Step 4: Run

```bash
npx tsx src/index.ts
```

Open `http://localhost:3000/health`. Once the service connects and joins multiplayer, look for **My Agent** in the online players list. If it doesn't appear, check the project name and the service token's organization.

## AgentRunner

Use one runner to manage shared connections, multiplayer presence, health checks and shutdown for one or more agents.

### Loading Config

Pass the path to your configuration file. If the file is absent, `fromConfigFile()` reads `SERVICE_CONFIG_JSON`. The loader converts V1 and legacy flat configurations to V2.

```typescript
import { AgentRunner } from '@turbotwin/agent-sdk';

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');
```

Use `configOverrides` to change an individual setting in code, such as the health port.

```typescript
const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json', {
  configOverrides: { healthPort: 4000 },
});
```

### Registering Agents

Each factory receives the live connections and runner configuration. Register all agents before starting the runner.

```typescript
runner.register((connections, config) => new MyAgent(connections, config));
runner.register((connections, config) => new AnotherAgent(connections));

await runner.start();
```

### Lifecycle

When you call `start()`, the runner takes these steps in order.

1. Start the health server
2. Connect to core and org, to multiplayer and memory when named, and to any [external modules](#connecting-to-a-customer-module). Telemetry opens only when the org lists it Active for the project, checked once per start: a telemetry database deployed later opens at the next start
3. Instantiate all registered agent factories and call `startEarly()` on each (work that needs no presence; default: nothing)
4. On a redeploy, wait up to 150 s for the old instance of the agent to disconnect
5. Join the multiplayer session (agent appears in online players)
6. Call `start()` on each agent
7. Register SIGINT/SIGTERM handlers

On `stop()` the runner stops accepting chat turns and gives ongoing turns up to 120 seconds to finish. It then stops agents, disconnects and stops the health server. Allow more than 135 seconds after SIGTERM for the full shutdown. Closing the socket leaves the shared multiplayer presence available for the next instance.

### Reconnect Behavior

Callbacks belong to one connection. If any managed module reconnects, the runner stops and restarts every agent so callbacks bind to the new connection. Remove handlers in `stop()` and attach them in `start()`. When Multiplayer reconnects, the runner rejoins the session first.

If you supply an [external ConnectionManager](#external-connectionmanager), handle those restarts yourself.

### Config File Schema

The runner validates `turbotwin-agent.json` against the V2 schema. When you supply `connection.modules`, list every built-in database the agent needs. For example, an agent that reads twins and takes part in chat needs both `core` and `multiplayer`. Org stays available for heartbeats unless you set `"org": ""`.

| Field | Type | Required | Description |
|-------|------|----------|-------------|
| `version` | `2` | Yes | Schema version |
| `org` | `string` | Yes | Organization identifier (e.g., `"my-org"`) |
| `service.name` | `string` | Yes | Service name |
| `service.token` | `string` | Yes | Spacetime auth token |
| `service.id` | `number` | No | RegisteredService ID (enables health/log reporting) |
| `connection.uri` | `string` | Yes | WebSocket URI (e.g., `wss://your-instance.turbotwin.cloud`) |
| `connection.projects` | `string[]` | Yes | Project names (first one is used) |
| `connection.modules` | `object` | No | Target databases, e.g. `{"core": "custom-db", "multiplayer": "my-org-mp"}` |
| `connection.moduleTables` | `object` | No | Override the subscription table list per module (e.g., `{"core": ["digital_twin", "twin_property"]}`). Omit a module to keep its default subscriptions. `[]` means subscribe to nothing. See [Narrowing a subscription](#narrowing-a-subscription) |
| `agent.displayName` | `string` | Yes | Display name in multiplayer |
| `agent.avatarColor` | `string` | No | Hex color (default: `#6366F1`) |
| `agent.agentType` | `string` | No | Agent type identifier |
| `openai.apiKey` | `string` | No | OpenAI API key (falls back to `OPENAI_API_KEY` env var) |
| `openai.model` | `string` | No | Model name (falls back to `OPENAI_MODEL` env var) |
| `health.port` | `number` | No | Health server port (default: `3000`) |
| `logLevel` | `string` | No | Log level: `debug`, `info`, `warn`, `error` |

### Narrowing a subscription

Set `connection.moduleTables` for each module where you need a smaller subscription. This example reads two Core tables and keeps Org available for reducer calls without subscribing to its tables.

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

A narrower subscription reduces startup traffic. It can also help if your bindings include a table the deployed module lacks. One missing table causes the entire batch to fail. Subscribe to the tables you need while you bring the deployment and bindings back into sync.

Set `[]` for a module that only receives reducer calls, such as a service sending `service_heartbeat` and `report_service_logs`. In code, use `AgentRunnerConfig.moduleTables`. The runner forwards each list to the corresponding `SdkConfig` field (`stdbCoreTables`, `stdbTelemetryTables`, `stdbMemoryTables`, `stdbMultiplayerTables` or `stdbOrgTables`).

### Telemetry values are subscribed on demand

Telemetry stores one current row per stream. Every reading changes that row. To limit traffic, the runner leaves `primitive_telemetry_*`, `complex_telemetry` and `twin_transform` out of the default subscription.

| When you read telemetry | What to do |
|---|---|
| During a tool call | `BaseAgent` waits for the rows and ends the subscription after five minutes without a tool call. |
| From a timer or another trigger | Call `await this.ensureTelemetryValues()` before reading `connections.telemetry.db`. |
| On every reading | Set `connection.moduleTables.telemetry` to all the tables you need, including the value tables. This replaces the default list and keeps those subscriptions active. |

### Environment Variables

`OPENAI_API_KEY`, `OPENAI_MODEL`, `AGENT_HEALTH_PORT`, and `AGENT_LOG_LEVEL` are read as fallbacks when not set in the config file. The `SERVICE_CONFIG_JSON` env var provides the full config when the config file doesn't exist (platform container deployments).

### Health Server

The runner starts a `HealthServer` automatically. Use these endpoints to check the service.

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

Pass your own `ConnectionManager` when you need custom reconnect logic.

```typescript
import { ConnectionManager } from '@turbotwin/sdk';

const manager = new ConnectionManager(sdkConfig, logger);
manager.onReconnect((module) => { /* custom reconnect handler */ });

const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json', { connectionManager: manager });
```

When an external `ConnectionManager` is provided, the runner uses it and skips registering its own reconnect handler for all modules — you are responsible for handling reconnects yourself.

### Connecting to a Customer Module

For a module whose generated bindings live in your project, pass `externalModules` to `fromConfigFile`. The runner registers it before connecting and manages subscriptions and reconnects. Access the connection at `connections.<name>`.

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

See [`registerExternalModule`](connection-manager.md#external-customer-modules) for the underlying API and the full `ExternalModuleBinding` field reference. Check detailed connection status in **Organization → Services**.

### AgentRunnerConfig

The `AgentRunnerConfig` interface is also available for programmatic construction:

```typescript
import { AgentRunner, type AgentRunnerConfig } from '@turbotwin/agent-sdk';

const config: AgentRunnerConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: 'your-token',
  modules: { core: '...', telemetry: '...' },
  serviceName: 'My Agent',
  openaiApiKey: process.env.OPENAI_API_KEY!,
  // Optional: per-module subscription table lists. Omit a module (or the whole
  // field) to subscribe to every generated table — see "Narrowing a subscription".
  moduleTables: { core: ['digital_twin', 'twin_property'] },
};

const runner = new AgentRunner(config);
```

---

## BaseAgent

Extend `BaseAgent` and implement [four methods](#abstract-methods) to define the prompt, choose tools and manage startup and shutdown.

### Two-Phase Tool Selection

With fewer than 15 tools, the model gets every tool. At 15 or more, the SDK uses a planner to limit how much tool information goes into each turn.

1. The planner (`gpt-5.4-nano` by default) reads a short catalog of names and descriptions and selects up to 15 specialized tools.
2. The main model gets those tools plus your core tools.

A tool omitted by the planner is unavailable for that turn. If your prompt names a tool the model must use, include it in `getCoreToolNames()`. Set `llm.toolSelection: false` to offer every tool on every turn.

**Check what you log.** Each turn records the planner's choices and each tool's outcome, arguments and result, clipped to 200 characters. Keep sensitive values out of these logs.

```typescript
protected getCoreToolNames(): string[] {
  return ['list_twins', 'get_twin_info'];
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

Use `WorkingMemory` for temporary state such as the current task. Create a store on your agent with `private workingMemory = new WorkingMemory()`. Values can expire and disappear when the process stops. You choose which values to include in the prompt.

The planner also caches tool selections for ten minutes, keyed by the two latest user messages.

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

Choose the factories you need in `getTools()`. Most return arrays of `StructuredToolInterface` objects. Wrap the single tool returned by `createMemoryTool` in an array.

### Run tools with the right permissions

**Wait for writes to finish.** Built-in writes such as `update_twin_property` and memory updates check the server response, report rejections to the model as `Failed: ...` and stop waiting after a timeout. Use `awaitReducer` or `callReducer` in custom tools so the model learns when a change fails.

**For chat, run project writes as the caller.** By default, tools use the agent’s credentials, which may have more access than the person sending the message. Pass `resolveCallerConnections` to `createTwinTools` and `createReducerRegistryTools` so Core and Telemetry check the caller's permissions.

```typescript
// Inside the agent, use a per-user ProjectConnectionPool and the token relay.
const resolveCallerConnections = async () => {
  const userHex = getCurrentAgentContext()?.senderIdentity?.toHexString?.();
  if (!userHex) return null;
  const token = await this.getCallerToken(PROJECT_TOKEN_AUDIENCE);
  if (!token) return null;
  return pool.acquire(userHex, { core, telemetry }, token);
};

createTwinTools(connections, { resolveCallerConnections });
createReducerRegistryTools(connections, {
  resolveCallerConnections,
  // List only operations explicitly delegated to this agent.
  agentPrivilegedReducers: [],
});
```

A `null` or string result refuses the write. A string also explains why. By default, Multiplayer and Memory reducers still run as the agent. To route all modules through the caller, pass `callerScopedModules: ['all']` to `createReducerRegistryTools`. Only `agentPrivilegedReducers` then run as the agent. A `module:Reducer` qualifier uses the same routing as the bare reducer name.

**Enable the token relay.** An Org Admin must turn on **Services → Acts for users** for the agent service. New services start with this off and `getCallerToken` returns `null`. The built-in Turbot has it enabled.

### Follow the caller's open project

Use `createProjectResolverWithReason({ pool, orgConnections, org })` to locate the sender’s open `/project/<id>/...` page. It returns `{ connections, project, projectId }` using the user's relayed token. Core is available for a new project. Telemetry, Simulator and Connector require an Active `module_deployment` row and a pool that opens the module.

If the caller, project, token or connection is missing, the resolver returns an explanation. It waits briefly for a navigation earlier in the turn to finish. Use `createProjectResolver` if you prefer `null` on failure.

```typescript
const resolve = createProjectResolverWithReason({ pool, orgConnections, org });
const resolveCallerConnections = async () => {
  const result = await resolve();
  return typeof result === 'string' ? result : result.connections;
};
```

A `CallerConnectionResolver` can return a reason string. Write tools quote it and read tools use `callerReadRefusal(reason)`.

**Scope reads too.** Pass `resolveReadConnections` to `createTwinTools`, `createTableRegistryTools`, `createTemporalTools` and `createConnectionTools`. Use the same resolver shape without write side effects. These tools resolve the caller's project on each call and refuse access if resolution fails. They never substitute the agent's own cached tables.

<a id="1-createtwintools-7-tools-2-opt-in"></a>

### 1. createTwinTools (8 tools, +2 opt-in)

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

**Enable undo for this chat.** Set `agentUndo: { agentName }` to add `undo_edit` and `undo_last_turn`. Use the same name in `withEditProvenance`. The tools accept edits marked `agent:{agentName}:{chat session}` and refer other edits to History.

You can undo twin moves, rotations, creations and property changes, telemetry streams, channels, alerts, REST endpoints and simulator edits. Each connected project module (Core, Telemetry, Simulator or Connector) records its own edit group for the turn. Each module also decides independently whether it can undo its part.

Check `complete` and read `summary` for changes that succeeded, were blocked or couldn't be undone. You can revisit refused edits in History. When one user runs two chats concurrently, a shared pooled connection can record an edit under the other chat.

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

**Choose who receives a command.** Camera and selection tools accept an optional `targetPresenceId`. Without it, the tool uses the sender's presence in the chat session, then their newest connected presence. If neither exists, it broadcasts to the session.

Set `askerOnlyCommands: true` to remove the target parameter and refuse a command when the sender is offline. To restrict only some sessions, provide a function such as the one below.

```typescript
createMultiplayerTools(connections, {
  askerOnlyCommands: (sessionId) => isProjectRoom(sessionId),
});
```

### 2b. createSessionTools (6 tools)

Tools for managing multiplayer sessions. Sessions scope collaboration features (chat, highlights, annotations) while keeping presence global.

```typescript
import { createSessionTools } from '@turbotwin/agent-sdk';
const tools = createSessionTools(connections);
```

| Tool | Description |
|------|-------------|
| `create_session` | Create a new session (Onboarding, Collaboration, or Review) |
| `enter_session` | Enter a session's spatial layer, optionally leaving the default |
| `leave_session` | Step out of a non-default session; the membership stays. An agent goes to no session, not to the org lobby |
| `quit_session` | Stop being a member of a session (not for a Default session, a direct message or a managed session) |
| `get_session_info` | Get details about a specific session |
| `list_my_sessions` | List all sessions the agent participates in |

### 3. createMemoryTool (1 tool)

Use `memory` to keep small text files under `/memories/` in the organization's agents module. It supports `view`, `create`, `str_replace` and `delete`. The sender and open project determine which directories the agent can access.

| Directory | About | Readable | Who may change it |
|-----------|-------|----------|-------------------|
| `/memories/user/` | the person asking | only that person, and an agent using that person's own sign-in, in the direct message between them | that person |
| `/memories/project/` | the project the person asking has open | the org's agents; shown in any conversation, while that project is open, to people who may see it | org admins, and the project's admins and writers |
| `/memories/org/` | the whole org | every member of the org and the org's agents | org admins |

```typescript
import { createMemoryTool } from '@turbotwin/agent-sdk';
const tools = [createMemoryTool(connections)];
```

**User notes.** The sender's identity determines whose notes are available. User notes are private to the one-to-one conversation between the sender and agent. A session type alone doesn't establish that relationship.

Override `BaseAgent.callerMemoryConnections()` to return connections with the sender's own identity. Use `getCallerToken` and a separate `ProjectConnectionPool` for memory, for example `acquire(personHex, { core: '', memory: '{org}-agents' }, relayedToken)`. At the start of a direct message turn, the agent waits up to five seconds. If the connection fails, the agent explains that private notes are unavailable and continues.

Removing an organization member or receiving a WorkOS membership deletion triggers deletion of their user notes. WorkOS account deletion triggers it in their mapped organization and the public organization. Failed requests retry for 24 hours. Shared project and organization notes remain.

**Project notes.** The client supplies the open project. Org Admins, Org Viewers and project members may read its notes, as may members of the organization for a public project.

If the agent can't see project roles, override `BaseAgent.canReadProject(projectId)` to check access at the start of the turn. This also covers prompt and handoff content. Pass the same check and `canWriteProject(projectId)` to `createMemoryTool(connections, { canReadProject, canWriteProject })`. The tool reuses the turn's decision and requires an explicit `true`. Without those checks, only Org Admins, Org Viewers and members visible to the agent can read project notes. Only Org Admins can change them. A refusal explains who can make the change.

**Limits and handoffs.** Each scope holds at most 20 files and 8 KiB. Relative paths allow up to 200 bytes of `A-Z a-z 0-9 . _ / -`.

- `getSystemPromptWithMemory()` adds a `## Memory` section with one fenced `<memory scope="...">` block per readable scope. Treat notes as reference data only. Empty readable scopes produce `Memory is empty.` and the prompt identifies inaccessible scopes.
- In Claude Code, `agent_memory` lets the caller read organization notes and manage their own. A `handoff_to_claude_code` bundle includes that turn's visible notes in `artifacts.memory`.

**Conversation state.** By default, LangGraph's in-process `MemorySaver` drops threads after 24 hours of inactivity. The SDK leaves a custom `checkpointer` alone. When no checkpoint exists, the SDK rebuilds context from up to 20 preceding chat messages in the session. That reconstruction excludes tool calls.

### 4. createTemporalTools (2-3 tools)

Ask about an earlier measurement, compare past values or run a history query. See [Temporal Queries](temporal-queries.md) for permissions and SQL examples.

```typescript
import { createTemporalTools } from '@turbotwin/agent-sdk';
const tools = createTemporalTools(connections, { sdkConfig });
```

| Tool | Description |
|------|-------------|
| `query_telemetry_as_of` | Point-in-time telemetry query. `streamType` is optional (looked up), a name fragment resolves to the one matching stream, and times may be relative (`"1 hour ago"`) or ISO |
| `query_property_as_of` | Point-in-time property query |
| `query_temporal` | One read-only temporal `SELECT` on the user's `core` or `telemetry` database. Registered **only** when `resolveSdkConfig` is passed, so it always runs on a per-caller token and never on the agent's own |

For a snapshot, use `AS OF <time>`. Relative times use digits, such as `10 MINUTES AGO`. The server rejects `AS OF NOW` and bare `BETWEEN`. For a range, use `BETWEEN a AND b SAMPLE n`, `BETWEEN a AND b EVERY <interval>` or `ALL BETWEEN a AND b [LIMIT n]`. Add `FOR event_time` to use measurement time. Filter large queries because `temporal:read` cannot override the row limit.

With only `sdkConfig`, queries use that configuration's token. To choose credentials per request, pass `resolveSdkConfig(kind)`. It receives `'core'` or `'telemetry'` and returns an `SdkConfig` or a reason string. A refusal returns `{ error }` to the model without sending a query.

For chat, use `createCallerTemporalConfigResolver(deps)`. It finds the caller's project and uses the relayed token from `BaseAgent.getCallerToken` to mint a short-lived `temporal:read` token for that database. If the caller, project or grant is missing, the request fails. An inactive Telemetry deployment also stops the request before minting.

Keep the minted token in memory only for that call. Never log it or show it to the model.

### 5. createReducerRegistryTools (4 tools)

Tools for searching and calling Spacetime reducers dynamically.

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

Tools for reading Spacetime tables.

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

Guide someone through the web app, find a twin by name or search the area around their camera. Pass [`resolveCallerConnections`](#follow-the-callers-open-project) to use the project they have open, even when your agent has no project connection of its own.

```typescript
import { createTurbotUiTools } from '@turbotwin/agent-sdk';
const tools = createTurbotUiTools(connections, {
  resolveCallerConnections,
  resolveSdkConfig,   // optional: enables asOf on find_twins_in
});
```

If the resolver returns `null` or a reason string, the tools refuse the read and pass along any explanation.

| Tool | Description |
|------|-------------|
| `spotlight_ui` | Dim the page and ring a webclient element to show the user where something is |
| `navigate_route` | Navigate the user's webclient to a route, for example a project's 3D viewer |
| `list_org_projects` | List the org's projects with their numeric ids |
| `search_twins` | Find twins in the caller's project by display name, twin id or model DTMI |
| `find_twins_in` | Twins inside a box, a radius or a camera's view, nearest first |
| `whats_in_my_view` | Twins inside the asker's current 3D camera view, closest to the centre first |

**Search by location.** Pass exactly one search area to `find_twins_in`.

| Area | Arguments |
|---|---|
| Bounding box | `box: { south, west, north, east }` |
| Radius | `radius: { center: { lat, lon }, meters }` or use `{ twinId }` as the center |
| Camera view | `frustum: { presenceId?, farM? }` |

For the sender’s own camera, use `whats_in_my_view`. It takes only `farM` and `limit`. The default distance reaches the ground from the camera’s height, with a minimum of 2,000 m.

Both tools use WGS84 degrees and metres. They test the origin of each placed static twin or current moving twin. A mesh can be visible even when its origin is outside the search area. To search static twins in the past, pass `resolveSdkConfig` to enable `asOf` on `find_twins_in`. Only historical calls mint a token.

**Camera freshness.** The tools read `my_session_camera_poses`. The web viewer publishes a pose when someone sends chat with the viewer open. Unreal publishes when the camera stops. With multiple clients, the most recently active one wins. Unreal normally takes priority because it streams the avatar continuously. If a pose is missing, the tool returns a message you can relay to the user.

## Multiplayer Integration

Joining multiplayer puts the agent on the online players list. [Sessions](#sessions) control who shares chat, highlights and annotations.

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
  autoJoinGeneralChat: true,      // optional, default false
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
const players = getOnlinePlayers(connections);
for (const player of players) {
  console.log(`${player.displayName} (${player.actorType})`);
}

// Get the agent's own presence ID (set after joining)
const myId = getAgentPresenceId(connections);
```

### Sessions

Presence is global. Sessions group chat, highlights, annotations and cursors. The first person to join a project creates its default session automatically.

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

Creating a non-default session also creates its chat and adds the participants in the same transaction.

## Logger

Use `Logger` for JSON logs. It serializes `BigInt` values automatically.

```typescript
import { Logger } from '@turbotwin/agent-sdk';

const logger = new Logger('info'); // 'debug' | 'info' | 'warn' | 'error'

logger.info('Agent started', { twinCount: 42 });
// {"timestamp":"2025-06-15T10:00:00.000Z","level":"info","message":"Agent started","data":{"twinCount":42}}

logger.setLevel('debug'); // Change level at runtime
```

At `warn` level, the logger skips `debug` and `info` messages.

## Configuration

Choose how the runner gets its configuration based on where the agent runs.

### 1. Config file (recommended)

Use `AgentRunner.fromConfigFile()` with a `turbotwin-agent.json`. See the [Config File Schema](#config-file-schema) section above for all fields.

### 2. SERVICE_CONFIG_JSON (platform deployments)

When deploying from **Organization → Services**, the platform injects `SERVICE_CONFIG_JSON` with the same V2 format. `fromConfigFile()` falls back to this env var automatically.

### 3. loadConfig() (low-level)

Use `loadConfig()` to read just the connection settings from environment variables.

```typescript
import { loadConfig } from '@turbotwin/agent-sdk';

const defaults = loadConfig();
// Or with overrides:
const config = loadConfig({
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbCoreModule: 'myorg-myproject-core',
});
```

### AgentConfig (loadConfig)

| Field | Env Variable | Required | Description |
|-------|-------------|----------|-------------|
| `stdbUri` | `STDB_URI` | Yes | Spacetime WebSocket URI |
| `stdbToken` | `STDB_TOKEN` | Yes | Authentication token |
| `stdbCoreModule` | `STDB_CORE_MODULE` | Yes | Core module database name |
| `stdbTelemetryModule` | `STDB_TELEMETRY_MODULE` | No | Telemetry module database name. Set it only when the project has Telemetry deployed: empty (the default) skips it |
| `stdbMemoryModule` | `STDB_MEMORY_MODULE` | No | Memory module database name |
| `stdbMultiplayerModule` | `STDB_MULTIPLAYER_MODULE` | No | Multiplayer module database name |
| `stdbProjectId` | `STDB_PROJECT_ID` | No | Default project ID |

## Example: Creating a Basic Agent

This agent checks double-precision temperature updates and asks the model for a short explanation when the value crosses 30 °C. Pick a stream measured in Celsius and adjust the example threshold to fit your data. A local check limits model calls to crossings.

In `turbotwin-agent.json`, add `"moduleTables": { "telemetry": ["primitive_telemetry_double"] }` inside `connection`. This keeps the value table subscribed. Use the setup from the [quick start](#quick-start) with the following two files.

**`src/monitor-agent.ts`**

```typescript
import { BaseAgent } from '@turbotwin/agent-sdk';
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
    return 'Summarize the reading and threshold. Do not infer the cause.';
  }

  protected getTools(): StructuredToolInterface[] {
    return [];
  }

  private unsubscribe?: () => void;

  async start(): Promise<void> {
    this.initialize();
    this.running = true;
    const readings = this.connections.telemetry.db.primitiveTelemetryDouble;
    const onUpdate: Parameters<typeof readings.onUpdate>[0] = (_ctx, before, row) => {
      if (row.streamName !== 'temperature' || before.value >= 30 || row.value < 30) return;
      this.recordActivity();
      void this.report(row.streamId, row.value).catch(err => this.recordError(err));
    };
    readings.onUpdate(onUpdate);
    this.unsubscribe = () => readings.removeOnUpdate(onUpdate);
  }

  private async report(streamId: bigint, value: number) {
    const response = await this.agent!.invoke(
      {
        messages: [
          new SystemMessage(this.getSystemPromptWithMemory()),
          new HumanMessage(`Stream ${streamId} reached ${value} °C. Threshold: 30 °C.`),
        ],
      },
      { configurable: { thread_id: this.generateThreadId(String(streamId)) } },
    );
    console.log(response.messages.at(-1)?.content);
  }

  async stop(): Promise<void> {
    this.unsubscribe?.();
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

Run `npx tsx src/index.ts`. With an existing `temperature` stream, send a value below 30 followed by a value at or above 30. Check the console for a response. Inserts and readings that stay above the threshold won't trigger another call.

See `examples/hello-agent/` in the SDK for a project with a Dockerfile. CI builds and pushes the image. Use **Organization → Services** to start, stop and update the service. Store `OPENAI_API_KEY` in **Secrets** (`update_service_secrets` on `RegisteredService`).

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

- Use `getSystemPromptWithMemory()` for caller context, notes and the current time.
- Reuse the same `generateThreadId` input within one conversation. Give separate conversations distinct IDs.
- The response includes the full message history. Read the last message for the reply.
- For streaming replies, `queryStream()` filters out raw tool output.
