# MCP Server Setup

Connect your coding agent to a TurboTwin project with the Model Context Protocol (MCP) server. You can ask the agent to find a twin, inspect past readings or change the graph. The agent works with the permissions of your login or service token.

You'll need a TurboTwin account and the URL of your instance. If you're on an invitation-only instance, use the account and project your onboarding contact set up. For automated jobs, see [service token configuration](#configuration).

## Installation

### Claude Code

[Install the Claude Code plugin](../claude-plugin/installation.md). It bundles the server, commands and skills. Skip the manual setup below.

### Codex, Antigravity and other agents

Install Node.js 22 or later. These examples use the npm package at version 0.14.0. Your agent runs it locally over stdio. You can ask the agent to call [`read_guide`](#guides) before you sign in.

#### Codex CLI

Choose a name for your login profile. The examples use `work`. Replace `<instance URL>` with the URL from your invitation. If you already have a profile, skip the login command and use its name in place of `work`.

```bash
npx -y -p @turbotwin/mcp-server@0.14.0 tt-login work --url "<instance URL>"
codex mcp add turbotwin --env TT_PROFILE=work -- npx -y -p @turbotwin/mcp-server@0.14.0 turbotwin-mcp
```

Confirm the code in your browser. The second command adds the server to your Codex configuration and pins it to that profile. Check the organization and project separately.

Start a new Codex session and try this read-only request. Replace `greenhouse` with your project name.

```text
Call get_connection_status. Show me the instance, profile and organization.
Wait for my confirmation before selecting greenhouse with switch_project.
Then call get_project_config and check whether Core is connected.
Don't change any data.
```

If the profile is wrong, correct `TT_PROFILE` in your MCP configuration and restart Codex. Review the project and any proposed changes before approving a write. Approval prompts vary by client and session settings.

#### Optional Codex skills

If your [SDK checkout](https://github.com/Arvikasoft/TurboTwin-SDK) includes `typescript/mcp-server/codex/install.mjs`, run this from the folder where you want to use Codex. Replace `<SDK>` with the full path to the checkout.

```bash
node "<SDK>/typescript/mcp-server/codex/install.mjs"
```

The installer copies two skills into `.agents/skills` in the current folder. It leaves your login and MCP configuration alone. Restart Codex in that folder and try one of these prompts.

- `$turbotwin Check which 3D model is linked to my greenhouse and when the outside temperature was last measured. Read only.`
- `$turbotwin-app Build a local dashboard that flags a pump with low pressure. Use sample data and test the filter.`

If the installer is missing, use the [coding agent guide](../guides/coding-agent.md) with the MCP server alone.

#### Antigravity and other clients

Sign in with the same terminal login command as for Codex. In Antigravity, add the server with the matching profile.

```bash
agy mcp add --env TT_PROFILE=work turbotwin -- npx -y -p @turbotwin/mcp-server@0.14.0 turbotwin-mcp
```

For other stdio clients, use the npm package and set the profile name to match your login.

```json
{
  "mcpServers": {
    "turbotwin": {
      "command": "npx",
      "args": ["-y", "-p", "@turbotwin/mcp-server@0.14.0", "turbotwin-mcp"],
      "env": { "TT_PROFILE": "work" }
    }
  }
}
```

Restart the agent and try the same read-only request. To upgrade the npm server, change the version in the startup and login commands together.

**Using the examples outside Claude Code**

| In Claude Code | In another agent or terminal |
|---|---|
| `/tt-login …` | `npx -y -p @turbotwin/mcp-server@0.14.0 tt-login …` |
| `/tt-logout …` | `npx -y -p @turbotwin/mcp-server@0.14.0 tt-logout …` |
| `/tt-status` | Ask the agent to call `get_connection_status`. |
| Plugin skills | Ask the agent to call `read_guide` without a topic, then pick one. |

## Authentication

In Claude Code, replace the placeholder with your instance URL. For other clients, use the [terminal equivalent](#codex-antigravity-and-other-agents).

```text
/tt-login --url <your instance URL>
```

1. Open the printed sign-in URL if a browser tab doesn't open.
2. Check that the codes match, then confirm within five minutes.
3. Check the user, organization, profile and token expiry in the result. The login becomes your active profile in `~/.turbotwin/profiles.json` (mode `600`).

If you prefer a local callback, `--browser` uses localhost port 9876.

**Login profiles** keep one login per platform account (and one org at a time):

```
/tt-login work --url <your instance URL>    # first login to another platform account, as profile "work"
/tt-login work                              # make it active again later, no browser while its login lives
/tt-login --status                          # list profiles (never prints a token)
/tt-logout [profile]                        # remove one profile (defaults to this session’s profile)
```

The server can start before you sign in. It picks up a new login within seconds and refreshes the session automatically.

- If the server is unpinned, use `switch_login_profile` to move this session to another saved account. A server pinned with `TT_PROFILE` requires a configuration change and restart to use another profile.
- Use `switch_org` to change organizations within that account. The saved profile changes. Other sessions keep their original organization until their tokens expire. Restart the other session to pick up the change.
- After signing out of the active profile, run `/tt-login <profile>` to choose another one. See [Login Profiles](../authentication.md#login-profiles).

### Token resolution order

For tools that require a login, the server checks credentials in this order.

1. `STDB_TOKEN` environment variable (if set, takes priority)
2. A saved login profile, checked in this order at startup — `TT_PROFILE`, the profile bound to this Claude Code session, then the active profile.
3. If neither is available, the tool returns a sign-in command.

## Configuration

When you sign in interactively, the profile supplies your instance and the server discovers modules from your organization and project.

For CI or containers, copy the four values from **Organization > Services** into the environment of the process that starts the server. Store the token in your CI secret manager. The server doesn't load `.env` files.

| Variable | Description |
|----------|-------------|
| `STDB_TOKEN` | Service token (see [Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents)); skips the login profiles. Never refreshed: renew it before it expires and restart the server ([Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal)) |
| `STDB_URI` | Your instance's server, as a WebSocket URI (`wss://…`) |
| `STDB_ORG` | Your org. With `STDB_TOKEN` it names the org's databases (`{org}-org`, `{org}-mp`, `{org}-agents`, `{org}-assets`) |
| `STDB_PROJECT` | Your project: the server connects its databases at startup, `{org}-{project}-core` and the `-telemetry`, `-simulator` and `-connector` databases the project has deployed. Without it (a service with no project leaves it empty), pick one with `switch_project` |
| `STDB_CORE_MODULE`, `STDB_TELEMETRY_MODULE`, `STDB_MEMORY_MODULE`, `STDB_MULTIPLAYER_MODULE`, `STDB_ORG_MODULE`, `STDB_SIMULATOR_MODULE`, `STDB_CONNECTOR_MODULE` | Set `STDB_CORE_MODULE` for an explicit connection. Add other database names only if you need them. This takes precedence over `STDB_ORG` and `STDB_PROJECT`. See the [database naming convention](../getting-access.md#database-naming-convention) |

With a login instead of `STDB_TOKEN`, `TT_PROFILE=<name>` pins the server to one saved login profile.

## Tools Reference

The examples pair each tool name with its arguments. Ask your agent to run them, or use your MCP client's tool inspector.

| Goal | Start here |
|---|---|
| Check your connection | [Diagnostics](#diagnostics) |
| Inspect current or historical data | [Read tools](#read-tools) |
| Find nearby or incomplete twins | [Spatial tools](#spatial-tools) and [data quality](#data-quality-tools) |
| Change a twin | [Find the reducer](#discovery-tools), inspect its parameters, then [call it](#write-tools) |
| Load a spreadsheet | [Analyze and validate before importing](#import-tools) |
| Review or undo a change | [Edit history](#edit-history-tools) |
| Move a viewer's camera | [Cinematic camera](#cinematic-camera-multiplayer) |

### Guides

#### `read_guide`

Read the same task guides that ship with the Claude Code plugin. Topics cover modelling, twin graphs, telemetry, history, file imports, 3D assets and app development. You can read them before signing in.

```text
read_guide {}
read_guide { topic: "model-from-prompt" }
```

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `topic` | string | No | A topic from the list. Omit it to get the list of topics. |

### Discovery Tools

#### `search_reducers`

Search for Spacetime reducers (write operations) by keyword.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `query` | string | Yes | Keywords to search for (e.g., "create twin", "telemetry stream") |
| `module` | enum | No | Filter by module: `core`, `telemetry`, `memory`, `multiplayer`, `org`, `simulator`, `connector`, `launcher`, `bugReport` |
| `limit` | number | No | Maximum results (default: 10) |

```text
search_reducers { query: "create twin" }
search_reducers { query: "telemetry stream", module: "telemetry", limit: 5 }
```

#### `get_reducer_info`

Get detailed parameter information for a specific reducer.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `name` | string | Yes | Reducer name (e.g., "AddTwin", "CreateNewStream") |

```text
get_reducer_info { name: "AddTwin" }
```

#### `list_module_reducers`

List all reducers in a module, grouped by category (Twins, Models, Properties, Relationships, Auth, etc.).

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | Yes | Module name: `core`, `telemetry`, `memory`, `multiplayer`, `org`, `simulator`, `connector`, `launcher`, `bugReport` |

```text
list_module_reducers { module: "core" }
```

### Read Tools

At startup, the server subscribes to your organization's `module_deployment` table and your own `presence_state` row. Other reads run on demand. Allow a few seconds for the first read of a view.

For repeated reads, `query_table` subscribes to `edit_journal` and `alert_event`, and `get_recent_telemetry` subscribes to telemetry values. Until the subscriptions are ready, each read goes to the server. After that, the Claude Code UI can refresh from the cache every five seconds. Subscriptions expire five minutes after the last read.

#### `list_tables`

List all tables of the connected modules with their fields and descriptions. A table whose rows are not loaded has `rowCount: null` and a `rowCountNote`; `get_table_info` counts one table.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | No | Filter by module |

```text
list_tables {}
list_tables { module: "telemetry" }
```

#### `get_table_info`

Get detailed information about a specific table including fields, indexes, primary key, and row count.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `tableName` | string | Yes | Table name from `list_tables` (e.g., "digital_twin", "twin_property") |

```text
get_table_info { tableName: "digital_twin" }
```

#### `query_table`

Query rows from any table. Supports filtering, field projection, sorting, and pagination. A table that grows with the project (the property values, `import_run`, `asset_metadata`, the asset chunk and node tables) needs an exact filter on an indexed field.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `tableName` | string | Yes | Table name from `list_tables` |
| `filterField` | string | No | Field to filter by (e.g., "twinId") |
| `filterValue` | string | No | Value to match (case-insensitive for strings) |
| `filters` | array | No | Multiple AND filters: `[{field, value}, ...]` |
| `fields` | array | No | Fields to return (default: all) |
| `sortBy` | string | No | Field to sort by |
| `sortOrder` | enum | No | `"asc"` or `"desc"` (default: `"asc"`) |
| `offset` | number | No | Rows to skip (default: 0) |
| `limit` | number | No | Maximum rows to return (default: 50) |

```text
query_table { tableName: "digital_twin" }
query_table { tableName: "twin_property", filterField: "twinId", filterValue: "building-1" }
query_table { tableName: "digital_twin", filters: [{ field: "dtmi", value: "dtmi:com:example:Room;1" }], sortBy: "twinId", limit: 20 }
```

#### `search_tables`

Full-text search across all string fields in all tables.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `query` | string | Yes | Text to search for |
| `modules` | array | No | Modules to search in (default: all) |
| `limit` | number | No | Maximum table results (default: 10) |

```text
search_tables { query: "temperature" }
search_tables { query: "building", modules: ["core"] }
```

#### `query_temporal`

Ask what a twin looked like at one instant (`AS OF`), which readings arrived over an interval (`BETWEEN`) or how the trend looks with fewer samples (`SAMPLE`). Replace the dates below with times covered by your project's history.

The tool runs SQL on public tables in your project's Core or Telemetry database. For each database, the server obtains a short-lived history token scoped to your project membership.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | Yes | `core` or `telemetry` (the current project's database) |
| `sql` | string | Yes | Temporal SQL query |

```text
query_temporal { module: "core", sql: "SELECT * FROM digital_twin AS OF '2025-06-01T00:00:00Z'" }
query_temporal { module: "telemetry", sql: "SELECT * FROM primitive_telemetry_double BETWEEN '2025-06-01' AND '2025-06-02' SAMPLE 50" }
query_temporal { module: "telemetry", sql: "SELECT * FROM primitive_telemetry_double FOR event_time AS OF '2025-06-01T10:00:00Z'" }
```

### Spatial Tools

Both tools cover placed static twins (their authored position) and moving twins (their latest telemetry pose). A twin matches by its origin point, not its mesh extents. Coordinates are WGS84 decimal degrees and distances are metres. Each result carries `twinId`, `displayName`, `dtmi`, position, `distanceM` and `bearingDeg`.

#### `find_twins_in`

List the twins inside a geographic area, nearest first. Give exactly one shape.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `box` | object | One shape | `{south, west, north, east}` in degrees |
| `radius` | object | One shape | `{center: {lat, lon} or {twinId}, meters}` |
| `frustum` | object | One shape | `{presenceId?, farM?}`: what a camera currently sees. Defaults to your own camera, reaching 2000 m |
| `limit` | number | No | Maximum twins to return (default: 50) |
| `asOf` | string | No | ISO-8601 instant: static twin positions at that time. Needs membership of the project |
| `includeDynamic` | boolean | No | Include moving twins (default: true; ignored with `asOf`) |

```text
find_twins_in { box: { south: 59.30, west: 18.00, north: 59.35, east: 18.10 } }
find_twins_in { radius: { center: { twinId: "pump-01" }, meters: 500 } }
find_twins_in { radius: { center: { lat: 59.33, lon: 18.06 }, meters: 1000 }, asOf: "2026-09-01T10:00:00Z" }
```

#### `whats_in_my_view`

List the twins inside your current 3D camera view, closest to the centre of the screen first. Frustum results add `offAxisDeg` (0 = dead centre).

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `farM` | number | No | How far the view reaches in metres (default: 2000) |
| `limit` | number | No | Maximum twins to return (default: 50) |

```text
whats_in_my_view {}
```

If the tool reports no camera pose, send a chat message with the web viewer open or move the Unreal camera and let it come to rest. Those actions publish your camera position. When both viewers are open, the tool uses Unreal.

### Data-Quality Tools

#### `find_twins_missing`

List twins that are missing a location or a 3D asset. Read-only; it fixes nothing. Pass the returned `twinIds` to `select_twins` to show them in the viewer.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `kind` | `"location"` \| `"binding"` | Yes | `location`: twins with no stored position, except Dynamic twins (placed by telemetry). `binding`: Static or Dynamic twins with no asset binding of their own and none on their model. Mesh-section twins (drawn as part of a parent's mesh) are never listed. |
| `limit` | number | No | Maximum twins to return (default: 50, max: 200) |

Returns `totalCount`, `truncated`, `twinIds`, and `twins` (id, display name, model DTMI, location mode). A twin's mode is `None` until someone places it, so a `None` twin in the `location` list may be an abstract one, such as a site.

```text
find_twins_missing { kind: "location" }
```

#### `query_collected_rows`

Use this when an import collected child rows into a JSON array in a string property. For example, find the assay interval at a depth of 50 metres in drill hole DH-007. This read-only tool filters the whole value, even if other tools truncate it at 4,096 characters.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `twinId` | string | Yes | The twin that holds the property |
| `property` | string | Yes | The collected property's name |
| `where` | `{field, op, value}[]` | No | Filters that must all hold. `op` is `eq`, `lt`, `lte`, `gt`, `gte` or `contains`; the comparisons are numeric, `eq` and `contains` ignore case |
| `depthAt` | number | No | Keeps the interval row with `from <= depthAt < to`. The from/to fields are found by name (`from_m`/`to_m`, `fromDepth`/`toDepth`, `depth_from`/`depth_to`); without them the tool says so |
| `fields` | string[] | No | Return only these fields of each row |
| `limit` | number | No | Maximum rows to return (default: 50, max: 200) |

Returns `totalRows`, `matched`, `truncated`, the rows' `fields` and the matching `rows`.

```text
query_collected_rows { twinId: "DH-007", property: "assays", depthAt: 50 }
```

### Write Tools

#### `call_reducer`

Execute a Spacetime reducer (write operation) by name. Always use `search_reducers` and `get_reducer_info` first to find the correct reducer and its parameter schema.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `reducerName` | string | Yes | Reducer name (e.g., "AddTwin") |
| `params` | object or JSON string | Yes | Parameters matching the reducer signature |

```text
call_reducer { reducerName: "AddTwin", params: { twinData: { twinId: "sensor-1", dtmi: "dtmi:com:example:Sensor;1" } } }
```

### Import Tools

Use the same workflow as [Import Studio](../guides/import-studio.md). Start with a local file path, map the columns and validate the proposed changes before applying them. The tool parses files locally. The agent sees column profiles (including sample values), validation summaries and receipts. Passing inline `content` supplies the data directly to the tool call.

The mapping schema is available at `turbotwin://schemas/mapping-spec-v1`.

> **Undo only deletes twins created by the run.** It cannot restore overwritten fields on existing twins. Review replacement counts and missing links before applying the import.

| Tool | Purpose |
|------|---------|
| `import_analyze_source` | Pass a local `path` (preferred) or inline `content` for CSV, TSV, XLSX, JSON or JSONL. Inspect column types, missing and unique values, samples, fingerprint and available project models. |
| `import_validate` | Preview type conversions, ID checks and create or overwrite counts without writing. Review links with missing targets and any links the tool couldn't check offline. Neither counts as a resolved relationship. |
| `import_apply` | Import in chunks. More than 5,000 rows requires `confirm: true`. Keep the receipt's `runId` and check `linkWarning` for links skipped because their targets were missing. |
| `import_list_templates` | List saved mappings and recent import receipts. |
| `import_save_template` | Save a mapping by fingerprint to reuse on files with the same structure. |
| `import_undo_run` | Confirm with the user before deleting the twins created by that run. |

**Choose how to handle existing twins before calling `import_apply`.** The default, `MergeExisting`, preserves other properties, position and outgoing relationships. `UpdateExisting` removes any properties, position, location stream and outgoing relationships missing from the file. It also deletes geometry, rig and mesh-section bindings.

The guided flow is available as the [`/tt-import` command](../claude-plugin/installation.md#available-commands).

### Edit History Tools

Start with `list_edits` and identify the author, target and time. Core and Telemetry keep separate journals. Use the same module and edit ID for undo.

| Tool | Purpose |
|------|---------|
| `list_edits` | Read the newest edits first. Filter by `actor` or set `limit` (default 20, maximum 100). Use `module: "core"` by default or `module: "telemetry"` for streams, computed channels, alert rules and REST endpoints. |
| `undo_edit` | Supply `editId` and, for Telemetry, `module: "telemetry"`. Writers can undo another person's eligible edit. Undoing an `Undo` entry performs a redo. |

- You can reverse a move, rotation or property change. Undoing creation deletes the twin. Undoing deletion restores the twin under its original ID.
- Relationships, models, imports and settings can appear in history even when the change can't be undone.
- An `editGroup` reverses together, such as a move and rotation from one gizmo action.
- A newer change to the same part of the target blocks undo. Moves and rotations count separately, as do different properties. An undone change stops blocking earlier edits unless someone redoes it. If the server refuses an undo, read the reason and conflicting edit ID.

See [Edit History & Undo](../guides/edit-history.md) for coverage and conflict rules.

### Cinematic Camera (Multiplayer)

**Choose who sees the movement.** Pass your `presenceId` from `get_connection_status` as `targetPresenceId` to move only your own camera. If it's null, open your viewer first. A direct MCP call without a target broadcasts to the whole session. The [Claude Code UI](../claude-plugin/installation.md#claude-code-ui) adds your own target when you omit it.

Use `sessionId` to choose a session or omit it to use the caller's active session. The caller must be a `SessionParticipant`.

- **Personal login.** MCP shares your WorkOS identity with the web or Unreal client. The client maintains your presence.
- **Service agent.** With `TT_MCP_AGENT_MODE=1` the agent registers as `ActorType::Agent`, maintains its own presence and can direct sessions it has joined by invitation.

The tools call `cmdFlyToTwin`, `cmdOrbitTwin`, `cmdLookAtTwin`, `cmdFlyAndLookAt`, `cmdFollowTwin`, `cmdSelectTwins`, `cmdHighlightTwin` and `cmdStopCamera`. Web and Unreal clients receive the results through `PlayerCommandEvent`.

#### `fly_to_twin`

Move the camera smoothly to a twin.

```
Args:
  twinId: string             // required — twin to fly to
  message?: string           // optional caption shown to viewers
  durationMs?: number        // optional fly duration in milliseconds
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

For a guided tour, include a short caption explaining what to look for.

#### `orbit_twin`

Circle a twin at a chosen distance and pitch.

```
Args:
  twinId: string             // required — twin to orbit
  distance?: number          // optional orbit radius
  pitch?: number             // optional camera pitch (degrees)
  rotateSpeed?: number       // optional angular speed
  durationMs?: number        // optional total orbit duration
  message?: string           // optional caption shown to viewers
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Set `durationMs` to give viewers time to inspect each side of the twin.

#### `look_at_twin`

Rotate the camera to face a twin without moving (preserves the current camera position).

```
Args:
  twinId: string             // required — twin to look at
  message?: string           // optional caption shown to viewers
  durationMs?: number        // optional look-rotation duration
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Use this to compare two assets from the same viewpoint.

#### `fly_and_look_at`

Fly to one target while smoothly rotating to face a different target.

```
Args:
  flyTarget: CommandTarget        // required — destination
  lookAtTarget: CommandTarget     // required — what to face on arrival
  durationMs?: number             // optional total motion duration
  lookAtBlendStart?: number       // optional — when in the motion to start blending the look-at (0-1)
  message?: string                // optional caption shown to viewers
  targetPresenceId?: string       // optional — scope to one player
  sessionId?: string              // optional — override session

CommandTarget is a tagged union:
  { tag: 'Twin',     value: 'twin-id' }
  { tag: 'Location', value: { latitude, longitude, altitude? } }
```

For example, fly to a hillside while turning the camera toward a building below.

#### `follow_twin`

Attach the camera to a moving twin with orbit controls.

```
Args:
  twinId: string             // required — twin to follow
  distance?: number          // optional follow distance
  pitch?: number             // optional camera pitch
  message?: string           // optional caption shown to viewers
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Try this on a vehicle with live position telemetry.

#### `select_twins`

Replace the target client's selection with these twins.

```
Args:
  twinIds: string[]          // required — twins to select
  message?: string           // optional caption shown to viewers
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

For example, select the IDs returned by `find_twins_missing` to review incomplete twins.

#### `cinematic_highlight`

Highlight twins as a camera command. Distinct from `highlight_element` (a UI-only highlight); `cinematic_highlight` participates in the cinematic camera command stream.

```
Args:
  twinIds: string[]          // required — twins to highlight
  durationMs?: number        // optional highlight duration
  message?: string           // optional caption shown to viewers
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Use a short highlight to point out a pump while keeping the current selection.

#### `stop_camera`

Stop any active camera action and return the camera to free-look.

```
Args:
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Call this at the end of an orbit, follow or flight to hand control back to the viewer.

### Diagnostics

#### `get_connection_status`

Start here if an agent can't find your data. Check the instance, profile, version and commit. Then look for disconnected modules, the last `connectionError`, retries, backoff and table statistics.

For each module, `standing` lists startup subscriptions and `onDemand` lists subscriptions the tools currently hold. If the server reports schema drift or returns `actions`, [check the suggested fixes](../claude-plugin/installation.md#what-the-tt-status-action-lines-mean).

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| (none) | | | |

```text
get_connection_status {}
```

## Troubleshooting

### "TurboTwin needs a login for profile …"

Run the `/tt-login` command the message names. The first login on a machine is `/tt-login --url <your instance URL>`. Headless, set `STDB_TOKEN` and `STDB_URI` instead (see [Configuration](#configuration)).

### Login code expired

The code is valid for 5 minutes. Run `/tt-login` again, open the printed sign-in URL if no browser tab opened, and confirm that the code matches.

### `--browser` login times out

The `--browser` flow waits up to 120 seconds for the callback on port 9876 (9877 if 9876 is in use). Another program, such as the Blender MCP server, can hold or receive that port. Use the default device-code login instead.

### Token expired

Login profiles refresh automatically, including when a tool call finds one expired after your computer slept. If the WorkOS session itself has ended (its maximum length or inactivity timeout), run `/tt-login <profile>` once.

### Module not connected

Run `get_connection_status` or `/tt-status` and inspect `connectionError` on the disconnected module.

- If you see `JWT org_id 'A' != expected 'B'`, your login belongs to organization A and the database belongs to B. Run `list_my_orgs` and use `switch_org` if B is the intended destination.
- Check your login profile, organization and project with `/tt-status`, `/tt-org` and `/tt-project`. Confirm that your account can access the databases.
- In CI, confirm `STDB_URI`, `STDB_ORG` and `STDB_PROJECT` or the explicit module names.

### Credential file permissions

The files in `~/.turbotwin/` are created with `chmod 600` (owner read/write only) in a `chmod 700` directory. If you encounter permission issues, verify them:

```bash
ls -la ~/.turbotwin/
```
