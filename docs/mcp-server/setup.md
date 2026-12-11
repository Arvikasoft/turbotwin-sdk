# MCP Server Setup

The TurboTwin MCP (Model Context Protocol) server gives AI assistants read/write access to your TurboTwin platform account. Its tools search and call reducers, query tables, run temporal (time-travel) SQL queries and report connection health.

## Installation

### Claude Code

The MCP server ships inside the TurboTwin plugin for Claude Code: follow [Claude Code Plugin Installation](../claude-plugin/installation.md). The plugin adds slash commands and skills to the server.

### Codex, Antigravity and other agents

The server is one self-contained file that an agent starts as a local command (stdio). It needs Node.js 22 or later and nothing else. The file is in the SDK repository, in the folder `claude-plugin/server/`.

1. Clone the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK). The steps below call its folder `<SDK>`: use the full path.

2. Add the server to your agent:

    | Agent | Command |
    |---|---|
    | Codex CLI | `codex mcp add turbotwin -- node <SDK>/claude-plugin/server/index.js` |
    | Antigravity CLI | `agy mcp add turbotwin node <SDK>/claude-plugin/server/index.js` |

    For any other MCP client, add a stdio server to its configuration:

    ```json
    {
      "mcpServers": {
        "turbotwin": {
          "command": "node",
          "args": ["<SDK>/claude-plugin/server/index.js"]
        }
      }
    }
    ```

3. Sign in, in a terminal:

    ```bash
    node <SDK>/claude-plugin/server/login.js --url <your instance URL>
    ```

4. Ask the agent to call `get_connection_status`. The answer names the version, your server and your login profile.

To update the server, pull the SDK repository and start the agent again.

**What the agent asks you.** Each tool states whether it only reads. Codex runs a read tool with no question, and asks before each tool that changes something. A run with no person to ask refuses what it cannot ask about: `codex exec` refuses each tool that changes something, and `agy -p` refuses each tool that has no allow rule (`mcp(turbotwin/<tool>)` under `permissions.allow` in its settings).

**What is different from the plugin.** The slash commands and skills are part of the Claude Code plugin. Another agent gets the tools, their descriptions and the server's instructions. It reads the how-to texts of the skills with the `read_guide` tool. Where this page shows `/tt-login …` or `/tt-logout …`, run `node <SDK>/claude-plugin/server/login.js …` or `node <SDK>/claude-plugin/server/logout.js …`. When a tool needs a login, its answer gives the full command.

These steps were tested with Codex CLI 0.172 and Antigravity CLI 1.5.

## Authentication

The first login to your platform account is:

```
/tt-login --url <your instance URL>
```

This will:

1. Print a sign-in URL and a code, and open your browser on a confirmation page
2. Wait until you confirm the code (it expires after 5 minutes)
3. Save the login as a **login profile** in `~/.turbotwin/profiles.json` (`chmod 600`), and make it the active profile
4. Print the authenticated user, org, profile and token expiry time

`--browser` uses a localhost callback on port 9876 instead of the code.

**Login profiles** keep one login per platform account (and one org at a time):

```
/tt-login work --url <your instance URL>    # first login to another platform account, as profile "work"
/tt-login work                              # make it active again later, no browser while its login lives
/tt-login --status                          # list profiles (never prints a token)
/tt-logout [profile]                        # remove one profile (default: the active one)
```

