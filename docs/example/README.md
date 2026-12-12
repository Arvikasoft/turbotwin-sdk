# Riverside HQ

[Download smart-building.json](smart-building.json) to explore a two-floor office in Stockholm. The sample contains **4 models, 11 twins and 10 relationships**. All positions and settings are examples.

## What's inside

| Floor | Room | Thermostat |
| --- | --- | --- |
| 1 | Lobby | `thermostat-101` |
| 1 | Cafe | `thermostat-102` |
| 2 | Open Office | `thermostat-201` |
| 2 | Meeting Room | `thermostat-202` |

The building connects to its floors through `hasFloor`. Each floor connects to two rooms through `hasRoom`. Each room has a `hasThermostat` link. The thermostat model defines `temperature` and `humidity`, but the file includes no readings or 3D meshes.

## Import it

Use a **new practice project** where you have Writer access. If you already created `thermostat-101` by hand, use a different project to avoid an ID conflict.

!!! warning "The sample changes the project’s location settings"
    The import sets the origin to Stockholm, enables first-twin fallback and clears any Unreal startup map. `SkipExisting` protects existing keys in `$systemConfig`. The sample’s `$projectConfig` still takes effect.

Choose one import method.

=== "Web app"

    Drop `smart-building.json` onto **Import**. Choose **Fail if anything exists**, then **Import graph**. Native graph files skip the spreadsheet mapping step.

=== "Claude / MCP"

    Connect the [Claude plugin](../claude-plugin/installation.md) to your project and point it to the downloaded file. Ask it to confirm the empty project and graph counts before importing. Use `FailOnConflict` for the graph and `SkipExisting` for system settings.

=== "TypeScript SDK"

    Run this in Node.js with an [active Core connection](../typescript/connection-manager.md) from the directory containing the file.

    ```typescript
    import { readFileSync } from 'node:fs';

    const graphJson = readFileSync('smart-building.json', 'utf8');
    await connections.core.reducers.importDtdlGraphFromJsonWithStringModes({
      graphJson,
      conflictModeStr: 'FailOnConflict',
      configModeStr: 'SkipExisting',
    });
    ```

Open **Graph** and follow `riverside-hq` → `floor-1` → `room-101` → `thermostat-101`. Check that the thermostat is in `auto` mode with a setpoint of 21. To add readings, [send temperature data](../first-twin.md#5-send-telemetry).

If the import reports a conflict, check the destination and existing IDs before retrying. [Compare import modes](../guides/import-export.md) before choosing an option that changes existing data.

## Remove it

In **Digital Twins**, check each ID against the sample file before deleting anything. Start with the thermostats, then remove the rooms, floors and building. Check for links you added after import. Only remove models if no other twins use them. Deleting twins leaves project settings and telemetry streams in place. Stop any simulation you started, then remove only streams you created for this exercise.
