# CAD import reference

Use this reference to choose a file, decide who can access the asset and
check what happens to each layer. For the full workflow, see
[Import a CAD drawing or survey surface](cad-survey-import.md).

## Which file to upload

| Source | Upload |
| --- | --- |
| DXF with 3D faces, such as a terrain surface, pit design or stockpile | The `.dxf` file or a ZIP containing it |
| DXF over 100 MB | A ZIP to reduce upload time |
| DXF with a matching `.prj` file | A ZIP containing both files so TurboTwin can read the coordinate system |
| Survey STL | A single `.stl` or a ZIP with several STL files |
| DWG | Export the drawing as DXF first |

The DXF reader imports `3DFACE` entities. It counts and skips lines,
polylines and other entities. Check **Layers** for the count of omitted
entities.

STL files near the local origin (0, 0, 0) use the same short import as GLB
models. For STL files in survey coordinates, check [precision limits](cad-placement.md#stl-precision).

## Scope

**Scope** in **New Asset** controls where TurboTwin saves the asset.

- **Project** is the usual choice for a Writer. Check that the selected short
  name matches your project.
- **Organization** shares the asset with every project in the organization.
  Only an admin can change it later. If you're an admin and want a project
  asset, [select the project before uploading](cad-survey-import.md#step-1-start-a-new-asset).

## Layers

TurboTwin skips **Layers** for a single-layer drawing. If you keep one
layer, the asset keeps the name you entered. If you keep several, each becomes
an asset named `<asset name> – <layer name>`.

### How TurboTwin suggests Terrain

TurboTwin looks for an open surface with at least 100 triangles and either
a large footprint relative to the drawing or a name containing a terrain term
such as topo, terrain, surface, DTM, DEM, ground, pit or grade. It suggests
**Object** for other layers. Review the suggestions before conversion.

### The layers in the 3D viewer

Open **Layers → Terrain & surfaces**. The chosen terrain layer and all object
layers start visible. Other terrain layers start hidden. No layer cuts through
the ground until you [enable clipping](terrain-surfaces.md).

**Terrain surface in this project** on an asset means the model belongs to the
project's layers. The switch can be on for object layers too.

## Leave the import before it ends

| When you leave | What happens | How to continue |
| --- | --- | --- |
| After upload, before the layer split | TurboTwin keeps the file as one asset with all layers. | Resume on the asset page. Keep the importer open if you need separate assets. |
| During conversion, after all rows start | **Continue in background** lets the server finish. It leaves the models out of the 3D view. | Open each asset with **Not in this project's 3D view yet** and select **Add to project**. |

A completed conversion row means TurboTwin has saved the model's position and
outline if you supplied a coordinate system. Check the project layer separately.