The server starts without waiting for a login. It binds to the profile named by `TT_PROFILE`, else to the active profile, and refreshes it on its own from then on. Logins made while it runs are picked up within seconds; the `switch_login_profile` tool moves the session to another saved profile, and `switch_org` moves it to another org of the same platform account without a browser. Logging out of the active profile leaves no active profile until you run `/tt-login <profile>`. See [Login Profiles](../authentication.md#login-profiles).

### Token resolution order

The server resolves auth tokens in this order:

1. `STDB_TOKEN` environment variable (if set, takes priority)
2. The login profile named by `TT_PROFILE`, else the active profile (refreshed automatically)
3. Error -- every tool answers with the `/tt-login` command to run

## Configuration

With a login profile the server needs no configuration: the profile names your instance, and modules are discovered from your org and project.

For headless use (CI, containers) without a login, set these in the environment of the process that starts the server. The server reads no `.env` file. The first four are the `.env` block that **Organization → Services** shows for a service token: paste it as is.

| Variable | Description |
|----------|-------------|
| `STDB_TOKEN` | Service token (see [Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents)); skips the login profiles. Never refreshed: renew it before it expires and restart the server ([Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal)) |
| `STDB_URI` | Your instance's server, as a WebSocket URI (`wss://…`) |
| `STDB_ORG` | Your org. With `STDB_TOKEN` it names the org's databases (`{org}-org`, `{org}-mp`, `{org}-agents`, `{org}-assets`) |
| `STDB_PROJECT` | Your project: the server connects its databases at startup, `{org}-{project}-core` and the `-telemetry`, `-simulator` and `-connector` databases the project has deployed. Without it (a service with no project leaves it empty), pick one with `switch_project` |
| `STDB_CORE_MODULE`, `STDB_TELEMETRY_MODULE`, `STDB_MEMORY_MODULE`, `STDB_MULTIPLAYER_MODULE`, `STDB_ORG_MODULE`, `STDB_SIMULATOR_MODULE`, `STDB_CONNECTOR_MODULE` | Database names, instead of `STDB_ORG` and `STDB_PROJECT` (core and telemetry at least). See the [database naming convention](../getting-access.md#database-naming-convention) |

With a login instead of `STDB_TOKEN`, `TT_PROFILE=<name>` pins the server to one saved login profile.

## Tools Reference

The MCP server's tools are organized into discovery, read, spatial, write, multiplayer, cinematic camera, and diagnostics categories.

### Guides

#### `read_guide`

Returns the how-to text for a task: DTDL models, twins and relationships, telemetry and live data, history queries, bulk import and export, 3D models, and an app or script on the SDKs. The texts are the skills of the Claude Code plugin, so an agent that has no skills reads the same guidance. It only reads, and it needs no login.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `topic` | string | No | A topic from the list. Omit it to get the list of topics. |

### Discovery Tools

#### `search_reducers`

Search for SpacetimeDB reducers (write operations) by keyword.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `query` | string | Yes | Keywords to search for (e.g., "create twin", "telemetry stream") |
| `module` | enum | No | Filter by module: `core`, `telemetry`, `memory`, `multiplayer`, `org`, `simulator`, `connector`, `launcher` |
| `limit` | number | No | Maximum results (default: 10) |

**Example:**
```
search_reducers { query: "create twin" }
search_reducers { query: "telemetry stream", module: "telemetry", limit: 5 }
```

#### `get_reducer_info`

Get detailed parameter information for a specific reducer.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `name` | string | Yes | Reducer name (e.g., "AddTwin", "CreateNewStream") |

**Example:**
```
get_reducer_info { name: "AddTwin" }
```

#### `list_module_reducers`

List all reducers in a module, grouped by category (Twins, Models, Properties, Relationships, Auth, etc.).

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | Yes | Module name: `core`, `telemetry`, `memory`, `multiplayer`, `org`, `simulator`, `connector`, `launcher` |

**Example:**
```
list_module_reducers { module: "core" }
```

### Read Tools

When it connects, the server subscribes only your org's `module_deployment` table and your own `presence_state` row. Every other read happens when a tool runs: the tool reads the rows it needs from the server, or subscribes a view while it reads it. `query_table` subscribes `edit_journal` and `alert_event`, and `get_recent_telemetry` the telemetry value tables, so the Claude Code plugin's 5 s refresh reads them locally; until a subscription is ready, the read is one-off. Each such subscription ends 5 minutes after its last read. The first call that reads a view can take a few seconds.

#### `list_tables`

List all tables of the connected modules with their fields and descriptions. A table whose rows are not loaded has `rowCount: null` and a `rowCountNote`; `get_table_info` counts one table.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | No | Filter by module |

**Example:**
```
list_tables {}
list_tables { module: "telemetry" }
```

#### `get_table_info`

Get detailed information about a specific table including fields, indexes, primary key, and row count.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `tableName` | string | Yes | Table name in camelCase (e.g., "digitalTwin", "twinProperty") |

**Example:**
```
get_table_info { tableName: "digitalTwin" }
```

#### `query_table`

Query rows from any table. Supports filtering, field projection, sorting, and pagination. A table that grows with the project (the property values, `import_run`, `asset_metadata`, the asset chunk and node tables) needs an exact filter on an indexed field.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `tableName` | string | Yes | Table name in camelCase |
| `filterField` | string | No | Field to filter by (e.g., "twinId") |
| `filterValue` | string | No | Value to match (case-insensitive for strings) |
| `filters` | array | No | Multiple AND filters: `[{field, value}, ...]` |
| `fields` | array | No | Fields to return (default: all) |
| `sortBy` | string | No | Field to sort by |
| `sortOrder` | enum | No | `"asc"` or `"desc"` (default: `"asc"`) |
| `offset` | number | No | Rows to skip (default: 0) |
| `limit` | number | No | Maximum rows to return (default: 50) |

**Examples:**
```
query_table { tableName: "digitalTwin" }
query_table { tableName: "twinProperty", filterField: "twinId", filterValue: "building-1" }
query_table { tableName: "digitalTwin", filters: [{ field: "dtmi", value: "dtmi:com:example:Room;1" }], sortBy: "twinId", limit: 20 }
```

#### `search_tables`

Full-text search across all string fields in all tables.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `query` | string | Yes | Text to search for |
| `modules` | array | No | Modules to search in (default: all) |
| `limit` | number | No | Maximum table results (default: 10) |

**Example:**
```
search_tables { query: "temperature" }
search_tables { query: "building", modules: ["core"] }
```

#### `query_temporal`

Execute temporal (time-travel) SQL queries against SpacetimeDB. Supports `AS OF` for point-in-time snapshots, `BETWEEN` for time ranges, and `SAMPLE` for downsampling. This is raw SQL over the **public tables** of the current project's `core` or `telemetry` database. Project members can use it: the MCP server mints a short-lived history token for you for each database it queries, so you can read exactly the history your project membership allows.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `module` | enum | Yes | `core` or `telemetry` (the current project's database) |
| `sql` | string | Yes | Temporal SQL query |

**Examples:**
```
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

**Examples:**
```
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

**Example:**
```
whats_in_my_view {}
```

The MCP server runs as your identity, so "your view" is the camera of your own webclient or Unreal session. The webclient's 3D viewer publishes its camera each time you send a chat message while the viewer is open; the Unreal client publishes it each time the camera comes to rest. With both open, the Unreal camera is used. If there is no pose yet, the tool says so.

### Data-Quality Tools

#### `find_twins_missing`

List twins that are missing a location or a 3D asset. Read-only; it fixes nothing. Pass the returned `twinIds` to `select_twins` to show them in the viewer.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `kind` | `"location"` \| `"binding"` | Yes | `location`: twins with no stored position, except Dynamic twins (placed by telemetry). `binding`: Static or Dynamic twins with no asset binding of their own and none on their model. Mesh-section twins (drawn as part of a parent's mesh) are never listed. |
| `limit` | number | No | Maximum twins to return (default: 50, max: 200) |

Returns `totalCount`, `truncated`, `twinIds`, and `twins` (id, display name, model DTMI, location mode). A twin's mode is `None` until someone places it, so a `None` twin in the `location` list may be an abstract one, such as a site.

**Example:**
```
find_twins_missing { kind: "location" }
```

#### `query_collected_rows`

Read the rows of a collected property: a string property whose value is a JSON array of row objects, which an import's collect packs from a child sheet (a drill hole's assay intervals, for example). Other tools show only the first 4096 characters of a long value; this one reads the whole value and returns only the matching rows. Read-only.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `twinId` | string | Yes | The twin that holds the property |
| `property` | string | Yes | The collected property's name |
| `where` | `{field, op, value}[]` | No | Filters that must all hold. `op` is `eq`, `lt`, `lte`, `gt`, `gte` or `contains`; the comparisons are numeric, `eq` and `contains` ignore case |
| `depthAt` | number | No | Keeps the interval row with `from <= depthAt < to`. The from/to fields are found by name (`from_m`/`to_m`, `fromDepth`/`toDepth`, `depth_from`/`depth_to`); without them the tool says so |
| `fields` | string[] | No | Return only these fields of each row |
| `limit` | number | No | Maximum rows to return (default: 50, max: 200) |

Returns `totalRows`, `matched`, `truncated`, the rows' `fields` and the matching `rows`.

**Example:**
```
query_collected_rows { twinId: "DH-007", property: "assays", depthAt: 50 }
```

### Write Tools

#### `call_reducer`

Execute a SpacetimeDB reducer (write operation) by name. Always use `search_reducers` and `get_reducer_info` first to find the correct reducer and its parameter schema.

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| `reducerName` | string | Yes | Reducer name (e.g., "AddTwin") |
| `params` | object | Yes | Parameters matching the reducer signature |

**Example:**
```
call_reducer { reducerName: "AddTwin", params: { twin_data: { twin_id: "sensor-1", dtmi: "dtmi:com:example:Sensor;1" } } }
```

### Import Tools

The tabular-import surface behind the webclient's
[Import Studio](../guides/import-studio.md). Files are parsed **locally in the
tool process** — their contents never enter the model context, only column
profiles, validation summaries and receipts. The MappingSpec JSON Schema is
published as the MCP resource `turbotwin://schemas/mapping-spec-v1`.

| Tool | Purpose |
|------|---------|
| `import_analyze_source` | Parse + profile a CSV/TSV/XLSX/JSON/JSONL file (by `path`, preferred, or inline `content`) → column types, null/unique ratios, samples, fingerprint, plus the project's models to map against |
| `import_validate` | Dry-run a MappingSpec against the source: per-row coercion results, twin-id checks, relationship resolution, create-vs-overwrite counts. Its verdict says how many links have no target twin, or could not be checked without a project connection: those are not counted as relationships. No writes. |
| `import_apply` | Transform and import in chunks through the conflict-aware graph reducer. Merges into existing twins by default (`MergeExisting`: their other properties, position and outgoing relationships stay); `UpdateExisting` replaces them: properties, position, location stream and outgoing relationships the file does not carry are deleted, and so are their geometry, rig and mesh-section bindings. Refuses >5,000 rows without `confirm: true`. Returns a receipt with a `runId` for undo, and a `linkWarning` when links had no target twin and were not created. |
| `import_list_templates` | List saved mapping templates and recent import runs (receipts) |
| `import_save_template` | Save a MappingSpec as a fingerprint-keyed template — re-imports of the same source shape auto-match it |
| `import_undo_run` | Undo an import run: deletes the twins it *created*. What it wrote onto twins that already existed is not reverted. Destructive — confirm with the user first. |

The guided flow is available as the [`/tt-import` command](../claude-plugin/installation.md#available-commands).

### Edit History Tools

Read and reverse changes recorded in the project's edit history — every
twin move, rotation, creation, deletion, and property change is journaled
with who did it and when. See the [Edit History & Undo](../guides/edit-history.md)
guide for the full coverage boundary and undo rules.

| Tool | Purpose |
|------|---------|
| `list_edits` | List the project's edit history (who did what, when), newest first: twin moves and rotations, creates, deletes, property changes, and the kinds that are journaled but not undoable (relationships, models, imports, settings). Read-only. Optional `limit` (default 20, max 100) and `actor` filter. Optional `module`: `core` (default) or `telemetry` for stream, computed channel, alert rule and REST endpoint edits; each module keeps its own journal and edit ids. |
| `undo_edit` | Undo one edit by `editId` (from `list_edits`). Covers twin moves and rotations, twin creations (undo deletes the twin), twin deletions (undo restores the whole twin under its id) and property changes. Needs the Writer role, and works on anyone's edit. It is refused while a newer edit by anyone changed the same part of the target (a move and a rotation are separate parts, as are two properties; a newer edit that was itself undone does not count, a redo does); the conflict error names that edit. Undoing an `Undo` entry performs a redo. An edit that carries an `editGroup` in `list_edits` (a 3D gizmo move and rotation, or several properties set in one call) is undone together with the rest of its group. A refusal returns the server's reason. Pass `module: "telemetry"` for an edit from the telemetry journal. |

### Cinematic Camera (Multiplayer)

These tools wrap the existing `cmdFlyToTwin`, `cmdOrbitTwin`, `cmdLookAtTwin`, `cmdFlyAndLookAt`, `cmdFollowTwin`, `cmdSelectTwins`, `cmdHighlightTwin`, and `cmdStopCamera` reducers. They emit `PlayerCommandEvent` rows that connected UE5 / webclient clients subscribe to in order to drive the cinematic camera.

**Authorization** — the multiplayer module enforces that the caller is a `SessionParticipant` of the target session. This works the same way for two callers:

- **Claude Code (default)** runs with the user's WorkOS identity. Same SpacetimeDB identity as the user's webclient/UE — the user's existing presence row + session participation are inherited automatically. The MCP server does **not** register a separate presence; the user's UE/web client owns the lifecycle.
- **Service-identity agent (e.g., Docker onboarding agent)** runs with `TT_MCP_AGENT_MODE=1`. Registers as `ActorType::Agent`, heartbeats its own presence, and can drive any session it has been invited to as a `SessionParticipant`.

Common optional arguments on every tool:

- `targetPresenceId` — scope the command to a single player; if omitted, the command broadcasts to all session participants.
- `sessionId` — override the session; if omitted, resolved from the caller's active session via their presence row.

#### `fly_to_twin`

Cinematic camera fly-to-twin. Smoothly moves the camera to focus on a twin.

```
Args:
  twinId: string             // required — twin to fly to
  message?: string           // optional caption shown to viewers
  durationMs?: number        // optional fly duration in milliseconds
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Use case: guided tours, demos, or directing user attention to a specific twin.

#### `orbit_twin`

Auto-rotating cinematic orbit around a twin.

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

Use case: showcase a twin from all sides during a demo or explanation.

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

Use case: turn the viewer's attention without disturbing their current vantage point.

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

Use case: cinematic establishing shots where you fly past one asset to frame another (e.g., fly to a vantage point and look at a building).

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

Use case: track vehicles, drones, or any twin whose position changes over time.

#### `select_twins`

Replace the target client's selection with these twins.

```
Args:
  twinIds: string[]          // required — twins to select
  message?: string           // optional caption shown to viewers
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Use case: drive the viewer's selection panel to a specific set of assets for review.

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

Use case: pulse attention onto specific twins during an explanation without disturbing the viewer's selection.

#### `stop_camera`

Stop any active camera action and return the camera to free-look.

```
Args:
  targetPresenceId?: string  // optional — scope to one player
  sessionId?: string         // optional — override session
```

Use case: cancel an in-progress orbit, follow, or fly-to and hand control back to the user.

### Diagnostics

#### `get_connection_status`

Check the health and connection status of all SpacetimeDB modules. Shows whether each module is connected, reconnect attempts, backoff state, and table statistics. A module that is not connected shows its last `connectionError`. Each module's `standing` lists the queries the server subscribes when it connects (`[]`: none), and `onDemand` lists the subscriptions tools hold now. It also reports the server's version and commit, your instance, the login profile, per-module schema drift, and any `actions` to take (see [what the action lines mean](../claude-plugin/installation.md#what-the-tt-status-action-lines-mean)).

| Parameter | Type | Required | Description |
|-----------|------|----------|-------------|
| (none) | | | |

**Example:**
```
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

Tokens are refreshed automatically, including when a tool call finds one expired after your computer slept. If the WorkOS session itself has ended (its maximum length or inactivity timeout), run `/tt-login <profile>` once.

### Module not connected

Check `get_connection_status` (or `/tt-status`) to see which modules are disconnected and which server and profile the session uses. When a database refuses your login, the module's `connectionError` gives the database's reason, for example `<db> refused this login: Connection rejected: JWT org_id 'A' != expected 'B'`. That one means your login is for org A, but the database belongs to org B: `list_my_orgs` lists your orgs, and `switch_org` moves the session to B. Verify that:
- The session is on the login profile and org you expect (`/tt-org`, `/tt-project`)
- Your account has access to those databases
- Headless: `STDB_URI`, `STDB_ORG` and `STDB_PROJECT` (or the module names) point at your instance

### Credential file permissions

The files in `~/.turbotwin/` are created with `chmod 600` (owner read/write only) in a `chmod 700` directory. If you encounter permission issues, verify them:

```bash
ls -la ~/.turbotwin/
```
