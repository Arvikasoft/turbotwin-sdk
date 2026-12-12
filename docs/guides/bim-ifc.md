# Import an IFC building model

Use **Assets** to explore the building in 3D. Use **Import Studio** to turn
storeys, spaces and elements into twins. If you need both, import the same
IFC file twice and preserve its case-sensitive GlobalIds.

| You want | Use | Result |
|---|---|---|
| The building as a **3D asset** — geometry, hierarchy, element properties | **Assets → New Asset** | `ifc` + `glb` + `3dtiles` renditions, browsable hierarchy, searchable element properties |
| The building as **digital twins** — storeys and elements as twins with relationships | **Import Studio** (`/import`) | DTDL twins + `contains` hierarchy, element properties as twin properties |

## Importing the 3D asset

Drop the `.ifc` file into **Assets → New Asset**. Check **Renditions** for
the three outputs.

- **`ifc` rendition** — the untouched source file.
- **`glb`** holds the converted geometry at several levels of detail. Each
  element has a named node (`IfcClass:GlobalId`) in the spatial hierarchy.
- **`3dtiles`** streams the full-resolution model and preserves the element
  IDs for selection. Standard BIM conversions build [3D Tiles](3d-tiles.md)
  at every file size.

The renditions panel shows `ifc → glb → 3dtiles` with sizes, files and
triangle counts. The tileset can have more triangles than the GLB shown
here. The GLB count describes a simplified display file. The tiler reads
the original full-resolution geometry.

### Hierarchy, metadata and element search

Check the schema, element count, triangle count and georeference status on
the asset page. Open **Hierarchy** to navigate from site to building, storey,
space and element. Select an entry to highlight it and move the camera to it.

Use **Element search** to find a name, IFC class, GlobalId, property key or
value. Try `FireRating` or a room number. Expand a match to read its properties.
The element index (`ifc_elements.json`) accompanies the model.

**Metadata** includes `ifc/schema`, `ifc/element_count`, `ifc/triangle_count`,
`ifc/site_lat`, `ifc/site_lon` and the building's spatial structure.

## Importing twins (Import Studio)

Open [Import Studio](import-studio.md) (`/import`) and drop in the same
`.ifc` file. The browser accepts files up to **64 MB**. For larger files, use
the asset workflow above to browse the hierarchy and properties.

Review the two sheets.

- **Spatial** — one row per container (site, building, storey, space) with
  its parent, ready to become a twin hierarchy via `contains`
  relationships.
- **Elements** — one row per element with its identity (GlobalId, name,
  IFC class), its containing storey, and its property sets flattened into
  columns (`Pset_WallCommon.IsExternal`, …).

Review the suggested AI mapping. Keep each GlobalId exactly as written for
the twin ID, including capitalization. Validate the mapping, then apply it.
When you import the file again, matching IDs update the existing twins.

## Element identity end to end

Select a wall in the streamed model to check the link. The viewer uses its
GlobalId to select the corresponding twin. Changing the twin ID breaks that link.

```mermaid
flowchart TD
    A[IFC element GlobalId] --> B[glb node name IfcClass:GlobalId]
    B --> C[3D Tiles feature tables]
    B --> D[Hierarchy outliner + element search]
    A --> E[Import Studio twin id]
    C --> F[Click in viewer resolves the element]
    E --> F
```

## Notes and limits

- **Schemas**: IFC2x3 and IFC4 are fully supported (validated on Revit and
  ArchiCAD exports); IFC4x3 spatial types (facilities, roads, bridges) are
  recognized.
- **Example timing.** One 33 MB Revit export with 2,300 elements and 1.3 million
  triangles took about 8 seconds to convert and 15 seconds to tile.
- **Colors**: IFC surface styles map to materials; unsupported Revit styles
  use a default color. Textures are not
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
