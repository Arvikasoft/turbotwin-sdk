# CAD Import Reference

This page gives the details of the [CAD & Survey
Import](cad-survey-import.md): which file to upload, the scope of an asset, the
layers, and what happens when you leave the import before it ends. For
coordinates, see [CAD Coordinates & Placement](cad-placement.md).

## Which file to upload

TurboTwin reads the 3D faces (triangles) of a drawing. The DXF reader reads
`3DFACE` entities. Lines, polylines and other entities are counted and left
out. The **Layers** step says how much was left out, for example "12 line
drawings are not imported (LINE: 8, POLYLINE: 4)."

| You have | Upload |
|---|---|
| A DXF with 3D faces (a terrain surface, a pit design, a stockpile) | The `.dxf`, or a `.zip` that holds it |
| A DXF over 100 MB | A `.zip` that holds it (often about 7 times smaller, so the upload is faster) |
| A DXF with a `.prj` file next to it | A `.zip` that holds both: the `.prj` gives the coordinate system |
| STL files in survey coordinates | The `.stl`, or a `.zip` of several `.stl` files |
| A DWG | Not available yet. Export DXF from your CAD software. |

An STL in local coordinates (near 0, 0, 0) is not a survey file. It uses the
short one-click import, like a GLB. An STL in survey coordinates can lose
precision: see [STL precision](cad-placement.md#stl-precision).

## Scope

**Scope** in the **New Asset** window tells where the asset is saved. For a
project member with the Writer role, it shows your project already. It can
show **Organization** for an admin. Then change it to your project ([Step
1](cad-survey-import.md#step-1-start-a-new-asset) of the import tells how). An
**Organization** asset is shared with every project of your organization, and
only an admin can change it later.

## Layers

A drawing with only one layer skips the **Layers** step.

When you keep more than one layer, each layer becomes its own asset, named
`<asset name> – <layer name>`. When you keep only one layer, the asset keeps
the name that you typed.

### How TurboTwin suggests Terrain

The Layers step suggests **Terrain** for an open surface with at least 100
triangles that covers a large part of the drawing, or whose layer name says
topo, terrain, surface, DTM, DEM, ground, pit or grade. Every other layer is
suggested as **Object**.

### The layers in the 3D viewer

In the **Layers** widget, under **Terrain & surfaces**, the terrain layer you
chose to show is on, other terrain layers are off, object layers are on, and
nothing cuts the ground. Turn on clipping from the Layers widget if a layer
should open the terrain under it. See [Terrain & Surfaces](terrain-surfaces.md).

On the asset's page, the switch **Terrain surface in this project** is on for
each model that the import added to the project. This is also true for
objects. It means "this model is one of the project's layers".

## Leave the import before it ends

**After the upload**, you can close the window. The upload is kept, and you
can continue from the asset's page. But then all layers stay in one asset:
they are not split into one asset for each layer. We recommend that you wait.

**During the conversion**, when all rows have started, you can click
**Continue in background**. The conversion continues on the server. But
TurboTwin then does not add the models to the project's 3D view. Later, open
each asset. At the top left, the message "Not in this project's 3D view yet."
shows. Click **Add to project**.

A row of the conversion that says done is converted and placed: its position
and its outline are already saved.
