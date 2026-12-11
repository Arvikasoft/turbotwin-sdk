# Georeferencing in Unreal

Twins carry real-world coordinates (WGS84 latitude, longitude and altitude). The plugin turns
them into Unreal world positions through a georeferencing actor in the level. This page says
what the level needs, which actor the plugin uses, and how to add Cesium for Unreal to your own
level.

For the C++ and Blueprint conversion functions, see
[Geospatial Setup with Cesium](integration-guide.md#geospatial-setup-with-cesium) in the
Integration Guide.

## Where the origin comes from

The world origin (Unreal X=0, Y=0) is the project's origin. An organization admin sets it in the
web client under **Project Config > Project Location**, in the **Project origin** setting:

| Project origin | The plugin uses |
|---|---|
| **Coordinates** | The latitude, longitude and altitude entered there |
| **Twin** | The position of the chosen twin. The plugin waits until that twin's location has arrived |
| **None** | With **Fall back to the first located twin** on: the mean position of the project's placed static twins, taken when the first one is placed. With it off: no origin, so twins land on the world origin, and the log says `No geo-referencing configured and first-twin fallback disabled` |

When the session is ready, the plugin writes that origin into the georeferencing actor of the
level, replacing the origin the actor had in the editor. A later change of the project location
in the web client is applied while the session runs.

To turn this off and set the origin yourself, clear **Project Settings > Plugins > TurboTwin >
Spawning > Auto Setup Geo Referencing on Session Ready**.

## What a level needs

One of these:

- **Unreal's `GeoReferencingSystem` actor**, from Epic's GeoReferencing plugin. The TurboTwin
  plugin enables GeoReferencing for you. Add the actor from **Place Actors** (search for
  "GeoReferencingSystem"). Its origin fields can stay as they are: the plugin overwrites them.
- **A Cesium georeference** (`CesiumGeoreference` actor), when Cesium for Unreal is installed and
  enabled in your project and the plugin was built with it. See
  [Adding Cesium to your level](#adding-cesium-to-your-level).

When the project has an origin, a level that has neither still works while the game runs (Play In Editor or a packaged app): the
plugin adds a `GeoReferencingSystem` actor, sets it to the project origin, and logs
`the level has no georeferencing actor, spawned a GeoReferencingSystem`. The added actor is not
saved with the level.

Outside a running game, in the level you edit, the plugin adds nothing. A coordinate converted
there with no georeferencing actor lands on the world origin (X=0, Y=0, Z=0), so twins placed that
way stack on one spot, and the log says `No georeferencing system available`. Add a
`GeoReferencingSystem` actor to the level to fix it.

## When the level has both

By default Cesium wins. **Project Settings > Plugins > TurboTwin > Georeferencing > Georeferencing Mode**
decides which actor converts coordinates:

| Mode | Behaviour |
|---|---|
| **Auto Detect** (default) | The Cesium georeference when the level has one and Cesium is available, else the `GeoReferencingSystem` actor. With both in the level, the log warns that both were found and names the one in use |
| **Use Cesium** | The Cesium georeference only. The log reports an error when Cesium is not built in, not enabled, or the level has no Cesium georeference |
| **Use GeoReferencingSystem** | The `GeoReferencingSystem` actor only. The log reports an error when the level has none |

The plugin sets the origin of both actors when both are present, so either one agrees with the
other at the origin.

## Without Cesium

The plugin works without Cesium for Unreal. Twins sit at their real positions relative to each
other and to the project origin, but there is no terrain, imagery or globe under them: the rest
of the world is whatever your level holds. `3dtiles` renditions are skipped (see
[Asset Formats](asset-formats.md)).

## Adding Cesium to your level

1. Install Cesium for Unreal for your engine version from the
   [Cesium website](https://cesium.com/platform/cesium-for-unreal/).
2. Enable it in your project: add `{ "Name": "CesiumForUnreal", "Enabled": true }` to the
   `Plugins` array of your `.uproject`, or tick it under **Edit > Plugins**.
3. Rebuild the project (the TurboTwin plugin included), then restart the editor. See
   [How the plugin detects Cesium](#how-the-plugin-detects-cesium) for why.
4. Open your level and add a `CesiumGeoreference` actor, for example from the Cesium panel of
   Cesium for Unreal. Its origin can stay as it is: the plugin sets it to the project origin
   when the session is ready.
5. Add your tilesets (terrain, imagery, buildings) as `Cesium3DTileset` actors, with your own
   Cesium ion token or your own tile endpoint. Follow the
   [Cesium for Unreal documentation](https://cesium.com/learn/unreal/) for this part.
6. Optional: remove a `GeoReferencingSystem` actor from the level, or keep it. With both, the
   Cesium georeference is used (see [When the level has both](#when-the-level-has-both)).
7. Press **Play**. The log line `SetupAllGeoReferencingOrigins: Cesium configured` (or
   `Both GeoReferencingSystem and Cesium configured`) confirms the setup.

Twins are placed against your Cesium georeference. The terrain clamp of twins traces the
`TerrainTrace` channel, so set your terrain tilesets to block it (see
[What the Plugin Adds to Your Project](project-additions.md)).

### How the plugin detects Cesium

Cesium support is compiled in, not detected while the game runs. When the plugin's
`GeoreferencingHelper` module is built, it reads your project's `.uproject` and compiles the
Cesium code only when Cesium for Unreal is installed and the `.uproject` enables it. So:

- After you enable or disable Cesium for Unreal, rebuild. Until you do, the plugin behaves as it
  did before.
- A build made with Cesium enabled checks again at startup that the Cesium plugin is enabled, and
  ignores Cesium actors when it is not.
- When Cesium is enabled but the plugin was built without it, the plugin ignores Cesium actors, and
  the log can say `If you have enabled Cesium/Georef plugin in the project Please Compile from Source!`.

The same build-time rule applies to the LiDAR Point Cloud plugin (`laz` and `las` renditions).

## Orientation and the scene yaw offset

Positions come from latitude, longitude and altitude only. The heading of a static twin turns it
about the vertical axis, plus the project's **Scene yaw offset** (web client, **Project Config >
Unreal Client**, default 90 degrees). The offset rotates every twin and never moves one. The
default suits imported models; use 0 only for Unreal actors modelled facing +X. The terrain
clamps for static and dynamic twins are under **Project Config > Project Location**, in the
**Twin heights** group.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| Every twin stands on the same spot at the world origin | No georeferencing actor where the twins were placed (the editor level outside Play), or no project origin. Add a `GeoReferencingSystem` actor, and set the project origin in the web client |
| Log: `No georeferencing system available` | As above |
| Log: `No geo-referencing configured and first-twin fallback disabled` | The project origin is **None** and the fallback is off. Set an origin or turn the fallback on |
| Twins are off from the Cesium terrain | The plugin was built before Cesium was enabled, so it placed twins against a `GeoReferencingSystem` instead. Rebuild |
| Log: `Both Cesium and GeoReferencingSystem detected in scene` | Informational. Remove one actor, or pick one with **Georeferencing Mode** |
| Models face the wrong way but stand in the right place | Check the **Scene yaw offset** |

## Related

- [Integration Guide](integration-guide.md)
- [Asset Formats](asset-formats.md)
- [What the Plugin Adds to Your Project](project-additions.md)
- [Camera System](camera-system.md)
