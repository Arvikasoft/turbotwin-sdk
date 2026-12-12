# Dashboards

Arrange the 3D viewer, map, charts and tables so you can work with the
same twin from several angles. For example, choose **Presets → Visualization**,
select a twin on the map, then inspect its details in **Focused Twin**.
Add **Live Values** to watch its sensor readings.

Changes save automatically in this browser. Use **Save As** before
experimenting if you want to keep the current layout.

## The dashboard toolbar

Hover over an icon to see its label.

| Control | Action |
|---|---|
| **Layout selector** | Switch layouts. Hover over a name for its description. |
| **Rename** | Change the current layout's name. |
| **Save As** | Save a copy under a new name. |
| **Reset** | Restore the original preset. For a layout created with **Save As**, this loads the first preset. |
| **Presets** | Add a built-in layout. |
| **Delete** | Confirm to remove the current layout. Deleting the last one creates a fresh copy of the first preset. |
| **Add Widget** | Add a widget. The list excludes widgets already in the layout. |

## Arranging widgets

- To **split** a panel, drag a widget's tab to the panel's left, right, top or bottom edge.
- To **stack** widgets, drop the tab onto another panel's tab bar.
- To **resize** two panels, drag the divider between them.
- To **remove** a widget, close its tab. You can bring it back with **Add Widget**.

!!! note "Moving the 3D Viewer restarts it"
    Dragging the **3D Viewer** to another panel reloads the 3D scene. That's
    expected, and the viewer picks up where you left off once it has loaded.

## Built-in layouts

Choose **Presets** and hover over a layout for its description.

| Preset | What's in the layout |
|---|---|
| **Editor** | The 3D viewer beside Models and Digital Twins, with Focused Twin and Turbot below. Drag a model into the viewer to place a twin. |
| **Telemetry** | A history chart, location trail and live values above streams and alerts. |
| **Visualization** | The twin map and 3D viewer side by side, with the focused twin, recent twins and relationship graph below. |
| **Simulation** | The simulator beside the 3D scene, with live values, telemetry history and alerts below. |

## Where your layouts live

Your browser stores layouts separately for each organization. You can
reuse a layout across projects in that organization on this browser.
Teammates and other browsers have their own layouts.

A layout or preset only appears when you have access to all its widgets.
For example, a layout with **Simulator** disappears in projects without a
simulator. It returns when you open a project where you can use every widget.

## One twin selection across views

Select a twin in the graph, map, 3D viewer or a list. The other views
highlight it, and the map and graph pan to it if it's out of view.
**Focused Twin** and **Live Values** follow your selection.

## Widget catalog

| Widget | What it shows | Who sees it |
|--------|---------------|-------------|
| **Statistics Cards** | Counts of twins, models, relationships, properties and telemetry | Everyone |
| **Project Analytics** | Charts about the project's twins, relationships and telemetry (see below) | Everyone |
| **Telemetry History** | Line chart of the streams you pick, over a time range | Everyone |
| **Location History** | Map trail of a location stream (see below) | Everyone |
| **Recent Digital Twins** | The latest created twins, with quick navigation | Everyone |
| **System Status** | Connection and role details (see below) | Everyone |
| **Digital Twins** | The full twins table | Everyone |
| **Models** | The full models table | Everyone |
| **Telemetry** | The full telemetry streams table | Writers |
| **Relationship Graph** | Interactive graph of twin [relationships](relationships.md) | Everyone |
| **Twin Map** | Twins on a map, from their [geospatial properties](geospatial-properties.md) | Everyone |
| **3D Viewer** | The live 3D scene of the project | Everyone |
| **Focused Twin** | Full details of the selected twin | Everyone |
| **Focused Model** | Full details of the selected model | Everyone |
| **Live Values** | Latest value per linked telemetry stream (see below) | Everyone |
| **Gauges** | Numeric gauges with alert zones and on/off indicators for the selected twin | Everyone |
| **Alerts** | Alert rules and the alert timeline | Writers |
| **Edit History** | Recent edits, with undo for your own ([Edit History](edit-history.md)) | Everyone |
| **Simulator** | Simulations and configurations | Writers, in projects with a simulator |
| **Turbot** | Chat with the built-in Turbot assistant | Everyone |

"Writers" means anyone who can edit project content (ProjectWriter,
ProjectAdmin, or an organization administrator). See [roles and permissions](../concepts.md#roles-and-permissions).
While **Focused Twin** or **Focused Model** is on the dashboard, opening a
twin or model shows it there instead of in the details drawer.

### Project Analytics

Explore twins by model or location mode, relationships by type, and
telemetry streams by type, link status or freshness. **Recent Changes**
counts daily edits to twins, properties and relationships over the last
30 days.

**Telemetry Coverage** counts the telemetry slots your models declare and
how many of them have a stream bound, per model. Models that declare no
telemetry don't appear in it.

Click a chart slice or bar to open a searchable list of the twins, streams
or edits behind it. A slice in **Twins per Model** opens that model's
details instead.

### System Status

Shows **Connection** (a summary across every module the project uses, such
as "4/4 modules connected", or which ones are connecting or have errors),
**Organization**, **Project**, **Project ID**, **Project role**, and
whether the TurboTwin **Launcher** is **Running** or **Not running** on
your computer.

### Live Values

Each row shows a linked stream's latest value and timestamp. Turn on
**Selected twin** to focus on one twin. Turn it off or clear the selection
to see every linked stream in the project.

### Gauges

Select a twin in the viewer, map, graph or twins table. Each numeric
stream gets a live dial or level bar. On/off streams have a lamp that
lights up green when on.

**Alert zones** come from enabled rules in **Alerts**. A “value below”
rule shades the scale below its threshold, “value above” shades the top,
and “outside range” shades both ends. Yellow means Warning and red means
Critical. When a rule fires, a matching outline and label appear on the gauge.

**Automatic scale** uses the alert thresholds and the last hour's low
and high readings, rounded out to convenient numbers. The scale expands
to fit readings beyond either end and stays expanded while the page is open.

**Manual settings** let you compare readings against a fixed scale. Use
the adjust button to set the minimum, maximum, unit and display style.
Your browser saves these settings per project. Choose **Reset** to
restore automatic scaling.

### Location History

Follow one location stream on satellite imagery. Open settings to choose
a stream and a time range. Pick 1, 6 or 24 hours, 7 days, or **Custom**
for a duration in minutes, hours or days. The trail updates as new positions
arrive. Use **Fit to view** to see the full trail, **Start** to jump to
the first point or **End** to see the latest one.

## Related

- [Edit History & Undo](edit-history.md)
- [Relationships](relationships.md)
- [Geospatial Properties](geospatial-properties.md)
- [Core Concepts](../concepts.md): roles and permissions
