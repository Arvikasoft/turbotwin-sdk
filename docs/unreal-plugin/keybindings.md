# Keybindings Reference

Complete reference for all keyboard and mouse bindings in the TurboTwin Unreal plugin. All bindings are defined in `ATurboTwinCameraController` and use Unreal's Enhanced Input system.

Behavior often depends on the active camera mode, so each table notes which modes the binding applies to. See [Camera System](camera-system.md) for an overview of the modes.

> **Webclient and Launcher:** Neither has custom keybindings. The bindings below apply to the Unreal client.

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
| `Mouse Wheel` | Adjust speed multiplier | FreeLook, FirstPerson (multiplies by 1.2x per tick) |
| `Mouse Wheel` | Zoom in / out | Orbit modes (exponential, scales with distance) |
| `Shift` + `Mouse Wheel` | Force speed adjust | All modes (overrides zoom in orbit modes) |
| `=` / `+` | Increase speed multiplier | All modes |
| `-` / `_` | Decrease speed multiplier | All modes |

Speed multiplier range: 0.1x to 10.0x. Defaults are configurable in **Project Settings > Plugins > TurboTwin > Camera**.

## FreeOrbit Pivot Control

The FreeOrbit mode lets you reposition the orbit pivot interactively.

| Input | Action |
|-------|--------|
| `Click MMB` | Re-pivot to terrain point under cursor |
| `Hold MMB` + `Mouse` | Pan pivot along the camera plane |

MMB is ignored while RMB is held (you can orbit OR re-pivot, not both at once).

## FirstPerson

| Key | Action |
|-----|--------|
| `Space` | Jump (variable height: release early for a shorter hop) |

## Mode Navigation

| Key | Action |
|-----|--------|
| `Escape` | Exit current orbit mode and return to FreeLook |
| `Escape` | Open the menu (Settings, Controls, Disconnect, Quit) |

Escape first cancels whatever is in progress: an active tool, an orbit, a flight, an expanded marker cluster or the selection. Only when none of those is active does it open the menu. Inside the menu, Escape closes it. The world keeps running while the menu is open.

## HUD

| Key | Action | Active in |
|-----|--------|-----------|
| `H` | Show / hide all HUD UI | All modes |

The menu also opens from the gear button on the HUD rail. Its Controls page lists the keys of each camera mode and the ones that work in every mode (read only; debug keys are not listed).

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
| FreeLook | Yes | Yes | Yes | Speed | No | No | No |
| FirstPerson | Yes | Always on | No | Speed | No | Yes | No |
| EarthOrbit | No | Orbit | No | Zoom | No | No | Yes |
| ActorOrbit | No | Orbit | No | Zoom | No | No | Yes |
| FreeOrbit | No | Orbit | No | Zoom | Yes | No | Yes |
| FlyTo | No | No | No | No | No | No | No |

## Customizing Keybindings

The bindings above are created in `ATurboTwinCameraController` using the Enhanced Input system. To customize them in a consuming project, subclass the controller and override `SetupInputBindings` (or replace the input mapping context entirely):

```cpp
UCLASS()
class AMyProjectCameraController : public ATurboTwinCameraController
{
    GENERATED_BODY()

protected:
    virtual void SetupInputBindings() override
    {
        Super::SetupInputBindings();
        // Add or replace bindings here.
    }
};
```

See the [Camera System](camera-system.md) page for the broader API (FlyTo, Teleport, mode transitions).
