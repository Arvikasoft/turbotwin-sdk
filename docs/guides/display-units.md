# Display Units

TurboTwin stores every length in metres and every speed in metres per
second. How those values are *shown* is your choice: metric (m, km, m/s,
m², ha) or imperial (ft, mi, mph, ft², ac). The setting is per browser and
applies to the web client pages and the 3D viewer embedded in them.

## Choosing a system

1. Open your account menu (top right) and choose **Settings**.
2. Open the **Units** tab.
3. Pick **Metric (m, km)** or **Imperial (ft, mi)**.

The change applies at once, on every page and in the 3D viewer. The
viewer's measure tool also has an m / ft switch on its readout strip, which
flips the same setting.

The default is metric for everyone, whatever the browser's language. The
choice is saved in the browser you made it in: another browser, another
device or a private window starts at metric again, and other people in your
organization are not affected.

## What changes

Only displayed text and the unit of input fields. Nothing stored in your
project changes, nothing sent to connectors, agents or SDKs changes, and
exports stay metric.

| Where | Metric | Imperial |
|---|---|---|
| Lengths (route lengths, map drag guides, bounds, measure) | m, km from 1000 m | ft, mi from 1000 ft |
| Elevations and altitudes | m | ft |
| Speeds (simulator, camera speed sliders) | m/s | mph |
| Areas (measure tool) | m², ha from 10 000 m² | ft², ac from 43 560 ft² |
| 3D viewer Sightline panel (distance along, distance to target, elevation, eye height) | m | ft |
| 3D viewer Sightline speed field | km/h | mph |
| 3D viewer labels (gizmo moves, path vertices, control point and alignment panels) | m | ft, mi |

Input fields that take a length, such as a twin's altitude or a simulator
route distance, edit in the display unit: with imperial on, an altitude
field is labelled **Altitude (ft)** and the value you type is converted to
metres when you save.

## What does not change

- **Survey coordinates.** GRID and GROUND readouts in the control point and
  coordinate system panels keep the units of the coordinate system itself,
  since a state plane value may already be in survey feet. See
  [Survey Control Points](survey-control-points.md).
- **Telemetry values.** A telemetry stream shows the unit its source sends.
  Only the elevation part of a location stream follows the setting.
- **Other clients.** The Unreal client and the launcher have their own
  settings. An application that embeds the viewer through
  `@turbotwin/viewer-react` passes the system itself through the `units`
  prop, so its users see the units that application chose.

## For developers embedding the viewer

A host passes the system to `ViewerPage` or `TwinViewerHost` as
`units: 'metric' | 'imperial'`. The host sends it to the viewer as the
`setUnits` message (protocol level 32), and a standalone viewer page takes
`?units=imperial` in its URL. Everything on the wire, including
`measureChanged`, stays in metres. See
[Viewer Protocol](../typescript/viewer-protocol.md#setunits).
