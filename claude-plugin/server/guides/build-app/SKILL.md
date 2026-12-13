---
name: build-app
description: Use when the user wants to build an app, script, dashboard, service or AI agent on their live TurboTwin twins with the TypeScript SDK, the Python SDK, the agent SDK or the MCP server, or asks how to get access, which SDK to pick or how to wire a token. Also use to drop an AGENTS.md / CLAUDE.md into the user's own app repo.
---

# Build an app on live twins

## Access comes first: invite-only

The [documentation](https://www.turbotwin.cloud/docs/) is public. Connecting to a development project requires an invitation.

- There is no self-serve sign-up, no API-key page and no free sandbox. Never tell the user they can create an account, an org or a token on their own.
- Without access, the user requests it from the TurboTwin platform team (**Request a demo** on www.turbotwin.cloud). The team creates the organization and invites its first admin. The org admin then invites users and adds them to projects.
<!-- registry: build-app -->
- The TypeScript packages are on the public npm registry (`@turbotwin/sdk`, `@turbotwin/agent-sdk`). Installing them needs no token. The steps, and the `spacetimedb` line for generated bindings: [Install the SDK Packages](https://www.turbotwin.cloud/docs/typescript/packages/). The Python SDK is `turbotwin` on PyPI.
<!-- /registry -->
- Never invent an instance URL, an org, a project or a token. Ask the user, or read `get_connection_status` when this plugin is logged in.

## Pick the path

| The user wants to... | Use | Doc |
|---|---|---|
| Explore data, make one-off changes, prototype before code | The MCP tools of this plugin | [MCP server](https://www.turbotwin.cloud/docs/mcp-server/setup/) |
| A Node.js app, a service or a web backend | TypeScript SDK `@turbotwin/sdk` | [TypeScript SDK](https://www.turbotwin.cloud/docs/typescript/getting-started/) |
| A browser app where people sign in | `@turbotwin/sdk` + WorkOS AuthKit | [Browser client](https://www.turbotwin.cloud/docs/typescript/browser-client/) |
| Scripts, notebooks, bulk imports, pandas, polling monitors | Python SDK `turbotwin` | [Python SDK](https://www.turbotwin.cloud/docs/python/getting-started/) |
| An AI agent that reads and changes twins, deployed as a container | Agent SDK `@turbotwin/agent-sdk` (LangGraph, OpenAI) | [Agent SDK](https://www.turbotwin.cloud/docs/typescript/agent-sdk/) |
| A container with no AI (simulator, connector, worker) | `@turbotwin/sdk/service` | [Service containers](https://www.turbotwin.cloud/docs/guides/service-containers/) |

The client SDKs are **TypeScript and Python**. There is no Rust client SDK for customers: never suggest one.

## Explore with MCP, then write code

Use this plugin's tools to learn the real schema before you write SDK code:

1. `list_tables` / `get_table_info` / `query_table` show the tables and real rows.
2. `search_reducers` → `get_reducer_info` show a write's exact name and parameters. Never guess a reducer name or its parameters.
3. Write the SDK call with the same names and parameters.

The domain skills cover the data model: `dtdl-models`, `twin-management`, `graph-patterns`, `telemetry-patterns`, `temporal-queries`.

## Tokens

| App shape | Token |
|---|---|
| Browser app, people sign in | WorkOS PKCE with the platform's WorkOS client id. The platform team gives the client id and registers the redirect URI, sign-out URI and web origin. An app's own WorkOS environment is refused. |
| Headless app, service, agent, CI | A **service token**: the org admin registers the service in **Admin > Services**. Its **Connection Details** dialog gives `STDB_URI`, `STDB_TOKEN`, `STDB_ORG`, `STDB_PROJECT`. |
| Python script or notebook | `turbotwin login`, or a token in `TT_TOKEN` |
| A script or a local prototype that runs as you | Your own sign-in token. `tt-token`, a command of the MCP server package, prints it: `npx -y -p @turbotwin/mcp-server tt-token` (Claude Code plugin: the `tt-auth` skill has the command). Put it in `STDB_TOKEN` or `TT_TOKEN` for one run. It is short-lived, so ask again for each run and never store it. |

- Keep a token in an environment variable or a secret store. Never commit it.
- Never read, copy or print `~/.turbotwin/profiles.json`. It holds single-use refresh tokens.
- History over HTTP (`AS OF`, `BETWEEN`) needs the database owner or a scoped token (an **External reader** token). A person's own sign-in token is refused.

## Database names

| Level | Pattern | Example |
|---|---|---|
| Project | `{org}-{project}-{type}` | `acme-plant-core`, `acme-plant-telemetry` |
| Org | `{org}-{type}` | `acme-org`, `acme-mp`, `acme-agents`, `acme-assets` |

## Minimal code

TypeScript (`@turbotwin/sdk`):

```typescript
import { ConnectionManager, TableRegistry } from '@turbotwin/sdk';

const { STDB_URI, STDB_TOKEN, STDB_ORG: org, STDB_PROJECT: project } = process.env;
const manager = new ConnectionManager({
  stdbUri: STDB_URI!,                      // wss://<your instance>
  stdbToken: STDB_TOKEN!,
  stdbCoreModule: `${org}-${project}-core`,
  stdbTelemetryModule: '', // '' skips a database; see below
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
});
const connections = await manager.connect();
const twins = new TableRegistry(connections).queryTable('digitalTwin');
await connections.core.reducers.addTwin({ twinData: { twinId: 'pump-01', dtmi: 'dtmi:com:example:Pump;1' } }); // object params
```

A new project has only its Core database. Set `stdbTelemetryModule` to `${org}-${project}-telemetry` only when the project has Telemetry: its org `module_deployment` row is Active (`deployedOptionalModules` reads it from the `{org}-org` connection, so also set `stdbOrgModule` (`${org}-org`)). A name for a database that does not exist makes `connect()` fail and retry. Set `stdbMultiplayerModule` (`${org}-mp`) for presence and chat, and `stdbMemoryModule` (`${org}-agents`) only for agent memory.

Python (`turbotwin`):

```python
import turbotwin

conn = turbotwin.connect(org="acme", project="plant", server="https://<your instance>")
conn.reducers.add_twin(twin_data={"twin_id": "pump-01", "dtmi": "dtmi:com:example:Pump;1"})  # keyword args
df = conn.sql("SELECT * FROM digital_twin").to_pandas()
```

Agent SDK: start from the Quick Start of the agent SDK doc (`turbotwin-agent.json` + `AgentRunner`).

## Rules that bite

- **Reducer calls take one object** (TypeScript) or keyword arguments (Python). `addTwin(twinId, dtmi)` with positional arguments fails without an error.
- **Table names are snake_case on the wire** (`digital_twin`) in SQL and subscriptions.
- **BigInt fields** (stream ids, timestamps) come back as strings in JSON results.
- **Python `watch()` polls `/sql`**, at most once a second. Each poll spends the org's energy budget, so stop a loop that nobody reads.
- **Agent SDK:** pin `@langchain/core` and `@langchain/langgraph` to the versions the SDK declares. Two copies of `@langchain/core` break tool typing.
- **History:** a query reaches back to any moment since the data was written, but not past the database's retention floor. Never promise "forever".

## Add an AGENTS.md to the user's repo

When the user starts an app repo, offer the template `templates/AGENTS.md` of this plugin (`${CLAUDE_PLUGIN_ROOT}/templates/AGENTS.md`). Copy it to the repo root and fill in the instance URL, org and project. For Claude Code, add a `CLAUDE.md` with the line `@AGENTS.md`.
