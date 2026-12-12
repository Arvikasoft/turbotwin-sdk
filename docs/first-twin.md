# Create your first twin

Build a thermostat that has a target temperature of 21. If your project has Telemetry, send a reading of 22.5 and compare it with the target.

You need [Writer access](getting-access.md) to a practice project. If you already imported [Riverside HQ](example/README.md), open `thermostat-101` and [skip to step 5](#5-send-telemetry). The sample already contains this model and twin.

## 1. Define a model

Open **Models**. If the project already has the Thermostat model below, [create the twin](#2-create-a-twin). Otherwise, select **Upload DTDL** (or **Upload** if you already have models), paste this [DTDL definition](dtdl/modeling-guide.md) into **Upload DTDL Models** and select **Upload** to save it.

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

The model’s `@id` identifies this type of thermostat. Each thermostat gets its own ID in the next step. Properties hold the current settings. The two telemetry declarations tell the app what readings to expect.

## 2. Create a twin

1. Open **Digital Twins → Create Twin**. If you see **Open Models**, check that you saved your model.
2. Enter `thermostat-101` as the **Twin ID**. Choose `dtmi:com:turbotwin:example:Thermostat;1` for **Model**.
3. Choose **Create Twin**. Open the new twin and find its `setpoint` and `mode` properties.

You can also drag a model onto the graph’s **Twins** tab or **Twin Map**, then select **Confirm** in the pending twins panel. A map drop sets a static position at terrain height. A graph drop leaves the position blank.

## 3. Set properties

Set `setpoint` to **21.0** and `mode` to **auto**. Save the changes and reopen the twin. Both settings should still be there, even if the thermostat has never sent a reading.

## 4. Give it a place

For this example, put the thermostat in Stockholm. Select **Static** on the twin’s **Overview** tab. Enter latitude `59.3293`, longitude `18.0686` and elevation `0`. Save, then open the map to check the location.

If you prefer, open the 3D viewer or Twin Map, select **Pick in scene** beside the location fields and click a point. The 3D viewer also fills in elevation. Select **Save**. Dragging an existing twin onto the map moves it immediately.

A position tells the viewer where the twin belongs. To give it a 3D model, choose a **Visual Asset** when creating the model or twin. The twin inherits its model’s asset by default.

## 5. Send telemetry

If your project has only Core, you can stop here and check the settings and location. To send a reading, you need Writer access to **Telemetry**.

Creating the twin adds a [link in Core](architecture.md#cross-module-linking). The stream itself lives in Telemetry. Follow these steps even if you imported Riverside HQ.

1. Open **Telemetry → Streams**. Look for `thermostat-101_temperature`. If someone changed the link, use its current stream name throughout this example.
2. If the stream is missing, choose **New Stream**, enter that name, select **Double** for **Stream Type** and choose **Create Stream**.
3. Check that the stream is a **Double** and belongs to your practice thermostat. Choose one way to send a reading.

=== "Simulator"

    Open **Simulator** and check for **Telemetry linked**. If the simulator is missing or unlinked, choose another tab above.

    1. Select **New Configuration**, give it a name and choose **Constant** for **Pattern**.
    2. Leave **Create a new stream** off. Select `thermostat-101_temperature` as the **Target stream** and set **Value** to `22.5`.
    3. Leave **Start right away** on, set **Max ticks** to `1` and choose **Create and start**. The simulation stops after one reading.

=== "Claude / MCP"

    With the [plugin](claude-plugin/installation.md) connected, ask it to confirm the project and stream, then send a single temperature reading of 22.5 to `thermostat-101`.

=== "TypeScript SDK"

    Use a [connected client](typescript/connection-manager.md) with write access to Telemetry.

    ```typescript
    await connections.telemetry.reducers.sendTelemetryDoubleByStreamName({
      streamName: 'thermostat-101_temperature',
      value: 22.5,
      description: '',
      eventTime: undefined,
    });
    ```

## 6. See what you built

Open **Telemetry** and find the temperature stream. Check that the value is **22.5** and the timestamp matches your test. Return to **Digital Twins** and check that the target is still **21**. A new measurement leaves the target unchanged.

## Shortcut: import the whole thing

For a building with two floors, four rooms and four thermostats, [import Riverside HQ](example/README.md) in a separate empty project. The file uses the same thermostat ID as this tutorial.

## Next steps

[Connect two twins](guides/relationships.md), [read historical measurements](typescript/temporal-queries.md) or [bring in your own spreadsheet](guides/import-studio.md).
