# TurboTwin plugin for Claude Code

Gives Claude read/write access to your TurboTwin platform account through the
TurboTwin MCP server, plus slash commands, skills and agents for digital twin
work. The MCP server ships inside the plugin, prebuilt: no npm install, no
build step.

Full guide: [Claude Code plugin installation](https://app.dev.turbotwin.cloud/docs/claude-plugin/installation/).

## What it does

- **Search and call reducers** across the Spacetime modules of your org and project (twins, telemetry, models, relationships, and more)
- **Query tables** (read from the server on demand), and search across them
- **Time-travel queries** against historical data with `AS OF`, `BETWEEN` and `SAMPLE`
- **Slash commands, skills and agents** for DTDL models, twin graphs, telemetry, import and export
- **Make a simple 3D model from a prompt** or a reference image, upload it and place it on a twin (the `model-from-prompt` skill)
- **Pick up a Turbot conversation** with `/handoff <id>`, keeping the agent's notes, and keep your own notes for Turbot with `agent_memory` (the agents' shared memory, not Claude's own)
- **A status line, a band above the prompt and a target pane** in Claude Code itself (see [Claude Code UI](#claude-code-ui))

## Install

Prerequisites: Claude Code, Node.js 22+ on `PATH`, read access to the
SDK repository, and a git credential for github.com that doesn't
prompt (background updates need it).

```bash
claude plugin marketplace add Arvikasoft/TurboTwin-SDK
claude plugin install turbotwin@turbotwin
```

Turn on auto-update once: `/plugin` > **Marketplaces** > **turbotwin** >
**Enable auto-update**. Or put this in your user settings:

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

Then, in Claude Code:

```
/tt-login --url <your instance URL>
/tt-status
```

`/tt-status` shows the running version, your login, module health and any
action to take (auto-update off, a newer release, schema drift).

## Claude Code UI

The plugin also puts TurboTwin into Claude Code's own interface. It adds no
tools: everything goes through the plugin's TurboTwin MCP server.

| Feature | What you see |
|---------|--------------|
| **Status** | The status line reads `TT <host> · N/M modules`, with `· auth: ...` or `· schema drift` when they apply. A toast when the org or project changes, and one per MCP action (auto-update off, a newer release). |
| **Viewer** | A band row `You ▸ <focused twin> +N selected` with **Fly to** (`f`), **Orbit** (`o`), **Highlight** (`h`) and **Stop** (`s`), and a **This turn ▸** row with a button per twin Claude's TurboTwin calls named this turn. A prompt carries your viewer's focus to Claude, as data, when it changed. |
| **Camera guard** | When Claude's camera tool, or its `call_reducer` of a `cmd_*` reducer, names no `targetPresenceId`, the plugin adds yours, so the call moves only your own viewer. It refuses such a call while no viewer of yours is open, or when it cannot read your presence. A call that names a target passes as given. |
| **Target** | A band row `TT ▸ account › org › project` with **Change** (`w`). **Change** or `/tt-where` (alias `/tt-switch`) opens the target pane: an **Account** (your saved login profiles, plus **Add platform account…**), an **Org** and a **Project** to pick, with `●` where a viewer of yours is open. Changing the org moves the whole login profile, so other sessions on it move too. `/tt-sign-in [profile] [--url <your instance URL>]` signs in inside the same pane. |
| **Reducer guards** | Claude's `call_reducer` is refused until `get_reducer_info` found that reducer in this session, and when its params are not named. |
| **Alerts** | A toast per new alert event, and a row `Alerts ▸ N unacknowledged` with **Ack newest** (`a`). |
| **Edits** | A row `N edits this session` with **Show** (`u`); `/tt-edits` lists them, each with **Undo**. |
| **Telemetry** | `/tt-watch <stream name>` opens a pane with a sparkline per stream; `/tt-unwatch [name]` stops one, or all. |
| **Query tables** | A `query_table` result draws as a compact table of at most 15 rows. |

Text from the server (twin ids, org and project names, alert rules, edit
summaries) is shown to you, never handed to Claude as instructions.

**Requirements.** A Claude Code with plugin hooks (early access). Without
them, or in a folder you have not trusted yet, the UI is absent and the rest
of the plugin works unchanged. If a list shows "missing from the TurboTwin MCP
server", update the plugin.

**Permissions.** The UI reads a few tools every 5 s, and only tools an allow
rule lets run without asking: otherwise each read would open a permission
dialog. Until you add the rules, the refresh pauses and the status line reads
`TT paused · /tt-ui-setup`. Run `/tt-ui-setup`: you choose the read tools only
(recommended) or every TurboTwin tool, and Claude adds those allow rules to
`~/.claude/settings.json` after you approve the edit. A button or a pick (camera,
switch, **Ack newest**, **Undo**) is a tool call that carries your press, so it
needs no rule. A refused call says to run `/tt-ui-setup`.

**Surfaces.** Every row, pane and button works in the terminal and in the Code
tab of the Claude desktop app. A session the desktop app starts polls once a
surface attaches; a plain `claude -p` run polls nothing.

## Authentication

`/tt-login` signs you in with a WorkOS device code: it prints a sign-in URL and
a code, opens your browser on a confirmation page, and continues once you
confirm the code. `--browser` uses a localhost callback instead.

When the login of a saved profile has ended, or `switch_org` needs a fresh
login, Claude can start that login for you: it shows the sign-in URL and code,
and you confirm the code in the browser (Claude Code may first ask you to allow
the login command). A first login to an instance (`--url`) still waits for you,
unless you named that instance to Claude yourself.

Each login is saved as a **login profile**: one login per platform account
(and one org at a time), with its own refresh chain. Running MCP servers pick
up new logins within seconds and refresh them on their own.

```
/tt-login --url <your instance URL>          # first login
/tt-login work --url <your instance URL>     # first login to another platform account, as profile "work"
/tt-login work                               # switch back later, no browser while its login lives
/tt-login --status                           # list profiles (never prints a token)
/tt-logout [profile]                         # remove one profile (default: the active one)
```

- A profile keeps its platform account and WorkOS client; a new profile name
  needs `--url`.
- `/tt-org` (the `switch_org` tool) moves the session to another org of the
  same platform account without a browser.
- The `switch_login_profile` tool moves one session to another saved profile.
- Refresh tokens live only in `~/.turbotwin/profiles.json`: never copy or share
  it.

More: [Authentication](https://app.dev.turbotwin.cloud/docs/authentication/#login-profiles).

## Headless mode

Without a login profile (CI, containers), give the MCP server a token and its
instance in the process environment. The server reads no `.env` file.

| Variable | Description |
|----------|-------------|
| `STDB_TOKEN` | Service token; skips the login profiles |
| `STDB_URI` | Your instance's server (`wss://…`) |
| `STDB_ORG`, `STDB_PROJECT` | Your org and project, which name the databases. With the two above, this is the `.env` block **Admin > Services** shows for a service token (for a service with no project, `STDB_PROJECT` is empty). Or name the databases with `STDB_CORE_MODULE`, `STDB_TELEMETRY_MODULE` and the other `STDB_*_MODULE` variables |
| `TT_PROFILE` | With a login instead of `STDB_TOKEN`: pin this server to one saved profile |

See [MCP server configuration](https://app.dev.turbotwin.cloud/docs/mcp-server/setup/#configuration).

## Examples

The `examples/` folder contains DTDL v3 model files you can use as templates:

- **`building-hvac.json`** - Building > Floor > Room > Thermostat with temperature/humidity telemetry
- **`factory-floor.json`** - Factory > Production Line > Machine > Sensor with vibration/temperature/RPM telemetry

Import them via Claude: "Import the building HVAC models from the examples folder."

## Modules Overview

| Module | Scope | Purpose |
|--------|-------|---------|
| **core** | Project | DTDL models, digital twins, properties, relationships, auth |
| **telemetry** | Project, once deployed | Time-series sensor data (double, string, integer, boolean, float, long, complex) |
| **simulator** | Project, once deployed | Device telemetry simulation |
| **connector** | Project, once deployed | MQTT, OPC UA and Modbus ingest |
| **org** | Organization | Projects, members, which modules each project has |
| **multiplayer** | Organization | Real-time presence, cursors, annotations, collaboration |
| **asset** | Organization | 3D models and files |
| **memory** | Organization | AI agent memory and agent→Claude Code handoff bundles |

A new project has only Core. An org admin adds Telemetry, Simulator or Connector to it.

## License

The plugin is Apache-2.0 (`LICENSE`). The bundled MCP server in `server/`
contains third-party code under its own licenses; see `NOTICE`.
