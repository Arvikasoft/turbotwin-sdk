# Actors (Private)

- **`ATTwinActor`** — the default C++ twin actor (billboard icon + `ActorUI`
  widget), used by `DefaultStaticTwinClass` / `DefaultDynamicTwinClass` in
  project settings.
- **`AHiddenStaticTwinActor`** — a mesh-less variant for DTDL models that need a
  world position (fly-to, relationship cascades, `navigate_to_twin`) but whose
  placeholder sphere/icon would be visual noise. It calls
  `SetActorHiddenInGame(true)` on BeginPlay so mesh/UI children are
  propagate-hidden. Map a DTDL model to it via
  `UTurboTwinProjectSettings::ModelClassFallbacks` or the DTDL `$turboTwin.ueClass`
  extension.
