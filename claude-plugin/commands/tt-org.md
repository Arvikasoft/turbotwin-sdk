---
description: Switch the TurboTwin MCP to a different WorkOS organization
allowed-tools: [mcp__turbotwin__list_my_orgs, mcp__plugin_turbotwin_turbotwin__list_my_orgs, mcp__turbotwin__switch_org, mcp__plugin_turbotwin_turbotwin__switch_org, mcp__turbotwin__get_project_config, mcp__plugin_turbotwin_turbotwin__get_project_config, mcp__turbotwin__get_connection_status, mcp__plugin_turbotwin_turbotwin__get_connection_status]
argument-hint: "[org name or orgId — optional, omit to list]"
---

# Switch Org

Switch the MCP server to a different WorkOS organization. Reconnects org-level modules (org, multiplayer, memory, bugReport).

## Steps

1. If the user passed an `orgId` (starts with `org_`), skip to step 3. If they passed a name, call `list_my_orgs` and take the id of the one org whose name matches it exactly; if none or several match, continue with step 2.
2. If no argument was given, call `list_my_orgs` (the user's own orgs on this login profile; `current` marks the bound one) and show the user the choices, then ask which one to switch to. Stop and wait for the answer.
3. Call `switch_org` with `{ orgId: "..." }`. It switches by refreshing the login profile's token (no browser). Without an orgId it asks for one; if the refresh is refused, start the login `/tt-login <profile> --org <org_id>` it offers yourself, once, as the tt-auth skill says (the user confirms the code in the browser).
4. Confirm the switch with `get_project_config` and report the new org and the list of connected modules from `get_connection_status`. Note that no project is selected yet — the user can run `/tt-project` next if they need project-scoped modules (core, telemetry, simulator, connector).

## Notes

- `list_my_orgs` lists WorkOS memberships. One that is not a provisioned TurboTwin org makes `switch_org` say so and put the profile back on its previous org.
- The switch changes the org of the login profile itself (its token and refresh chain are per profile), so the scripts of this session (`tt-token`) and any other session or script on the same profile get the new org's token. To work in two orgs at once, keep one login profile per org (`/tt-login <name> --org <org_id>`). The table registry is rebuilt so subsequent `query_table` calls hit the new org's databases.
