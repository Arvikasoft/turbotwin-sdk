# Geospatial Properties: Draw Roads, Boundaries and Points

A model can give its twins geospatial properties: a road's centreline, a
pit's boundary, the position of a pump. These are DTDL properties with a
GeoJSON schema (see [Geospatial](../dtdl/modeling-guide.md#geospatial) in
the modeling guide). In the webclient you draw, edit and pick them directly
on the **Twin Map** and in the **3D viewer**, instead of typing coordinates.

Authoring needs the Writer role on the project. Readers see the shapes and
can open their details, but get no drawing actions.

## Kinds of shapes

| Kind | What you author |
|------|-----------------|
| `Point` | One position, picked with a click |
| `LineString` | A line of two or more vertices, or a closed line (a loop) of three or more |
| `Polygon` | An area with one outer ring of three or more vertices |
| `MultiPoint`, `MultiLineString`, `MultiPolygon` | A list of parts, each authored like the single kind above |

A Multi* value is edited part by part: you add a part, edit one part, or
remove one part, and the rest of the value stays as it was.

## Starting from the twin menu

Right-click a twin in the 3D viewer or on the Twin Map. When its model has
at least one geospatial property, the menu has a **Geospatial** entry. Its
submenu lists one row per property, with the property name, its kind and
its current state, and a verb:

- **Draw** for an empty line or area ("boundary", "Polygon · not set").
- **Edit** for a filled line or area ("centreline", "LineString ·
  5 vertices"). The existing vertices get handles.
- **Pick** for a Point ("Point · 65.52, 23.10" or "Point · not set"). The
  next click sets it.

A set line, area or Point row also has a trailing **Delete value** button
that unsets the property.

A Multi* property with parts opens a nested submenu, captioned for example
"pipes · 2 parts". It has one row per part ("part 1", "part 2", or "point 1"
for a MultiPoint), each with Edit (Pick for a point) and a **Remove part**
button, and **Add part** last (**Pick new point** for a MultiPoint). An
unset Multi* property shows a single **Add** row instead (**Pick** for a
MultiPoint).

Hovering a row lights the shape it stands for in the hover colour, in the
3D viewer and on the map at once: a single shape, every part of a Multi*
property, or just the part a nested row names.

While an edit is in progress the Geospatial entry becomes **Done editing
&lt;property&gt;** (or **Done drawing**), which ends it.

!!! note
    The menus in the twin graph and twin list also offer the Geospatial
    submenu and list the parts, but cannot remove a part or delete a value.
    Use the 3D viewer, the Twin Map or the details panel for that.

## Starting from the details panel

Each geospatial property in a twin's details panel shows a summary, such
as "LineString · 5 vertices", "Point · 65.52, 23.10", "MultiPolygon ·
2 parts" or "Not set". While a scene edits it, the summary reads
"editing…". Open the property to get its editor card:

- An empty line or area: **Draw in 3D** and **Draw on map**.
- A filled line or area: **Edit in 3D** and **Edit on map**, plus
  **Redraw**, which starts the shape over from nothing.
- A Point: **Pick in 3D** and **Pick on map**.
- A Multi* property: its parts ("Part 1 · 5 vertices", "Point 1 · 65.52,
  23.10"), each with Edit (or Pick) in 3D and on the map, and **Remove**.
  Below the list, **Add part in 3D** / **Add part on map** (**Pick new
  point in 3D** / **on map** for a MultiPoint).
- **Delete value** unsets a set property, every part of a Multi* one
  included.
- **Edit as JSON** opens the raw GeoJSON editor with Save and Cancel.

The 3D and map buttons are enabled only while that view is on the page.
With neither open they are disabled, with the tooltip "Open the 3D viewer
or the Twin Map to draw". On a dashboard, a view in a hidden tab still
counts: pressing its button brings that tab forward.

## Right-clicking a shape

Right-click a drawn line, area or point, on the map or in the 3D viewer, to
get a menu for that shape. It names the twin and the property (and the part
of a Multi* property), then offers:

- **Edit** (or **Pick** for a point)
- for a part of a Multi* property: **Add part** and **Remove part**
- for a set single shape: **Delete value**
- **Snap to ground** (see [Heights](#heights))
- for a line in 3D: **Drive**, with **From start** and **From end**, which
  drives the camera along the line. It is greyed out ("No elevation on this
  line") until the line has heights, for example after Snap to ground.
- **Properties**, which opens the twin's details on that property and part

In 3D, a twin nearer the camera keeps its own twin menu, and a hovered
relationship line keeps the relationship menu. Shapes of hidden or ghosted
twins cannot be clicked. Hovering a shape lights it in the hover colour in
the view you are pointing in.

## Drawing and editing

Starting from any menu or button arms the tool in both the 3D viewer and
the Twin Map, so you can work in whichever view suits you. A bar names the
property being edited ("Editing centreline (LineString)") and holds one
button, **Done**.

- **Drawing**: click the ground in 3D or the map for each vertex. On the
  map a double-click also ends the draw.
- **Editing**: drag a vertex to move it, click a midpoint marker to insert
  a vertex, Shift-click a vertex to remove it.
- **Picking a Point**: the first click in either view sets it.

Every completed change is saved at once: the end of a vertex drag, a
midpoint insert, a vertex removal, and each new click once the shape is
valid (from the second vertex of a line, the third of an area). Everyone in
the project sees each change as it happens. There is nothing to save at the
end: **Done**, **Esc** or **Enter** just put the tool away. To take a
change back, undo it from [Edit History](edit-history.md).

Only one authoring tool runs at a time. Starting a geospatial edit puts
away Move & rotate, the relationship wizard, a footprint draw, alignment
and a location pick, and starting one of those ends the geospatial edit.

!!! note
    **Esc** pressed inside the 3D viewer only clears the viewer's own
    drawing, and the next click there starts a fresh line over the stored
    one. To end an edit, use **Done**, or press Esc outside the viewer.

## Closed lines

A closed line is a `LineString` that ends where it starts: a haul circuit,
a fence line, a conveyor loop. It is stored as standard GeoJSON, with the
last position an exact copy of the first. It renders as a seamless loop in
the line style, never filled, so it reads differently from a `Polygon`. Its
summary says so: "LineString · closed · 3 vertices" (the count is distinct
vertices).

- **While drawing**: with at least three vertices placed, click the first
  vertex. It turns green while you hover it ("Click to close the line" on
  the map), and the click closes the line and ends the draw.
- **While editing**: drag the first or the last vertex onto the other end.
  Within reach it snaps there, both end handles turn green and the closing
  segment shows; releasing saves the closed line. The end you did not drag
  keeps its position and height. This needs at least four vertices, since
  merging the ends of three would leave an out and back line. A middle
  vertex dropped on an end does not snap.
- **Editing a closed line**: one handle per vertex, with a midpoint marker
  on the closing segment too. Removing a vertex is refused below three.
- **Open line**: while a closed line is edited, the edit bar shows **Open
  line**. It drops the closing segment, so the line runs from its first
  vertex to its last.
- **Open here**: right-click a vertex or the midpoint marker of a segment
  of a closed line, on the map or in 3D, and choose **Open here**. On a
  midpoint that segment is dropped, so the line runs from the vertex after
  it round to the vertex before it. On a vertex the segment after it is
  dropped, so that vertex becomes the end of the line and the next one its
  start.

A line whose last position only nearly matches its first stays open:
closure is an exact match of latitude and longitude (height is not
compared). A three position line `A, B, A` is an out and back line, not a
closed one.

## Heights

- A vertex placed in 3D takes the height of the ground you clicked.
- A vertex dragged on the map keeps its height above the ground, so a line
  drawn in 3D does not flatten when you adjust it on the map.
- A new vertex added on the map, and a Point picked on the map, get an
  approximate height sampled from the terrain.
- **Snap to ground** in a shape's right-click menu gives every vertex the
  height of the ground under it and keeps its position, in one change (one
  part of a Multi* property at a time). In 3D the height comes from what the
  viewer shows under the vertex (terrain, reality mesh or models, the twin's
  own model left out); on the map from the project's terrain layer, so it is
  greyed out without one. Use it to give heights to a shape imported without
  them.
- When only some vertices have ground under them (a line that leaves the
  reality mesh, say), Snap to ground asks what to do with the others:
  **Fill from neighbours** gives each the height blended from the nearest
  snapped vertices along the line (around the ring for an area), **Leave as
  they are** keeps each at its height, or without one when it has none (a
  vertex without a height is drawn on the ground, the same ground clamped
  twins stand on), and **Cancel** changes nothing. Fill from neighbours is
  greyed out when a line or ring has no snapped vertex at all.
- **Snapping many shapes with Turbot.** With the project's 3D viewer open,
  ask Turbot to snap the shapes of one or more twins ("snap all the lines of
  Tram 15 to the ground"; up to 50 twins at a time, or one property only). The
  viewer asks you to confirm first, then snaps every shape in turn and asks
  the question above once for the whole batch. Turbot answers it for you
  only when you have said how to treat points with no ground under them. Each
  property is one change written as you, and a summary names any shape it
  skipped. This works only in the 3D viewer, not on the Twin Map.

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
