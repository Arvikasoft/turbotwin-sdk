---
description: Switch the TurboTwin MCP to a different project within the current org
allowed-tools: [mcp__turbotwin__list_projects, mcp__plugin_turbotwin_turbotwin__list_projects, mcp__turbotwin__switch_project, mcp__plugin_turbotwin_turbotwin__switch_project, mcp__turbotwin__get_project_config, mcp__plugin_turbotwin_turbotwin__get_project_config, mcp__turbotwin__get_connection_status, mcp__plugin_turbotwin_turbotwin__get_connection_status]
argument-hint: "[project name — optional, omit to list]"
---

# Switch Project

Switch the MCP server to a different project within the current organization. Reconnects the project's core, and its telemetry, simulator and connector when the project has them. The org modules (org, multiplayer, asset, memory) and bugReport stay connected.

## Steps

1. If the user passed an argument, treat it as the project name and skip to step 3.
2. If no argument was given, call `list_projects` and show the user the choices, then ask which project to switch to. Stop and wait for the answer.
3. Call `switch_project` with `{ projectName: "..." }`.
4. Verify with `get_project_config` and report the connected modules from `get_connection_status`.

## Notes

- Requires a current org; if none is set, suggest running `/tt-org` first.
- The connections to the per-project databases are rebuilt; tools subscribe what they read again on their next call.
