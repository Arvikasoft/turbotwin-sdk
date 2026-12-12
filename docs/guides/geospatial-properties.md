# Draw roads, boundaries and points

Trace a road, mark a site boundary or place a pump on the **Twin Map**
or in the **3D viewer**. The shape lives on the twin as a
[GeoJSON property](../dtdl/modeling-guide.md#geospatial) declared by its model.

Writers can draw and edit. Readers can inspect shapes and their details.

## Kinds of shapes

| Kind | What you author |
|------|-----------------|
| `Point` | One position, picked with a click |
| `LineString` | A line of two or more vertices, or a closed line (a loop) of three or more |
| `Polygon` | An area with one outer ring of three or more vertices |
| `MultiPoint`, `MultiLineString`, `MultiPolygon` | A list of parts, each authored like the single kind above |

You can change one part of a multipart shape without touching the others.

## Starting from the twin menu

Right-click a twin in the viewer or on the map. If its model declares a
geospatial property, open **Geospatial**. Each row shows the property's
name, type and current value or vertex count. Hover over a row to highlight
the shape in both views.

| To change | Choose |
|---|---|
| An empty line or area | **Draw** |
| An existing line or area | **Edit** to show the handles |
| A point | **Pick**, then click its new position |
| An empty multipart shape | **Add**, or **Pick** for a `MultiPoint` |
| One part of a multipart shape | Open its row, then **Edit**, **Pick** or **Remove part** |
| The number of parts | **Add part** or **Pick new point** |

Use **Delete value** to clear a single shape. During an edit the menu
shows **Done editing &lt;property&gt;** or **Done drawing**.

The graph and twin list offer the same menu for drawing and editing.
To delete a value or remove a part, use the map, viewer or details panel.

## Starting from the details panel

Open a geospatial property in the twin's details. Its summary shows the
coordinates, vertex count, number of parts, “Not set” or “editing…”.

- **Draw**, **Edit** and **Pick** let you choose **in 3D** or **on map**. Open the corresponding view to enable its button. On a dashboard, selecting a view brings its tab forward.
- **Redraw** starts an existing line or area from scratch. It drops any holes.
- For multipart shapes, edit or remove individual parts, choose **Add part** or **Pick new point**, or clear the whole property with **Delete value**.
- **Edit as JSON** opens the GeoJSON editor with **Save** and **Cancel**.

## Right-clicking a shape

Right-click the shape itself to see its twin, property and part. Use
**Edit** or **Pick** to change it, **Add part** or **Remove part** for
multipart shapes, and **Delete value** for single shapes. **Properties**
opens the details panel at the selected part.

To follow a line with the 3D camera, choose **Drive → From start** or
**From end**. If you see “No elevation on this line,” use
[Snap to ground](#heights) first.

Hovering highlights the shape in the current view. Hidden and ghosted twins
ignore clicks. In 3D, a nearer twin or a hovered relationship line takes
priority and opens its own menu.

## Drawing and editing

The edit bar shows the active property and type. Switch between the map
and viewer as you draw.

1. Click the ground in 3D or click the map to add vertices. For a point, one click sets its position.
2. Drag a vertex to move it. Click a midpoint to insert a vertex or **Shift+click** a vertex to remove it.
3. Choose **Done** or press **Enter** to put the tool away. On the map you can also double-click to finish drawing.

**Edits save immediately.** Others see each new vertex once a line has
two vertices or an area has three. Each completed drag, insertion and
removal also saves. Use [Edit History](edit-history.md) to undo changes.

!!! warning "Esc in the 3D viewer clears the current drawing"
    Your saved changes remain. Clicking again in the viewer starts a
    fresh line over the stored one. End the edit with **Done** or press
    **Esc** outside the viewer.

Only one tool runs at a time. Starting a geospatial edit ends Move &
rotate, the relationship wizard, footprint drawing, alignment or location
picking. Starting any of those tools ends the geospatial edit.

## Closed lines

Use a closed `LineString` for a loop such as a fence or conveyor.
It has an outline and no fill. The summary counts distinct vertices,
so a triangular loop reads “LineString · closed · 3 vertices”.

- **Close as you draw.** Place at least three vertices, then click the first vertex when it turns green.
- **Close an existing line.** Drag one end onto the other. When both handles turn green, release to snap to the stationary end's position and height. Start with at least four vertices so three remain after merging. Middle vertices never snap to an end.
- **Edit a loop.** Each vertex has one handle. You can insert a vertex on the closing segment, and you must keep at least three vertices.
- **Open line** in the edit bar removes the closing segment.
- **Open here** in a midpoint's context menu removes that segment. On a vertex it removes the following segment, making that vertex the end and the next vertex the start.

GeoJSON stores a loop by repeating the first position at the end.
Longitude and latitude must match exactly. Height doesn't affect the
test. `A, B, A` is an out-and-back line.

## Heights

| Action | Result |
|---|---|
| Place a vertex in 3D | Uses the ground height where you clicked. |
| Drag a vertex on the map | Preserves its height above ground. |
| Add a vertex or pick a point on the map | Samples an approximate terrain height. |

### Give an imported shape elevations

Right-click a shape and choose **Snap to ground**. This changes every
vertex's height in one operation while keeping its horizontal position.
Work on one part at a time for multipart shapes.

In 3D, the viewer samples terrain, reality meshes and models under each
vertex, excluding the twin's own model. On the map, snapping requires a
project terrain layer.

If only some vertices have ground under them, choose how to handle gaps.

- **Fill from neighbours** interpolates between the nearest snapped vertices along the line or around the ring. It requires at least one snapped vertex on that line or ring.
- **Leave as they are** preserves existing heights. Vertices without heights display at ground level.
- **Cancel** leaves the whole shape unchanged.

### Snap several shapes with Turbot

Open the project's 3D viewer and ask Turbot to “snap all the lines of
Tram 15 to the ground.” You can specify one property or up to 50 twins.
Batch snapping requires the 3D viewer.

After you confirm, the viewer processes each shape and asks once about
missing ground for the batch. Turbot answers only if you specified how
to handle gaps. Each property saves as one change under your name. The
summary lists skipped shapes.

## Limits

- A `Polygon` with holes cannot be edited in place: use **Redraw**
  (which drops the holes) or **Edit as JSON**. A part of a `MultiPolygon`
  with holes can be edited in place, and keeps its holes.
- Holes cannot be drawn. Add them through **Edit as JSON**.
- Geospatial properties of relationships and components are edited as
  JSON only.
- Editing in place, live saving, right-clicking shapes and hover
  highlighting require an up-to-date viewer. Closing a line in 3D, and
  editing a closed line there with one handle per vertex, needs viewer
  protocol 30; an older viewer shows both ends as separate handles.

## Related

- [DTDL Modeling Guide](../dtdl/modeling-guide.md#geospatial): declaring
  geospatial properties
- [Edit History & Undo](edit-history.md): reviewing and undoing changes
- [Measuring in 3D](measuring.md): distances, slopes and areas that are not
  saved on a twin
