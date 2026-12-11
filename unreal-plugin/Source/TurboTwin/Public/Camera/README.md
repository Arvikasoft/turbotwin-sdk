# Camera System

Drone-style camera system for TurboTwin projects. Provides free-look controls, smooth interpolated camera flights with terrain avoidance, orbit cameras for Earth overview and actor inspection, and instant teleportation.

## Architecture

```
ATurboTwinCameraController (PlayerController)
├── Manages camera modes (FreeLook, FlyTo, EarthOrbit, ActorOrbit)
├── Enhanced Input bindings (WASD, mouse, scroll)
├── Routes input to orbit components when in orbit mode
├── TeleportTo*() — instant positioning
└── FlyTo*() — wraps FlightComponent for smooth flights
    │
    ▼
ATurboTwinCameraPawn (Pawn)
├── USceneComponent (root)
├── UCameraComponent (uses pawn control rotation in FreeLook/FlyTo)
├── UTurboTwinCameraFlightComponent
│   ├── FlyToLocation() — world-space flight (steers toward the destination while visible, travel direction while blocked)
│   ├── FlyToGeoCoordinate() — WGS84 → Unreal conversion
│   └── FlyToTwin() — fly to a digital twin actor
├── UTurboTwinCameraOrbitBaseComponent (abstract base)
│   ├── Shared orbit state, interpolation, spherical positioning
│   ├── UTurboTwinCameraEarthOrbitComponent
│   │   └── Orbits around Earth center (via GeoReferencingSystem)
│   └── UTurboTwinCameraActorOrbitComponent
│       └── Orbits around any target actor
```

## Camera Modes

| Mode | Description | Input |
|------|-------------|-------|
| **FreeLook** | Drone controls — WASD/arrow move, RMB+mouse look, Q/E vertical, scroll speed | All enabled |
| **FlyTo** | Automated smooth flight in progress | All disabled |
| **EarthOrbit** | Orbit around Earth center | RMB+mouse orbits, scroll zooms. WASD/arrows/Q/E disabled |
| **ActorOrbit** | Orbit around a target actor | RMB+mouse orbits, scroll zooms. WASD/arrows/Q/E disabled |
| **FreeOrbit** | Orbit around an arbitrary world point under the cursor | RMB+mouse orbits, scroll zooms, MMB-click re-pivots, MMB-drag pans. WASD/arrows/Q/E disabled |
| **FirstPerson** | Grounded walking pawn with gravity, jump, and capsule collision | Hold RMB to look, WASD/arrows walk along ground plane, Space jumps. Q/E/PageUp/PageDown vertical disabled. |

Step/tour logic and mode-switching keys are the consuming project's responsibility. Subclass `ATurboTwinCameraController` or listen to `OnFlightComplete` to add project-specific camera behavior.

### User Navigation Lock

`SetUserNavigationLocked(true)` / `IsUserNavigationLocked()` lock all direct user navigation input across every mode: WASD/arrow move, mouse look, Q/E vertical, scroll, speed keys, RMB/MMB mode gestures, jump, and Esc orbit exit. Programmatic camera moves (`FlyToTwin`, `FlyToLocation`, orbit entry, agent commands via `UPlayerCommandDispatcher`) are unaffected because they call the flight/orbit APIs directly. `UTwinSelectionToolBase` also suppresses the F-key camera focus while locked. Intended for guided playback where an external driver (e.g. an orientation agent) owns the camera; the consuming project is responsible for unlocking and for telling the user why input is ignored.

## Controls

| Action | Key | FreeLook | Orbit Modes |
|--------|-----|----------|-------------|
| Move forward/back/left/right | W/A/S/D or Arrow keys | Move (relative to yaw) | Disabled |
| Look around / Orbit | RMB + Mouse | Look around | Orbit yaw/pitch |
| Move up/down | E / Q or PageUp / PageDown | World-space vertical | Disabled |
| Change speed / Zoom | Mouse Wheel | Multiplier 0.1x – 10x | Zoom in/out |
| Re-pivot (FreeOrbit only) | MMB click | — | Sets pivot to cursor terrain hit |
| Pan (FreeOrbit only) | MMB drag | — | Slides pivot along camera plane |
| Jump (FirstPerson only) | Space | — | — |

