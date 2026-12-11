# Create your first twin

This tutorial builds one digital twin by hand — a thermostat — so you see each
piece: a **model**, a **twin**, its **properties**, a **telemetry** stream, and
where it all shows up. At the end you'll import the rest of the
[Riverside HQ example](example/README.md) to get the full hierarchy.

**You need:** a project you can write to (Writer role) in the web client. See
[Getting Access](getting-access.md) if you're not there yet. Prefer to skip
the manual steps? Jump to [the shortcut](#shortcut-import-the-whole-thing).

## 1. Define a model

A twin is always an instance of a model. Models are written in
[DTDL](dtdl/modeling-guide.md). In a project that already has data, look on the
**Models** page first: when a model for your kind of thing is there, use it and
go to [step 2](#2-create-a-twin). Add a new model only for a new kind of thing.
For this tutorial, add a new model on the **Models** page and paste this
Thermostat definition:

```json
{
  "@context": "dtmi:dtdl:context;3",
  "@type": "Interface",
  "@id": "dtmi:com:turbotwin:example:Thermostat;1",
  "displayName": "Thermostat",
  "contents": [
    { "@type": "Property",  "name": "setpoint",    "schema": "double" },
    { "@type": "Property",  "name": "mode",        "schema": "string" },
    { "@type": "Telemetry", "name": "temperature", "schema": "double" },
    { "@type": "Telemetry", "name": "humidity",    "schema": "double" }
  ]
}
```

This says: a Thermostat has two **properties** (a `setpoint` and a `mode`, which
change rarely) and two **telemetry** channels (`temperature` and `humidity`,
which stream continuously). The `@id` — its **DTMI** — is how twins reference it.

**Tip:** the Create model and Create twin drawers have a collapsible **Visual
Asset** section for picking the 3D asset up front. In the twin drawer, the
model's asset shows as the inherited default.

## 2. Create a twin

1. Open the **Digital Twins** page and click **Create Twin**. (The button is greyed out
   until the project has at least one model.)
2. In the **Create New Digital Twin** panel, fill in:
    - **Twin ID:** `thermostat-101`
    - **Model:** `dtmi:com:turbotwin:example:Thermostat;1`
3. Click **Create Twin**.

You now have one twin. Open it — it has the `setpoint` and `mode` properties from
the model, empty for now.

**Or** drag the model from the **Models** list onto the graph (its **Twins**
tab) or the **Twin Map**. This stages a draft in the pending twins panel, and **Confirm**
creates it. A drop on the map also gives the twin a Static location at the drop
point, with its height taken from the terrain; a drop on the graph sets no
location.

## 3. Set properties

On the twin, set its property values:

- `setpoint` → `21.0`
- `mode` → `auto`

Properties are the twin's current state. They're stored once and updated when
they change — unlike telemetry, which is an append-only time series.

## 4. Give it a place

Set the twin's location so it appears on the map and in 3D. Put it in Stockholm:

- **Location mode:** Static
- **Latitude:** `59.3293`, **Longitude:** `18.0686`, **Elevation:** `0`

Open the **Map** or the **3D viewer** — your thermostat is now on the globe.
(Twins without a location still work; they just don't render spatially.)

**Or** pick the spot instead of typing it: with a 3D viewer or the Twin Map
open, click **Pick in scene** next to the location fields on the twin's
**Overview** tab, then click the spot. The latitude and longitude fill in (the
elevation too, when you click in 3D); **Save** writes them. Dragging an existing
twin onto the map sets or moves its static location directly.

## 5. Send telemetry

Telemetry flows through a **stream**. TurboTwin links a twin's telemetry to a
stream named `{twinId}_{telemetryName}` — here, `thermostat-101_temperature`.

The no-code way to see live data: open the **Simulator**, select the
`thermostat-101` temperature channel, and start it — readings begin flowing and
you can watch them on the **Telemetry** page. Both pages are in the menu for
the Writer role, and only when the project has the simulator (for
**Simulator**) or telemetry module (for **Telemetry**). To send a reading
yourself instead:

=== "Claude / MCP"

    *"Send a temperature reading of 22.5 to thermostat-101."* The
    [plugin](claude-plugin/installation.md) creates the stream and sends it.

=== "TypeScript SDK"

    ```typescript
    connections.telemetry.reducers.sendTelemetryDoubleByStreamName({
      streamName: 'thermostat-101_temperature',
      value: 22.5,
      description: '',
      eventTime: undefined,
    });
    ```

    Full reference: [Telemetry guide](guides/telemetry.md).

## 6. See what you built

- **Digital Twins** — `thermostat-101` with its properties.
- **Telemetry** — the temperature stream and its incoming values (sparkline).
- **Map / 3D viewer** — the twin at its Stockholm position.

You've now touched the whole loop: model → twin → properties → telemetry →
visualization.

## Shortcut: import the whole thing

One thermostat isn't a graph. Import the full
[Riverside HQ example](example/README.md) to get a two-floor building —
Building → Floors → Rooms → Thermostats — connected by relationships. Go to
**Import** in the project's left menu and drag on
[`smart-building.json`](example/smart-building.json). It imports directly (it
reuses the same Thermostat model you just made, so those merge). Then open the
**Graph** page to see the hierarchy as a network.

## Next steps

- [Graph patterns](guides/relationships.md) — model richer hierarchies and relationships
- [Telemetry guide](guides/telemetry.md) — types, querying, and history
- [Import Studio](guides/import-studio.md) — bring in your own spreadsheets, CSV, or IFC
- [DTDL modeling guide](dtdl/modeling-guide.md) — author real models
- [TypeScript SDK](typescript/getting-started.md) — automate all of this in code
