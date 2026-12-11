# Example Project: Riverside HQ

`smart-building.json` is a small, complete TurboTwin graph you can import in one
step to explore the platform with real data. It is the dataset used in the
[Create your first twin](../first-twin.md) tutorial.

## What's inside

A two-floor smart office building — **11 twins** across **4 models**, wired into
a hierarchy with live-ready telemetry:

```
Riverside HQ (Building)
├── Floor 1
│   ├── Lobby (Room) ── Thermostat 101
│   └── Cafe  (Room) ── Thermostat 102
└── Floor 2
    ├── Open Office  (Room) ── Thermostat 201
    └── Meeting Room (Room) ── Thermostat 202
```

| Model | Properties | Telemetry | Relationships |
|-------|-----------|-----------|---------------|
| **Building** | name, address | — | `hasFloor` → Floor |
| **Floor** | floorNumber | — | `hasRoom` → Room |
| **Room** | name, area | — | `hasThermostat` → Thermostat |
| **Thermostat** | setpoint, mode | temperature, humidity | — |

Every twin has a real geographic position (Stockholm), so the graph shows up on
the **Map** and in the **3D viewer** immediately. The thermostats declare
`temperature` and `humidity` telemetry but ship with no readings yet — sending
the first reading is a step in the tutorial.

## Import it

=== "Web client (recommended)"

    Open **Import** in the project's left menu, then drag `smart-building.json` onto the page.
    Native graph JSON is detected automatically and imports directly — no column
    mapping. See the [Import Studio guide](../guides/import-studio.md).

=== "Claude / MCP"

    With the [Claude plugin](../claude-plugin/installation.md) installed, ask
    Claude to *"import the Riverside HQ example graph"* and point it at this
    file, or use the `import_dtdl_graph_from_json` reducer via `call_reducer`.

=== "TypeScript SDK"

    ```typescript
    import fs from 'node:fs';
    const graphJson = fs.readFileSync('smart-building.json', 'utf8');

    // Core module: models, twins, properties, relationships, spatial metadata.
    // The `…WithStringModes` variant takes plain strings ('SkipExisting' |
    // 'MergeExisting' | 'UpdateExisting' | 'FailOnConflict'; config takes
    // 'SkipExisting' | 'UpdateExisting' | 'ReplaceAll') —
    // this is what the webclient uses and it avoids the SpacetimeDB enum
    // encoding entirely.
    connections.core.reducers.importDtdlGraphFromJsonWithStringModes({
      graphJson,
      conflictModeStr: 'UpdateExisting',
      configModeStr: 'UpdateExisting',
    });
    ```

    See [Import/Export Workflow](../guides/import-export.md) for conflict
    modes and the telemetry-module second step.

## Remove it

The twin ids (`riverside-hq`, `floor-1`, `thermostat-101`, …) are namespaced so
they are easy to find and delete from the **Digital Twins** page when you're done
exploring, or re-import with `conflictMode: UpdateExisting` to reset property values.
