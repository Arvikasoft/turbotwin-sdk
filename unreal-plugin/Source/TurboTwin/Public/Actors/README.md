# Actors (Public)

Public header files for concrete `AActor` subclasses shipped by the TurboTwin module. These classes are intended to be referenced from the TurboTwin settings (`DefaultStaticTwinClass`) or the TurboTwin Project settings (`ModelClassFallbacks`) or spawned by game code.

## Key Classes

| Class | Base | Description |
|-------|------|-------------|
| `ATTwinActor` | `ATwinActor` | Default C++ twin actor — billboard icon + `UDefaultIconWidget` via `ActorUI`. Used for `DefaultStaticTwinClass` / `DefaultDynamicTwinClass`. |
| `AHiddenStaticTwinActor` | `ATwinActor` | Mesh-less twin actor that hides its mesh/UI on BeginPlay. Use for DTDL models whose twins need a position (fly-to, relationships, `navigate_to_twin`) but whose default placeholder would be visual noise. |

## Mapping DTDL Models to Actor Classes

`AHiddenStaticTwinActor` is typically assigned via `UTurboTwinProjectSettings::ModelClassFallbacks`:

```ini
ModelClassFallbacks=(("dtmi:your:Area;1", "/Script/TurboTwin.HiddenStaticTwinActor"))
```

Or via the DTDL `$turboTwin.ueClass` extension on the model itself.

## Related Documentation

- [Private/Actors/](../../Private/Actors/README.md) — Implementation details
