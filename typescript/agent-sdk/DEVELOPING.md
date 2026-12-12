# Developing the Agent SDK

For developers working **on** the Agent SDK itself. Paths in this file are relative to this package folder. This file stays out of the npm package; the README is the public guide.

## Where things live

```
./
├── src/
│   ├── base-agent.ts          # BaseAgent, tool selection, streaming
│   ├── message-history.ts     # Pure history helpers: prepareMessages, repairDanglingToolCalls, token tiers
│   ├── thread-compaction.ts   # Background per-thread compaction summaries (BaseAgent delegates to it)
│   ├── chat-subscription.ts   # Incoming chat filters and own-message id capture (BaseAgent delegates to it)
│   ├── agent-runner.ts        # AgentRunner, start/stop, reconnect orchestration
│   ├── config-file.ts         # turbotwin-agent.json loader + SERVICE_CONFIG_JSON fallback
│   ├── multiplayer.ts         # joinMultiplayer, getAgentPresenceId, session helpers
│   ├── health-server.ts       # /health and / HTTP probes
│   ├── working-memory.ts      # in-process K-V store with TTL
│   ├── logger.ts              # JSON structured logger
│   └── tools/                 # One file per factory
│       ├── twin-tools.ts
│       ├── multiplayer-tools.ts      # also exports createSessionTools
│       ├── memory-tool.ts            # createMemoryTool + the prompt's memory section
│       ├── temporal-tools.ts
│       ├── reducer-registry.ts
│       ├── table-registry.ts
│       ├── connection-tools.ts
│       ├── chat-history-tools.ts
│       ├── turbot-ui-tools.ts        # createTurbotUiTools (spotlight/navigate the webclient)
│       └── index.ts                  # Re-exports — add new factories here
└── examples/hello-agent/      # Runnable smoke test for local changes
```

`package.json` takes `@turbotwin/sdk` through a `file:` link to the SDK package folder next to this one.

## Tool factory conventions

Each factory follows the same shape. When adding a new tool to an existing factory (or creating a new factory), stay consistent:

```typescript
import { tool } from '@langchain/core/tools';
import { z } from 'zod';

const myTool = tool(
  async ({ twinId, limit }) => {
    try {
      const rows = /* ... SDK call or db.table.iter() ... */;
      return safeJson({ count: rows.length, rows });
    } catch (error) {
      return `Failed: ${error}`;
    }
  },
  {
    name: 'my_tool',                              // snake_case
    description: 'Short action-oriented summary.',// starts with a verb
    schema: z.object({
      twinId: z.string().describe('The twin ID'),
      limit: z.number().optional().nullable().default(20).describe('Max rows'),
    }),
  },
);
```

Checklist when adding a tool:

- **Name** — snake_case (`query_telemetry_as_of`, not `queryTelemetryAsOf`). Fields inside the schema stay camelCase (matches SDK convention).
- **Description** — one sentence, verb-first. The planner only gets the first `PLANNER_CATALOG_CHARS` (250) of it, so lead with the action and put the *why you'd pick this tool* clause early — anything past the cut cannot influence whether the tool is ever offered. The main model does receive the full text.
- **Schema** — every field needs a `.describe()` string; that's what the LLM sees at plan time.
- **Optional fields** — use `.optional().nullable()` (LLMs sometimes emit `null`; Zod will reject a pure `.optional()` on `null`). Add `.default(...)` where sensible.
- **Enums** — prefer `z.enum([...])` over `z.string()` whenever the set is closed; the planner makes better decisions from concrete enum lists.
- **Return value** — always a string. For structured data use `safeJson(obj)` (BigInt-safe). For user-facing summaries, return plain text. Never throw — catch and return an error string with enough context for the LLM to recover.
- **BigInt** — tool arguments arrive as strings (not BigInts) because LLMs can't emit BigInt literals. Convert at call site: `BigInt(sessionId)`. Return BigInts via `safeJson` or `.toString()`.
- **Core tool list** — if the new tool belongs in `getCoreToolNames()` (always-on rather than planner-selected), update the default list in `base-agent.ts`.

## Running locally

In this package folder:

```bash
npm run build              # vp pack → dist/
npm test                   # Vitest
npm run lint               # vp check: the Oxfmt check and Oxlint (`npx vp fmt` formats)
npm run typecheck          # tsc (TypeScript 7)
```

The build, lint and tests run Vite+, which needs Node.js `^22.18 || ^24.11 || >=26`.

For an end-to-end smoke test, point the example at a live Spacetime server:

```bash
cd examples/hello-agent
# Edit turbotwin-agent.json with your instance URL, a valid service token and org
npm install
npx tsx src/index.ts
```

The hello-agent binds only the twin and multiplayer tool factories, so it exercises the runner + connections path with little else on top. It's the fastest loop for reproducing connection-related issues.
