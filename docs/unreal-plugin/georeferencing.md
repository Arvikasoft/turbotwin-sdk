# Georeferencing in Unreal

If your twins appear together at the world origin, check the project location and the level’s georeferencing actor. The plugin uses both to convert WGS84 latitude, longitude and altitude into Unreal positions.

For C++ and Blueprint examples, see [coordinate conversion](integration-guide.md#geospatial-setup-with-cesium).

## Where the origin comes from

An organization admin can set the Unreal world origin in the web console under **Project Config > Project Location > Project origin**.

| Project origin | The plugin uses |
|---|---|
| **Coordinates** | The latitude, longitude and altitude entered there |
| **Twin** | The position of the chosen twin. The plugin waits until that twin's location has arrived |
| **None** | With **Fall back to the first located twin** on: the mean position of the project's placed static twins, taken when the first one is placed. With it off: no origin, so twins land on the world origin, and the log says `No geo-referencing configured and first-twin fallback disabled` |

By default the plugin replaces the actor’s saved origin when the session starts and applies later changes from the web console. To manage the origin yourself, clear **Project Settings > Plugins > TurboTwin > Spawning > Auto Setup Geo Referencing on Session Ready**.

## What a level needs

- **While editing**, add a `GeoReferencingSystem` from **Place Actors**, or use a [Cesium georeference](#adding-cesium-to-your-level) in a build with Cesium support. Without either actor, coordinate conversions return the world origin and the log reports `No georeferencing system available`.
- **During play**, a project with an origin can start without either actor. The plugin creates a temporary `GeoReferencingSystem` in Play In Editor or the packaged app. Look for `the level has no georeferencing actor, spawned a GeoReferencingSystem` in the log. This actor disappears when you stop playing.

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

Unreal’s native georeference keeps the twins in their correct relative positions. Add your own landscape, imagery or meshes for context. Without Cesium, Unreal skips [3D Tiles renditions](asset-formats.md).

## Adding Cesium to your level

Use a [source build](integration-guide.md#plugin-installation). The [Fab build](limits.md) has no Cesium support.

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

At build time, `GeoreferencingHelper` checks that Cesium for Unreal is installed and enabled in your `.uproject`. Rebuild after changing that setting. The same build-time check applies to LiDAR Point Cloud (`laz` and `las`).

If the app starts with Cesium disabled, TurboTwin ignores Cesium actors even when compiled with support. If the project enables Cesium after compilation, look for `If you have enabled Cesium/Georef plugin in the project Please Compile from Source!` and rebuild.

## Orientation and the scene yaw offset

If a model stands in the right place but faces the wrong way, check **Project Config > Unreal Client > Scene yaw offset**. The plugin adds this angle to the static twin’s heading. The offset rotates models in place.

Keep the default 90° for imported models. For Unreal actors modeled facing +X, use 0°. To change how static and dynamic twins sit on terrain, use **Project Config > Project Location > Twin heights**.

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
