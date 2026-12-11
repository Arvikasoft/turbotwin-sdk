# TurboTwinAssets Module

The actor that shows a twin's or a surface's asset (`ATwinAssetActor`: pak, glb and gltf, point
clouds, USD in the editor), the cooked-mesh cache, rigid DoF clips, and runtime USD file loading.
Named TurboTwinUSD until December 2026. The cooked-pak manifest (`UCookedUsdManifest`) stayed behind
in the small `TurboTwinUSD` module, because every cooked pak imports it by path: see that module's
README.

## Features

- **Runtime USD Loading** — Load `.usd/.usda/.usdc/.usdz` files at runtime via `LoadUSDStage()`
- **Shared Mesh Cache** — Load a USD file once, extract meshes, reuse across many instances
- **Async Loading** — Non-blocking load with callback when ready (Blueprint async action)
- **Lightweight Instances** — Per-instance material overrides and metadata access without duplicating mesh data
- **Optional USD Dependency** — Compiles gracefully even without the USDImporter plugin installed

## Architecture

```
                   ┌─────────────────────┐
                   │ AsyncLoadUSDMeshes   │  (Blueprint async action)
                   │ LoadUSDMeshes()     │
                   └─────────┬───────────┘
                             │
                   ┌─────────▼───────────┐
                   │   USDMeshCache       │  (UEngineSubsystem)
                   │ BeginLoad()         │
                   │ RegisterCallback()  │
                   └─────────┬───────────┘
                             │ spawns hidden
                   ┌─────────▼───────────┐
                   │  AUsdStageActor      │  (hidden, kept alive for GC)
                   │  OnStageLoaded →    │
                   └─────────┬───────────┘
                             │ extracts
                   ┌─────────▼───────────┐
                   │   FUSDMeshData       │  (cached mesh entries)
                   └─────────┬───────────┘
                             │ creates from
              ┌──────────────┼──────────────┐
              ▼              ▼              ▼
     ┌──────────────┐ ┌──────────────┐ ┌──────────────┐
     │ InstanceActor│ │ InstanceActor│ │ InstanceActor│
     │ (own comps)  │ │ (own comps)  │ │ (own comps)  │
     └──────────────┘ └──────────────┘ └──────────────┘
        All share the same UStaticMesh pointers
```

## Usage

### Direct Loading (Simple)

```cpp
FTurboTwinUSDSettings Settings;
AActor* Stage = UUSDStageFunctionLibrary::LoadUSDStage(
    this, TEXT("Content/Models/Truck.usdz"), Settings, FTransform::Identity);
```

### Shared Mesh Instancing (Efficient for Many Copies)

```cpp
// Async load (C++)
UAsyncLoadUSDMeshes* Action = UAsyncLoadUSDMeshes::LoadUSDMeshes(
    this, TEXT("Content/Models/Truck.usdz"), Settings);
Action->OnSuccess.AddDynamic(this, &AMyActor::OnLoaded);
Action->Activate();

// In callback: spawn lightweight instances
void AMyActor::OnLoaded(bool bSuccess, const FUSDMeshData& MeshData)
{
    for (int i = 0; i < 100; i++)
    {
        FTransform T(FVector(i * 500, 0, 0));
        ATwinAssetActor::SpawnInstance(this, MeshData, T);
    }
}
```

### Per-Instance Material Overrides

```cpp
ATwinAssetActor* Instance = /* from SpawnInstance */;
Instance->SetMaterialOverride(TEXT("/Root/Body/Chassis"), 0, RedMaterial);
Instance->ClearMaterialOverrides(TEXT("/Root/Body/Chassis")); // restore original
```

## Memory Impact (100 identical actors)

| | Direct Loading | Shared Mesh Instancing |
|---|---|---|
| `AUsdStageActor` | 100 | 1 (hidden) |
| `UStaticMesh` copies | 100x | 1x (shared) |
| Visible actors | 100 stage actors | 100 lightweight instances |
| Per-instance material override | No | Yes |
| Load time | 100x pipeline runs | 1 pipeline run |

## `WITH_USD_SUPPORT` Guards

All USD-specific code is wrapped in `#if WITH_USD_SUPPORT`. Without the USDImporter plugin:
- API functions return nullptr/empty and log warnings
- Struct types (`FUSDMeshEntry`, `FUSDMeshData`) remain available
- Module compiles without errors
