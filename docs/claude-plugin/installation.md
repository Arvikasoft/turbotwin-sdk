# Claude Code Plugin Installation

The TurboTwin plugin for Claude Code gives Claude read/write access to your TurboTwin platform account. It bundles the TurboTwin MCP server (prebuilt, nothing to build or install from npm) together with slash commands, skills and agents for digital twin work.

## Prerequisites

- **Claude Code**
- **Node.js 22+** on your `PATH` (the bundled MCP server runs on it)
- **On Windows: [Git for Windows](https://git-scm.com/download/win)**. Claude Code's Bash tool runs in its Git Bash, and `/tt-login`, `/tt-status` and `/tt-logout` run shell steps through that tool.
- **Read access to the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK)**, which hosts the plugin marketplace
- **A git credential for github.com that doesn't prompt**, so background updates can fetch the marketplace. For example `gh auth login` followed by `gh auth setup-git`, or any credential helper that already holds a github.com login.

## Install

1. Add the marketplace and install the plugin:

   ```bash
   claude plugin marketplace add Arvikasoft/TurboTwin-SDK
   claude plugin install turbotwin@turbotwin
   ```

2. **Turn on auto-update. Do not skip this step: auto-update is off by default for this marketplace.** Without it your plugin stays on the version you installed while your instance gets updates. `/tt-status` says when it is off. In Claude Code: `/plugin` > **Marketplaces** > **turbotwin** > **Enable auto-update**. Or put this in your user settings (`~/.claude/settings.json`):

   ```json
   {
     "extraKnownMarketplaces": {
       "turbotwin": {
         "source": { "source": "github", "repo": "Arvikasoft/TurboTwin-SDK" },
         "autoUpdate": true
       }
     },
     "enabledPlugins": { "turbotwin@turbotwin": true }
   }
   ```

