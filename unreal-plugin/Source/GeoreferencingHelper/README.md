# GeoreferencingHelper

WGS84 ↔ Unreal coordinate conversion and geo-referencing setup for placing
digital twins in real-world coordinates. `UCoordinateConversionLibrary` is the
Blueprint entry point; `SetupAllGeoReferencingOrigins` is the one to call at
level start.

Non-obvious: it drives **two** systems at once — Unreal's native
`AGeoReferencingSystem` and (when the plugin is installed) Cesium's
`ACesiumGeoreference`. Cesium is optional and gated behind the `CESIUM_INSTALLED`
compile flag **and** a runtime `IPluginManager` enabled-check; without it,
conversion falls back to the native path. The origin comes from the project
settings.