WASD and arrow keys are mapped to the same `IA_Move` action — both work simultaneously. Same goes for E/Q and PageUp/PageDown on `IA_VerticalMove`. UI focus on a widget that consumes arrow / page keys (Slate buttons, etc.) takes precedence via Enhanced Input mapping context priorities, so they won't interfere with menu navigation.

## FreeOrbit

Lets users orbit around any point in the scene (not tied to a selected actor or geo location), similar to RTS / CAD viewer cameras.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());

// Enter FreeOrbit. Pivot is set from the cursor raycast at the moment of entry —
// uses the channel from UTurboTwinSettings::TerrainTraceChannel so consumer
// projects can rebind it to a custom terrain channel.
CC->EnterFreeOrbitMode();
```

| Behavior | Detail |
|----------|--------|
| Initial pivot | Cursor raycast on `TerrainTraceChannel`. If the ray misses, falls back to a point at `FreeOrbitFallbackDepth` cm in front of the camera. |
| Re-pivot | MMB click → re-runs the cursor raycast and snaps the pivot to the new hit point. |
| Pan | MMB drag → slides the pivot along the camera-local right/up axes. Speed scales with current orbit distance and `FreeOrbitPanSensitivity`. |
| Orbit | RMB + mouse → rotates yaw/pitch around the pivot (same as Earth/Actor orbit). |
| Zoom | Scroll wheel → exponential zoom toward/away from the pivot. |
| Visualization | A `UWidgetComponent` (`PivotMarkerWidget`) on `ATurboTwinCameraPawn` set to `EWidgetSpace::Screen` shows the pivot location. The base orbit class pins the pawn at the orbit center each tick, so the widget is automatically at the pivot — no extra actor or per-frame sync. FreeOrbit toggles `SetVisibility(true/false)` on Activate/Deactivate. Same screen-space mechanism as twin icons, so the dot keeps a true constant pixel size at any zoom (vs. `UMaterialBillboardComponent::bSizeIsInScreenSpace`, which still grows visibly when the camera is kilometres out). Default class is `UOrbitPivotMarkerWidget` (a small circular dot using `T_Circle`); override `PivotMarkerWidgetClass` on the pawn for a different look. |
| Snap-to-actor hover cue | While the pivot marker is visible **and** `bEnableOrbitPanModeSwitch` is on, a ~15 Hz crosshair trace highlights the twin under the dot in cyan via `UTwinHighlightSubsystem` — the same twin an MMB release would snap into ActorOrbit (see `HandleMiddleMouseReleased`). Honors the roundtrip gate: the just-unlocked twin (`GetSnapSuppressedTwin()`) is **not** highlighted, because the next release on it hovers out rather than snapping. The cue is cascade-suppressed, slow-breathing (0.7 Hz), and skipped if the twin is already highlighted by selection/agents; it clears on hover-out and on Deactivate. Driven by `UpdateHoverHighlight()` in `TickComponent`. |

Settings live under **Project Settings > Plugins > TurboTwin > Camera > Free Orbit**:

| Field | Default | Notes |
|-------|---------|-------|
| `FreeOrbitDefaultDistance` | 50 000 cm | Snap distance when entering with the camera at the pivot. |
| `FreeOrbitMinDistance` / `MaxDistance` | 1 000 / 5 000 000 cm | User zoom limits. |
| `FreeOrbitPositionInterpSpeed` | 3.0 | Yaw/pitch/distance smoothing. |
| `FreeOrbitInputSensitivity` | 1.0 | Yaw/pitch input scale. |
| `FreeOrbitZoomSensitivity` | 0.15 | Exp-zoom rate per scroll tick. |
| `FreeOrbitMin/MaxPitchAngle` | -89 / 89 | Pitch clamps. |
| `FreeOrbitFallbackDepth` | 50 000 cm | Pivot depth when the cursor raycast misses. |
| `FreeOrbitPanSensitivity` | 1.0 | MMB-drag pan scale. |
| `FreeOrbitMaxTraceDistance` | 100 000 000 cm | Cursor raycast length. |

## FirstPerson

Grounded walking pawn with gravity, jump, and capsule collision — useful for inspecting facilities, warehouses, or ground-level perspectives in a twin.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());
CC->SetTurboTwinCameraMode(ETurboTwinCameraMode::FirstPerson);
// or via the camera-mode dropdown widget → "First Person"
```