3. Log in to your platform account:

   ```
   /tt-login --url <your instance URL>
   ```

   It prints a sign-in URL and a code and opens your browser on a confirmation page. The login is saved as a login profile and the MCP server picks it up automatically. See [Login Profiles](../authentication.md#login-profiles).

4. Check that everything is connected:

   ```
   /tt-status
   ```

   The first line names the running version, your platform account's server and your login profile, for example `TurboTwin MCP 0.3.0 (<commit>), https://<your server>, profile <name>`, or `not logged in`.

## What the /tt-status action lines mean

`/tt-status` (and the end of `/tt-login`) relays one line per thing you should act on. No lines means nothing to do.

| Action line about | What to do |
|-------------------|------------|
| Auto-update is off | Enable it (step 2 above), or update by hand (below). |
| The plugin catalog has not refreshed for a while | Update by hand, and check your git credential for github.com: without one, background updates fail silently. |
| A newer release exists | Update by hand, or wait for auto-update and run `/reload-plugins`. |
| Schema drift on a module | This plugin version and the module on your instance disagree about some tables. The line names the fix: a newer plugin exists (update), you run a source checkout (update it), or you run the newest plugin (after a stale catalog, it says to refresh the marketplace first). In the last case the module on your instance changed after this release, and the next plugin release fixes it: there is nothing to do locally. If your platform admin holds module updates, the instance can be older instead: ask them to apply the pending update. |

## Updating by hand

```bash
claude plugin marketplace update turbotwin
claude plugin update turbotwin@turbotwin
```

Then run `/reload-plugins` in any running session. Auto-update does the same in the background, within a few minutes of starting a session; a running session keeps the old copy until `/reload-plugins`.

## Removing old copies

Earlier guides configured the MCP server by hand. An old entry starts a second, outdated server next to the plugin's, so remove it:

```bash
claude mcp list
claude mcp remove turbotwin -s <scope>
```

Remove every `turbotwin` entry that runs a `dist/` path, `npx`, or a path inside a vendored SDK checkout; `<scope>` is `user`, `project` or `local`, as `claude mcp list` shows. A project-scope entry lives in that project's `.mcp.json`: delete it there. Also delete any TurboTwin instructions file you copied into a project root earlier; the plugin ships that knowledge itself.

## Team repositories

To give every contributor of a repository the plugin, commit the settings snippet from step 2 in `<repository root>/.claude/settings.json`. Claude Code offers to install the plugin once a contributor trusts the folder. Each contributor then runs `/tt-login --url <your instance URL>` once.

## Headless and CI

- Install the plugin in a setup step with the two commands from step 1, or pre-seed it into the image with `CLAUDE_CODE_PLUGIN_SEED_DIR` (see the Claude Code plugin documentation). A seeded plugin does not auto-update: the image is the version.
- Authenticate with a service token instead of a login. In the environment of the Claude Code process, set the `.env` block that **Organization → Services** shows for the token: `STDB_TOKEN`, `STDB_URI` (your server, `wss://…`), `STDB_ORG` and `STDB_PROJECT`. [MCP server configuration](../mcp-server/setup.md#configuration) lists every variable, including database names as an alternative to `STDB_ORG` and `STDB_PROJECT`; see also [Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents).
- The MCP server reads no `.env` file. Only the process environment counts.

## Available Commands

Commands are slash commands you can type in Claude Code to trigger guided workflows. `/tt-help` lists the ones your installed version has.

| Command | Description |
|---------|-------------|
| `/tt-login` | Log in, or switch login profile |
| `/tt-logout` | Remove a saved login profile |
| `/tt-status` | Show version, auth, connections and table statistics |
| `/tt-org` | Switch to another org of your platform account |
| `/tt-project` | Switch to another project in the current org |
| `/tt-help` | List the commands and summarize the MCP tools |
| `/tt-create-twin` | Interactive wizard to create a digital twin with properties |
| `/tt-create-hierarchy` | Build a parent-child twin hierarchy with relationships |
| `/tt-import` | Import a tabular file (CSV/XLSX/JSON) into the twin graph — Claude authors the column mapping, validates, applies with receipts and undo |
| `/tt-import-model` | Import DTDL models from a JSON file (v2, v3, or v4) |
| `/tt-explore` | Browse twins, relationships, properties, and models interactively |
| `/tt-query` | Natural language queries against your twin data |
| `/tt-telemetry` | Create streams, send readings, or view telemetry data |
| `/tt-simulate` | Configure and run telemetry simulations |
| `/tt-snapshot` | Query point-in-time historical state using temporal queries |
| `/tt-export` | Export twins, relationships, and properties to JSON or CSV |
| `/tt-chat` | Send messages and query chat history |
| `/tt-presence` | Check and manage multiplayer presence |
| `/tt-my-user` | Show your sign-in and your org and project roles |
| `/tt-ui-setup` | Add the allow rules the [Claude Code UI](#claude-code-ui) needs to refresh |
| `/tt-where` (or `/tt-switch`) | Open the target pane: pick the platform account, org and project Claude works in (UI) |
| `/tt-sign-in [profile] [--url <your instance URL>]` | Sign in inside the target pane (UI) |
| `/tt-edits` | Show your edits this session, each with **Undo** (UI) |
| `/tt-watch <stream name>` / `/tt-unwatch [name]` | Watch a telemetry stream in the Telemetry pane, or stop (UI) |

Commands marked (UI) exist only where the [Claude Code UI](#claude-code-ui) loads.

## Available Skills

Skills provide Claude with deep domain knowledge for specialized tasks. They are activated automatically when relevant, or you can reference them directly.

| Skill | Description |
|-------|-------------|
| `dtdl-models` | DTDL model authoring, validation, and import (v2/v3/v4, v4 default). Covers interface definitions, properties, telemetry, relationships, components, and the DTMI naming convention. |
| `twin-management` | Creating, updating, and querying digital twins and their properties. Covers twin lifecycle, property updates, and bulk operations. |
| `telemetry-patterns` | Telemetry stream creation, data ingestion, and querying. Covers stream types (double, string, integer, boolean, float, long, complex), event time vs system time, and data flow patterns. |
| `temporal-queries` | Time-travel SQL queries for historical data. Covers AS OF (point-in-time), BETWEEN (time ranges), SAMPLE (downsampling), EVERY (interval sampling), and event-time queries. |
| `graph-patterns` | Common twin graph hierarchies and relationship patterns. Covers building-floor-room hierarchies, factory layouts, and graph traversal strategies. |
| `data-import-export` | Bulk import and export workflows for DTDL models, twins, relationships, and telemetry. Covers JSON import, graph import, CSV export, and migration patterns. |
| `tt-auth` | Authentication and login profiles. Covers login/logout, token resolution, refresh, and troubleshooting auth issues. |
| `build-app` | Building an app, script or AI agent on your live twins with the TypeScript SDK, the Python SDK, the agent SDK and the MCP server. Covers invite-only access, picking the SDK, tokens, and an `AGENTS.md` template (`templates/AGENTS.md`) for your own app repo. |
| `asset-convert` | Converting 3D files (IFC, USD, FBX, OBJ, STL, glTF) to web-ready GLB with the cloud conversion service. Covers upload, queueing a conversion, progress and the result metadata. |
| `model-from-prompt` | Making a simple 3D model from a description or a reference image, then uploading it, linking it to a twin and placing the twin. Covers the model script, the checks and the placement. See [Make a 3D Model from a Prompt](model-from-prompt.md). |
| `agent-handoff` | Picking up a conversation that a TurboTwin agent handed off to Claude Code (`/handoff <id>`). Covers reading the handoff bundle and continuing the work. |

## Available Agents

Agents are sub-agents that Claude can delegate to for specific task types.

| Agent | Description | Tools |
|-------|-------------|-------|
| `data-explorer` | Read-only agent for exploring and querying twin data. Useful for answering questions about the current state of your digital twin environment without making changes. | `list_tables`, `get_table_info`, `query_table`, `search_tables`, `get_connection_status`, `query_temporal` |
| `twin-builder` | Guided agent for building digital twin environments end-to-end. Can create models, twins, relationships, telemetry streams, and verify the result. | The data-explorer tools plus `search_reducers`, `get_reducer_info`, `call_reducer`, `list_module_reducers` |

In Claude Code the plugin's MCP tools are named `mcp__plugin_turbotwin_turbotwin__<tool>`, for example `mcp__plugin_turbotwin_turbotwin__query_table`. Use that form in permission rules and in your own agents' `tools:` lists.

## Turbot handoff and agent memory

- When Turbot hands a conversation to Claude Code, it shows a `/handoff <id>` line. Run it in Claude Code: Claude fetches the bundle, claims it and continues the work. The bundle carries the notes Turbot could use in that chat: the org's, the open project's and, from a direct message, yours. Claude reads them first, as reference data.
- `agent_memory` reads and changes the notes the org's agents keep (what Turbot remembers). You read the org notes, and read and change your own notes under `/memories/user/`, for example by asking Claude to "remember this for Turbot". Org and project notes change through Turbot, which checks your role.
- Agent memory is separate from Claude Code's own memory. Claude never copies its own memory files into it.

## Claude Code UI

The plugin also puts TurboTwin into Claude Code's own interface:

- **Status line:** `TT <host> · N/M modules`, plus `auth` or `schema drift` when they apply. The band's TT row shows the account, org and project.
- **A band above the prompt:**
  - your viewer's focused twin, with **Fly to**, **Orbit**, **Highlight** and **Stop**, and a row of the twins Claude's calls named this turn;
  - where Claude works (`account › org › project`), with **Change**, and a note when your viewer is open in another project;
  - unacknowledged alerts, with **Ack newest**;
  - your edits this session, with **Show**.
- **Target pane** (`/tt-where`, `/tt-switch`): pick the platform account (your login profiles, or **Add platform account…**), the org and the project; `●` marks where a viewer of yours is open. Changing the org moves the whole login profile, so other sessions on it move too. `/tt-sign-in [profile] [--url <your instance URL>]` signs in inside the same pane.
- `/tt-edits` lists your edits with **Undo**; `/tt-watch <stream name>` opens a Telemetry pane with a sparkline per stream, and `/tt-unwatch [name]` stops it.
- `query_table` results draw as a compact table.
- **Guards:** a camera call of Claude's that names no target moves only your own viewer (a call that names one passes as given), and `call_reducer` is refused until `get_reducer_info` has found that reducer in the session.

It needs a Claude Code version with plugin hooks (early access, on by default in current versions), and works in the terminal and in the Code tab of the Claude desktop app. Without plugin hooks, or in a folder you have not trusted yet, the UI is absent and the rest of the plugin works unchanged.

**Permissions:** the UI refreshes every 5 seconds, and only through read tools that an allow rule lets run without asking, so it never opens a permission dialog on a timer. Until you add the rules the status line reads `TT paused · /tt-ui-setup`. Run `/tt-ui-setup` and choose **Reads** (recommended: read tools only) or **Everything** (every TurboTwin tool, so Claude also changes twin data and switches without asking). Claude adds the rules to `~/.claude/settings.json` after you approve the edit, or prints them with **Show only**. The rules also let Claude call those tools without asking. Buttons and picks that change something (the camera, the account, org and project switches, **Ack newest**, **Undo**) are tool calls that carry your press: they need no rule, Claude Code asks once per press in the default modes, and auto mode runs them. A refused call says to run `/tt-ui-setup`.

## Quick Start Workflow

Once installed and logged in, here is a typical first session:

1. **Check status**: `/tt-status` -- verify connections are healthy
2. **Explore existing data**: `/tt-explore` -- see what twins, models, and data already exist
3. **Import models**: `/tt-import-model` -- import DTDL model definitions from a JSON file
4. **Create twins**: `/tt-create-twin` -- create twin instances from your models
5. **Build hierarchy**: `/tt-create-hierarchy` -- connect twins with relationships
6. **Add telemetry**: `/tt-telemetry` -- set up telemetry streams and send readings
7. **Query data**: `/tt-query` -- ask natural language questions about your twin data
8. **View history**: `/tt-snapshot` -- query historical state at any point in time

You can also interact conversationally. For example:
- "Show me all twins of type Thermostat"
- "What was the temperature in room-1 yesterday at 3pm?"
- "Create a building with 3 floors, each with 2 rooms and a thermostat"
- "Export all twins and relationships to JSON"

## MCP Tools Reference

See the [MCP Server Setup](../mcp-server/setup.md#tools-reference) guide for the tools with their parameters and examples. A representative slice:

| Tool | Purpose |
|------|---------|
| `search_reducers` | Find write operations by keyword |
| `get_reducer_info` | Get parameter details for a reducer |
| `call_reducer` | Execute a write operation |
| `list_module_reducers` | Browse all reducers in a module by category |
| `list_tables` | List all tables with their fields |
| `get_table_info` | Get table schema and fields |
| `query_table` | Query table rows with filters, sorting, and pagination |
| `search_tables` | Full-text search across all tables |
| `get_connection_status` | Version, login and module connection health |
| `agent_memory` | Read the org agents' notes; read and change your own |
| `query_temporal` | Time-travel SQL queries (AS OF, BETWEEN, SAMPLE) |

## Troubleshooting

### `node` not found

The MCP server does not start, and `/mcp` shows `turbotwin` as failed. Install Node.js 22 or newer so that `node` is on the `PATH` of the shell Claude Code starts from, then restart Claude Code. Check with `node --version`.

### Updates never arrive

Background updates fetch the marketplace with git. Without a stored github.com credential they fail silently and keep the old copy; `/tt-status` then reports that the catalog has not refreshed. Set up a credential (`gh auth login`, then `gh auth setup-git`) and update by hand once.

### The marketplace is not found

`claude plugin marketplace update turbotwin` cannot find the repository, or finds no marketplace in it, although you have read access. Your marketplace entry names an address that the repository no longer has. Remove the entry, add it again, and install the plugin again:

```bash
claude plugin marketplace remove turbotwin
claude plugin marketplace add Arvikasoft/TurboTwin-SDK
claude plugin install turbotwin@turbotwin
```

If a settings file has an `extraKnownMarketplaces` entry for `turbotwin` (see Install, step 2), set its `repo` to the same address.

### "TurboTwin needs a login…"

No login profile is saved yet, or its login ended. Run the `/tt-login` command the message names. When a saved profile's login has ended, or `switch_org` needs a fresh login, Claude can start it for you: you confirm the code in the browser. A first login to an instance (`--url`) still waits for you. The first login on a machine is `/tt-login --url <your instance URL>`; after that `/tt-login <profile>` restores a profile, and it opens a browser only when its login has ended.

### Commands not available

Run `/plugin` and check that `turbotwin@turbotwin` is installed and enabled, then `/reload-plugins`.
