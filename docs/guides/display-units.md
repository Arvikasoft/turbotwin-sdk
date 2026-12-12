# Switch between metric and imperial units

Choose the units for the web client and its 3D viewer. Your preference applies
only in this browser. Other users, devices and private windows start in metric.

## Choosing a system

1. Open your account menu (top right) and choose **Settings**.
2. Open the **Units** tab.
3. Pick **Metric (m, km)** or **Imperial (ft, mi)**.

The change takes effect immediately. The **m / ft** switch in the
[measurement tool](measuring.md) controls the same preference.

## What changes

Labels and input fields follow your preference. TurboTwin stores lengths in
metres and speeds in metres per second. Connectors, agents, SDKs and exports
keep their original metric values.

| Where | Metric | Imperial |
|---|---|---|
| Lengths (route lengths, map drag guides, bounds, measure) | m, km from 1000 m | ft, mi from 1000 ft |
| Elevations and altitudes | m | ft |
| Speeds (simulator, camera speed sliders) | m/s | mph |
| Areas (measure tool) | m², ha from 10 000 m² | ft², ac from 43 560 ft² |
| 3D viewer Sightline panel (distance along, distance to target, elevation, eye height) | m | ft |
| 3D viewer Sightline speed field | km/h | mph |
| 3D viewer labels (gizmo moves, path vertices, control point and alignment panels) | m | ft, mi |

For example, with imperial units enabled, type the altitude in feet in
**Altitude (ft)**. TurboTwin converts the value to metres when you save.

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
