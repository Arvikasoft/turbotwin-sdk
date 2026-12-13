# TurboTwin SDK

Build 3D applications and AI agents that share a live model of a site.
[TurboTwin](https://www.turbotwin.cloud/) connects equipment, 3D models and sensor
readings in a twin graph. Your apps can follow changes as they happen or replay
an earlier shift.

For example, an operator can select a cooling tank in 3D, an engineer can plot
its level over time, and an agent can trace the pipes back to the pumps that
supply it. All three use the same equipment IDs and relationships.

[Documentation](https://www.turbotwin.cloud/docs/) · [Get project access](docs/getting-access.md) · [Changelog](docs/changelog.md)

## Read your first twins

You can install the SDK and check the import without signing in.

**TypeScript** · In a Node.js project, use a current patch release of Node.js 22 or 24.

```sh
npm install --save-exact @turbotwin/sdk
node --input-type=module -e "import { ConnectionManager } from '@turbotwin/sdk'; console.log(typeof ConnectionManager)"
```

The check prints `function`. The [TypeScript quick start](docs/typescript/getting-started.md)
connects to Core, prints up to ten twins and exits without changing the project.

**Python** · In a virtual environment with Python 3.10 or later, run:

```sh
python -m pip install turbotwin
python -c "import turbotwin; print(callable(turbotwin.connect))"
```

The check prints `True`. Follow the [Python guide](docs/python/getting-started.md)
to sign in and query the project over HTTP.

**Connecting to a project** requires [access](docs/getting-access.md).
Use the connection details for your project. The server address can differ
from the URL you use to sign in. Start with Core for models, twins and
relationships. Add a Telemetry connection only if the project has it.

## Choose a guide

| What you want to do | Where to start |
| --- | --- |
| Build a web app | [Browser client](docs/typescript/browser-client.md) and [React viewer](typescript/viewer-react/README.md). Check the [hosting requirements](docs/typescript/packages.md) before embedding the viewer. |
| Explore a past shift | [Replay changes](docs/typescript/replay.md) through the same callbacks as live updates, or [query history](docs/typescript/temporal-queries.md) for a snapshot. |
| Give a coding agent access | Set up [Codex, Antigravity or another MCP client](docs/mcp-server/setup.md). For Claude Code, use the [plugin](docs/claude-plugin/installation.md), which bundles the MCP server. |
| Build your own agent | Use the [Agent SDK](docs/typescript/agent-sdk.md) to give a LangGraph agent tools to read the graph and respond to sensor changes. |
| **Unreal Plugin** | [Start with TwinLab and a Blueprint](docs/unreal-plugin/first-project.md) or [connect an existing UE 5.8 project](docs/unreal-plugin/install.md) on Windows. |
| Add server logic | [Write a server module in Rust](docs/guides/server-modules.md) with the included bindings and [organization access checks](rust/shared-org-auth/README.md). |

**Try the MCP server before signing in.** Once your client is configured, ask it
to list the available guides with `read_guide`. Reading project data requires a
login or service token. Confirm the organization and project before making edits.

## Working with the graph

Define asset types, properties and relationships with Digital Twins Definition
Language (DTDL). For a worked example, [open the sample building](docs/quickstart.md)
and follow a room to its thermostat. Use the [connection manager](docs/typescript/connection-manager.md)
to subscribe to just the tables your application needs.

## Versions

Pin the [TypeScript SDK, Agent SDK and React viewer](docs/typescript/packages.md)
to the same exact release when you use them together. For source builds, check
out the matching release tag. The SpacetimeDB client has its own version.
Use the build specified by the SDK.

## License

TurboTwin-authored SDK code is licensed under the **Apache License 2.0**, unless
this section names another licence for it —
Copyright 2024-2026 Arvika Software Services AB ("Arvikasoft"). See [LICENSE](LICENSE) and [NOTICE](NOTICE).

`unreal-plugin/` (the TurboTwin Unreal Engine plugin) is **Apache 2.0** too, with its own [LICENSE](unreal-plugin/LICENSE). Its [NOTICE](unreal-plugin/NOTICE) lists the third-party material it includes (Google Material Icons, the Roboto font).

This SDK includes code of **SpacetimeDB by Clockwork Labs, Inc.**, licensed under the **Apache License 2.0**. Arvikasoft modified it for the TurboTwin platform, and those changes are **Apache 2.0** too. The `NOTICE` in each folder lists the changes:

- `typescript/spacetimedb-sdk/` — the TypeScript client SDK. Licence text in its `LICENSE.txt`.
- `unreal-spacetimedb-sdk/` — the Unreal client SDK. Licence text in its `LICENSE.txt`.
- `rust/stdb/crates/` — the crates a Server Module needs to compile (`bindings`, `bindings-macro`, `bindings-sys`, `lib`, `primitives`, `query-builder`, `sats`). Licence text next to each crate (`rust/stdb/crates/<crate>/LICENSE`), the changes in `rust/stdb/NOTICE`.

The SpacetimeDB **server** has its own licence and is **not** in this SDK.
