# Measure distances, slopes and areas in 3D

Use **Measure** to check a road width, slope, wall area or a twin's dimensions.
Anyone with viewer access can measure. Only you see the result and it disappears
when you close the tool. To save a line or boundary, draw a
[geospatial property](geospatial-properties.md).

## Turning it on

Select the ruler beside **Fit to view** at the top right of the 3D viewer.
A readout appears near the bottom. Select the ruler again to stop. There is
no start shortcut. If the button is missing, check that the viewer supports
protocol level 33 or later.

While measuring, clicks place points instead of selecting twins or opening
context menus. You can still drag to orbit. Drawing, point picking and shape
editing each end measurement. Starting measurement ends those tools.

## Measuring

Use **Points** for distance and area.

1. Click the start of the segment. Move the cursor to preview length, height
   difference and slope.
2. Click the end to finish a single distance. To measure a path, enable
   **multi-segment** (polyline) and click each vertex in order.
3. For an open path, click the last point again. To measure area, place
   at least three points and click the first one to close the loop.

Turning off multi-segment with two or more points finishes the path.
The browser remembers your multi-segment and snapping preferences.

| Key or gesture | Effect |
| --- | --- |
| Click after finishing | Start a new measurement, replacing the last one |
| Hold **Shift** | Reverse snapping for one placement |
| **Delete** | Remove the last point or clear the finished measurement |
| **Esc** | Clear the measurement. Press again to exit. |

## Size

Select **Size** (viewer protocol 35 or later), then click a twin.
The box follows the twin's orientation, so a truck parked at an angle
still measures along its body. The readout shows the longer horizontal
side (**L**), the other side (**W**), height (**H**) and **Footprint**
(length × width).

The box measures the twin's own model in its rest pose. It moves with the
twin, excludes child twins and ignores animation such as a raised tipper.
Placeholders, 3D Tiles, point clouds and splats have no size box and may
show **No 3D asset on this twin**.

Click another twin to move the box. **Delete** clears it and **Esc** closes
the tool. Switching tabs clears the measurement. Snap and multi-segment
controls appear only under **Points**.

## Snapping

Snapping starts on. To place points freely, turn off the magnet in the
readout (viewer protocol 34 or later). Older viewers always snap. Green
markers show a snap within about 14 screen pixels at any zoom level.
The first and last points stay selectable so you can always finish a path.

| Glyph | Snaps to |
|---|---|
| Square | a vertex (corner) of the surface under the cursor |
| Triangle | the nearest point on an edge of that surface |
| Ring with a crosshair | the point under the cursor, no snap |
| Large ring | the measurement's own first point (close) or last point (finish), multi-segment only |

You can place points on twin models, terrain, the basemap, project
surfaces and 3D Tiles meshes. The marker disappears over point clouds and
Gaussian splats. Hidden objects and clipped ground are also excluded.

## Reading the result

Each straight segment shows its length between two ticks, even behind
terrain. It measures the direct distance between points. Add intermediate
points to follow a slope. A closed loop shows its area at the center.

| Value | Meaning |
|---|---|
| **Length** | the current segment: the live one while you place, else the last one |
| **Δh** | the height difference of that segment, positive uphill |
| **Slope** | the slope of that segment in degrees from horizontal |
| **Total** | the sum of every segment (shown once there is more than one) |
| **Area** | the area of a closed loop in its own plane |

The viewer measures area in the loop's best-fit plane. A loop on flat
ground gives the footprint. A loop on a vertical wall gives the face area.

## Units

Set **Account Settings → Units**, or use **m / ft** in the readout.
Both change [display units](display-units.md) across the web app. Lengths
use two decimal places. Areas switch from m² to hectares at 10,000 m² or
from ft² to acres at 43,560 ft².

## Limits

Only one measurement can be active. Switching tools or leaving the page clears
it. Point clouds and splats support neither point placement nor a size box.

## Related

- [Geospatial Properties](geospatial-properties.md): draw roads, boundaries
  and points that are saved on a twin
- [Terrain & Surfaces](terrain-surfaces.md): the ground and surfaces you
  measure on
- [Survey Control Points](survey-control-points.md): checking a model against
  surveyed points
- [Viewer PostMessage Protocol](../typescript/viewer-protocol.md): the
  `measure` and `measureChanged` messages, for an app that embeds the viewer
