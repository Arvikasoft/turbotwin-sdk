# @turbotwin/viewer-react

React UI for the TurboTwin 3D viewer: the iframe/postMessage host, the generic
tool panels, and a composed sample page with extension slots.

One implementation, two consumers — the TurboTwin webclient and any third-party
React app that today embeds only the raw viewer iframe. An embedding app gets
its own tool rail directly below the built-in one, can add its own side panels,
hide built-ins, add context-menu entries, and restyle everything through a MUI
`ThemeProvider`.

## Install

Use it at the same version as `@turbotwin/sdk`.
[Install the SDK Packages](https://www.turbotwin.cloud/docs/typescript/packages/)
says where the package comes from and which version to use.

The package ships TypeScript sources (`types: src/index.ts`) like the rest of the
SDK packages, so a bundler resolves it with no build step. It also ships the
prebuilt ESM in `dist/`.

Peer dependencies you must already have: `react`, `react-dom`, `@mui/material`,
`@mui/icons-material`, `@emotion/react`, `@emotion/styled`, `@turbotwin/sdk`. The 2D
map's peers are optional and listed under "2D map pieces" below, which also says what a
`tsconfig.json` that includes the whole `src` needs.

### Why MUI stays

The panels are ~5.7k lines of MUI, and MUI's `ThemeProvider` is exactly the
theming hook an embedding app needs (palette, density, shape — including a
per-account brand). Rewriting them onto CSS variables would be a rewrite with no
consumer asking for it. MUI is a **peer** dependency, so the host's theme and
the host's MUI instance win.

## Quick start

```tsx
import { ViewerPage, ViewerHostProvider } from '@turbotwin/viewer-react';

<ViewerHostProvider value={{ coreConn, nameOf, canEdit: true }}>
  <ViewerPage token={token} orgId={org} projectId={project} />
</ViewerHostProvider>
```

See `examples/extended-page.tsx` for a host that adds its own rail, a side
panel, a context-menu entry, hides a built-in panel, and applies its own theme.

## 2D map pieces: `@turbotwin/viewer-react/map` (0.8.0)

A second entry with the shared parts of a 2D Leaflet map of twins. It imports
no MUI and no Spacetime, and the main entry does not re-export it, so a page
without a map pulls in none of it. It loads no Leaflet either, so a test or a
worker can use it without a browser. The React components are in
`@turbotwin/viewer-react/map/leaflet`, which needs `leaflet` (1.9) and
`react-leaflet` (4.2, which needs React 18), optional peer dependencies; the host imports
`leaflet/dist/leaflet.css` once. `TwinMap` and `ClusteredMarkersLayer` also need `leaflet.markercluster` (1.5),
another optional peer, and the host imports its CSS, `leaflet.markercluster/dist/MarkerCluster.css`
(not `MarkerCluster.Default.css`: the layer draws its own cluster bubbles).

```tsx
import 'leaflet/dist/leaflet.css';
import { CircleMarker } from 'react-leaflet';
import { TurboTwinMap } from '@turbotwin/viewer-react/map/leaflet';

<div style={{ height: 400 }}>
  <TurboTwinMap layer="street" layerControl="topright" fitBounds={bounds}>
    <CircleMarker center={[59.33, 18.06]} radius={8} />
  </TurboTwinMap>
</div>
```

| Export | What it is |
|---|---|
| `TurboTwinMap` (`./map/leaflet`) | The map shell: one base layer (`layer`, or Leaflet's own switcher with `layerControl`), the zoom control (`zoomControl`: a corner or `false`), a fit to `fitBounds` once per `fitKey`, and a size that follows its container. It fills the element that holds it; layers are react-leaflet children, and the ref is the Leaflet map. A layer inside it reads the base layer it shows with `useBaseLayer()`, a `TileLayerId` (a pick in the switcher included); `tileLayerFor(id).dark` says whether that is dark imagery. A map of your own (a react-leaflet `MapContainer` with your own tile layer) wraps the package's layers in `<BaseLayerProvider layer={id}>` so they know what they are drawn over; without it they take Satellite. |
| `TwinMap` (`./map/leaflet`) | The usual 2D twin map in one component: a `TurboTwinMap` (it takes the shell's props too) with the clustered markers, the shapes of the twins' Geospatial values and the relationship lines, and the wiring between them. `twins` is every twin (a `TwinMarkerEntry` with `geoObjects`: see `TwinMapTwin`) and `markers` the ones drawn as markers, so the host filters. A relationship line ends on the twin's marker, or the cluster bubble that holds it, else on the twin's first shape (`geoAnchorOf`), and the lines are drawn again when markers move or clusters re-form. The options of the three layers are props. Markers: `markerColorOf`, `clusterColors`, `selectedTwinId`, `pick`, `labels`, `onTwinClick(twinId)` and `onTwinContextMenu(twinId, x, y)`. Shapes: `showShapes` (default true), `shapesOf(twin)` (default the twin's `geoObjects`), `shapeColor`, `shapeColorOf(twin)` (a twin's own shape colour, selected or not, say its marker fill, so a shape never reads as a relationship line), `shapeColors`, `renderShapeTooltip(twin, geo)`, `onShapeClick(twinId, propertyId, propertyName, part)` and `onShapeContextMenu(twinId, propertyName, part, x, y)`. Lines: `relationships` (the edges to draw; without it there is no lines layer), `relationshipColorOf`, `onRelationshipClick` and `onRelationshipContextMenu`. `useShapeHighlight(twinId)` is a hook the map calls once for every twin with shapes, to light a property or part from outside the map (say a menu row under the pointer); it must be a hook defined at module level, the same on every render. The host's own layers are children, added to the map before the twin layers. The ref is the markers' handle (`TwinMapHandle`): `zoomToTwin`, `endpointOf` and `revealTwin`. It needs what `ClusteredMarkersLayer` needs. |
| `TraceLayer` (`./map/leaflet`) | A path over time or a route, as a child of `TurboTwinMap`. `points` is a list of `{ latitude, longitude }` objects, oldest (or first) first. `line` picks the look. `'gradient'`, the default, is a path over time: a line that shades from blue (oldest) to green (newest) and, past ten points, up to nine small markers on evenly spaced points between the ends (every second point of a 20-point trace, every tenth of a 100-point one). `'dashed'` and `'solid'` are a route: one line in `color` (default: the gradient's blue), with no markers between the ends. Every look has a marker on the first and the last point (`endpoints`, default true). `arrows` puts an arrowhead in the middle of each segment, pointing the way the path runs; they take no clicks. `activeIndex` draws the segment from that point to the next twice as wide and solid, say the one being flown. `renderTooltip(point, kind)` gives a marker's tooltip (`kind` is `'start'`, `'end'` or `'waypoint'`); without it markers have none. `colors` overrides the marker colours, and `TRACE_COLORS` holds the defaults. |
| `RelationshipLinesLayer` (`./map/leaflet`) | Relationship lines between placed twins, as a child of `TurboTwinMap`, on one canvas renderer. Lines are dashed, so they never look like a twin's (solid) geospatial shapes. `edges` is the list to draw (see `relationshipEdges`). `endpointOf(twinId)` gives a twin's visible position (its cluster bubble when clustered), or `null` for no line. Relationships whose ends meet on the same pair of points draw as one line, with ` ×N` in its tooltip, and a dot marks the target end. `colorOf(edge)` sets a line's colour (the prop is `relationshipColorOf` on `TwinMap`). Without it a line takes `relationshipLineStyle` (`./map`) over the base layer the map shows: orange for an outgoing relationship, teal for an incoming one, and a line with no direction (shown by its type) in its relationship's own colour, pale over Satellite, and over Street and Terrain darker, on a thin white casing. For one fixed colour, pass a function that returns it, say `() => '#90a4ae'`; a line drawn in a `colorOf` colour has no casing. Keep the function stable (defined once, not an inline arrow), since a new one redraws every line. `layoutVersion` redraws the lines when markers move or clusters re-form. `onEdgeClick(sourceTwinId, relationshipId)` hears a click, and `onEdgeContextMenu(edges, x, y)` a right-click at viewport `x`, `y`, with every relationship the line draws. |
| `GeoShapesLayer` (`./map/leaflet`) | The shapes of twins' Geospatial values, as a child of `TurboTwinMap`: polygons, lines (with a wide invisible hit area, so a thin line is easy to hover and click) and points. Lines and rings draw smoothed (`smoothPath`), a closed line as a loop. `geoObjects` is the list to draw (see `extractGeoObjects`) and `color` the stroke and fill; `selected` draws thicker strokes in the selection colour. The shape under the pointer takes the hover colour, and so does the property or part `highlight` names, say a menu row under the pointer. `colors` overrides the selection and hover colours (`GEO_SHAPE_COLORS` holds the defaults). `renderTooltip(geo)` gives a shape its tooltip, sticky on polygons and lines; without it shapes have none. `onGeoClick(propertyId, propertyName, part)` hears a click, and `onGeoContextMenu(propertyName, part, x, y)` a right-click at viewport `x`, `y`. `interactive={false}` lets a click through to the map, even on a line, with no hover colour and no tooltip (`highlight` still lights a shape). The shapes draw in Leaflet's overlay pane, or in the react-leaflet `Pane` around the layer. |
| `ClusteredMarkersLayer` (`./map/leaflet`) | Twin markers, clustered, as a child of `TurboTwinMap`. `entries` are the twins to mark: any objects with `twinId`, `displayName`, `modelName`, `locationMode` (`'Static'`, `'Dynamic'` or `'None'`: the marker's shape), `position` (`{ latitude, longitude }`, or `null` for no marker) and, optionally, `thumbnailUrl` (see `TwinMarkerEntry`). Markers that sit close together merge into a count bubble that lists its twins on hover and zooms in on a click. `colorOf(entry)` gives a marker's `{ fill, stroke }` (`MARKER_COLORS` for every marker by default; keep the function stable, since a new one restyles every marker), and `colors` the bubble's `background`, `accent` and `text` (`CLUSTER_COLORS` holds the defaults). `selectedTwinId` draws that twin's marker larger, ringed in its own colour (`makeMarkerIcon`), lifts it above the others and keeps it out of the clusters, as for a Dynamic twin that moved in the last ten seconds. `pick` (see `relPickOf`) rings the valid targets of a relationship pick in progress and dims the rest, and `labels` puts a name pill under every marker. `onClick(twinId)` and `onContextMenu(twinId, x, y)` hear a click and a right-click, and `onLayoutChange()` hears clusters re-form or spiderfy and the view move. `interactive={false}` lets a click on a marker through to the map, with no tooltip (say while the host places something there); a cluster bubble still zooms in, and an open spider stays open. The ref gives `zoomToTwin(twinId)`, `endpointOf(twinId)` (where the twin shows right now: its marker, or the cluster bubble that holds it, which is what `RelationshipLinesLayer` wants) and `revealTwin(twinId)` (pan to it when it is out of view). It needs `leaflet.markercluster` and its `MarkerCluster.css`. The pick ring brings its own pulse animation (see `makeMarkerIcon`). |
| `MoversLayer` (`./map/leaflet`) | Live markers for the twins that move (vehicles, say), as a child of `TurboTwinMap`, next to a `ClusteredMarkersLayer` for the rest: never clustered, and above the other markers (`zIndexOffset`, default 1000; `ClusteredMarkersLayer`'s selected twin, at 100 000, stays on top). `movers` are any objects with `id`, `position` (`{ latitude, longitude }`) and, optionally, `heading` (degrees clockwise from north), `label` and `modelName` (see `MoverEntry`); pass the latest on every update. A marker is found by `id` and moved in place, never drawn again on an update. It is the Dynamic twin's hexagon, and a mover with a `heading` gets a nose that points that way and turns to a new heading in 0.4 s, the short way round (a turn under one degree leaves it). `colorOf(mover)` gives a marker's `{ fill, stroke }` (`MARKER_COLORS` by default; the nose takes the stroke). `selectedId` draws that mover as `ClusteredMarkersLayer` draws its selected twin: larger, ringed in its own colour, above every other marker. The tooltip shows `label` (else the id) and `modelName`. `onClick(id)` hears a click, and `interactive={false}` lets a click through to the map, with no tooltip. It needs no `leaflet.markercluster`. |
| `makeMarkerIcon(entry, { fill, stroke }, { selected, pick, label, noseRotation, halo })` (`./map/leaflet`) | The `L.divIcon` of one twin marker, as `ClusteredMarkersLayer` draws it: the silhouette of the twin's location mode in `fill` and `stroke`, a thumbnail fill, the selected look (`selected`: the marker keeps its colours, drawn larger, with a steady ring in its `fill` that follows its shape, `SELECTION_MARK`, and with `halo` a thin light halo outside the ring, for dark imagery), the pick ring (`pick`: `'valid'` or `'invalid'`), a heading nose (`noseRotation`) and a name pill under it (`label`). The nose and the pill stay outside a selected marker's ring. The pick ring pulses: the first icon with one adds the animation's `@keyframes` to the page (a `<style id="tt-map-pulse-style">`), so the host defines no CSS for it. |
| `TILE_LAYERS`, `tileLayerFor`, `TileLayerId` | The Street, Terrain and Satellite base layers: URL template, attribution, `maxNativeZoom`, and `dark` (true for Satellite's dark imagery: what the map draws over it takes a pale colour; over the light map tiles of Street and Terrain, a dark one). `tileLayerFor(id)` gives Satellite for an unknown id. |
| `markerInnerHtml`, `markerSelectionRing`, `escapeHtml`, `safeMarkerThumbnailUrl`, `MARKER_SELECTION` | HTML for `L.divIcon` twin markers: a circle (Static), hexagon (Dynamic) or diamond (None), optionally filled with a model thumbnail. With `isSelected` a marker is drawn larger and opaque in its own colours: `markerSelectionRing({ mode, size, color, thumbnail, halo })` draws its ring (an SVG over the marker's box, `html`, and how far it reaches, `reach`, for whatever you place outside it). `MARKER_SELECTION.selected` is the default colour of a selected twin's shapes (`GEO_SHAPE_COLORS`); markers do not use it. |
| `SELECTION_MARK` | How a selected twin looks in every view: it keeps its own colour, with a ring in that colour `gapPx` outside it and `ringPx` wide, and a light halo outside the ring (`haloPx` wide, `haloColor` at `haloOpacity`). Screen pixels, the same at any zoom. |
| `HEX_CLIP`, `DIAMOND_CLIP`, `LocationModeTag` | The marker silhouettes as CSS `clip-path` polygons, for lists and legends that show the same shapes. |
| `sampleTerrainHeight(source, lat, lon)` | Ground height in metres from a Terrarium DEM (`TerrainSource`: an XYZ template and a zoom), or `null` when it cannot be read. `decodeTerrarium`, `tileAt`, `sampleTile`, `bilinear` and `terrariumHeight` are its steps. |
| `traceSegmentColor`, `traceWaypointIndices`, `traceArrows` | The numbers behind `TraceLayer`, for a host that draws a path itself. `traceSegmentColor(index, total)` is the `rgb(...)` colour of segment `index` in a path of `total` points, blue to green. `traceWaypointIndices(total)` lists the points that get a waypoint marker: every `Math.ceil(total / 10)`th point between the first and the last, none for ten points or fewer. `traceArrows(points)` gives an arrow per segment (`TraceArrow`: its segment's `index`, the `latitude` and `longitude` of the segment's middle as the map draws it, and its `rotation` in degrees clockwise from up on the map); a segment of no length gets none. |
| `relationshipEdges`, `relationshipLineStyle`, `bundleEdges`, `lineEnd`, `LIVE_END_EVENT` | The rules behind `RelationshipLinesLayer`, for a host that draws relationship lines itself. `relationshipEdges(rows, shownTwinIds, shownTypes?)` picks the relationship rows (`{ relationshipId, sourceTwinId, targetTwinId, name }`) that touch a shown twin, in both directions, plus every row whose `name` is in `shownTypes`. A row that touches a shown twin has a `direction` (`'outgoing'` or `'incoming'`, as seen from that twin); a row shown only by its type has none. `relationshipLineStyle(edge, dark)` gives a line's `color` and `casing` (a colour, or `null`) over a base layer: `dark` is the layer's flag in `TILE_LAYERS`. `lineEnd(twinId, live, placed)` gives where a line end goes, or `null` when it has no position. `bundleEdges(edges, live, placed)` returns the lines to draw: both ends placed and apart, with edges of the same name and direction between the same two points as one line. `LIVE_END_EVENT` is the map event an editor fires with `{ twinId, at }` for a twin it took out of the cluster group (`at` is `null` when it closes), so the lines follow that twin's live position. |
| `extractGeoObjects`, `withoutGeoPart`, `geoAnchorOf`, `geoPathStyles`, `geoShapeEvents`, `geoShapeLit`, `smoothPath`, `GEO_HOVER_COLOR`, `GEO_SHAPE_COLORS`, `partsOf` | The rules behind `GeoShapesLayer`, for a host that draws shapes itself. `extractGeoObjects(rows)` reads `{ propertyId, name, value }` rows and gives one `GeoObject` per Geospatial value: `positions` as `[lat, lon]` lists, the `parts` each list belongs to, and a `centroid` for a label. `withoutGeoPart(geo, part)` leaves one part out, for a part an editor draws itself. `geoAnchorOf(geoObjects)` gives the point a twin's shapes anchor it at, as `{ lat, lng }`: the first shape's centroid, else its first position, or `null` for a twin with no shape (where `TwinMap` ends a relationship line to a twin with no marker). `geoPathStyles(selected, color, lit, colors?)` gives the Leaflet `pathOptions` of each kind of shape, `geoShapeEvents` the click, right-click and hover handlers of one shape, and `geoShapeLit(targets, propertyName, part)` says whether a hover target lights it. `GEO_HOVER_COLOR` is the hover colour, which the 3D viewer uses too, and `GEO_SHAPE_COLORS` the default selection and hover colours. `partsOf(value)` lists the vertices of any Geospatial value, one list per part or ring. `smoothPath(positions, closed)` is the Catmull-Rom curve the 3D viewers draw a line or ring with; a closed line (`isClosedPath`) smooths as a loop. |
| `outsideView`, `REVEAL_MARGIN_PX`, `relPickOf`, `RelPick` | The rules behind `ClusteredMarkersLayer`'s `revealTwin` and `pick`, for a host that draws markers itself. `outsideView(x, y, width, height, margin?)` says whether a point in a view's pixels lies outside the view or within `margin` (`REVEAL_MARGIN_PX`, 32) of an edge: pan only then, so a twin already on screen leaves the camera alone. `relPickOf(mode, validTargets)` turns the state of the Create-relationship wizard (`step`, `sourceTwinId` and `targetTwinId`) and its valid target twins into a `RelPick` (`{ valid, keep }`), or `null` when no pick is in progress: until a target is picked the valid targets can be picked, and once one is, only it stays highlighted. |
| `modelDisplayName`, `ModelLabelSource` | The name a model shows under, the rule the webclient and the viewer use on every page: `modelDisplayName({ dtmi, displayName })` is the display name, else the last segment of the DTMI without the version (`'Room'` for `dtmi:com:example:Room;1`). Pass `{ dtmi }` for a model with no loaded row. |

For a MUI host, `@turbotwin/viewer-react/map/mui` exports `leafletControlSx`,
which restyles Leaflet's zoom control to match MUI buttons: spread it into the
`sx` of the box that holds the map. The main entry also exports
`useElementResize(ref, onResize)`, which the shell uses to follow its container.

A bundler or `tsconfig` alias that maps `@turbotwin/viewer-react` to
`src/index.ts` needs one per entry, the subpaths first:
`@turbotwin/viewer-react/map/mui` → `src/map/mui/index.ts`,
`@turbotwin/viewer-react/map/leaflet` → `src/map/leaflet/index.ts`, then
`@turbotwin/viewer-react/map` → `src/map/index.ts`. When the package's sources
sit outside your app, alias `leaflet`, `leaflet.markercluster` and `react-leaflet` to
your app's copies too, as you do for React and MUI: a second copy breaks react-leaflet,
and the cluster plugin patches the Leaflet it loads after.

A `tsconfig.json` whose `include` takes in the package's whole `src` typechecks
`src/map/leaflet` too, which needs the Leaflet types where those files resolve them. The
package lists `@types/leaflet` and `@types/leaflet.markercluster` as devDependencies, so a
workspace that installs its copy of the sources (with `react-leaflet` resolvable) has them.
A `tsconfig.json` that includes the sources without installing the package maps those
types with `paths`, as the webclient does, or lists `src/map/leaflet` in its `exclude`
when the app shows no map. An app that installs the package from npm and imports
`./map/leaflet` installs `@types/leaflet` itself: a dependency's devDependencies are never
installed.

## Extension points

| Slot | What goes in it |
|---|---|
| `hostRail` / `hostRailLabel` | **Your tools.** A second rail under ours, divider between, optional caption. |
| `sidePanels` | Your flyout panels, in the same column as the built-ins. |
| `overlays` | Anything absolutely positioned over the canvas. |
| `contextMenuItems` | Extra entries on the twin right-click menu. |
| `hidePanels` | Built-in rail tools to leave out. |
| `renderTwinDetails` | Your twin-details surface for the selected twin. |

### The two rails

The left rail is the platform's tools; **your** tools go in a second rail
directly beneath, separated by a divider, in the same container so the two line
up by construction. Build the buttons with the same components the built-in
rail is made of — `ToolRail` (the column) and `ToolRailButton` (icon, tooltip,
active/disabled) — and they match ours exactly with no styling to copy. They are
literally the components `ViewerPage` renders its own rail with, so they cannot
drift, and your `ThemeProvider` restyles both rails at once. The rail sits
behind a burger button and starts folded (`<ToolRail collapsible>`); your tools
fold with ours, and folding closes the open flyout.

```tsx
import { ToolRailButton, ViewerPage } from '@turbotwin/viewer-react';

<ViewerPage
  …
  hostRailLabel="Acme"
  hostRail={
    <>
      <ToolRailButton
        title="Notes"
        icon={<NoteAddIcon fontSize="small" />}
        active={notesOpen}
        onClick={() => setNotesOpen((on) => !on)}
      />
    </>
  }
/>
```

### A host-run "Create relationship" wizard (0.6.0)

By default the page runs its own wizard: the twin menu's "Create relationship"
opens `RelCreationPanel` over the scene and a click on a highlighted twin picks
the target. A host that shows the same twins in several views (a map, a graph,
a list next to the viewer) can run ONE wizard for all of them and let the user
pick the target in any view. Pass `relationshipWizard`:

```tsx
<ViewerPage
  …
  relationshipWizard={{
    mode,                 // RelCreationModeState | null, the host's wizard
    validTargets,         // ReadonlySet<string>, e.g. relWizardOptions().targets
    onStart: (twinId) => startWizard(twinId), // the menu entry
    onPick: (twinId) => pickTarget(twinId),   // a click on a valid target
  }}
/>
```

The page then renders no wizard panel (render `RelCreationPanel` yourself), and
the scene follows `mode`: the source stays selected, valid targets pulse and the
rest are ghosted while a target is picked, and in preview the source and the
picked target are outlined. A click on any twin while picking calls `onPick`
for a valid target and is otherwise ignored; it never selects. Omit the prop and
nothing changes.

### A host-owned Move & rotate (0.6.0)

By default "Move & rotate" in the twin menu turns the page's own edit mode on
for the selected twin, and it ends when the selection clears. A host that edits
the same twin in another view too (a map editor next to the viewer) can own the
edit twin instead. Pass `editTwin`:

```tsx
<ViewerPage
  …
  editTwin={{
    twinId,                         // string | null, the host's edit twin
    onChange: (id) => setTwinId(id), // the menu's "Move & rotate" (id) / "Stop editing" (null)
  }}
/>
```

The gizmo's author mode then follows `twinId`. The gizmo attaches to the
viewer's selected twin, so keep that twin selected (`viewerRef.current.select`)
when the edit starts outside the viewer; the menu entry selects it itself.
Starting "Create relationship" calls `onChange(null)`. The page still writes
each gizmo drag to the database itself, as before. Omit the prop and nothing
changes.

### A host-owned draft list (0.6.0)

By default a model dropped on the viewer becomes a draft in the page's own
list, shown in its own `PendingTwinsPanel`. A host whose other views take
drops too (a map, a graph) can keep ONE list for all of them. Call
`usePendingTwins` once and pass the result as `pendingTwins`:

```tsx
const drafts = usePendingTwins({ coreConn, notify, onFocus: (id) => showDraft(id) });

<ViewerPage … pendingTwins={drafts} />
<PendingTwinsPanel {...drafts.panelProps} />
```

The viewer then stages its drops in that list and shows every draft in it as a
placeholder, at the draft's position when it has one (a map drop sends it with
protocol level 25). It renders no panel of its own, and its camera follows a
draft only on its own drop: move it on `onFocus` (`viewerRef.current.focusTwin(id)`)
if the panel should. A ground click while drafts exist still places the
highlighted one. Omit the prop and nothing changes.

### Geospatial properties (0.7.0)

The twin menu's geospatial entry is one "Geospatial" item that opens a submenu
with a row per geospatial property of the twin's model: its name, its kind and
state ("LineString · 5 vertices", "Polygon · not set") and the row's verb.
"Draw" (or "Redraw" on a filled property) arms the draw tool for that property;
a Point row and the Multi* rows are listed disabled, saying where they are
edited instead. Pass `geoPropertiesFor`:

```tsx
<ViewerPage
  …
  geoPropertiesFor={(twinId) => [
    // every geospatial property of the twin's model; vertexCount null = not set
    { propertyName: 'centreline', kind: 'LineString', vertexCount: 5 },
    { propertyName: 'boundary', kind: 'Polygon', vertexCount: null },
  ]}
/>
```

It replaces 0.6's `drawablePropertyFor`, which named one property (the
model's first LineString or Polygon). Omit it and the entry is never offered.

`geoShape` converts a Geospatial value (the inner `{ tag, value }` of a
`complex_property` row) to vertex lists and back, for a host that draws or
writes the same values: `partsOf` reads all six variants, `verticesOf` the
vertices of a Point, LineString or Polygon (outer ring open), `valueOf(kind,
vertices)` writes those three (a polygon ring closed and counter-clockwise),
`toOverlayCoords` gives the viewer's integer wire units and `describe(value,
kind)` the label above. `MenuSubmenu` renders any twin menu entry's `items`
(`TwinContextMenu` does it for you).

### Geospatial edit in place (0.8.0)

A filled LineString or Polygon row now says "Edit": the draw tool opens on the
stored vertices (`drawPath { mode: 'edit', coords }`, protocol level 13), with
a handle per vertex, a midpoint handle to insert one and Shift-click to remove
one. Finish writes the whole value once, exactly as a new draw does. The menu
keeps one row per property; drawing a filled property again from nothing is
the twin details panel's "Redraw". Pass the vertices with each property
(`geoShape.verticesOf` of its value); a property without them can only be
redrawn, as in 0.7:

```tsx
geoPropertiesFor={(twinId) => [
  { propertyName: 'centreline', kind: 'LineString', vertexCount: 5, vertices },
]}
```

Arming a draw or an edit puts away Move & rotate, alignment and a footprint
draw. The Cancel / Finish bar names the property ("Editing centreline
(LineString)"). Against a viewer below level 13 the row reads "Redraw" with
"Viewer too old to edit in place": the handle's new `supports(level)` answers
from the protocol version the viewer announced when it was ready.

**Controlled draw.** `draw` / `onDrawChange` (a `GeoDraw`: `twinId`,
`propertyName`, `kind`, `mode`, `coords` for an edit) let a host own the armed
tool, for one geo edit shared across several views. When `draw` is present
(`null` = put away) the page keeps no draw state of its own: the submenu, the
bar, the tools that put it away and the disarm after a saved finish all go
through `onDrawChange`, so the host and the page never disagree on whether the
tool is up. Omit `draw` and the page owns it, as before; `onDrawChange` then
only notifies. A changed `coords` list re-arms the viewer on it (from 0.11
not when it is the path the viewer just reported, see below).

### Point pick (0.9.0)

A Point row of the Geospatial submenu says "Pick" when the host passes
`onPickGeoPoint(twinId, prop)`: the host arms its own location pick for that
property (`pickPoint`, answered in `onPointPicked` with the snapped
coordinate) and writes it, `geoShape.valueOf('Point', [vertex])`. The row's
second line is "Point · 65.52, 23.10" (lat, lon) from the property's
`vertices`, or "Point · not set". Omit the prop and Point rows stay disabled,
as in 0.8. `geoMenuRows` takes the same callback as its fourth argument.

### Measure (0.10.0)

A built-in "Measure" button (`ActionIcon.measure`, the ruler) on the top-right
edge of the stage, outside the collapsible tool rail and left of Fit to view
(the same placement as the other clients), arms the viewer's measure tool (protocol level 33; the button stays hidden on an older
viewer). Without multi-segment, two clicks measure a distance; with it, a
click adds a point, the last point again finishes and the first closes an
area. Points snap to corners and edges; Shift inverts snapping while held
(places freely, or snaps once with snapping off). Delete removes the last
point, Esc clears and a second Esc exits. While armed, a strip at the bottom centre reads "Length
42.10 m    Δh +3.20 m    Slope 4.4°", plus Total past one segment and Area
once closed, with a hint line, a multi-segment chip (`ActionIcon.polyline`,
off by default, localStorage `tt-measure-polyline`), a snap chip
(`ActionIcon.snap`, the magnet, on by default, localStorage `tt-measure-snap`,
shown only on a viewer at level 34 or higher) and, when the host passes
`onUnitsChange`, an m / ft switch that flips the host's units preference. The
strip and the viewer's labels follow the page's `units` prop (`setUnits`,
level 32). `hidePanels={['measure']}` leaves the button out. `onMeasureChanged(msg)` hears every `measureChanged` (metres);
`measureReadout={false}` drops the page's strip for a host that renders its
own with `fmtLength(m, units)` and `fmtArea(m2, units)`.

On `TwinViewerHost` the tool is the `measure` prop (`{ enabled, polyline?,
color?, snap? }`, sent after `ready` and on every change, dropped below level 33;
`snap` is level 34, absent = on, and an older viewer ignores it;
removing the prop disarms) and `onMeasureChanged`. A second Esc disarms the tool inside the viewer and posts `armed: false`: drop `enabled`
then so the button follows.

Feature-gate your own button on the handle's `supports(33)` (or the level
`onReady` reports), as `ViewerPage` does. The wire is metres, always: the
viewer posts `measureChanged` on every click, finish, clear and disarm, and at
most every 50 ms while only the cursor moves. A placing measurement:

```json
{
  "type": "measureChanged",
  "state": "placing",
  "points": [{ "latE7": 672545162, "lonE7": -1567470089, "elevMm": 879000 }],
  "segmentsM": [42.5],
  "totalM": 42.5,
  "riseM": 3.25,
  "slopeDeg": 4.5,
  "closed": false,
  "armed": true
}
```

`state` is `idle` (nothing placed), `placing` or `finished`. While placing,
the live segment to the cursor is the last entry of `segmentsM` and counts in
`totalM`; `riseM` and `slopeDeg` describe that current segment (the last fixed
one once finished). `areaM2` is present only on a closed loop. `points` are
the placed points, degrees x 1e7 and orthometric millimetres. An `idle` message
with `armed: true` is a clear, with `armed: false` a disarm. A `requestId` on
`measure` completes when a measurement finishes and is interrupted on disarm,
including when the host arms `pickPoint` or `drawPath`. The full contract is
the [viewer protocol guide](https://www.turbotwin.cloud/docs/typescript/viewer-protocol/).
The types are `MeasureMessage`
and `MeasureChangedMessage` from `@turbotwin/sdk/viewer-protocol`.

**Size mode (level 35).** On a viewer at level 35 or higher the strip starts
with a Points / Size tab pair. On Size a click pins the clicked twin's
oriented bounding box (measured from its loaded mesh in the twin's own frame,
rest pose), a click on another twin moves it, Delete clears and Esc exits; the
multi-segment and snap chips hide, and the strip reads "L 9.80 m    W 4.10 m
   H 4.35 m    Footprint 40.2 m²". Switching tab clears the measurement. On
`TwinViewerHost` the tab is `measure.mode` (`'points' | 'size'`, absent =
`points`, an older viewer ignores it), and a pinned box arrives as
`measureChanged.size` (`{ twinId, lengthM, widthM, heightM, footprintM2,
source }`, `source` `mesh` or `stored` while the mesh streams in) on a
`finished` message with no points. A `finished` message with no `size` in Size
mode is a click on a twin with no 3D asset.

### Sightline (0.11.0)

A built-in "Sightline" button (`ActionIcon.sightline`) left of Measure drives
a drawn line at eye height, looking along the road or at a chosen twin. It
needs a viewer at protocol level 35 (hidden below) and is disabled, with a
tooltip, while no `LineString` or `MultiLineString` property with vertices
is known through `geoPropertiesFor`. Arming it puts Measure and the draw
tool away, and they put it away. While armed and nothing is placed, the
bottom centre strip says how to place a start: hover a line, click to place,
ends snap. After a click the strip becomes the panel: a scrubber over the
line with distance along, elevation and the straight distance to the target
(from `twin_position`, omitted when the page has no location), then play or
pause, stop (back to the placed start), reverse, eye height (default 4 m),
speed (default 40 km/h), a look-at twin field with a pick-in-scene button
(`ActionIcon.pickInScene`; the next selected twin becomes the target), and
close. Fields edit in the page's `units` and store metres; eye height,
speed, reverse and the target persist in localStorage `tt-sightline`. The
Geospatial menu's "Drive" row (submenu "From start" / "From end") opens the
same panel locked at that end and starts driving. `hidePanels={['sightline']}`
leaves the button out.

On `TwinViewerHost` the picker is the `sightline` prop (`{ enabled,
reverse }`, sent after `ready` and on every change, removing it disarms) with
`onSightlineChanged`; a path flight reports `onPathProgress` about 10 times
a second, and the handle's `setPathPlayback({ playing, reverse,
positionMilli? })` pauses, reverses or seeks it. `flyAlongPath` takes an
optional `lookAt` (`{ twinId }` or a `GeoPathPoint`). The pure helpers
behind the panel (`cutLine`, `pointAtFraction`, `stationM`,
`seekPositionMilli`) live in `src/sightline.ts`.

### Host-rendered draw bar (0.6.0)

A host that shows one geo edit in several views (the viewer next to a map
editor on the same vertices) renders one Cancel / Finish bar for all of them.
Pass `drawBar={false}` with the controlled `draw`: the page then renders no
bar of its own for a property draw. The host's Finish sends
`viewerRef.current?.request({ type: 'finishDrawPath' })` (level 21), which
saves exactly as Enter does; its Cancel sets `draw` to `null`. A footprint
draw is the page's own tool and keeps the page's bar. Omit the prop and the
page renders its bar, as before.

### Select without flying (0.6.0)

A host with several linked views (a list, a graph, a map next to the viewer)
passes a selection made in one of the others as
`viewerRef.current?.select(twinId, { reveal: true })`. The viewer selects the
twin and leaves the camera where it is. Only when the twin is outside the view
does the camera turn in place to face it, in every camera mode; in orbit the
twin also becomes the pivot, at the current distance. It never flies or zooms.
Needs protocol level 26: against an older viewer the handle sends
`setSelection` instead, which selects without moving the camera. Plain
`select(twinId)` still flies to the twin, as before.

### Live geo edits (0.6.0)

With a viewer at protocol level 27 the draw tool reports every completed
gesture as `pathChanged` (a drag end, a midpoint insert, a removal; in a new
draw each click once the shape is valid), and `ViewerPage` writes the property
each time, exactly as it writes a finish, with the tool left up. Every client
sees the change at once; undo is the host's edit history. A finish whose path
the last gesture already wrote is not written again. The page's bar for a
property draw has one button, Done, and the twin menu's entry reads "Done
editing <property>": there is nothing left to discard or to save. A footprint
draw keeps Cancel and Finish and is still written on Finish only. `onPathChanged(msg, written)` on `ViewerPage`
notifies a host after each write is sent; `written` settles with that write. A
host that follows the property's row holds the echoes that arrive while its
writes are out and takes the latest once `written` has settled, so the echo of
an earlier gesture never undoes a later one.

On `TwinViewerHost`, `onPathChanged` is the raw report. A controlled host that
writes it and passes the written vertices back as `drawPath { mode: 'edit',
coords }` re-arms nothing: a `drawPath` whose path equals the one the viewer
last reported is not sent (`geoShape.pathKey`, positions only, a polygon ring
in any start and direction), so a new draw keeps appending. A path that differs,
such as another view's or another user's change, is sent and the viewer's
handles follow it. A change of heights alone does not count as a different path:
it is not sent, and the handles keep their old heights. Against an older viewer nothing changes: it reports only on
finish and the bar keeps Cancel.

### Multi* geospatial properties as parts (0.7.0)

A MultiPoint, MultiLineString or MultiPolygon value is a list of parts, and
each part is drawn or edited with the single-shape tool of its kind: the
viewer only ever sees one Point, LineString or Polygon. The Geospatial
submenu's row for a Multi* property is now enabled: "Add" draws a new part
(`onDraw` in mode `'new'` with the part's kind), "Pick" picks a new
MultiPoint point through `onPickGeoPoint` (disabled without it, as a Point
row). Pass the part count with each Multi* property so the row reads
"MultiLineString · 2 parts" and the page draws the next part:

```tsx
geoPropertiesFor={(twinId) => [
  { propertyName: 'roads', kind: 'MultiLineString', vertexCount: null, partCount: 2 },
]}
```

`GeoDraw.part` names the part a draw targets (an index; the part count
appends). With it, `ViewerPage` writes the whole value with that part set,
composed into the property's stored `complex_property` row, on each gesture
and on finish; the bar reads "Editing roads, part 2 (LineString)". Without
`part` nothing changes. `geoShape` adds the helpers a host needs for the same
writes: `partKindOf(kind)`, `partValues(value)` (each part as its own
single-shape value; `partsOf` still lists every ring for drawing),
`withPart(value, kind, index, vertices)` (replace a part, or append one at
the part count; a replaced polygon part keeps its holes),
`withoutPart(value, kind, index)` and `storedGeoValue(rows, twinId,
propertyName)`.

### Right-click a geospatial shape (0.7.0)

With a level 28 viewer a right-click on a drawn line, area or point opens
that property's menu (`GeoPropertyMenu`): the twin, the property line
("roads · MultiLineString · part 2 · 5 vertices") and the Geospatial
submenu's row for that shape, which arms exactly as the submenu row does. A
Multi* part gets the Edit of THAT part (a MultiPoint part a Pick of it), Add
part and Remove part; every shape gets Properties (the twin's details).
While a draw is up the menu offers its Done and disables the rest. The page
renders it from `geoPropertiesFor`; pass `parts` (each part's vertices,
`verticesOf` of each of `partValues`) with a Multi* property so a part edits
in place, or it can only be redrawn. A host with its own menu passes
`onGeoContextMenu` (the viewer's `geoContextMenu`, `x`/`y` in viewport px),
and the page then renders none. `TwinViewerHost` passes the raw message as
`onGeoContextMenu`. `GeoPropertyMenu` is exported for a host's own scenes
(the webclient's map uses it), with the pure `geoShapeMenuRows`,
`geoShapeLine` and `geoShapeOf` behind it. For a part, its `onDraw` and
`onPick` get the property with `partCount` set to that part, the index a
Multi* submenu row targets, so one handler serves both menus.

### Snap a geospatial shape to the ground

With a level 40 viewer the shape menu of `ViewerPage` has **Snap to
ground** (when the user may edit, after the Edit rows, disabled while an
edit is armed). Every vertex of the right-clicked shape keeps its lat/lon
and takes the height of whatever is under it: terrain, surfaces, tiles and
other twins' meshes, the twin's own meshes excluded. A single shape snaps
whole, a Multi* property one part at a time; the closing vertex of a closed
ring takes the first one's height. It is all or nothing: when any vertex
has nothing under it, nothing is written and the toast says how many
missed. Otherwise the value is written once (`update_property_complex`).
The pieces are public: `TwinViewerHandle.sampleGround(points,
excludeTwinId)` (heights in the project datum, `null` for a miss),
`groundSamplePoints(stored, kind, part)` (the vertices to sample) and
`withElevations(stored, kind, part, elevs)` (the value to write), and
`GeoShapeMenuActions.onSnapToGround` for a host's own shape menu, with
`snapToGroundDisabled` to grey the row out with a reason (the webclient's
map does this without a terrain layer or on surveyed ground).

### Parts and deletes in the Geospatial submenu (0.7.0)

Submenus nest: a `MenuSubItem` with `items` (and a `caption` for its
header) shows a chevron instead of a verb, and hovering or clicking it opens
those items as another `MenuSubmenu` beside it (on the left when the right
has no room). Hovering another row (after a short delay, so a diagonal move
into the level keeps it open), a click-away or Escape closes just that
level; a nested row closes the whole
menu, then runs. Given its `parts`, a Multi* property is one such row
("roads", "MultiLineString · 3 parts", caption "roads · 3 parts"): a row
per part ("part 2", "LineString · 3 vertices", Edit; "point 2" and Pick for
a MultiPoint), armed exactly as the shape menu arms that part, then "Add
part" ("Pick new point") last. An unset Multi* stays a single Add row. A
row can carry a trailing delete button (`MenuSubItem.remove`,
rendered by `MenuSubmenu`): a part row's "Remove part 2", and "Delete value"
on a set single-shape or Point row. `geoMenuRows` takes them as an optional
fifth argument (`{ onRemovePart(prop, part), onDeleteValue(prop) }`); without
it no row offers a remove. `ViewerPage` offers Remove part in both menus,
through `onRemoveGeoPart(twinId, prop, part)` when the host sets it (a host
that arms picks moves its own pick of a later part there) and otherwise as
one write of the value without that part. "Delete value" (the submenu and
the shape menu, `GeoShapeMenuActions.onDeleteValue`) is offered only when
the host passes `onDeleteGeoValue(twinId, prop)`, e.g. the
`delete_twin_property` reducer.

### Hover highlight (0.7.0)

A `MenuSubItem` can carry `hover(on)`: `MenuSubmenu` calls it when the
pointer enters and leaves the row, and with `false` when its level closes.
`geoMenuRows` fills it from `onHover(prop, part, on)` in its fifth argument:
a LineString, Polygon, Point or Multi* row stands for the property (`part`
null, every part), a nested part row for that part, an Add row for nothing.
The viewer (protocol level 29) draws the line, area or point under the cursor
in a light cyan, and draws what `setGeoHighlight` names the same way.
`TwinViewerHost` and `ViewerPage` take it as an optional controlled prop:

```tsx
<ViewerPage
  …
  onGeoHover={(twinId, propertyName, part, on) => setHover(on ? { twinId, propertyName, part } : null)}
  geoHighlight={hover}   // GeoHighlight | null; sent once per change
/>
```

Without `geoHighlight`, `ViewerPage` lights its own Geospatial menu row's
target. Pass both to light a row hovered in another view (a map next to the
viewer) in 3D too. The viewer never reports its cursor hover to the host.
`geoHighlightMessage(highlight)` builds the message for a host that posts
it itself.

### Closed lines (0.9.0)

A `LineString` is closed (a loop) when it has at least 4 positions and the
last equals the first in latitude and longitude, so it has at least 3
distinct vertices; `A, B, A` stays an out and back line. `geoShape` follows
the rule everywhere:

- `isClosedLine(value)` tests a Geospatial value, `isClosedPath(positions)`
  a position list.
- `verticesOf` opens a closed line as it opens a polygon ring: one vertex per
  distinct point, no closing copy.
- `valueOf('LineString', vertices, { closed: true })` and
  `withPart(value, 'MultiLineString', index, vertices, { closed: true })`
  write the closing position as an exact copy of the first.
  `closePath(vertices, closed)` does the same for any list.
- `describe` reads "LineString · closed · 3 vertices".
- A `GeoProperty` carries `closed`, and a Multi* one `closedParts`, one flag
  per part. The page sends a closed line to the viewer closed, as stored.

The viewer draws a closed line as a seamless loop and edits it with one handle
per vertex plus a midpoint on the closing segment (protocol level 30). In the
draw tool, dragging an end of an open line of 4 or more vertices onto the
other end closes it (the ends merge), and in a new draw a click on the first
vertex with 3 or more placed closes the line and finishes. `pathDrawn` and
`pathChanged` report a closed line closed; write the coords as they are.

**Open here.** While a closed line is edited, a right-click on a midpoint or
vertex handle posts `pathSegmentContextMenu { segment, x, y }` (level 31)
instead of the twin's menu. `segment` runs from vertex `segment` to the next,
the last being the closing segment; a vertex names the segment after it, so
it becomes the line's end. Offer "Open here", rotate the open vertices so
that segment is the one dropped, write the line open and re-arm the viewer
with `drawPath { mode: 'edit', coords }`:

```tsx
<ViewerPage
  …
  onPathSegmentContextMenu={({ segment, x, y }) => openSegmentMenu(segment, x, y)}  // x/y in viewport px
/>
```

`TwinViewerHost` takes the same callback with `x`/`y` relative to the canvas.
Without it the right-click does nothing.

### A host-owned relationship type filter (0.6.0)

The Display panel's Relationships section (All, None and the type picker)
filters which relationship types draw lines. A host whose other views draw the
same types (a map next to the viewer) can own that filter. Pass
`relationshipTypeFilter`:

```tsx
<ViewerPage
  …
  relationshipTypeFilter={{
    types,                            // ReadonlySet<string>: enabled relationship names, empty = none
    onChange: (next) => setTypes(next), // the panel's All / None / type picks
  }}
/>
```

The panel shows `types`, and `onChange` fires only on a user pick, never when
`types` changes from outside, so a host can write it straight to shared state.
Omit the prop and the page keeps the filter itself, as before.

`ToolRail` is exported for a host composing its own page out of the panels —
`ViewerPage` already puts `hostRail` inside one, so pass buttons, not a rail.

> **Removed in 0.2.0: `toolbarStart` / `toolbarEnd`.** They injected host
> buttons *into* the platform rail, which mixed the two products' tools in one
> column and turned every change to our rail into a host conflict. `hostRail` is
> the one way to add tools. Move a `toolbarStart`/`toolbarEnd` node into
> `hostRail` and swap its hand-rolled `Tooltip`/`IconButton` for
> `ToolRailButton`.

### The Display panel

The rail's "Display" tool (the `hidePanels` id stays `'visibility'`) opens
`ViewerVisibilityPanel`: what the scene draws over the twins, one section per
layer. Markers (Name labels, Hidden behind, Fade distance), Geospatial shapes,
Relationships and Ground grid. Each section header shows the layer's icon,
name, a one-line summary of its state and its on/off switch; the chevron folds
its settings open. The header's Reset puts every section but Relationships back
to its defaults and forgets the stored values. `ViewerPage` wires all of it;
a host that renders the panel itself passes `onReset` (no Reset without it) and
may keep the fold state with `openSections` / `onOpenSectionsChange`, since a
flyout that unmounts on close would fold every section again.

A host with its own Display panel (the twin map) builds it from the same
parts: `DisplayHeader` (title and Reset), `DisplaySection` (icon, title,
summary, optional switch, controlled fold), `DisplaySwitchRow` (a label with a
switch), `DisplayOption` (a caption over a control), and the summary functions
`markersSummary`, `geospatialSummary` and `relationshipsSummary`.
`RelationshipFilter` is the body of a Relationships section: All / None and
the type picker, then the per-twin filters. It no longer draws an icon or
"Relationships" title of its own; wrap it in a `DisplaySection` for those.

## Import-boundary map

Everything the viewer UI used to reach into the webclient for, and what it
became. This is the contract — keep it honest when adding a panel.

### (a) SDK-able — connection/identity, now on `ViewerHostContext`

| Was (webclient) | Now |
|---|---|
| `useSpacetimeDB().client` / `.db` (core module) | `host.coreConn` |
| `useAssetDBSafe().connection` | `host.assetConn` |
| `usePlatformConnectionSafe().connection` | `host.platformConn` |
| `useOrgDBSafe().connection` / `.isPlatformAdmin` | `host.orgConn` / `host.orgIsPlatformAdmin` |
| `useCurrentUser().canEdit` | `host.canEdit` |
| `useTwinDisplayNames().nameOf` | `host.nameOf` |
| `useModelThumbnails()` (dtmi -> URL) | `host.thumbnailForDtmi` |
| `useTwinThumbnails()` + `twinThumbnail()` (twin's own asset, else model) | `host.thumbnailForTwin` |
| `getRuntimeConfig()`'s platform account | `platformAccountId` prop |
| `useViewerToken(getAccessToken)` (deleted) | `token` prop — the host passes its CURRENT token and re-renders on every refresh; the viewer reconnects with it |

`ViewerHostContext` is one object, not twenty props: every panel needs some
slice of it, and prop-drilling it through the rail/flyout tree was the
alternative.

### (b) Host-app-only — optional callback props / slots, default no-op

| Was | Now |
|---|---|
| `useNavigate()` (AI-render gallery link) | host renders that button itself via `overlays` |
| `<AIRenderDialog>` (webclient feature) | `overlays` slot + `onScreenshotCaptured` + the exposed `viewerRef` |
| `<TwinDetailsDialog>` (webclient feature) | `renderTwinDetails({ twinId, open, onClose })` slot |
| `usePlayerCommandResponder` (agent camera) | host wires it off the exposed `viewerRef` |
| `services/twinContext` (dashboard cross-linking) | `onTwinSelected` + `focusTwinId` props |
| `services/turbot/pendingRenderRequest` | host-side entirely |
| `utils/modelPropertyResolver` (draw-tool schema lookup) | `geoPropertiesFor(twinId)` prop; omit => no geospatial menu entry |
| `utils/twinDrag` MIMEs (drop contract with the host's own widgets) | `dragMimes` prop; omit => drag-to-stage off |
| `services/Logger` | `console` |

### (c) Pure — moved as-is

`protocol` (a re-export of `@turbotwin/sdk/viewer-protocol`), `cameraModes`,
`layerCatalog`, `timelineHidden`, `plannedTwins` / `trajectoryData` (reshaped to
take a connection argument instead of calling `useSpacetimeDB()`),
`useOptionalSubscription`.

## Not extracted (still host-only)

- **AI Render** dialog and its style catalogue — a webclient product feature.
- **Twin details** panel/dialog — the whole `Twins/` tab set; the viewer only
  asks the host to render one for the selected twin.
- **Agent wiring** — player-command responder, spotlight/navigate directives,
  the pending-render hand-off.
- **Dashboard dock integration** — twin-focus cross-linking, the drag *sources*,
  undo hotkeys.
- Connection management: pooling, reconnect/backoff, token minting. The host
  owns connections and hands them to `ViewerHostProvider`.

## Development

```bash
npm ci --omit=peer   # the peers (React, MUI, emotion) belong to the host app
npm run build        # vp pack: dist/index.js
npm test             # vp test run (Vitest)
npm run lint         # vp check: the Oxfmt check and Oxlint (npx vp check --fix formats)
```
