# TurboTwin Module

Main runtime module: session lifecycle, twin actor spawning, DTDL/geo-referencing,
and SpacetimeDB orchestration. `UTurboTwinSubsystem` (`TurboTwinSubsystem.h`) is the
engine subsystem that drives it.

## Detailed class docs

- [TwinActor.md](Private/TwinActor.md) — `ATwinActor`, the in-scene twin actor.
- [DigitalTwinManager.md](Private/DigitalTwinManager.md) — `UDigitalTwinManager`, local twin data + workspace files.

## Related modules

- `STDBIntegration` — SpacetimeDB connection layer + WorkOS auth glue
- `GeoreferencingHelper` — coordinate conversion
- `ToolsFramework` — interactive tools
- `TurboTwinCommon` — shared DTDL/JSON types
