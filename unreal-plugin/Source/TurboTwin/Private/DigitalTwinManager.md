# ADigitalTwinManager

Manager actor responsible for spawning, tracking, and managing all digital twins in a level.

## Overview

`ADigitalTwinManager` is a level-placed actor that coordinates the lifecycle of all `ATwinActor` instances. It handles spawning twins from database data, managing the twin registry, and coordinating updates.

## Key Responsibilities

- Spawn `ATwinActor` instances from database data
- Maintain registry of all active twins
- Coordinate bulk operations (select all, filter, etc.)
- Handle twin lifecycle events (create, update, delete)
- Manage visual actor assignments

## Usage

### Get Manager Instance
```cpp
ADigitalTwinManager* Manager = nullptr;
for (TActorIterator<ADigitalTwinManager> It(GetWorld()); It; ++It) {
    Manager = *It;
    break;
}
```

### Spawn Twins
```cpp
Manager->SpawnTwinsFromData(TwinDataArray);
```

### Find Twin by ID
```cpp
ATwinActor* Twin = Manager->GetTwinById(TwinId);
```

### Get All Twins
```cpp
TArray<ATwinActor*> AllTwins = Manager->GetAllTwins();
```

### Filter Twins
```cpp
TArray<ATwinActor*> Buildings = Manager->GetTwinsByModel("dtmi:example:Building;1");
```

## Events

```cpp
// Twin spawned
UPROPERTY(BlueprintAssignable)
FOnTwinSpawned OnTwinSpawned;

// Twin destroyed
UPROPERTY(BlueprintAssignable)
FOnTwinDestroyed OnTwinDestroyed;

// Twin selected
UPROPERTY(BlueprintAssignable)
FOnTwinSelected OnTwinSelected;
```

## Related Files

| File | Description |
|------|-------------|
| `TwinActor.cpp` | Individual twin actor |
| `TurboTwinSubsystem.cpp` | Global plugin subsystem |
| `FileTreeSubsystem.cpp` | Tree representation of twins |
