---
description: Allow the tools the TurboTwin status line, band and target pane need, so they refresh without asking
---

# TurboTwin UI setup

The plugin's status line, band and target pane read TurboTwin tools themselves,
every 5 s. A plugin's call without an allow rule would open a permission dialog
on every tick (in the default, accept-edits and plan modes), so the refresh
runs only for tools an allow rule lets run without asking. Until then it
pauses and the status line reads `TT paused · /tt-ui-setup`. A plugin cannot
grant itself allow rules, so the user chooses them here once.

## Steps

1. Ask the user which rules to allow (AskUserQuestion when you have it), with
   these three options:
   - **Reads (recommended):** the first block below. The UI refreshes, and
     Claude may call these read tools without asking.
   - **Everything:** the second block below: every tool of both TurboTwin
     servers. Claude then also creates, changes and deletes twin data
     (`call_reducer`, `update_twin_property`, `undo_edit`, `upload_asset`),
     changes alerts and switches the account, org and project without asking,
     and auto mode no longer checks these calls.
   - **Show only:** change nothing.
2. For Reads or Everything, add that block's rules to `permissions.allow` in
   `~/.claude/settings.json`. Read the file first, keep every key and rule
   already in it, and add only the rules it lacks. If the file does not exist,
   create it with the block alone. Claude Code asks the user to approve the
   edit. Edit no other settings file and remove no rule.
3. For Show only, print the first block exactly as written, in one `json`
   code block, and say where it goes: `~/.claude/settings.json` for all
   projects, or `.claude/settings.local.json` in one project, merged into an
   existing `permissions.allow` list.
4. Tell the user, briefly, what you added and that the refresh picks it up
   within 5 s.

## Reads

```json
{
  "permissions": {
    "allow": [
      "mcp__plugin_turbotwin_turbotwin__get_connection_status",
      "mcp__plugin_turbotwin_turbotwin__get_project_config",
      "mcp__plugin_turbotwin_turbotwin__query_table",
      "mcp__plugin_turbotwin_turbotwin__get_recent_telemetry",
      "mcp__plugin_turbotwin_turbotwin__list_telemetry_streams",
      "mcp__plugin_turbotwin_turbotwin__list_my_orgs",
      "mcp__plugin_turbotwin_turbotwin__find_my_viewers",
      "mcp__plugin_turbotwin_turbotwin__list_projects",
      "mcp__turbotwin__get_connection_status",
      "mcp__turbotwin__get_project_config",
      "mcp__turbotwin__query_table",
      "mcp__turbotwin__get_recent_telemetry",
      "mcp__turbotwin__list_telemetry_streams",
      "mcp__turbotwin__list_my_orgs",
      "mcp__turbotwin__find_my_viewers",
      "mcp__turbotwin__list_projects"
    ]
  }
}
```

## Everything

```json
{
  "permissions": {
    "allow": [
      "mcp__plugin_turbotwin_turbotwin",
      "mcp__turbotwin"
    ]
  }
}
```

## Notes for the user

- **Why both prefixes:** `mcp__plugin_turbotwin_turbotwin` is the installed
  plugin's server; `mcp__turbotwin` is a server named `turbotwin` in a
  project's `.mcp.json`. Rules for a server that isn't there do nothing.
- **What Reads leaves out on purpose:** every tool that changes something:
  the account, org and project switches, the camera tools,
  `acknowledge_alert_event` and `undo_edit`. A button or a pick in the UI sends
  them as a tool call that carries the press, so they need no rule: in the
  default modes Claude Code asks once per press, and auto mode lets them run.
  Claude's own calls of them keep asking.
