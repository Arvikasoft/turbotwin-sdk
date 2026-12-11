# Multiplayer Commands

Multiplayer commands let agents, admins, and other players drive the camera, highlights, and selection on remote clients within a multiplayer session. They live on the **multiplayer module** (`{org}-mp`), are session-scoped, and are delivered through the public `player_command_event` event table. Use them for guided tours, presentations, cinematic agent narration, or any "show this to that user" workflow.

This page is the canonical reference for every command reducer. For TypeScript SDK call sites the same reducers are exposed in camelCase (e.g. `cmd_fly_to_twin` becomes `cmdFlyToTwin`). For Unreal, callers should go through `USTDBMultiplayerSubsystem` rather than the raw `Tmp` bindings.

## How Commands Work

Every command reducer inserts a row into `player_command_event`, which is broadcast to subscribers and then immediately deleted (event tables never retain rows — though the transaction is still journaled to the commitlog on disk like any other). Connected webclients and Unreal clients subscribe with a `WHERE session_id = ...` filter and react in `on_insert`.

```
caller  ──►  cmd_*  reducer  ──►  player_command_event row
                                          │
                                          ├──►  client A (subscribes, runs handler)
                                          ├──►  client B (subscribes, runs handler)
                                          └──►  ...
```

The receiving client resolves all visual specifics locally (highlight color from the source presence, default flight duration, default orbit pitch, etc.), so commands stay small and intent-focused.

### Authorization

The module enforces that the caller is a `SessionParticipant` of the target `session_id`. This single rule applies to humans and service-identity agents alike:

- The user's webclient or Unreal client is a participant after `enter_session`.
- An agent (Docker-hosted or otherwise) is a participant after being invited and joining the session.
- Calls outside the user's joined sessions are rejected by the reducer.

### Targeting model

Every command takes an optional `target_presence_id`:

| Value | Effect |
|-------|--------|
| `None` (omitted) | Broadcast to every participant of the session. Use for presentations or shared cinematic moments. |
| `Some(presence_id)` | Deliver to a single player. Other participants drop the event in their handler. Use for one-on-one agent guidance, onboarding, or manager-to-trainee direction. |

Resolve `presence_id` from the `presence_state` table for that user. The receiving client filters by comparing `target_presence_id` to its own presence id.

### Resolving `session_id`

For most agents in a default project session:

```typescript
const defaultSession = Session
  .filterByProjectId(projectId)
  .find(s => s.sessionType === SessionType.Default);
const sessionId = defaultSession.sessionId;
```

For session-scoped flows (onboarding, breakout rooms), use the session the agent was invited to, typically resolved from `SessionParticipant` filtered by the agent's identity, or from `PresenceState.activeSessionId`.

## Command Reference

Every command shares `session_id` and `target_presence_id`. The list below names only the command-specific parameters.

