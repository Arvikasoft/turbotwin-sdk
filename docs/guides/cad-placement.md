# Place a CAD drawing on the map

To place a drawing, TurboTwin needs to know how its coordinates relate to
locations on Earth. Check the drawing's coordinate system before you
[import it](cad-survey-import.md). You can also import the model now and
[set the position later](cad-change-coordinate-system.md).

## EPSG codes

An EPSG code identifies a coordinate system. For example, `32612` means WGS 84 /
UTM zone 12N. Ask the person who supplied the drawing for the code used to
create it. Some [source files](cad-reference.md#which-file-to-upload) include it.

## Where a suggested code comes from

Check the text under **Coordinate system (EPSG code)**.

- **Your file says EPSG…** means the file declares its own coordinate system.
- Otherwise TurboTwin suggests UTM zones that fit the drawing and lists the
  nearest to the project first. It fills in a zone if the drawing would land
  near the project. Verify that suggestion before converting.
- A project without a location can't rank zones by distance. You can set the
  location in [Step 6](cad-survey-import.md#step-6-check-the-result).

## Models without a position

If you're unsure, select **Skip** in [Step 4](cad-survey-import.md#step-4-enter-the-coordinate-system).
Choose **Unit of the drawing** if the file omits its unit. The model stays
unplaced until you [set its coordinate system](cad-change-coordinate-system.md).

## Local coordinates (a mine grid)

A local grid may give distances from a reference point on site. If TurboTwin
can't suggest a zone and you have no official code, skip placement. Turn on
**Terrain surface in this project** on the asset page, then use
[survey control points](survey-control-points.md) to align the surface in 3D.
See [Terrain and surfaces](terrain-surfaces.md) for layer settings.

## Far from the project

The viewer works best within 100 km of the project location. Beyond that,
TurboTwin warns you and leaves the model out of the project's layers. It still
converts the file.

Check the EPSG code and UTM zone with the surveyor. If they're correct, select
**Add anyway** in **Done**, or ask an organization admin for a project at the
site. If they're wrong, [correct the coordinate system](cad-change-coordinate-system.md).

## The origin is fixed

TurboTwin saves the model's origin on the first import. Changing the coordinate
system moves the model while preserving that origin. [Revised drawings](cad-update-drawing.md)
reuse it, so changes to the drawing's bounds won't shift the model.

## STL precision

STL stores coordinates as 32-bit numbers. For northings of several million
metres, rounding can reach about half a metre. If you see a precision warning,
export DXF to retain the surface coordinates.
