# BIM / IFC Import

TurboTwin imports IFC building models (the openBIM standard — IFC2x3 and
IFC4, as exported by Revit, ArchiCAD, Tekla and others) with their **full
semantics**: not just the geometry, but the building's spatial structure
(site → building → storey → space), every element's identity (its IFC
GlobalId), and every element's property sets. One upload produces a
streamable 3D model where each wall, door and duct is individually
clickable and searchable — and, if you want, a digital-twin hierarchy
mapped from the same file.

There are two doors, for two different goals:

| You want | Use | Result |
|---|---|---|
| The building as a **3D asset** — geometry, hierarchy, element properties | **Assets → New Asset** | `ifc` + `glb` + `3dtiles` renditions, browsable hierarchy, searchable element properties |
| The building as **digital twins** — storeys and elements as twins with relationships | **Import Studio** (`/import`) | DTDL twins + `contains` hierarchy, element properties as twin properties |

Most projects use both: import the asset for visualization, then map twins
in the studio. The two stay linked through the IFC GlobalId (below).

## Importing the 3D asset

Drop the `.ifc` in **Assets → New Asset**. One conversion job produces
everything:

- **`ifc` rendition** — the untouched source file.
- **`glb` rendition** — converted geometry with a level-of-detail ladder.
  The scene tree mirrors the IFC spatial structure, with **one named node
  per element** (`IfcClass:GlobalId`) — this is what makes elements
  individually addressable everywhere downstream.
- **`3dtiles` rendition** — built automatically for every BIM conversion
  (regardless of size): the full-resolution model streamed as
  [3D Tiles](3d-tiles.md), carrying per-element identity in the tiles so a
  click in the viewer resolves to the exact IFC element.

The renditions panel shows the derivation as a left-to-right graph:
`ifc → glb → 3dtiles`, with per-rendition size, file and triangle stats.

> **Reading the triangle counts:** the `glb` card counts its *display*
> file — level 0 of the LOD ladder, decimated to a size budget for fast
> whole-file loading. Derived renditions (the tiles) are built from the
> rendition's **pristine full-resolution source**, so the `3dtiles` card can
> legitimately show far more triangles than the `glb` card. Full detail is
> never lost.

### Hierarchy, metadata and element search

After conversion, the asset page carries the building's semantics:

- **Summary chips** — IFC schema, element count, triangle count, and a
  *georeferenced* chip when the IFC site declares coordinates.
- **Hierarchy tab** — the spatial structure as an outliner (site →
  building → storey → space → element). Clicking a node highlights it and
  flies the 3D preview to it.
- **Element search** (on the hierarchy tab) — every element's property
  sets, indexed for instant search. Type a name, an IFC class, a GlobalId,
  or any property key or value (`IsExternal`, `FireRating`, a room
  number…) and matching elements list with their full key/value tables.
  Property sets are stored complete, at any model size — a full-fidelity
  element index (`ifc_elements.json`) is uploaded alongside the model.
- **Metadata** — `ifc/schema`, `ifc/element_count`, `ifc/triangle_count`,
  `ifc/site_lat` / `ifc/site_lon` and the spatial-structure blob, visible
  on the asset page without any clicking.

## Importing twins (Import Studio)

Drop the same `.ifc` in **Import Studio** (`/import`). The file is parsed
in the browser and projected into two sheets:

- **Spatial** — one row per container (site, building, storey, space) with
  its parent, ready to become a twin hierarchy via `contains`
  relationships.
- **Elements** — one row per element with its identity (GlobalId, name,
  IFC class), its containing storey, and its property sets flattened into
  columns (`Pset_WallCommon.IsExternal`, …).

The AI mapping proposal understands BIM sources: it keeps **GlobalId as the
twin id, unmodified** — GlobalIds are case-sensitive, and they are the same
identity baked into the 3D geometry, so twins mapped this way line up with
the imported model's elements by construction. Validate, apply, and the
building exists as a twin graph; re-importing the same file updates instead
of duplicating.

Files over 64 MB are declined by the studio (browser parsing) — import them
as a 3D asset instead; the hierarchy and element properties arrive through
the asset path either way.

## Element identity end to end

The IFC GlobalId is the thread through the whole system:

```mermaid
flowchart LR
    A[IFC element GlobalId] --> B[glb node name IfcClass:GlobalId]
    B --> C[3D Tiles feature tables]
    B --> D[Hierarchy outliner + element search]
    A --> E[Import Studio twin id]
    C --> F[Click in viewer resolves the element]
    E --> F
```

Clicking a wall in the streamed tileset identifies its GlobalId; if a twin
with that id exists (the studio mapping default), the click selects the
twin. Keep the proposed GlobalId twin ids when mapping — renaming them
breaks this linkage.

## Notes and limits

- **Schemas**: IFC2x3 and IFC4 are fully supported (validated on Revit and
  ArchiCAD exports); IFC4x3 spatial types (facilities, roads, bridges) are
  recognized.
- **Performance ballpark**: a 33 MB Revit export (2,300 elements, 1.3 M
  triangles) converts in ~8 s and tiles in ~15 s, cloud-side.
- **Colors**: IFC surface styles map to materials; a few exotic Revit style
  types are not readable and fall back to a default color. Textures are not
  part of IFC geometry exports.
- **Spaces** (`IfcSpace`) are kept in the hierarchy but not rendered as
  geometry — a solid box per room would occlude the model.
- **Legacy converter**: a geometry-only conversion path remains available for
  compatibility, but it produces no element identity, hierarchy or property
  sets.

## Related guides

- [Import Studio](import-studio.md) — the mapping canvas the Elements /
  Spatial sheets flow through
- [3D Tiles Streaming](3d-tiles.md) — how the tiled rendition works and how
  to use it in Cesium runtimes
- [Import & Export](import-export.md) — DTDL graph round-trip
