# TurboTwinUSD (cooked-pak contract)

This module holds only `UCookedUsdManifest` and its three structs (`FCookedUsdPrimEntry`,
`FCookedSkeletalPrimEntry`, `FCookedDofEntry`). Everything else that used to live here moved to
`TurboTwinAssets` in December 2026.

**Never rename this module and never move or rename these types.** Every cooked pak imports
`/Script/TurboTwinUSD.CookedUsdManifest`, and the struct names sit in its tagged property data. A
packaged game resolves script imports by their exact path and does not apply CoreRedirects, so a
rename here breaks every pak cooked before it, in packaged apps only (PIE still loads them). The
test `TurboTwin.Assets.CookedManifestContract` pins the paths. It depends on engine modules only;
`TurboTwinAssets`, `TurboTwin` and `TurboTwinEditor` depend on it, never the reverse.

Background: script import paths are a wire contract between a cooked pak and the game.
