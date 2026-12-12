# Camera System

Use **FreeLook** to explore the scene, **FirstPerson** to walk through it, and an orbit mode to inspect an object or site. Use **FlyTo** for a guided camera move or teleport for an instant change of view.

## Setup

`TurboTwinGameMode` supplies the camera. For a custom game mode, set the pawn and controller in the Blueprint’s class defaults or in your C++ constructor.

```cpp
AMyGameMode::AMyGameMode()
{
    DefaultPawnClass = ATurboTwinCameraPawn::StaticClass();
    PlayerControllerClass = ATurboTwinCameraController::StaticClass();
}
```

## Camera Modes

Choose a mode for the task.

| Mode | Description |
|------|-------------|
| **FreeLook** | Drone-style navigation with WASD movement and mouse look |
| **FlyTo** | Automated smooth camera flight (input disabled during flight) |
| **EarthOrbit** | Orbit around Earth center for planetary overview |
| **ActorOrbit** | Orbit around a specific actor for close inspection |
| **FreeOrbit** | Orbit a point you pick in the scene |
| **FirstPerson** | Walk with gravity, look around and jump |

## Controls

| Task | Control |
|---|---|
| Move in FreeLook or FirstPerson | WASD or arrow keys |
| Look around | Hold the right mouse button and drag in FreeLook. Move the mouse in FirstPerson |
| Move vertically in FreeLook | E to rise, Q to descend |
| Adjust speed | Shift + mouse wheel or the + and − keys |
| Orbit a target | Hold the right mouse button and drag. Scroll to zoom |
| Exit orbit | Escape |

In FreeLook, scrolling moves the camera toward or away from the cursor. In FirstPerson, scrolling adjusts walking speed. See the [full keybindings](keybindings.md) for pivot controls, shortcuts and mode restrictions.

## Flying to Locations

Pick **one** of these calls from a possessed camera pawn. Durations are in seconds. A flight starts quickly and slows as the camera approaches the target.

```cpp
ATurboTwinCameraController* CC = Cast<ATurboTwinCameraController>(GetController());
if (!CC) return;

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
// CC is the camera controller. Bind before starting a flight.
if (CC && CC->GetPawn())
{
    if (auto* Flight = CC->GetPawn()->FindComponentByClass<UTurboTwinCameraFlightComponent>())
    {
        Flight->OnFlightComplete.AddDynamic(this, &UMyClass::OnCameraArrived);
    }
}
```

Declare `OnCameraArrived` as a parameterless `UFUNCTION()` on the listening class. Canceled flights don’t fire the completion event.

## Teleporting

To set the initial view or skip a transition, choose one of these calls. Teleporting cancels any current flight.

```cpp
CC->TeleportToLocation(FVector(5000, 3000, 1000), FRotator(-45, 90, 0));
CC->TeleportToTwin(TEXT("SENSOR-001"));
CC->TeleportToGeoCoordinate(67.256, -156.752, 625.0);
```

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

To orbit a point under the cursor, call `CC->EnterFreeOrbitMode()`. To fly to a twin and inspect it from all sides, use `CC->FlyToTwinThenOrbit(TEXT("PUMP-003"), 2.0f)`.

## Terrain Avoidance

The flight component samples the route and raises the camera above obstacles it can detect. Ground checks during the flight help clear peaks between samples. These checks depend on collision data. A mesh without collision or a tile that hasn’t loaded yet can still obstruct your view.

| Property | Default | Effect |
|---|---|---|
| `bAvoidObstacles` | `true` | Plan a path over obstacles |
| `ObstacleClearance` | `1000` | Extra height over detected geometry in Unreal units |
| `PathSampleInterval` | `300` | Distance between probe points in Unreal units |
| `bEnableTerrainFloor` | `true` | Check the ground below the camera during the flight |
| `TerrainFloorClearance` | `1500` | Ground clearance in Unreal units, tapering at the ends of the flight |

## Subclassing

For a tour, subclass the controller in your project. Supply your own `GetStepLocation` and `GetStepRotation` functions to resolve each stop.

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
