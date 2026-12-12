---
name: turbotwin
description: Create, inspect or troubleshoot a TurboTwin project through MCP. Use for DTDL models, twin graphs, 3D assets, live readings, replay and imports in the TurboTwin web console. A console twin needs no client SDK.
---

# TurboTwin

## Find the right project

Use the TurboTwin MCP server. Call `get_connection_status` and check its server, pinned profile, organisation and connected modules. Retry briefly if it says it is still connecting. The active profile in another session can differ. Never inspect credentials or ask for tokens.

- If signed out, give the human the server's login command for their instance. Let them sign up, sign in and review terms. An invitation-only instance needs an invitation. Never switch to another account or organisation to work around missing access.
- Select the requested project with `switch_project` using its name. Check `get_project_config` and Core before reading or writing. If the project is ambiguous, ask. For a fresh Free project have the user choose New project in the console. Stop if that requires payment.
- Use `read_guide` to discover available topics. Read the relevant topic before the first write. For a new graph use `dtdl-models`, `graph-patterns` and `twin-management`. For troubleshooting, use the smallest read that answers the question. Keep unrelated data out of output.

## Build and check

1. Start with a useful question about two connected objects. In a fresh workspace draft a graph with `digitalTwinsModels` and `digitalTwinsGraph`. Include declared properties, values, directed relationships and valid target models. Omit project settings. If present in the SDK checkout, run `node docs/example/check-twin.mjs <graph.json>` on a small starter graph. Read back existing IDs and bindings before changing them.
2. Confirm the target and scope. If changes are not already authorised, show the project, proposed edits, placement and costs and wait. Use `search_reducers` and `get_reducer_info` before `call_reducer`. For a new Core graph look up `ImportDtdlGraphFromJsonWithStringModes`, use FailOnConflict and SkipExisting for settings. Read back models, twins, property values and both endpoints of every link. A timeout calls for inspection before retrying.
3. For 3D, use the user's asset or `read_guide` with `model-from-prompt` for Sculta. Inspect dimensions and render. Use `asset-convert` only if needed. Upload a ready GLB with `upload_asset` scoped to the exact project, then `link_twin_asset` to the intended owner. For a rig, verify the uploaded file’s rig metadata. If missing, use the console upload workflow or register a validated manifest for that file. Confirm clips in the console before promising controls. Inspect `twin_position` before setting a full pose. Use approved coordinates. Check `twin_asset_binding`, position and selection after reload in the TurboTwin web viewer. Report if visual checks remain open.
4. For real data read [Connect a reading](references/live-data.md) and the MCP guide `telemetry-patterns`. For HTTP try one bounded database poll. For industrial protocols use a local connector on Free. Separate outdoor observations from indoor measurements and preserve source timestamps.
5. For replay read `temporal-queries`. Distinguish source time from database commit time. Hand over the project, verified IDs, what is running and how to stop it. A local file or a successful write alone cannot establish that the web viewer works.
