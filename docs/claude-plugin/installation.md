# Claude Code Plugin Installation

Connect Claude Code to TurboTwin to explore a project, build a twin graph or [place a 3D model from a prompt](model-from-prompt.md). Claude can read and change data with your account's permissions. Check the selected organization and project before making edits.

The plugin includes a prebuilt MCP server, commands, skills and agents. If you use Codex or Antigravity, follow [MCP Server Setup](../mcp-server/setup.md) instead.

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

2. **Enable auto-update.** This marketplace starts with updates off. Open `/plugin` and select **Marketplaces > turbotwin > Enable auto-update** so your tools stay in sync with your instance. Alternatively, merge the settings below into `~/.claude/settings.json`.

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

After sign-in, read the first line to confirm the server and profile. Each extra action line suggests a fix. If you see none, continue to the [first session](#quick-start-workflow).

| Action line about | What to do |
|-------------------|------------|
| Auto-update is off | Enable it (step 2 above), or update by hand (below). |
| The plugin catalog has not refreshed for a while | Update by hand, and check your git credential for github.com: without one, background updates fail silently. |
| A newer release exists | Update by hand, or wait for auto-update and run `/reload-plugins`. |
| Schema drift on a module | The plugin and server disagree about a table. Refresh the catalog and update the plugin, or pull your source checkout. If you're up to date, check with your admin for a pending module update. If the server is ahead, you'll need the next plugin release. |

## Updating by hand

```bash
claude plugin marketplace update turbotwin
claude plugin update turbotwin@turbotwin
```

Then run `/reload-plugins` in any running session. Auto-update does the same in the background, within a few minutes of starting a session; a running session keeps the old copy until `/reload-plugins`.

## Removing old copies

If you previously configured the server by hand, check for duplicates with `claude mcp list`. Look for an old `turbotwin` entry that uses `dist/`, `npx` or a vendored SDK path. Keep the plugin's own server.

For a manual user or local entry, run the matching command. For a project entry, remove only that entry from the project's `.mcp.json`.

```bash
claude mcp remove turbotwin -s user
claude mcp remove turbotwin -s local
```

The plugin includes the TurboTwin instructions that earlier installations copied into the project root. Retire those copies after saving any custom guidance.

## Team repositories

To give every contributor of a repository the plugin, commit the settings snippet from step 2 in `<repository root>/.claude/settings.json`. Claude Code offers to install the plugin once a contributor trusts the folder. Each contributor then runs `/tt-login --url <your instance URL>` once.

## Headless and CI

- Install the plugin in a setup step with the two commands from step 1, or pre-seed it into the image with `CLAUDE_CODE_PLUGIN_SEED_DIR` (see the Claude Code plugin documentation). A seeded plugin does not auto-update: the image is the version.
- Authenticate with a service token instead of a login. In the environment of the Claude Code process, set the `.env` block that **Organization → Services** shows for the token: `STDB_TOKEN`, `STDB_URI` (your server, `wss://…`), `STDB_ORG` and `STDB_PROJECT`. [MCP server configuration](../mcp-server/setup.md#configuration) lists every variable, including database names as an alternative to `STDB_ORG` and `STDB_PROJECT`; see also [Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents).
- The MCP server reads no `.env` file. Only the process environment counts.

## Available Commands

Type these commands in Claude Code. Run `/tt-help` to see which commands your version includes.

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

Claude picks a skill based on your request. You can also ask for one by name.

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

Choose `data-explorer` to investigate a project without changing it. Choose `twin-builder` to create or update data.

| Agent | Description | Tools |
|-------|-------------|-------|
| `data-explorer` | Read-only agent for exploring and querying twin data. Useful for answering questions about the current state of your digital twin environment without making changes. | `list_tables`, `get_table_info`, `query_table`, `search_tables`, `get_connection_status`, `query_temporal` |
| `twin-builder` | Guided agent for building digital twin environments end-to-end. Can create models, twins, relationships, telemetry streams, and verify the result. | The data-explorer tools plus `search_reducers`, `get_reducer_info`, `call_reducer`, `list_module_reducers` |

In Claude Code the plugin's MCP tools are named `mcp__plugin_turbotwin_turbotwin__<tool>`, for example `mcp__plugin_turbotwin_turbotwin__query_table`. Use that form in permission rules and in your own agents' `tools:` lists.

## Turbot handoff and agent memory

Paste the `/handoff <id>` line from Turbot into Claude Code. Claude claims the conversation and reads the attached notes for your organization and current project. A handoff from a direct message can also include your personal notes.

Ask Claude to “remember this for Turbot” to update your own notes under `/memories/user/`. The `agent_memory` tool also lets you read organization notes. Change organization and project notes through Turbot, which checks your role. Claude Code keeps its own memory files separate.

## Claude Code UI

The UI works in the terminal and the Code tab of the Claude desktop app when plugin hooks are available and you trust the folder. Without hooks you can still use the server and standard commands.

**Start with read access.** If the status line shows `TT paused · /tt-ui-setup`, run `/tt-ui-setup`. Choose **Show only** to inspect the proposed permission rules or approve an edit to `~/.claude/settings.json`.

| Permission | What Claude can do without asking |
|---|---|
| **Reads** (recommended) | Refresh the UI every five seconds and call the allowed read tools. |
| **Everything** | Call every TurboTwin tool, including writes and account or project switches. |

The timer only uses allowed read tools. Buttons such as **Ack newest** and **Undo** need no standing rule. Claude Code asks once per press in the default modes. Auto mode runs the action. If a call is refused, check `/tt-ui-setup`.

| To… | Use… |
|---|---|
| Check connectivity | The status line shows `TT <host> · N/M modules`, plus `auth` or `schema drift` when needed. |
| Change where Claude works | Choose **Change** above the prompt, `/tt-where` or `/tt-switch`. Pick a profile, org and project. Use **Add platform account…** or `/tt-sign-in [profile] [--url <your instance URL>]` for a new sign-in. |
| Locate your viewer | A `●` marks your open viewer. The band above the prompt warns if it's in another project and shows the focused twin and twins mentioned by tools this turn. |
| Inspect a twin | Choose **Fly to**, **Orbit**, **Highlight** or **Stop**. In the Claude Code UI, camera calls without a target move only your own viewer. Explicit targets pass through. |
| Review changes | Open **Show** or `/tt-edits` to see your edits and their **Undo** controls. |
| Watch live readings | Run `/tt-watch <stream name>` for a sparkline and `/tt-unwatch [name]` to stop. |
| Review alerts | Read unacknowledged alerts above the prompt. **Ack newest** acknowledges the most recent one. |

**Switching organizations changes the saved profile.** Other sessions stay in their original organization until their tokens expire. To follow the switch, use `switch_login_profile` with the same profile name in each session. To work in two organizations at once, use [separate profiles](../authentication.md#login-profiles).

The UI shows `query_table` results in a compact table and requires `get_reducer_info` before `call_reducer` for each reducer in a session.

## Quick Start Workflow

1. Run `/tt-status`, check the target and use `/tt-explore` to inspect the project.
2. Try a read first. Ask “Which thermostats are in this project, and which rooms are they linked to?” Use `/tt-query` for current data or `/tt-snapshot` for a specific time.
3. In a test project, import a DTDL file with `/tt-import-model`. Run `/tt-create-twin` for a room and a thermostat, then `/tt-create-hierarchy` to connect them.
4. Use `/tt-telemetry` to send a reading. Ask Claude to show the latest reading and its timestamp.

You can also describe the result in one prompt.

```text
Check my current organization and project. Plan a building with three
floors, two rooms on each floor and a thermostat in each room. Reuse
existing models where possible. Show me the proposed IDs and links.
Wait for approval before writing. Then verify the six room-to-thermostat
links and report any missing readings.
```

## MCP Tools Reference

See the [MCP Server Setup](../mcp-server/setup.md#tools-reference) guide for the tools with their parameters and examples. These are the most common tools.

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

For a first sign-in, run `/tt-login --url <your instance URL>`. To resume an existing profile, run `/tt-login <profile>`. If the login has expired or `switch_org` needs fresh authorization, Claude can start the sign-in flow. Confirm the matching code in your browser.

### Commands not available

Run `/plugin` and check that `turbotwin@turbotwin` is installed and enabled, then `/reload-plugins`.