| Behavior | Detail |
|----------|--------|
| Pawn class | `ATurboTwinFirstPersonPawn` (subclass of `ACharacter`). The capsule + `UCharacterMovementComponent` give gravity, slope handling, step-up, and collision for free. |
| Possession | Controller swaps from `ATurboTwinCameraPawn` to the FP pawn on entry; swaps back on exit. The FP pawn is lazy-spawned on first FirstPerson entry and kept across re-entries. |
| Position handoff | On entry: snap FP pawn to the camera's current view location, then line-trace down with the capsule's own channel and responses (Pawn; hits ground surfaces and twin models, ignores other pawns) and place feet on the surface (capsule center = ground + half-height + 2 cm clearance). On exit: copy current FP camera pose back to the camera pawn. |
| Movement | WASD / arrow keys → `Character->AddMovementInput` along yaw-only forward+right; `CharacterMovementComponent` handles the rest. Q/E and PageUp/PageDown disabled — you can't fly. |
| Look | Hold RMB to look, same as FreeLook. Body yaw rotates with controller; pitch stays on the camera. |
| Jump | Space → `Character->Jump()` / release → `StopJumping()` (Character variable-jump cap on early release). |

Settings live under **Project Settings > Plugins > TurboTwin > Camera > First Person**:

| Field | Default | Notes |
|-------|---------|-------|
| `FirstPersonWalkSpeed` | 600 cm/s | `MaxWalkSpeed` on the movement component. |
| `FirstPersonJumpVelocity` | 600 cm/s | `JumpZVelocity` on the movement component. |
| `FirstPersonCapsuleHalfHeight` | 88 cm | Capsule half-height (~human upper-body). |
| `FirstPersonCapsuleRadius` | 34 cm | Capsule radius. |
| `FirstPersonEyeHeightOffset` | 64 cm | Camera Z offset from capsule center. With defaults, eye height ≈ 88 + 64 = 152 cm above ground. |
| `FirstPersonGravityScale` | 2.5 | Per-character `GravityScale` multiplier on world gravity. Higher = snappier jumps and faster falls. Cesium scenes feel floaty at 1.0 due to km-scale terrain dwarfing a real-world ~1.8 m jump; 2.5 gives a crisp walking-sim feel. Doesn't affect other actors. |

Sprint, crouch, and stamina are out of scope for v1 — add via project subclass or extend with extra input actions.

## Orbit Mode API

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());

// Enter Earth orbit (overview of entire planet)
CC->EnterEarthOrbitMode();

// Orbit around a specific actor (e.g., a twin, building, vehicle)
CC->EnterActorOrbitMode(SomeActor);

// Return to FreeLook
CC->ExitOrbitMode();
```

Orbit modes compute initial yaw/pitch/distance from the current pawn position using inverse spherical math, so there's no camera snap on entry. Exiting orbit mode syncs the controller rotation to avoid snapping back to FreeLook.

FlyTo during orbit mode stores the previous mode and returns to it after flight completes.

## Flight API

Smooth animated transitions with ease-out cubic easing.

```cpp
// From controller (preferred)
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());
CC->FlyToTwin("MY-TWIN-ID", 3.0f);
CC->FlyToGeoCoordinate(67.256, -156.752, 625.0, 2.0f);
CC->FlyToLocation(FVector(1000, 2000, 500), FRotator(-30, 45, 0));
```

### FlyToTwin Parameters

```cpp
void FlyToTwin(
    const FString& TwinId,
    float InDuration = 2.0f,
    float StopDistance = 0.0f,   // Stop N units away from the twin
    bool bLookAtDestination = true       // Face the destination at arrival (vs. face travel direction)
);
```

## LookAt API

Rotate the camera to face a target without moving. Smooth interpolation with ease-out cubic easing.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());

// Look at a twin (0.5s default rotation)
CC->LookAtTwin("sensor-42", 0.5f);

// Look at a geo-coordinate
CC->LookAtLocation(59.3293, 18.0686, 0.0, 0.5f);
```

