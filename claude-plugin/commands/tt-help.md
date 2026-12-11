---
description: List all /tt-* commands and a summary of TurboTwin MCP tools
allowed-tools: [Bash, Read, Glob]
---

# TurboTwin Help

Show the user a concise overview of what they can do with the TurboTwin plugin.

## Steps

1. **List all available `/tt-*` commands** by reading the `commands/` directory of this plugin. For each `.md` file, parse the `description:` field from its YAML frontmatter.

   - Enumerate `${CLAUDE_PLUGIN_ROOT}/commands/tt-*.md`. If that path doesn't exist (a TurboTwin source checkout, where the commands are linked into the project), enumerate `packages/turbotwin-claude-plugin/commands/tt-*.md` under the repository root instead.
   - Use Glob and Read to enumerate — do not hardcode the list.

2. **Group the commands by category** when presenting:

   | Category | Commands |
   |----------|----------|
   | Auth & session | `tt-login`, `tt-logout`, `tt-status`, `tt-my-user`, `tt-org`, `tt-project` |
   | Data & queries | `tt-query`, `tt-snapshot`, `tt-telemetry`, `tt-import`, `tt-import-model`, `tt-export` |
   | Twins | `tt-create-twin`, `tt-create-hierarchy`, `tt-explore` |
   | Collaboration | `tt-chat`, `tt-presence` |
   | Simulation | `tt-simulate` |
   | Help | `tt-help` (this command), `tt-ui-setup` |

   If a command exists on disk but isn't in the table above, add it under "Other" so the view stays complete.

   Then list, under "Claude Code UI", the commands the plugin's hooks module registers (they have no file in `commands/`, and exist only in a Claude Code with plugin hooks):

   - `/tt-where` (alias `/tt-switch`): choose the platform account, org and project Claude works in
   - `/tt-sign-in [profile] [--url <your instance URL>]`: sign in inside the target pane
   - `/tt-edits`: your edits this session, each with Undo
   - `/tt-watch <stream name>`, `/tt-unwatch [name]`: telemetry sparklines
   - `/tt-ui-setup`: the allow rules the UI needs to refresh

3. **Summarize the MCP tool surface** in one short paragraph — tools in groups: discovery, read, write (`call_reducer`), twins, connection/org, multiplayer, sessions, handoff, agent memory (`agent_memory`: the notes Turbot keeps, not Claude's own memory), chat, event monitoring. Point the user at `/tt-status` for the running version and connections, and at the tools reference: https://app.dev.turbotwin.cloud/docs/mcp-server/setup/

4. **End with a tips section:**

   - "Just ask in plain English — I'll pick the right MCP tool. Slash commands are scripted workflows for multi-step tasks."
   - "Not logged in? → `/tt-login`. Wrong org? → `/tt-org`. Wrong project? → `/tt-project`."
   - "Connection unhealthy? → `/tt-status` to diagnose, then `/mcp` to reconnect if needed."

## Output Format

Render as a single compact markdown block. No emoji. Keep it scannable — one line per command with its description. Example shape:

```
### Auth & session
- `/tt-login` — Log in to TurboTwin
- `/tt-status` — Show MCP server status
...

### MCP tools
Tools across 11 categories. /tt-status shows the running version; the tools reference is in the MCP server docs.

### Tips
- ...
```
