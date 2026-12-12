# Stream large assets with 3D Tiles

Use 3D Tiles to explore a large model without downloading the whole file.
As you move, the viewer loads the visible tiles and adjusts detail to the
camera distance. Open **Assets → Renditions** and look for `3dtiles`.
If it's already there, the web viewer uses it automatically.

## What gets tiled

Tiling produces a new **`3dtiles` rendition** on the asset, alongside the
original. Three source formats are supported:

| Source rendition | Content | Tiled as |
|---|---|---|
| `glb` | triangle meshes | mesh tiles with per-tile level of detail and downscaled textures |
| `las` / `laz` | LiDAR / survey point clouds | point tiles (near tiles full detail, distant tiles sampled) |
| `gsplat` | Gaussian splat captures (.ply) | splat tiles (distant tiles merge into fewer, larger splats) |

[BIM imports](bim-ifc.md) use the full-resolution mesh and preserve each
IFC element's identity. Tiling keeps the original file, so you can rebuild
the tileset later.

## Building tiles from the webclient

1. Open the asset and find its source in **Renditions**. Select **Build 3D Tiles**.
2. If you need a geographic origin in the tileset, enter `lon,lat,height`
   in WGS 84 degrees and ellipsoidal metres. For example, `-123.0684,44.0584,110`.
   A twin still positions its visual using its own placement.
3. Select **Build 3D Tiles** to queue the job. Large assets may take several
   minutes. When the `3dtiles` rendition appears, open the asset preview to
   check the result.

To position the tileset independently of a twin, [add it as a background layer](background-layers.md).

### In the Unreal plugin

Enable **Cesium for Unreal** to stream tiles on a twin or surface. The plugin
prefers a cooked `pak` when available. Without Cesium, it skips the tileset
and tries the next supported rendition. See [Unreal asset formats](../unreal-plugin/asset-formats.md).

## Automatic tiling on import

These are the default settings. Conversion can finish before tiling does.
If tiling fails, the whole file remains available.

| Source | When TurboTwin builds tiles |
| --- | --- |
| LAS or LAZ | Any point cloud up to 150 million points. Larger clouds keep only the original rendition. |
| GLB | The source exceeds 50 MiB (52,428,800 bytes). Smaller meshes usually load faster as a single file with levels of detail. |
| IFC | Every standard BIM conversion, regardless of size. |
| Gaussian splat | Use **Build 3D Tiles** on the `gsplat` rendition. |

```mermaid
flowchart TD
    A[Open Renditions] --> B{Already has 3dtiles?}
    B -->|Yes| E[Open the asset preview]
    B -->|No| C{Automatic tiling in progress?}
    C -->|Yes| D[Wait for the tileset]
    C -->|No| F[Build 3D Tiles on a supported source]
    F --> D
    D --> E
```

## Reference

| Behaviour | Detail |
|---|---|
| Viewer format preference | `3dtiles` → `glb`/`gltf` → `gsplat` → `laz` |
| Unreal format preference | `pak` → `3dtiles` (needs Cesium for Unreal) → `glb`/`gltf` → `laz` (needs the LiDAR Point Cloud plugin) → disk `usd` |
| Rebuilds | **Build 3D Tiles** always reads the original source |
| Geographic origin | stored with the tiles; TurboTwin placement comes from the twin |
| Splat colour fallback | splat tiles include standard vertex colours, so renderers without Gaussian-splat support still show a coloured point cloud |

## Related

- [Background Layers](background-layers.md) — tilesets as project world layers
- [Import/Export Workflow](import-export.md)
- [Concepts](../concepts.md) — twins, models, and assets