## FlyAndLookAt API

Fly to one target while smoothly rotating to face a different target. The `LookAtBlendStart` parameter controls when the camera starts rotating toward the look-at target during the flight (0.0 = immediately, 1.0 = on arrival). Uses ease-in interpolation.

```cpp
// Fly to pump-07 while looking at sensor-42
CC->FlyToTwinLookAtTwin("pump-07", "sensor-42", 5.0f, /*BlendStart=*/0.3f);

// Fly to a twin while looking at a geo-coordinate
CC->FlyToTwinLookAtLocation("pump-07", 59.3293, 18.0686, 0.0, 5.0f, /*BlendStart=*/0.0f);
```

Moving twins are followed: the camera ends at a non-Static fly twin's position at arrival (the same deferred tracking as `FlyToTwin`) and faces the look-at twin where it is now.

## Teleport API

Instant camera movement (no animation). Useful for initial positioning, respawning, or when smooth transitions aren't needed.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());
CC->TeleportToTwin("MY-TWIN-ID");
CC->TeleportToGeoCoordinate(67.256, -156.752, 625.0);
CC->TeleportToLocation(FVector(1000, 2000, 500), FRotator(-30, 45, 0));
```

Teleport methods automatically cancel any in-progress flight and set the camera to FreeLook mode. `TeleportToTwin` stands outside the twin's bounds, facing its geometry centre.

## Obstacle Avoidance

The flight component detects terrain and geometry between start and destination, then builds a path that arcs over obstacles. The system is designed for Cesium 3D Tiles terrain but works with any collidable geometry.

### Properties

| Property | Default | Description |
|----------|---------|-------------|
| `bAvoidObstacles` | `true` | Enable/disable obstacle avoidance |
| `ObstacleClearance` | `200` | Extra clearance above detected geometry (Unreal units) |
| `PathSampleInterval` | `5000` | Distance between probe samples (Unreal units, ~50m) |
| `MinPathSamples` | `5` | Minimum probe samples regardless of distance |
| `MaxPathSamples` | `64` | Maximum probe samples (editable up to 256) |
| `TraceChannel` | `Visibility` | Collision channel for traces |

### Debug Properties

| Property | Default | Description |
|----------|---------|-------------|
| `bShowDebugTraces` | `false` | Show debug trace visualizations |
| `DebugTraceDuration` | `60` | Duration in seconds for debug lines |

At runtime, `tt.Camera.FlightDebug 1` in the console turns the same drawing on without editing the component.

### Debug Visualization Colors

| Color | Meaning |
|-------|---------|
| Green line | Direct path is clear (no avoidance needed) |
| Red line + point | Direct path blocked (hit location) |
| Yellow line + orange point | Downward terrain probe (sample → ground hit) |
| Cyan line | Cover check: nothing above the endpoint (surface flight) |
| Magenta line + point | Cover check hit: endpoint is under something, flight goes direct |
| Green sphere | Raised sample point on avoidance path |
| Green curve | Final spline path |
| Blue line | Shortcut path (skipping terrain-hugging segments) |

### Algorithm Overview

1. **Quick check** — direct trace from start to end. If clear, use simple lerp.
2. **Distance-based sampling** — compute `N = ceil(distance / PathSampleInterval) + 1`, clamped to `[MinPathSamples, MaxPathSamples]`.
3. **Downward probes** — at each sample, trace downward to find ground height. Set `RequiredZ = groundZ + ObstacleClearance`.
4. **Forward traces with convergence** — trace between consecutive raised samples. If blocked, find obstacle top via downward trace and raise both endpoints. Loop until all segments are clear (max N passes).
5. **Smoothing** — prevent extreme spikes by clamping points far above their neighbors.
6. **Shortcut pass** — find contiguous regions of raised points. If a direct trace from the entry to the exit of a raised region is clear, flatten intermediate points onto that direct line. This prevents the camera from hugging terrain contours unnecessarily.
7. **Validation** — trace all interior segments of the final path. If any are still blocked, fall back to direct lerp.
8. **Spline construction** — build `FInterpCurveVector` with linear interpolation between raised samples. An arc-length LUT (100 steps) ensures constant-speed traversal.

### Multi-Channel Tracing

Cesium 3D Tiles terrain responds differently depending on tile LOD and streaming state. The system tries 5 trace strategies in order:

1. Configured channel (default Visibility) with complex collision
2. Same channel with simple collision
3. WorldStatic with complex collision
4. Object type query (WorldStatic + WorldDynamic + PhysicsBody) with complex
5. Object type with simple collision

### Behavior Summary

| Condition | Result |
|-----------|--------|
| Clear path | Direct lerp (no overhead) |
| Short flight (<500 units) | Direct lerp (skip avoidance) |
| Obstacles detected, clear arc found | Spline arc with shortcutting |
| No clear raised path possible | Falls back to direct lerp |

Set `bAvoidObstacles = false` on the component for guaranteed straight-line flights.

## Interpolation

Uses ease-out cubic easing: `1 - (1 - t)^3`

This gives smooth deceleration — the camera moves quickly at first and slows as it approaches the target. A looping `FTimerHandle` runs the update once per rendered frame with the real frame delta.

When following a spline path, the camera faces the travel direction (spline tangent) during 0-70% of the flight, then blends toward the target rotation for the final 30%.

## Project Settings

Camera orbit settings are configurable in **Project Settings > Plugins > TurboTwin > Camera**:

| Category | Settings |
|----------|----------|
| Camera | DefaultCameraMode |
| Camera\|Earth Orbit | DefaultDistance, MinDistance, MaxDistance, PositionInterpSpeed, RotationInterpSpeed, InputSensitivity, ZoomSensitivity |
| Camera\|Actor Orbit | Same structure with actor-scale defaults. `bActorOrbitClampPitch` (default true) gates the `ActorOrbitMin/MaxPitchAngle` clamps; disable for full 360-degree spins around floating targets like spacecraft. |

Components read these settings in BeginPlay. Per-instance overrides are also supported via the component properties.

## Editor Test Buttons

The camera controller exposes CallInEditor buttons for testing flights and highlights without writing code:

| Category | Button | Description |
|----------|--------|-------------|
| Flight | EditorFlyToTarget | Fly to `EditorFlyToTargetLocation` |
| Flight | EditorFlyToTwin | Fly to `EditorTwinId` twin |
| Flight | EditorFlyToTargetNoAvoidance | Fly to target without obstacle avoidance |
| Flight | EditorCancelFlight | Cancel current flight |
| Highlight | EditorHighlightTwin | Highlight twin marker |
| Highlight | EditorHighlightArea | Highlight polygon geo |
| Highlight | EditorHighlightRoute | Highlight linestring geo |
| Highlight | EditorClearAllHighlights | Clear all highlights |
| Mode Switch | EditorSwitchToFreeLook | Switch to FreeLook |
| Mode Switch | EditorSwitchToEarthOrbit | Switch to Earth Orbit |
| Mode Switch | EditorSwitchToActorOrbit | Switch to Actor Orbit |

## Integration Points

- **TurboTwinSubsystem** — `GetTwinActorInSceneById()` for FlyToTwin
- **GeoReferencingSystem** — WGS84 → Unreal coordinate conversion for FlyToGeoCoordinate and EarthOrbit center computation
- **Game Mode** — Set `DefaultPawnClass = ATurboTwinCameraPawn` and `PlayerControllerClass = ATurboTwinCameraController`
