# UI/Markers

Runtime user controls for how twin markers (the in-world icon widgets) are displayed.
`FMarkerDisplayState` holds the user prefs (hide all, hide labels, distance scale,
occlusion mode, hide geospatial shapes), persisted via `UMarkerDisplaySaveGame`.

## How it fits together

- `UTurboTwinSubsystem` owns the durable `FMarkerDisplayState` (`DesiredMarkerState`),
  loads/saves it via `UMarkerDisplaySaveGame`, and exposes BlueprintCallable setters
  (`SetHideAllMarkers`, `SetHideMarkerLabels`, `SetMarkerDistanceScale`,
  `SetMarkerOcclusionMode`) plus `GetMarkerDisplayState`.
- `UTwinIconClusterManager` consumes the state: it re-applies it on `Initialize`
  (so prefs survive session/PIE recreate) and enforces it inside its 0.25s update loop.
  Final per-marker visibility composes as
  `visible = twin-ready && !HideAll && !ClusteredAway && !Occluded`.
- Occlusion ("Hide markers behind" in the panel) is `EMarkerOcclusionMode`, the same
  three choices and labels as the web viewer's `TagOcclusionMode`:
  `None` ("Nothing") runs no trace, `Terrain` traces
  `UTurboTwinSettings::TerrainTraceChannel` so only ground hides a marker, `All` (the default)
  ("Everything") traces `ECC_Visibility`.
  A project whose `TerrainTraceChannel` is `ECC_Visibility` (the TurboTwin test project)
  gets the same result from Terrain and Everything. In Terrain mode a marker shows
  through anything that does not block the terrain channel: buildings, twin models,
  and tunnel scans loaded as twin models.
  A save from before the mode existed holds only the old on/off bool, and
  `UMarkerDisplaySaveGame::ResolveOcclusionMode` maps it (on = `All`, off = `None`), so
  only a fresh install or Reset lands on Everything (the web viewer defaults to Terrain).
- The trace is camera->marker (complex collision) for every
  twin, aimed at `GetStableMarkerWorldLocation()`: the question is whether the icon is
  visible, and the resting anchor keeps a cluster representative (parked at its centroid)
  from being traced there. The twin and its visual model are ignored, so a building never
  hides its own marker; a twin under a roof whose marker floats above it reads visible.
  Render-visibility is not used because Nanite meshes read as on screen behind terrain.
  Occluders need collision that blocks the traced channel.
  Debug: `tt.MarkerOcclusion.Debug 1` (verdict labels) or `2` (green dot at the trace
  target of clear twins).

`UTurboTwinMarkerPanelWidget` is the runtime overlay that binds to these setters. It is
wired into `ATurboTwinHUD` (session-gated, top-right) for generic consumers; a consumer
that does not use that HUD can add it from its own game mode's `BeginPlay` next to the
camera panel. It is intentionally a plain debug UI meant to be restyled by a UI developer.
