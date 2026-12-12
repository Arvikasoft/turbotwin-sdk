# Keybindings Reference

These controls apply to the Unreal client. Open the HUD gear menu and select **Controls** to see the shortcuts for your current camera mode. For setup and C++ examples, see [Camera system](camera-system.md).

## Camera Modes at a Glance

| Mode | Purpose |
|------|---------|
| **FreeLook** | Drone-style navigation with WASD + mouse look |
| **FirstPerson** | Walking character with gravity, mouse look always on |
| **EarthOrbit** | Orbit around the planet center |
| **ActorOrbit** | Orbit around a specific actor |
| **FreeOrbit** | Orbit around a user-placed pivot point |
| **FlyTo** | Automated flight (input disabled during flight) |

## Movement

| Key | Action | Active in |
|-----|--------|-----------|
| `W` / `Up Arrow` | Move forward | FreeLook, FirstPerson |
| `S` / `Down Arrow` | Move backward | FreeLook, FirstPerson |
| `A` / `Left Arrow` | Move left | FreeLook, FirstPerson |
| `D` / `Right Arrow` | Move right | FreeLook, FirstPerson |

Movement is relative to camera yaw. Disabled in all orbit modes and during FlyTo.

## Vertical Movement

| Key | Action | Active in |
|-----|--------|-----------|
| `E` / `PageUp` | Move up (world space) | FreeLook |
| `Q` / `PageDown` | Move down (world space) | FreeLook |

Disabled in FirstPerson (gravity instead), orbit modes, and FlyTo.

## Look and Orbit

| Input | Action | Active in |
|-------|--------|-----------|
| `Mouse` (move) | Look around | FirstPerson (always on) |
| `Hold RMB` + `Mouse` | Look around | FreeLook |
| `Hold RMB` + `Mouse` | Orbit around pivot | EarthOrbit, ActorOrbit, FreeOrbit |

Holding the right mouse button captures the cursor and switches input to game-only mode. Releasing returns the cursor to the UI.

## Speed and Zoom

| Key | Action | Behavior |
|-----|--------|----------|
| `Mouse Wheel` | Move toward or away from the cursor | FreeLook. Hold the right mouse button to move along the camera’s horizontal heading instead |
| `Mouse Wheel` | Adjust walking speed | FirstPerson |
| `Mouse Wheel` | Zoom in or out | Orbit modes |
| `Shift` + `Mouse Wheel` | Adjust speed instead of moving or zooming | FreeLook, FirstPerson and orbit modes |
| `=` / `+` | Increase speed multiplier | All modes |
| `-` / `_` | Decrease speed multiplier | All modes |

The default speed multiplier ranges from 0.1× to 10×. Open **Project Settings > Plugins > TurboTwin > Camera** to review camera defaults.

## FreeOrbit Pivot Control

The FreeOrbit mode lets you reposition the orbit pivot interactively.

| Input | Action |
|-------|--------|
| `Click MMB` | Re-pivot to terrain point under cursor |
| `Hold MMB` + `Mouse` | Pan pivot along the camera plane |

Release the right mouse button before you move the pivot. With orbit switching enabled, releasing the middle button over a twin can switch you to ActorOrbit.

## FirstPerson

Press **Space** to jump. Release it early for a shorter jump.

## Mode Navigation

Press **Escape** to cancel an active tool, exit an orbit, stop a flight, collapse a marker cluster or clear the selection. When nothing is active, Escape opens the system menu. Press it again to close the menu. The scene keeps running while the menu is open.

Guided playback can lock navigation. While locked, Escape won’t interrupt a guided flight or orbit.

## HUD

Press **H** to show or hide the HUD. The gear button opens **Settings**, **Controls**, **Disconnect** and **Quit**. The controls list is read-only and omits the debug keys.

## Debug and Developer

| Key | Action | Active in |
|-----|--------|-----------|
| `Y` | Fire debug line trace from camera forward (logs hits, draws debug geometry) | FreeLook |
| `C` | Toggle the command-test widget overlay | All modes |
| `~` (Tilde) | Open the Unreal console | All modes (engine default) |

## Mode Availability Matrix

A compact view of which input categories are active in each mode.

| Mode | WASD / Arrows | RMB Look | E/Q | Scroll | MMB Pivot | Space (Jump) | Esc (Exit) |
|------|:-:|:-:|:-:|:-:|:-:|:-:|:-:|
| FreeLook | Yes | Yes | Yes | Move | No | No | No |
| FirstPerson | Yes | Always on | No | Speed | No | Yes | No |
| EarthOrbit | No | Orbit | No | Zoom | No | No | Yes |
| ActorOrbit | No | Orbit | No | Zoom | No | No | Yes |
| FreeOrbit | No | Orbit | No | Zoom | Yes | No | Yes |
| FlyTo | No | No | No | No | No | No | Cancel |

## Customizing Keybindings

To add controls in your project, subclass `ATurboTwinCameraController` and override Unreal’s `SetupInputComponent`. Call the base method to keep the plugin’s Enhanced Input bindings.

```cpp
UCLASS()
class AMyProjectCameraController : public ATurboTwinCameraController
{
    GENERATED_BODY()

protected:
    virtual void SetupInputComponent() override
    {
        Super::SetupInputComponent();
        // Add or replace bindings here.
    }
};
```

See the [Camera System](camera-system.md) page for the broader API (FlyTo, Teleport, mode transitions).
