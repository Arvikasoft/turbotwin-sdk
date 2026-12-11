# ATwinActor

Core actor class representing a digital twin in the Unreal Engine scene.

## Overview

`ATwinActor` is the primary runtime representation of digital twins. All twin actors are instances of this single class, regardless of their underlying DTDL model type.

## Key Features

- Universal actor class for all digital twin models
- Real-time property and telemetry updates via SpacetimeDB
- Relationship management (incoming/outgoing)
- Geospatial positioning via GeoJSON and Cesium
- Visual actor spawning and mesh linking

## Quick Reference

### Get Twin Data
```cpp
FString twinId = TwinActor->GetTwinId();
FDTDLTwin twinData = TwinActor->GetTwinData();
```

### Property Access
```cpp
bool success;
FString value = TwinActor->GetPropertyStringValueByName("Temperature", success);
TArray<FString> allProps = TwinActor->GetAllPropertyNames(success);
```

### Relationships
```cpp
TArray<FDTDLRelationship> outgoing = TwinActor->GetRelationships(ERelationshipTargetingType::Outgoing);
TArray<FDTDLRelationship> incoming = TwinActor->GetRelationships(ERelationshipTargetingType::Incoming);
```

### Geospatial
```cpp
bool success;
FVector coords = TwinActor->GetGeospatialCoordinates(success);
```

## Visual Model Loading

Visual models are loaded from the `TurboTwin/` folder under the project directory:

```
{ProjectDir}/TurboTwin/{ModelsRootPath}/{asset_path}
```

- `ModelsRootPath` defaults to `Models` (configurable in Project Settings).
- The directory is auto-created if missing (`IFileManager::MakeDirectory`).
- Only USD formats supported (`.usd`, `.usda`, `.usdc`, `.usdz`).
- Lookup priority: twin-level → model-level → default sphere.

## Related Files

| File | Description |
|------|-------------|
| `TwinActor.h` | Header with full API |
| `DigitalTwinManager.cpp` | Manager that spawns/manages twins |
| `TwinActorLiveDataComponent.cpp` | Live telemetry updates |

## Interfaces

- `ITurboTwinInterface` - Core twin operations
- `ITwinInteractionInterface` - User interaction handling
- `ITurboTwinListener` - live twin data callbacks (properties, telemetry, transform, metadata). Formerly `ISTDBTwin`.
