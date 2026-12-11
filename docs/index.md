# TurboTwin SDK

Build real-time digital twin applications on the TurboTwin platform.

## Use the app

Working in the TurboTwin web app, with no code? Follow this path:

1. **Sign in** at your instance URL (the web address you got with your account). No account yet? See [Getting Access](getting-access.md).
2. **Open a project** from the start page of your organization: [Quickstart](quickstart.md#your-first-10-minutes).
3. **Import a CAD drawing** or a survey surface into the project: [CAD & Survey Import](guides/cad-survey-import.md).
4. **Look at it in the 3D viewer**, and show, order and clip its layers: [Terrain & Surfaces](guides/terrain-surfaces.md).

More app guides: [Import Studio](guides/import-studio.md) for spreadsheets and files, [Dashboards](guides/dashboards.md), and the rest under **Guides** in the menu.

## Getting Started

New to TurboTwin? Start here:

- [Quickstart](quickstart.md) -- from login to a live twin graph in about 10 minutes
- [Create Your First Twin](first-twin.md) -- build a twin by hand: model, twin, properties, telemetry, 3D
- [Core Concepts](concepts.md) -- key terms and definitions (SpacetimeDB, modules, reducers, twins, DTDL, etc.)
- [Getting Access](getting-access.md) -- how to get an account, platform structure, finding your config values
- [Authentication](authentication.md) -- browser login, service tokens, credential management

## Components

### TypeScript SDK
Connection manager, reducer/table registries, and temporal query helpers for Node.js and browser applications.

- [Getting Started](typescript/getting-started.md)
- [Connection Manager](typescript/connection-manager.md)
- [Browser Client](typescript/browser-client.md) -- WorkOS sign-in and a connection to your own Server Module, without React
- [Temporal Queries](typescript/temporal-queries.md)
- [Agent SDK](typescript/agent-sdk.md)
- [Org Module](typescript/org-module.md)
- [Viewer Protocol](typescript/viewer-protocol.md) -- embed the 3D viewer and drive it from your host page

### Python SDK
Typed reducer calls, SQL and temporal reads, and `watch()` for scripts and data pipelines.

- [Getting Started](python/getting-started.md)

### MCP Server
The Model Context Protocol server that gives an AI agent read/write access to your TurboTwin platform account. It ships inside the Claude Code plugin below, and Codex, Antigravity and other MCP clients can start the same server.

- [Tools and Configuration Reference](mcp-server/setup.md)

### Claude Code Plugin
Domain knowledge, skills, and commands for Claude Code. Pre-built workflows for twin management, telemetry, and DTDL modeling. The plugin includes the MCP server — you do not need to install both.

- [Installation](claude-plugin/installation.md)

### Unreal Engine Plugin
A C++ plugin for Unreal Engine 5.8. Real-time twin visualization, multiplayer collaboration, and Cesium geospatial integration.

- [Install the Plugin from Fab](unreal-plugin/install.md)
- [The Plugin's Levels](unreal-plugin/levels.md)
- [Limits of the Fab Build](unreal-plugin/limits.md)
- [Integration Guide](unreal-plugin/integration-guide.md)
- [Georeferencing](unreal-plugin/georeferencing.md)
- [What the Plugin Adds to Your Project](unreal-plugin/project-additions.md)
- [Module Reference](unreal-plugin/modules.md)
- [Keybindings Reference](unreal-plugin/keybindings.md)

### Server Modules (Rust)
Publish your own SpacetimeDB module under your organization, gated by your organization's WorkOS sign-in.

- [Server Modules](guides/server-modules.md) -- starts with a quickstart checklist
- [Server Module Operations](guides/server-module-operations.md) -- versions, deploys, HTTP calls, rate limits, limits, data export
- [Players and Identities](guides/players-and-identities.md) -- players, invitations, bot identities

### Launcher
Distribute desktop applications to your organization's users. Chunked uploads with deduplication, release channels, and a native helper app for install/launch.

- [Distribution Guide](launcher/distribution-guide.md)

## Which SDK Should I Use?

| I want to... | Use this | Get started |
|---|---|---|
| Build a web or Node.js app | TypeScript SDK | [Getting Started](typescript/getting-started.md) |
| Build an AI agent (LangGraph) | Agent SDK | [Agent SDK Guide](typescript/agent-sdk.md) |
| Run my own SpacetimeDB module under my org | Server Modules (Rust) | [Server Modules](guides/server-modules.md) |
| Deploy my own container (simulator, connector, worker) | TypeScript SDK + `@turbotwin/sdk/service` | [Service Containers](guides/service-containers.md) |
| Give Claude Code access to my twins | Claude Plugin (includes MCP) | [Plugin Installation](claude-plugin/installation.md) |
| Build 3D visualization in Unreal | Unreal Plugin | [Integration Guide](unreal-plugin/integration-guide.md) |
| Import a BIM building model (IFC) | Webclient | [BIM / IFC Import](guides/bim-ifc.md) |
| Import a CAD or survey drawing (DXF, STL) | Webclient | [CAD & Survey Import](guides/cad-survey-import.md) |
| Import data from spreadsheets / files | Import Studio | [Import Studio](guides/import-studio.md) |
| Review who changed a twin, or undo an edit | Webclient / MCP Server | [Edit History & Undo](guides/edit-history.md) |
| Arrange a project dashboard of widgets | Webclient | [Dashboards](guides/dashboards.md) |
| Show lengths in feet and miles instead of metres | Webclient | [Display Units](guides/display-units.md) |
| Draw a line, area or point on a twin | Webclient | [Geospatial Properties](guides/geospatial-properties.md) |
| Measure a distance, slope or area in 3D | Webclient | [Measuring in 3D](guides/measuring.md) |
| Save a camera view, or pick where a project opens | Webclient / Unreal Plugin | [Saved Views](guides/saved-views.md) |
| Distribute apps to my org's users | Launcher | [Distribution Guide](launcher/distribution-guide.md) |
| Host my web app's built files, with my own domain | Org console | [Hosted Web Apps](guides/hosted-web-apps.md) |

## Guides

- [Module Updates](guides/module-updates.md) -- how platform module updates roll out to your organization
- [Rigged Assets](guides/rigged-assets.md) -- animated and articulated 3D assets
- [Cascade Rules](guides/cascade-rules.md) -- propagate visual state along relationships, or restyle the selected twin itself
- [Custom Branding](guides/custom-branding.md) -- logo, colors and naming per organization
- [Reality Capture](guides/reality-capture.md) -- point clouds and photogrammetry
- [CAD & Survey Import](guides/cad-survey-import.md) -- DXF and STL drawings, placed by their coordinate system
- [Feedback and Bug Reports](guides/feedback-and-bug-reports.md) -- what a report sends and who can see it
- [Display Units](guides/display-units.md) -- metric or imperial, per browser, display only
- [Hosted Web Apps](guides/hosted-web-apps.md) -- a static site per web app, deployed from your CI, with custom domains

## Modules

The SDK connects to these SpacetimeDB modules:

| Module | Purpose | Required |
|--------|---------|----------|
| **core** | Twins, models, relationships, properties, auth | Yes |
| **telemetry** | Time-series data, streams, temporal queries | Yes |
| **multiplayer** | Presence, cursors, annotations, collaboration | Yes |
| **memory** | AI agent memory and handoff bundles | Yes |
| **org** | Organization management, projects, users | Optional |
| **simulator** | Device telemetry simulation | Optional |
| **connector** | External data ingestion (Modbus, MQTT, OPC UA) | Optional |
| **asset** | File storage, versioning, commands | Optional |

An app that connects only to its own [Server Module](guides/server-modules.md) gives `''` as the name of each required module, and the SDK does not connect it (see [Browser Client](typescript/browser-client.md)).

## Data Model

TurboTwin uses [DTDL](https://github.com/Azure/opendigitaltwins-dtdl) (Digital Twins Definition Language) for schema definitions. Versions **v2, v3, and v4** all parse; **v4 is the default** applied when a model omits `@context`. Models are portable and compatible with Azure Digital Twins.

### DTDL Extensions

- [TurboTwin Extension](dtdl/turbotwin-extension.md) -- spatial metadata, visual assets, and geolocation for digital twins

## License

TurboTwin SDK code is licensed under the [Apache License 2.0](https://www.apache.org/licenses/LICENSE-2.0).
Copyright 2024-2026 Arvika Software Services AB ("Arvikasoft").

The Unreal Engine plugin (`unreal-plugin`) is Apache 2.0 too. Its `NOTICE` lists the third-party material it includes (Google Material Icons, the SpacetimeDB Unreal SDK). The copy of the plugin on Fab is licensed under the Fab Standard License instead.

One exception is `typescript/turbot` (Turbot, the knowledge agent), which only licensees receive. It is proprietary, not Apache: it is licensed only to Arvikasoft licensees, under their agreement (see its `LICENSE`).

The SDK includes SpacetimeDB client SDKs and module crates from Clockwork Labs under the Apache License 2.0, with changes by Arvikasoft that are Apache 2.0 too. The `LICENSE` or `LICENSE.txt` and the `NOTICE` file of each component give the licence text and list the changes. The TurboTwin platform itself (server modules, web client, cloud service) is proprietary.
