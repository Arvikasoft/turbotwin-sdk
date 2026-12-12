# Multiplayer Commands

Guide another participant through a scene. You can move the camera, highlight equipment and select twins for inspection. Use the organization's Multiplayer database (`{org}-mp`) and a session you've joined.

In TypeScript, call the generated camelCase reducers on `connections.multiplayer`. In Unreal, use `USTDBMultiplayerSubsystem`. See the [command list](#command-reference) or [try a short tour](#example-agent-guided-mini-tour).

## How Commands Work

A command creates a temporary row in `player_command_event`. Subscribe before sending the command. Clients that connect later won't receive past commands. Filter the subscription by session and check the target in your handler.

```
caller  ──►  cmd_*  reducer  ──►  player_command_event row
                                          │
                                          ├──►  client A (subscribes, runs handler)
                                          ├──►  client B (subscribes, runs handler)
                                          └──►  ...
```

Each client chooses how to render the command, including the highlight color, flight duration and orbit angle when the caller provides no override.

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

Use the recipient’s current presence ID. A target controls which clients act on the event. Other session participants can still receive the event, so keep private information out of it.

### Resolving `session_id`

Use the session you joined. If the caller has several memberships, check the session ID against the invitation. After subscribing to `my_sessions`, you can look up the current presence like this.

```typescript
const conn = connections.multiplayer;
const active = [...conn.db.mySessions.iter()]
  .find(row => row.isActive && row.presenceId === myPresenceId);
if (!active) throw new Error('Join the session first');
const sessionId = active.sessionId;
```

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

```typescript
await conn.reducers.cmdFlyToTwin({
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

```typescript
await conn.reducers.cmdFlyAndLookAt({
  sessionId,
  targetPresenceId: userPresenceId,
  message: undefined,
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

---

## cmd_clear_selection

Clears the receiving client's current selection.

```
Required:
  session_id: u64

Optional:
  target_presence_id: Option<u64>
```

---

## cmd_set_transparency

Fades one or more twins to a given opacity by swapping their visual-model materials to a transparent material on the receiving client. Use it to reveal what is behind or inside a large asset (e.g. fade a plant building to expose the equipment inside while the camera flies the process line).

```
Required:
  session_id: u64
  twin_ids: Vec<String>         // at least one
  durationMs: undefined,
  message: undefined,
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

```typescript
// Fade the plant building to 25% so the internal ore-flow equipment is visible
await conn.reducers.cmdSetTransparency({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['building-a'],
  durationMs: undefined,
  message: undefined,
  opacity: 0.25,
});

// ...later, restore it
await conn.reducers.cmdSetTransparency({
  sessionId,
  targetPresenceId: traineePresenceId,
  twinIds: ['building-a'],
  durationMs: undefined,
  message: undefined,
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
  | { tag: 'Location'; value: { latitude: number; longitude: number; altitude: number | undefined } };
```

**HTTP `/call` (JSON)**: the two target arguments of a `cmd_fly_and_look_at` body.

```json
{
  "fly_target": { "location": { "latitude": -31.95, "longitude": 115.86, "altitude": { "some": 400.0 } } },
  "look_at_target": { "twin": "pump-07" }
}
```

## Reading the Camera Pose

To find out where a participant is looking, read `my_session_camera_poses`. It includes only people who share a session with you and whose 3D client has reported a camera pose. You can read it without making the session active. For example, with SQL access, run `SELECT * FROM my_session_camera_poses`.

| Columns | Meaning |
|---|---|
| `geo_lat`, `geo_lon` | WGS84 latitude and longitude in degrees |
| `geo_elev` | Metres above the WGS84 ellipsoid |
| `heading_deg`, `pitch_deg` | Heading clockwise from north and pitch positive upward |
| `vfov_deg`, `aspect` | Vertical field of view and width divided by height |

For rendering avatars in an active session, use `my_avatar_states`. That view is empty until you call `enter_session`.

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

conn.db.playerCommandEvent.onInsert((ctx, event) => {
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

Check `target_presence_id` in the receiver. Otherwise every subscribed client acts on a targeted command.

## Example: Agent-Guided Mini Tour

This example sends camera commands to a single trainee. The chat messages go to the session. `Caption` lets supported clients show subtitles. `Standard` suppresses subtitles. Neither tag controls voice playback.

Replace the sample twin IDs and supply your own session, agent and trainee presence IDs. Awaiting a reducer confirms the server call. To pace the tour, allow time for the receiving client to finish each camera movement.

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
  message: undefined,
  flyTarget:     { tag: 'Twin', value: 'observation-deck' },
  lookAtTarget:  { tag: 'Twin', value: 'pump-07' },
  durationMs: 5000,
  lookAtBlendStart: 0.3,
});

await new Promise(resolve => setTimeout(resolve, 5000));

// Emphasize the subject and put it in the inspector
await conn.reducers.cmdHighlightTwin({
  sessionId,
  targetPresenceId: traineePresenceId,
  message: undefined,
  twinIds: ['pump-07'],
  durationMs: 4000,
});

await conn.reducers.cmdSelectTwins({
  sessionId,
  targetPresenceId: traineePresenceId,
  message: undefined,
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
  message: undefined,
  distance: 2000,
  pitch: 30,
  rotateSpeed: 15,
  durationMs: 12000,
});

await new Promise(resolve => setTimeout(resolve, 12000));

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
