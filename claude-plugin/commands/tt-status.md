---
description: Show TurboTwin MCP server status (version, auth, connections, tables)
allowed-tools: [Bash, mcp__turbotwin__get_connection_status, mcp__plugin_turbotwin_turbotwin__get_connection_status, mcp__turbotwin__list_tables, mcp__plugin_turbotwin_turbotwin__list_tables, mcp__turbotwin__get_table_info, mcp__plugin_turbotwin_turbotwin__get_table_info]
---

# TurboTwin Status

Show the user a clear overview of their TurboTwin environment health and data.

## Steps

1. **Check authentication status** (never prints a token):

```bash
f="${CLAUDE_PLUGIN_ROOT}/server/login.js"; if [ -f "$f" ]; then node "$f" --status; else cd "$(git rev-parse --show-toplevel)/mcp-server" && npx tsx src/login.ts --status; fi
```

It lists every login profile; `*` marks the active one. `refresh=NO` means that
profile needs `/tt-login <name>`.

2. **Check MCP connection status** using the MCP tool:

Call `get_connection_status` with no arguments. It returns `version`, `commit`,
`server`, `platformDb`, `profile` (this session's login profile: its tools and
the scripts it runs use it), `activeProfile` (the `*` one: where new sessions
start), `auth`, per-module health (with
`schemaDrift` when a module's schema doesn't match this build), `update` and
`actions`.

3. **Check table availability** using the MCP tool:

Call `list_tables` with no arguments to get the tables of each module. It counts
only the tables this session holds: the others have `rowCount: null`. For the
Quick Stats, call `get_table_info` on `digital_twin`, `dtdl_interface` and
`twin_relationship_instance`: it counts one table on the server.

4. **Present a summary** to the user, starting with one line:

`TurboTwin MCP <version> (<commit>), <server>, profile <profile>`

`server` is the https URL of the platform account's server. When `server` or
`profile` is null, end the line with `not logged in` instead. When
`activeProfile` is set and differs from `profile`, add one line:
`This session uses <profile>; new sessions start on <activeProfile> (start one on a profile with TT_PROFILE=<name> claude).`

**Actions:** relay every line of `actions` verbatim, each on its own line
(auto-update off, stale catalog, newer release, schema drift). Omit this
section when `actions` is empty.

**Auth:**
- Logged in as X / not logged in / token expired
- Token validity remaining

**Connection Health:**
- Show each module (core, telemetry, memory, multiplayer, simulator, etc.) with its connection status
- Flag any modules that are disconnected, have errors, or report `schemaDrift`

**Data Overview:**
- Total tables, and the number of tables per module

**Quick Stats** (from `get_table_info`'s `rowCount`):
- Number of digital twins (`digital_twin`)
- Number of DTDL models (`dtdl_interface`)
- Number of relationships (`twin_relationship_instance`)

If not connected or not authenticated, suggest appropriate actions:
- No profile saved yet → `/tt-login --url <your instance URL>`
- Not logged in, or `refresh=NO` → `/tt-login <profile>`
- `get_connection_status` → `auth` is not `ok` → relay that sentence
- MCP not connected → `/mcp` to reconnect
