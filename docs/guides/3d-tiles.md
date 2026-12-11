# 3D Tiles Streaming

Large 3D assets — photogrammetry meshes, LiDAR point clouds, Gaussian splat
captures — quickly outgrow whole-file loading: a single 200 MB GLB or a
10-million-point survey can't be downloaded and decoded in one piece without
long waits and memory pressure in the browser. TurboTwin solves this with
**3D Tiles streaming**: the asset is split into a spatial tree of tiles, and
the viewer loads only the tiles in view, at the right level of detail for the
camera distance.

## What gets tiled

Tiling produces a new **`3dtiles` rendition** on the asset, alongside the
original. Three source formats are supported:

| Source rendition | Content | Tiled as |
|---|---|---|
| `glb` | triangle meshes | mesh tiles with per-tile level of detail and downscaled textures |
| `las` / `laz` | LiDAR / survey point clouds | point tiles (near tiles full detail, distant tiles sampled) |
| `gsplat` | Gaussian splat captures (.ply) | splat tiles (distant tiles merge into fewer, larger splats) |

IFC building models reach the mesh tiler through their converted `glb`
rendition — and BIM conversions **always** produce a tileset (see
[BIM / IFC Import](bim-ifc.md)), with each IFC element individually
identifiable in the tiles.

The original rendition is untouched — small assets keep loading whole-file,
and the tiled rendition can always be rebuilt from the source.

## Building tiles from the webclient

On an asset's detail page, find the rendition's card in **Renditions** and
click **Build 3D Tiles** (offered on `glb`, `las`/`laz`, and `gsplat`
renditions):

1. Optionally enter a **geographic origin** as `lon,lat,height` (WGS84
   degrees, ellipsoidal metres), e.g. `-123.0684,44.0584,110`. It is stored
   with the tiles. It does not affect the TurboTwin viewer, which always
   positions assets by their twin's placement.
2. Click **Build 3D Tiles**. The job queues, processing runs in the cloud,
   and the `3dtiles` rendition appears in the list when it finishes (a few
   minutes for large assets).

Once the `3dtiles` rendition exists, the TurboTwin 3D viewer prefers it
automatically — twins and asset previews stream tiles instead of downloading
the whole file. No twin or scene configuration changes are needed.

### In the Unreal plugin

The TurboTwin Unreal plugin streams a twin's or a surface's `3dtiles` rendition
through the **Cesium for Unreal** plugin, so tilesets load only in a project that
has Cesium for Unreal enabled. A cooked `pak` rendition still wins when the asset
has one. Without Cesium for Unreal the plugin skips `3dtiles` and loads the next
format in the priority list that it can load (the `laz` of a point cloud, for
example); nothing else changes, and the project builds and runs as before.

A `3dtiles` rendition can also be added to a project as a **background
layer** (a world-anchored dataset rather than a twin's visual) — see
[Background Layers](background-layers.md).

## Automatic tiling on import

Point clouds and big assets are tiled automatically during import, without
pressing anything:

- **Point clouds** are tiled **always**, after ingest, up to 150 million points.
  A larger cloud keeps its whole-file rendition only.
- **Meshes** whose source GLB exceeds **50 MB** are tiled after conversion /
  LOD baking.
- **IFC / BIM conversions** are tiled **always**, regardless of size —
  building inspection needs full-resolution interiors and per-element
  identity, which only the tiles carry at full fidelity.

Other smaller assets skip tiling — for them, whole-file loading (with the
standard LOD chain) is faster and simpler.

```mermaid
flowchart LR
    A[Upload asset] --> B[Convert / ingest]
    B --> C{Point cloud, BIM, or over the size threshold?}
    C -- no --> D[Whole-file rendition + LOD chain]
    C -- yes --> E[+ 3dtiles rendition built automatically]
    D --> F[Viewer loads whole file]
    E --> G[Viewer streams tiles in view]
```

## Reference

| Behaviour | Detail |
|---|---|
| Viewer format preference | `3dtiles` → `glb`/`gltf` → `gsplat` → `laz` |
| Unreal format preference | `pak` → `3dtiles` (needs Cesium for Unreal) → `glb`/`gltf` → `laz` (needs the LiDAR Point Cloud plugin) → disk `usd` |
| Auto-tile thresholds | > 5 M points (point clouds), > 50 MB source (meshes) |
| Rebuilds | **Build 3D Tiles** again any time — tiles are re-derived from the original source, never from previous tiles |
| Geographic origin | stored with the tiles; TurboTwin placement comes from the twin |
| Splat colour fallback | splat tiles include standard vertex colours, so renderers without Gaussian-splat support still show a coloured point cloud |

## Related

- [Background Layers](background-layers.md) — tilesets as project world layers
- [Import/Export Workflow](import-export.md)
- [Concepts](../concepts.md) — twins, models, and assets
