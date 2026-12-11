# Camera System

The TurboTwin plugin includes a camera system for navigating digital twin scenes. It provides drone-style free-look controls, smooth animated flights to locations and twins, orbit cameras for overview and inspection, and instant teleportation.

## Setup

Configure your Game Mode to use the TurboTwin camera classes:

```cpp
AMyGameMode::AMyGameMode()
{
    DefaultPawnClass = ATurboTwinCameraPawn::StaticClass();
    PlayerControllerClass = ATurboTwinCameraController::StaticClass();
}
```

Or set these in Blueprint via your Game Mode's class defaults.

## Camera Modes

The system supports four camera modes:

| Mode | Description |
|------|-------------|
| **FreeLook** | Drone-style navigation with WASD movement and mouse look |
| **FlyTo** | Automated smooth camera flight (input disabled during flight) |
| **EarthOrbit** | Orbit around Earth center for planetary overview |
| **ActorOrbit** | Orbit around a specific actor for close inspection |

## Controls

Common bindings:

| Action | Key | Notes |
|--------|-----|-------|
| Move forward/back/left/right | W/A/S/D | Relative to camera direction |
| Look around | Right Mouse + Mouse | Hold RMB to rotate view |
| Move up/down | E / Q | World-space vertical movement |
| Change speed / Zoom | Mouse Wheel | Speed multiplier in FreeLook, zoom in orbit modes |
| Exit orbit mode | Escape | Returns to FreeLook |

In orbit modes, WASD and Q/E are disabled. RMB+mouse orbits around the target and scroll zooms in/out.

See the [Keybindings Reference](keybindings.md) for the full list, including FreeOrbit pivot control (MMB), FirstPerson jump (Space), speed adjustment keys (+/-), and debug bindings.

## Flying to Locations

Smooth camera flights with ease-out deceleration. The camera moves quickly at first and slows as it approaches the destination.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());

// Fly to a world-space location
CC->FlyToLocation(FVector(1000, 2000, 500), FRotator(-30, 45, 0), 3.0f);

// Fly to a digital twin by ID
CC->FlyToTwin(TEXT("SENSOR-001"), 2.0f);

// Fly to a twin, stopping 500 units away and facing it
CC->FlyToTwin(TEXT("PUMP-003"), 2.0f, 500.0f, true);

// Fly to GPS coordinates (WGS84)
CC->FlyToGeoCoordinate(67.256, -156.752, 625.0, 2.5f);
```

### Listening for Flight Completion

```cpp
// Bind to the flight completion event
UTurboTwinCameraFlightComponent* FC = CC->GetPawn()->FindComponentByClass<UTurboTwinCameraFlightComponent>();
FC->OnFlightComplete.AddDynamic(this, &UMyClass::OnCameraArrived);
```

## Teleporting

Instant camera movement without animation. Useful for initial positioning or when smooth transitions aren't needed.

```cpp
CC->TeleportToLocation(FVector(5000, 3000, 1000), FRotator(-45, 90, 0));
CC->TeleportToTwin(TEXT("SENSOR-001"));
CC->TeleportToGeoCoordinate(67.256, -156.752, 625.0);
```

Teleport automatically cancels any in-progress flight.

## Orbit Modes

Orbit cameras rotate around a fixed center point, useful for inspecting objects or getting an overview of the scene.

```cpp
// Orbit around Earth center (planetary overview)
CC->EnterEarthOrbitMode();

// Orbit around a specific actor
CC->EnterActorOrbitMode(SomeActor);

// Return to FreeLook
CC->ExitOrbitMode();
```

The camera smoothly transitions into orbit position without any snap. If a flight is started during orbit mode, the camera returns to the same orbit mode after the flight completes.

## Terrain Avoidance

When flying between two points, the camera automatically detects terrain and obstacles along the path and arcs over them. This works with Cesium 3D Tiles terrain and any other collidable geometry.

The system:
1. Probes the direct path between start and destination
2. If obstacles are detected, samples the terrain at regular intervals along the path
3. Raises the flight path above detected obstacles with configurable clearance
4. Optimizes the path to fly directly over obstacles rather than hugging the terrain contour

Terrain avoidance is enabled by default. To disable it for guaranteed straight-line flights, set `bAvoidObstacles = false` on the flight component.

| Property | Default | Description |
|----------|---------|-------------|
| `bAvoidObstacles` | `true` | Enable/disable terrain avoidance |
| `ObstacleClearance` | `200` | Extra clearance above terrain (Unreal units) |
| `PathSampleInterval` | `300` | Distance between terrain probe points (Unreal units) |

## Subclassing

The camera controller is designed to be subclassed for project-specific behavior. Step sequences, tours, and custom navigation logic should be implemented in the consuming project:

```cpp
UCLASS()
class AMyProjectCamera : public ATurboTwinCameraController
{
    GENERATED_BODY()

public:
    UFUNCTION(BlueprintCallable)
    void FlyToStep(const FString& StepId)
    {
        FVector Location = GetStepLocation(StepId);
        FRotator Rotation = GetStepRotation(StepId);
        FlyToLocation(Location, Rotation, 2.5f);
    }
};
```

## Project Settings

Orbit camera settings are configurable in **Project Settings > Plugins > TurboTwin > Camera**:

| Setting | Description |
|---------|-------------|
| DefaultCameraMode | Initial camera mode on play |
| Earth Orbit distances | Default, min, and max orbit distance for Earth orbit |
| Actor Orbit distances | Default, min, and max orbit distance for actor orbit |
| Interpolation speeds | Position and rotation smoothing for orbit modes |
| Input sensitivity | Mouse and scroll sensitivity for orbit modes |

## Requirements

- **For FlyToTwin / TeleportToTwin**: Twins must be spawned in the scene via `UTurboTwinSubsystem`
- **For FlyToGeoCoordinate / TeleportToGeoCoordinate**: An `AGeoReferencingSystem` actor in the level. A level without one, and without a Cesium georeference, gets one from the plugin when the session sets up the project's location
- **For EarthOrbit**: A geo-referencing system (Unreal native or Cesium) must be configured
- **For terrain avoidance**: Terrain must have collision enabled (Cesium 3D Tiles have this by default)
