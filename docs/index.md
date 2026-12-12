# TurboTwin documentation

A digital twin connects a physical object to its data. Start with a building, follow a room to its thermostat, then see how the temperature changes.

## Getting started

- **[Explore a sample building](quickstart.md)**
  Import Riverside HQ and follow the connections between 11 twins. No code required.
- **[Create your first twin](first-twin.md)**
  Define a thermostat, set its target temperature and send a reading.
- **[Build an app](typescript/getting-started.md)**
  Connect to a project with TypeScript and read the twins your user can see.
- **[Work with a coding agent](guides/coding-agent.md)**
  Choose a 3D greenhouse or a pump dashboard. Check production access first.

Need an invitation? [Get access](getting-access.md) explains where to sign in and how to find your project.

## Use the app

| What are you working with? | Start here |
| --- | --- |
| A spreadsheet or an existing graph | [Map columns to twins](guides/import-studio.md) or [import a graph](guides/import-export.md) |
| A survey, drawing or building model | [Place a drawing](guides/cad-survey-import.md), [import IFC](guides/bim-ifc.md) or [check the terrain](guides/terrain-surfaces.md) |
| A 3D scene | [Measure a distance](guides/measuring.md), [save a view](guides/saved-views.md) or [animate a part](guides/rigged-assets.md) |
| Sensor readings | [Connect a data source](guides/rest-api-polling.md), [check a stream](guides/telemetry.md) or [build a dashboard](guides/dashboards.md) |
| Changes made by your team | [Find an edit and undo it](guides/edit-history.md) |
| A project for the Unreal desktop app | [Set its location and startup map](guides/unreal-app-project-setup.md) |

## Which SDK should I use?

### TypeScript SDK

Use [TypeScript](typescript/getting-started.md) for a web or Node.js app. [Install the packages](typescript/packages.md), [sign users in](typescript/browser-client.md) and [connect to your modules](typescript/connection-manager.md). Use [replay](typescript/replay.md) to play back a shift or [temporal queries](typescript/temporal-queries.md) to inspect a particular moment.

### Python SDK

Use [Python](python/getting-started.md) for a script or data pipeline. Read a snapshot, watch for changes or send new values.

### MCP server

Connect an existing coding assistant through [MCP](mcp-server/setup.md). To build your own agent, use the [Agent SDK](typescript/agent-sdk.md).

### Claude Code plugin

[Install the plugin](claude-plugin/installation.md) for guided workflows in Claude Code. It includes the MCP server.

### Unreal Engine plugin

[Install the plugin](unreal-plugin/install.md) for Unreal Engine 5.8, check [build limits](unreal-plugin/limits.md) and [connect your project](unreal-plugin/integration-guide.md). For a browser app, see the [3D viewer protocol](typescript/viewer-protocol.md).

## Components

### Server Modules (Rust)

[Publish a Server Module](guides/server-modules.md) to run your own database logic. Use [service containers](guides/service-containers.md) to run a worker, connector or simulator.

### Launcher

[Distribute a desktop app](launcher/distribution-guide.md) through release channels. For a web app, [host the build](guides/hosted-web-apps.md) on your own domain.

## Modules

Each project stores its graph in Core. Other modules depend on your project and organization. See [where the data lives](architecture.md), [who can access it](concepts.md#roles-and-permissions) and [how clients authenticate](authentication.md).

## Data model

A [model](dtdl/modeling-guide.md) defines what each twin can store. [Relationships](guides/relationships.md) connect twins into a graph. The [API reference](api-reference/index.md) lists the operations you can call.

### DTDL extensions

Use the [TurboTwin extension](dtdl/turbotwin-extension.md) to add positions, orientations and visual assets.

## License

The TurboTwin SDK and the Unreal plugin in the SDK repository use the [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0). The copy distributed on Fab uses the Fab Standard License. The plugin’s `NOTICE` lists third-party material, including Google Material Icons and the SpacetimeDB Unreal SDK.

The SDK includes SpacetimeDB clients and module crates from Clockwork Labs, with changes by Arvikasoft. Both use Apache 2.0. See each component’s `LICENSE` or `LICENSE.txt` and `NOTICE` for details.

The TurboTwin platform, including the web client, server modules and cloud service, is proprietary. The Turbot knowledge agent (`typescript/turbot`) is available to licensees under their agreement with Arvikasoft. See its `LICENSE`.

Copyright 2024–2026 Arvika Software Services AB (Arvikasoft).