| Reducer | Command-specific parameters | Purpose |
|---------|----------------------------|---------|
| [`cmd_fly_to_twin`](#cmd_fly_to_twin) | `twin_id`, `duration_ms?`, `message?` | Fly the camera to a twin |
| [`cmd_fly_to_location`](#cmd_fly_to_location) | `latitude`, `longitude`, `altitude?`, `duration_ms?`, `message?` | Fly the camera to WGS84 coordinates |
| [`cmd_fly_and_look_at`](#cmd_fly_and_look_at) | `fly_target`, `look_at_target`, `duration_ms?`, `look_at_blend_start?`, `message?` | Fly to one target while rotating to face another |
| [`cmd_look_at_twin`](#cmd_look_at_twin) | `twin_id`, `duration_ms?`, `message?` | Rotate to face a twin without moving |
| [`cmd_look_at_location`](#cmd_look_at_location) | `latitude`, `longitude`, `altitude?`, `duration_ms?`, `message?` | Rotate to face WGS84 coordinates without moving |
| [`cmd_orbit_twin`](#cmd_orbit_twin) | `twin_id`, `distance?`, `pitch?`, `rotate_speed?`, `duration_ms?`, `message?` | Cinematic auto-rotating orbit around a twin |
| [`cmd_follow_twin`](#cmd_follow_twin) | `twin_id`, `distance?`, `pitch?`, `message?` | Attach camera to a moving twin (user keeps orbit input) |
| [`cmd_stop_camera`](#cmd_stop_camera) | *(none)* | Cancel any flight, orbit, follow, or look-at and return to free-look |
| [`cmd_highlight_twin`](#cmd_highlight_twin) | `twin_ids`, `duration_ms?`, `message?` | Pulse icon and mesh overlay on one or more twins |
| [`cmd_highlight_geo`](#cmd_highlight_geo) | `twin_ids`, `property_names`, `duration_ms?`, `message?` | Highlight geo visualizations (polygons, lines, points) on twins |
| [`cmd_select_twins`](#cmd_select_twins) | `twin_ids`, `message?` | Replace the receiving client's selection with these twins |
| [`cmd_clear_selection`](#cmd_clear_selection) | *(none)* | Clear the receiving client's selection |
| [`cmd_set_transparency`](#cmd_set_transparency) | `twin_ids`, `opacity`, `duration_ms?`, `message?` | Fade one or more twins to an opacity (auto-revert or explicit restore) |

All parameters with a trailing `?` are optional. `message` is a short, human-readable caption that the receiving client may display alongside the command (e.g. a toast or a chat overlay).

The SDKs and the MCP server take plain values for optional parameters. Over HTTP `/call`, an optional value is a sum type: send `{"some": 2290.0}` for a value and `{"none": []}` for no value. The server rejects a bare value with `expected sum type`.

---

## cmd_fly_to_twin

Flies the receiving client's camera to a twin's location.

```
Required:
  session_id: u64
  twin_id: String

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>      // client default 5000ms when omitted
  message: Option<String>
```

**Use case**: guided tours, demo narration, "let me show you this".

**Example (TypeScript SDK):**
```typescript
conn.reducers.cmdFlyToTwin({
  sessionId,
  targetPresenceId: userPresenceId,
  twinId: 'pump-07',
  message: 'Let me show you the main cooling pump',
  durationMs: 3000,
});
```

---

## cmd_fly_to_location

Flies the receiving client's camera to a WGS84 geo-coordinate.

```
Required:
  session_id: u64
  latitude: f64
  longitude: f64

Optional:
  target_presence_id: Option<u64>
  altitude: Option<f64>         // defaults to terrain level
  duration_ms: Option<u32>      // client default 5000ms
  message: Option<String>
```

**Use case**: pointing at an installation site, a survey waypoint, or any geo location that is not yet a twin.

This command sets a position only. It sets no look direction, so the receiving client chooses the final orientation. To set a full viewpoint, use [`cmd_fly_and_look_at`](#cmd_fly_and_look_at) with a `Location` fly target and a `Twin` or `Location` look-at target.

---

## cmd_fly_and_look_at

Flies the camera to one target while smoothly rotating to face a different target. Both targets are `CommandTarget` (a tagged union of `Twin` or `Location`), so every combination is supported: twin to twin, twin to location, location to twin, location to location.

```
Required:
  session_id: u64
  fly_target: CommandTarget
  look_at_target: CommandTarget

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>            // client default 5000ms
  look_at_blend_start: Option<f32>    // 0.0 to 1.0, default 0.0
  message: Option<String>
```

**`look_at_blend_start`** controls when during the flight the camera begins rotating toward the look-at target:

| Value | Behavior |
|-------|----------|
| `0.0` | Face the look-at target for the entire flight (default) |
| `0.5` | First half: face the travel direction. Second half: blend toward the look-at target. |
| `1.0` | Face the travel direction during the flight, then snap to look-at on arrival |

The blend uses ease-in interpolation (subtle at the start, accelerating).

**Use case**: cinematic establishing shots. Fly past one asset to frame another, e.g. fly to a vantage point and look at a building.

**Example:**
```typescript
conn.reducers.cmdFlyAndLookAt({
  sessionId,
  flyTarget: { tag: 'Twin', value: 'observation-deck' },
  lookAtTarget: { tag: 'Twin', value: 'pump-07' },
  durationMs: 5000,
  lookAtBlendStart: 0.3,
});
```

See [CommandTarget](#commandtarget) for the type's wire format.

---

## cmd_look_at_twin

Rotates the receiving client's camera to face a twin without moving the camera position.

```
Required:
  session_id: u64
  twin_id: String

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>      // client default 500ms
  message: Option<String>
```

**Use case**: direct attention without disturbing the user's vantage point. Pair with `cmd_highlight_twin` for a "look at this" beat during agent narration.

---

## cmd_look_at_location

Rotates the receiving client's camera to face a WGS84 geo-coordinate without moving.

```
Required:
  session_id: u64
  latitude: f64
  longitude: f64

Optional:
  target_presence_id: Option<u64>
  altitude: Option<f64>         // defaults to terrain level
  duration_ms: Option<u32>      // client default 500ms
  message: Option<String>
```

**Use case**: turn the viewer's attention toward a geo point (e.g. a planned construction area or an off-twin event location).

---

## cmd_orbit_twin

Starts a cinematic auto-rotating orbit around a twin. The camera transitions smoothly into the orbit and rotates on its own. Use this for presentations where the agent narrates while the camera revolves around the subject.

```
Required:
  session_id: u64
  twin_id: String

Optional:
  target_presence_id: Option<u64>
  distance: Option<f32>         // 0 / omitted = client / project default
  pitch: Option<f32>            // degrees, default 30, positive = above the subject
  rotate_speed: Option<f32>     // deg/sec, default 20, positive = clockwise from above
  duration_ms: Option<u32>      // 0 / omitted = indefinite; end with cmd_stop_camera
  message: Option<String>
```

**Use case**: showcase a building, vehicle, or asset from every angle. Ideal for opening shots in a demo.

---

## cmd_follow_twin

Attaches the camera to a moving twin with orbit controls. Unlike `cmd_orbit_twin`, there is no auto-rotation and the user keeps manual orbit input. Use this for tracking vehicles, drones, mobile assets, or any twin whose position changes over time.

```
Required:
  session_id: u64
  twin_id: String

Optional:
  target_presence_id: Option<u64>
  distance: Option<f32>         // 0 / omitted = use twin's radius
  pitch: Option<f32>            // degrees, default 30
  message: Option<String>
```

**Note**: `cmd_follow_twin` has no `duration_ms`. The camera stays attached until the user manually disengages or another camera command (or `cmd_stop_camera`) supersedes it.

---

## cmd_stop_camera

Stops any active camera action (flight, orbit, follow, look-at) and returns control to free-look. Universal cancel.

```
Required:
  session_id: u64

Optional:
  target_presence_id: Option<u64>
```

**Use case**: end an indefinite orbit, release a follow, or hand control back after a guided sequence.

---

## cmd_highlight_twin

Pulses the icon widget and applies a mesh overlay on one or more twins. The highlight color is resolved by the receiving client from the source presence's assigned color, so a manager and an agent visually highlight differently.

```
Required:
  session_id: u64
  twin_ids: Vec<String>         // at least one

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>      // client default 5000ms; 0 = no auto-fade
  message: Option<String>
```

**Use case**: emphasize twins referenced by chat or narration. The order in which highlights are issued is the order the user perceives, so an agent can pulse twins one at a time to pace a script.

---

## cmd_highlight_geo

Highlights geospatial visualization actors (polygons, linestrings, points) on one or more twins. Optionally filter to specific geo property names.

```
Required:
  session_id: u64
  twin_ids: Vec<String>         // at least one
  property_names: Vec<String>   // empty = highlight all geo properties on the twin(s)

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>      // client default 5000ms; 0 = no auto-fade
  message: Option<String>
```

**Use case**: emphasize a boundary, a route, an evacuation corridor, or any subset of a twin's geospatial features without touching its base icon highlight.

---

## cmd_select_twins

Replaces the receiving client's current selection with the specified twins. This does not prescribe any visual behavior beyond selection itself: what happens on selection (inspector contents, property list, route highlight) depends on the consuming project's selection tool override.

```
Required:
  session_id: u64
  twin_ids: Vec<String>         // at least one

Optional:
  target_presence_id: Option<u64>
  message: Option<String>
```

**Use case**: drive a viewer's inspector panel to a specific set of assets for review. Common pattern: highlight twins for attention, then select them so the inspector shows their properties.

---

## cmd_clear_selection

Clears the receiving client's current selection.

```
Required:
  session_id: u64

Optional:
  target_presence_id: Option<u64>
```

**Use case**: reset the inspector after a guided beat ends, or clear stale selection before issuing a fresh `cmd_select_twins`.

---

## cmd_set_transparency

Fades one or more twins to a given opacity by swapping their visual-model materials to a transparent material on the receiving client. Use it to reveal what is behind or inside a large asset (e.g. fade a plant building to expose the equipment inside while the camera flies the process line).

```
Required:
  session_id: u64
  twin_ids: Vec<String>         // at least one
  opacity: f32                  // clamped 0.0 (fully transparent) to 1.0 (fully opaque)

Optional:
  target_presence_id: Option<u64>
  duration_ms: Option<u32>      // auto-revert after this long; omitted = stays until restored
  message: Option<String>
```

**Reverting**: there are two ways back to fully opaque:

| Mechanism | Behavior |
|-----------|----------|
| `duration_ms` timer | When set, the client auto-reverts the twin to its original materials after that many ms. |
| `opacity >= 1.0` | Calling `cmd_set_transparency` again with opacity `1.0` immediately restores the twin (the receiving client routes this to a clear). |

If `duration_ms` is omitted, the fade persists until an explicit `opacity >= 1.0` call. Re-issuing with a lower opacity re-applies cleanly at the new value.

**Use case**: agent narration that fades a building/enclosure to show internal flow, X-ray-style reveals, "see-through" beats during a guided tour.

**Example (TypeScript SDK):**
```typescript
// Fade the plant building to 25% so the internal ore-flow equipment is visible
conn.reducers.cmdSetTransparency({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['MZ-INF-BLD-PLANT'],
  opacity: 0.25,
});

// ...later, restore it
conn.reducers.cmdSetTransparency({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['MZ-INF-BLD-PLANT'],
  opacity: 1.0,
});
```

---

## CommandTarget

`fly_and_look_at` uses a tagged union so each target can independently be a twin or a geo coordinate.

**Rust**

```rust
pub struct CommandLocation {
    pub latitude: f64,
    pub longitude: f64,
    pub altitude: Option<f64>,
}

pub enum CommandTarget {
    Twin(String),
    Location(CommandLocation),
}
```

**TypeScript SDK**

```typescript
type CommandTarget =
  | { tag: 'Twin';     value: string }
  | { tag: 'Location'; value: { latitude: number; longitude: number; altitude?: number } };
```

**HTTP `/call` (JSON)**: the two target arguments of a `cmd_fly_and_look_at` body.

```json
{
  "fly_target": { "location": { "latitude": -31.95, "longitude": 115.86, "altitude": { "some": 400.0 } } },
  "look_at_target": { "twin": "pump-07" }
}
```

## Reading the Camera Pose

Commands are one way: they tell a client where to go, not where its user looks. To read the view a user has framed, read the geodetic camera pose through the `my_session_camera_poses` view. It returns the `avatar_state` row of every presence that shares a session with you, and only rows that carry a pose. You do not need an active session, so an agent or a script on HTTP `/call` or `/sql` can read it (`SELECT * FROM my_session_camera_poses`). The columns are `geo_lat`, `geo_lon` (WGS84 degrees), `geo_elev` (metres above the WGS84 ellipsoid), `heading_deg` (0 = north, clockwise), `pitch_deg` (positive up), `vfov_deg` and `aspect` (width / height). A 3D client writes them from its live render camera. A user whose client has not written a pose yet has no row.

Do not use `my_avatar_states` for this. It is for avatar rendering and returns only the avatars of your active session, so it returns no rows for a caller that has not called `enter_session`.

## Reducer Name Mapping

Rust snake_case names map to camelCase in the generated TypeScript SDK and to the `cmd*` PascalCase reducer methods on `UTmpDbConnection` in the Unreal bindings.

| Rust (server) | TypeScript SDK | Unreal (Tmp bindings) |
|---------------|----------------|----------------------|
| `cmd_highlight_twin` | `cmdHighlightTwin` | `CmdHighlightTwin` |
| `cmd_highlight_geo` | `cmdHighlightGeo` | `CmdHighlightGeo` |
| `cmd_fly_to_twin` | `cmdFlyToTwin` | `CmdFlyToTwin` |
| `cmd_fly_to_location` | `cmdFlyToLocation` | `CmdFlyToLocation` |
| `cmd_look_at_twin` | `cmdLookAtTwin` | `CmdLookAtTwin` |
| `cmd_look_at_location` | `cmdLookAtLocation` | `CmdLookAtLocation` |
| `cmd_fly_and_look_at` | `cmdFlyAndLookAt` | `CmdFlyAndLookAt` |
| `cmd_orbit_twin` | `cmdOrbitTwin` | `CmdOrbitTwin` |
| `cmd_follow_twin` | `cmdFollowTwin` | `CmdFollowTwin` |
| `cmd_stop_camera` | `cmdStopCamera` | `CmdStopCamera` |
| `cmd_select_twins` | `cmdSelectTwins` | `CmdSelectTwins` |
| `cmd_clear_selection` | `cmdClearSelection` | `CmdClearSelection` |
| `cmd_set_transparency` | `cmdSetTransparency` | `CmdSetTransparency` |

## Subscribing to Commands

Event tables are not included in `SubscribeToAllTables`. Subscribe explicitly and filter by session:

**TypeScript**

```typescript
const sub = conn.subscriptionBuilder()
  .onApplied(() => console.log('Command subscription active'))
  .subscribe([
    `SELECT * FROM player_command_event WHERE session_id = ${sessionId}`,
  ]);

PlayerCommandEvent.onInsert((ctx, event) => {
  if (event.targetPresenceId !== undefined && event.targetPresenceId !== myPresenceId) return;
  handleCommand(event);
});
```

**Unreal (C++)**

```cpp
TArray<FString> Queries;
Queries.Add(FString::Printf(
    TEXT("SELECT * FROM player_command_event WHERE session_id = %llu"), SessionId));

MultiplayerConn->SubscriptionBuilder()
    ->OnApplied(FOnSubscriptionApplied::CreateLambda([](){
        UE_LOG(LogTemp, Log, TEXT("Command subscription active"));
    }))
    ->Subscribe(Queries);

MultiplayerConn->Db->PlayerCommandEvent->OnInsert.AddDynamic(
    this, &UCommandHandler::HandleCommandEvent);
```

The `target_presence_id` check belongs in the client handler. Skipping it makes broadcast commands feel correct but turns targeted commands into broadcast-to-self, which is rarely what you want.

## Example: Agent-Guided Mini Tour

A single interleaved sequence (chat + camera + highlight + selection) targeted at one trainee.

Agents send chat through `sendAgentChatMessage`, which takes a presentation
`tag`: `Caption` marks the message eligible for an on-screen subtitle on
clients that support captions; `Standard` (the default for all other send
paths, including human `sendChatMessage`) is never subtitled. The tag only
controls subtitle display, not whether the message is voiced.

```typescript
// Narrate the moment (Caption = subtitle-eligible)
await conn.reducers.sendAgentChatMessage({
  presenceId: agentPresenceId,
  sessionId,
  content: 'Let me show you the cooling system.',
  tag: { tag: 'Caption' },
});

// Cinematic establishing shot
await conn.reducers.cmdFlyAndLookAt({
  sessionId,
  targetPresenceId: traineePresenceId,
  flyTarget:     { tag: 'Twin', value: 'observation-deck' },
  lookAtTarget:  { tag: 'Twin', value: 'pump-07' },
  durationMs: 5000,
  lookAtBlendStart: 0.3,
});

// Emphasize the subject and put it in the inspector
await conn.reducers.cmdHighlightTwin({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['pump-07'],
  durationMs: 4000,
});

await conn.reducers.cmdSelectTwins({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['pump-07'],
});

// Explain
await conn.reducers.sendAgentChatMessage({
  presenceId: agentPresenceId,
  sessionId,
  content: 'The temperature sensor on top is reading above normal.',
  tag: { tag: 'Caption' },
});

// Cinematic orbit while narrating
await conn.reducers.cmdOrbitTwin({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinId: 'pump-07',
  distance: 2000,
  pitch: 30,
  rotateSpeed: 15,
  durationMs: 12000,
});

// Hand control back
await conn.reducers.cmdStopCamera({
  sessionId,
  targetPresenceId: traineePresenceId,
});
await conn.reducers.cmdClearSelection({
  sessionId,
  targetPresenceId: traineePresenceId,
});
```

## See Also

- [Authentication](../authentication.md) for the role / per-org module model that grants multiplayer access.
- [Unreal Plugin Modules](../unreal-plugin/modules.md) for `STDBMultiplayerModuleBindings` and the `USTDBMultiplayerSubsystem` wrapper.
- [MCP Server Setup](../mcp-server/setup.md) for the cinematic camera tools that wrap these reducers as MCP tools.
