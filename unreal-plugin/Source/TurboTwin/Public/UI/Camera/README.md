# UI/Camera

Runtime camera panel widgets and their per-user settings persistence.

## Settings persistence model

- **Project defaults** live in `UTurboTwinSettings` (C++ defaults, overridable per
  consumer project via `DefaultGame.ini`). These are the values a fresh user gets.
- **Per-user tweaks** made in the camera panel are saved to the
  `TurboTwinCameraSettings` SaveGame slot (`UCameraSettingsSaveGame`), NOT written
  back into `DefaultGame.ini`. The old `TryUpdateDefaultConfigFile` flow risked
  committing one user's personal slider values for everyone.
- **Lifecycle owner**: `UTurboTwinSubsystem` (mirrors the marker settings pattern
  in `UI/Markers/`). It hooks `OnPostWorldInitialization` and, for game/PIE worlds
  only, applies the overlay onto the in-memory `UTurboTwinSettings` before camera
  controller/pawn `BeginPlay` reads it (`ApplyCameraSettingsOverlay`). The slot is
  read from disk once per process and cached; the panel saves through
  `SaveCameraSettingsOverlay`, which updates the cache and writes the slot.
- **Editor hygiene**: the overlay is not applied at editor startup, and on EndPIE
  the subsystem restores the captured project defaults onto the settings CDO, so
  a later Project Settings save cannot bake personal values into `DefaultGame.ini`.
- **Single source of truth**: the `UPROPERTY` list on `UCameraSettingsSaveGame`
  defines the persisted tunable set; `CopyTunables` copies by reflection in both
  directions, so adding a slider only requires declaring its field there.
- **Reset** in the panel restores hardcoded baseline values for the current mode
  and saves that snapshot to the slot.
- Slider display: speed rows show m/s (values are stored in Unreal units, cm/s).

Sliders apply live to the running controller/pawn while dragging; the SaveGame
snapshot is written on slider release.

## Quick camera button

While the HUD rail (`UTurboTwinHudOptionsWidget`) is collapsed, a translucent round button under the hamburger shows the current camera mode icon (free look, orbit, walk). Clicking it expands the rail and opens the camera panel through `CameraTrigger`, the same path as the rail button, so it works for any host that binds that trigger. It hides when the rail is open or the player controller is not an `ATurboTwinCameraController`.
