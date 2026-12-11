# Dashboards

A project's dashboard is a workspace you arrange yourself: pick the
widgets you need (3D viewer, map, graph, tables, charts, live values,
Turbot and more), then drag, split, stack and resize them into a layout.
You can keep several named layouts and switch between them, one for
building the scene and one for watching the data, for example.

## The dashboard toolbar

The toolbar above the widgets manages your layouts. Its buttons are
icon-only; hover one to see what it does.

- **Layout selector**: switch between your saved layouts. Hover an entry
  to see its description.
- **Rename**: give the current layout a new name.
- **Save As**: copy the current arrangement into a new, named layout.
  You don't need it to keep your work: edits to the current layout save
  automatically.
- **Reset**: put the current layout back to its preset arrangement. A
  layout you created with Save As resets to the first preset.
- **Presets**: add a built-in layout (see below).
- **Delete**: remove the current layout, after a confirmation. If it was
  your last one, a fresh copy of the first preset is created for you.
- **Add Widget**: pick a widget from the catalog and add it to the
  layout. Widgets already on the layout are not listed again.

## Arranging widgets

Each widget sits in a tab with its icon and name. Drag a tab to:

- **Split**: drop it on the edge of another panel to place the two side
  by side or one above the other.
- **Stack**: drop it on another panel's tab bar to make it one more tab
  in that panel.
- **Resize**: drag the divider between two panels.

Close a widget with the close button on its tab; add it back later with
**Add Widget**.

Inside the widgets, buttons and tabs are icon-only to save space. Hover
one to see its label.

!!! note "Moving the 3D Viewer restarts it"
    Dragging the **3D Viewer** to another panel reloads the 3D scene. That's
    expected, and the viewer picks up where you left off once it has loaded.

## Built-in layouts

The **Presets** menu offers ready-made arrangements. Hover an entry for
its description:

- **Editor**: the 3D viewer with the models and twins tables beside it,
  the focused twin and Turbot below them. Drag a model into the viewer to
  place a twin.
- **Telemetry**: history chart, location trail and live values on top,
  the streams table and alerts below.
- **Visualization**: twin map and 3D viewer side by side, with the focused
  twin, recent twins and relationship graph below.
- **Simulation**: the simulator beside the 3D scene, with live values,
  telemetry history and alerts below.

A preset that uses a widget your role or the project doesn't offer (see
the catalog below) is left out of the menu.

## Where your layouts live

Your layouts belong to the organization, not to a single project: a
layout you build in one project is there when you open any other project
in the same org. They are stored in your browser, so your layouts follow
you across projects in the org on this browser. They aren't shared with
teammates, and they don't follow you to another browser or computer.

If a layout uses a widget the current project doesn't offer (for example
the Simulator in a project without a simulator, or a Writer widget in a
project where you are a Reader), that layout is hidden in this project.
It isn't deleted: it shows up again in projects where all of its widgets
are available.

## One twin selection across views

The twin views on a dashboard share one selection. Select a twin in the
relationship graph, the map, the 3D viewer or a list, and it is selected
everywhere: the other views highlight it, and the map and graph pan to it
if it is outside what they currently show. **Focused Twin** and **Live
Values** follow the same selection.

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
| **Gauges** | A dial or level bar per numeric stream of the selected twin, with its alert zones (see below) | Everyone |
| **Alerts** | Alert rules and the alert timeline | Writers |
| **Edit History** | Recent edits, with undo for your own ([Edit History](edit-history.md)) | Everyone |
| **Simulator** | Simulations and configurations | Writers, in projects with a simulator |
| **Turbot** | Chat with the built-in Turbot assistant | Everyone |

"Writers" means anyone who can edit project content (ProjectWriter,
ProjectAdmin, or an org admin); see [roles and permissions](../concepts.md#roles-and-permissions).
While **Focused Twin** or **Focused Model** is on the dashboard, opening a
twin or model shows it there instead of in the details drawer.

### Project Analytics

Charts for twins per model, twins by location mode, relationships by
type, telemetry streams by type, stream links (linked to a twin or not),
stream freshness, and **Recent Changes** (twin, property and relationship
edits per day over the last 30 days).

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

The latest value and time of each telemetry stream linked to a twin.
With the **Selected twin** switch on, the list shows only the streams of
the twin currently selected; with it off, or with no twin selected, it
shows every linked stream in the project.

### Gauges

One gauge per numeric telemetry stream of the selected twin, and a lamp per
on/off stream (green when on), all updated live. Select a twin in the 3D
viewer, map, graph or twins table to fill it.

- **Zones** come from the stream's enabled alert rules (the **Alerts**
  widget or page): a "value below" rule shades the scale below its
  threshold, a "value above" rule above it, and an "outside range" rule both
  ends, yellow for Warning and red for Critical. While a rule fires, its gauge gets an outline and a
  chip in that colour.
- **Scale:** TurboTwin stores no range for a telemetry, so the scale fits the
  alert thresholds and the lowest and highest values of the last hour, rounded
  to round numbers. It widens when a live value goes beyond either end, and
  never shrinks while the page is open.
- **Settings:** the adjust button on a gauge sets its min, max and unit, and
  whether it is a dial or a level bar. They are saved in your browser for this
  project, like your layouts, and **Reset** goes back to the fitted scale.

### Location History

Plots the trail of one location stream on satellite imagery. Use the
settings button to pick the stream and the time range: a preset (1 hour,
6 hours, 24 hours, 7 days) or **Custom** for any number of minutes, hours
or days. New positions are appended live while the widget is open.
**Fit to view** frames the whole trail, and **Start** and **End** jump to
the first and the latest point.

## Related

- [Edit History & Undo](edit-history.md)
- [Relationships](relationships.md)
- [Geospatial Properties](geospatial-properties.md)
- [Core Concepts](../concepts.md): roles and permissions
