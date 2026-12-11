# Measuring in 3D

The **Measure** tool reads distances, height differences, slopes and plan
areas straight off the 3D scene: the width of a road, the height of a bench
face, the distance between two stops, the area of a pad. Measuring is
read-only. Nothing is written to a twin, and anyone who can open the 3D viewer
can measure.

## Turning it on

The **Measure** button (the ruler) sits at the top right of the 3D view, next
to **Fit to view**. Click it to arm the tool; the button fills while the tool
is on, and a readout strip appears at the bottom centre of the view. Click the
button again to turn the tool off.

There is no keyboard shortcut to start measuring: the button is the only way
in. The button is hidden when the viewer is too old to measure (viewer
protocol below 33).

While the tool is on, clicks in the scene place points. They do not select
twins or open the right-click menu. Starting a drawing, a point pick or a
shape edit turns the tool off, and turning the tool on ends those.

## Measuring

**One distance** (the default): click the start point, then click the end
point. The measurement is finished on the second click. Between the two
clicks a live segment follows the cursor, with its length, height difference
and slope.

**Several segments**: turn on the **multi-segment** chip (the polyline icon)
in the readout strip. Every click then adds a point, and the readout shows the
running total.

- Click the **last point** again to finish an open line.
- Click the **first point**, with three or more points placed, to close the
  loop. A closed loop also reports its **area**, measured in the plane of the
  loop itself: the footprint on flat ground, the face area on a wall or a
  bench face.

The multi-segment choice is remembered in this browser. Turning it off with
two or more points placed finishes what is there.

Next to it sits the **snap** chip (a magnet). Snapping is on by default; turn
it off when you want points exactly under the cursor, for example on a model
whose corners the snap keeps pulling you to. The choice is remembered in this
browser as well. The chip appears once the viewer reports protocol level 34;
an older viewer always snaps.

| Key or gesture | Effect |
|---|---|
| Click | place a point (or finish, or close, on the measurement's own end points) |
| Shift (held) | invert snapping for this placement: place freely while snapping is on, snap once while it is off |
| Delete | remove the last point, or clear a finished measurement |
| Esc | clear the measurement; a second Esc turns the tool off |

A click after a finished measurement starts a new one. Dragging still orbits
the camera: only a click places a point.

## Size

The **Size** tab, at the left of the readout strip, answers "how big is that"
with one click: click a twin and the viewer pins a box around it, with its
length, width and height on three of its edges. The strip reads **L**, **W**,
**H** and the **Footprint** (length times width). The tab appears once the
viewer reports protocol level 35; the **Points** tab next to it is the
distance tool above.

- **What it measures.** The box of the twin's own 3D model, **oriented** with
  the twin: a truck parked at an angle gets a box that hugs the truck, not a
  larger box along north and east. Length is the longer horizontal side,
  width the other, height the vertical, so a truck reads the same whichever
  way its model was built.
- **Rest pose.** The box is measured once, when you click. Moving parts and
  animations (a raised tipper body, a turning boom) do not change it. A
  moving twin carries its box along.
- **No hierarchy.** Only the clicked twin's own model counts, not its
  children: clicking a plant measures the plant's model, not the equipment
  inside it.
- **Twins with no box.** A twin with no 3D model of its own (shown as a
  placeholder), and twins shown as 3D tiles, a point cloud or a splat, give no
  box; the hint reads "No 3D asset on this twin".

Click another twin to move the box to it. **Delete** clears the box, **Esc**
turns the tool off. The multi-segment and snap chips belong to Points and
hide on Size. Switching between the tabs clears the current measurement.

## Snapping

A glyph follows the cursor and shows what the next click lands on:

| Glyph | Snaps to |
|---|---|
| Square | a vertex (corner) of the surface under the cursor |
| Triangle | the nearest point on an edge of that surface |
| Ring with a crosshair | the point under the cursor, no snap |
| Large ring | the measurement's own first point (close) or last point (finish), multi-segment only |

Snapped glyphs draw in green. A snap is taken within about 14 screen pixels of
the cursor, so it feels the same at every zoom level. The snap chip turns
snapping off for good; holding **Shift** inverts whichever mode is on, so with
snapping on it places exactly where the cursor is and with snapping off it
snaps once. The measurement's own end points (finish and close) stay snappable
with snapping off, so a loop can always be closed.

What you can measure on:

- twin models,
- the terrain and basemap, and project surfaces,
- 3D tiles (including reality-capture meshes delivered as 3D tiles).

What you cannot: **point clouds** and **Gaussian splats**. The glyph
disappears over them and a click places nothing. Hidden layers and hidden
twins are not hit either, and neither is ground that a surface has clipped
away.

## Reading the result

The viewer draws every segment with tick marks at both ends and its length at
the middle. Lines draw through the terrain, so a measurement stays visible
behind a hill. A closed loop shows its area at its centre.

The readout strip shows:

| Value | Meaning |
|---|---|
| **Length** | the current segment: the live one while you place, else the last one |
| **Δh** | the height difference of that segment, positive uphill |
| **Slope** | the slope of that segment in degrees from horizontal |
| **Total** | the sum of every segment (shown once there is more than one) |
| **Area** | the area of a closed loop in its own plane |

Lengths are straight lines between the points, not distances along the
ground. The area is the horizontal (plan) area, as on a map, not the area of
the sloped surface.

## Units

Measurements follow your **units preference** (metric or imperial, under
**Account Settings > Units**). Lengths read in metres or feet with two
decimals; areas in m² (hectares from 10,000 m²) or ft² (acres from one acre).

The **m / ft** switch in the readout strip changes that same preference, so
it changes units across the whole app, not only in the measure tool. The
labels in the 3D view follow it at once.

## Limits

- **One measurement at a time.** Starting a new one replaces the last.
- **Not saved and not shared.** A measurement lives in your own view until you
  clear it, turn the tool off or leave the page. Other people in the project do
  not see it.
- **Nothing is written to the twin.** To keep a line or an area, draw it as a
  [geospatial property](geospatial-properties.md) instead.
- Point clouds and splats cannot be measured on (see Snapping), and have no
  Size box.

## Related

- [Geospatial Properties](geospatial-properties.md): draw roads, boundaries
  and points that are saved on a twin
- [Terrain & Surfaces](terrain-surfaces.md): the ground and surfaces you
  measure on
- [Survey Control Points](survey-control-points.md): checking a model against
  surveyed points
- [Viewer PostMessage Protocol](../typescript/viewer-protocol.md): the
  `measure` and `measureChanged` messages, for an app that embeds the viewer
