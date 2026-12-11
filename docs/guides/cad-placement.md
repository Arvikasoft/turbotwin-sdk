# CAD Coordinates & Placement

This page tells you how TurboTwin finds the real position of a CAD drawing on
the map, and what to do when the drawing has no usable coordinate system. For the import itself, see [CAD & Survey Import](cad-survey-import.md).

## EPSG codes

An EPSG code is the number of a coordinate system, such as `32612` (WGS 84 /
UTM zone 12N). It tells TurboTwin where the drawing is on Earth.

To find the code of a drawing, ask the person who gave you the file. A file
can also declare its code (see [Which file to
upload](cad-reference.md#which-file-to-upload)). If nobody knows the code, you
can still import the drawing and add the code later (see [Models without a
position](#models-without-a-position)).

## Where a suggested code comes from

If TurboTwin knows the code already, the field **Coordinate system (EPSG
code)** is filled in for you. Check it. The file can declare it ("Your file
says EPSG:x."). Otherwise the list offers the UTM zones that fit the drawing,
nearest to the project first, and fills in the nearest one when it lands near
the project's location.

If the window says "This project has no location yet, so the list cannot put
the nearest zone first", that is normal for a new project. You set the
location in [Step 6](cad-survey-import.md#step-6-check-the-result) of the
import.

## Models without a position

A drawing that you import with **Skip** in [Step
4](cad-survey-import.md#step-4-enter-the-coordinate-system) has no position on
the map. The window shows **Unit of the drawing** only when the file does not
state its unit.

To give the model a position later, see [Change a CAD Drawing's Coordinate
System](cad-change-coordinate-system.md).

## Local coordinates (a mine grid)

Some drawings use a local grid, not a map projection. The Coordinate system
step says so, and offers no zones: a code alone cannot place the drawing. If
you clicked **Skip** in [Step
4](cad-survey-import.md#step-4-enter-the-coordinate-system), turn on **Terrain
surface in this project** on the asset's page, and align the surface in the 3D viewer with the [alignment tool](survey-control-points.md).
See also "Aligning imported terrain to reality" in [Terrain &
Surfaces](terrain-surfaces.md).

## Far from the project

The 3D viewer works best within 100 km of the project's location. A model
farther away gets the warning "This lands N km from this project's location."
Usually the code or the UTM zone is wrong. Check the code before you continue,
with the person who gave you the file. To fix the code of a model that is
already imported, see [Change a CAD Drawing's Coordinate
System](cad-change-coordinate-system.md).

The warning does not block the import, but the Done step then adds no project
layers, and offers **Add anyway**. If the position is correct, click **Add
anyway**, or ask an org admin for a project at that location.

## The origin is fixed

The model's origin is fixed at the first import. A new coordinate system moves
the model, but it keeps that origin. A revised drawing keeps it too, so it
lands in the same place as the version before.

## STL precision

STL stores 32-bit numbers. At a northing of millions of metres, positions
round to about half a metre. The conversion warns when this happens. Export
DXF for full precision.

## Related

- [Terrain & Surfaces](terrain-surfaces.md) — show, order and clip the
  imported layers
- [Survey Control Points](survey-control-points.md) — surveyed monuments and
  model alignment
