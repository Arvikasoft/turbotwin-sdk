# TurboTwin SDK

For detailed documentation, see the **[TurboTwin SDK Documentation](https://app.dev.turbotwin.cloud/docs/)**.
The documentation needs a TurboTwin account, and the same pages are in the [docs/](docs/) folder of this repository.

Build real-time digital twin applications on the [TurboTwin](https://www.turbotwin.cloud/) platform.

TurboTwin uses [DTDL v4](https://github.com/Azure/opendigitaltwins-dtdl) (Digital Twins Definition Language) for schema definitions and [SpacetimeDB](https://spacetimedb.com) as the real-time database backend.

## Getting Started

| SDK | Guide | Description |
|-----|-------|-------------|
| **Packages** | [Install the SDK Packages](https://app.dev.turbotwin.cloud/docs/typescript/packages/) | Install the TypeScript packages from npm, in the `@turbotwin` scope; the install needs no token |
| **TypeScript SDK** | [Getting Started](https://app.dev.turbotwin.cloud/docs/typescript/getting-started/) | Connection manager, reducer/table registries, temporal queries |
| **Agent SDK** | [Agent SDK Guide](https://app.dev.turbotwin.cloud/docs/typescript/agent-sdk/) | LangGraph tools for building AI agents (~50 tools across 8 categories) |
| **Claude Code Plugin** | [Installation](https://app.dev.turbotwin.cloud/docs/claude-plugin/installation/) | The TurboTwin MCP server (bundled) plus commands, skills and agents — install below |
| **Unreal Plugin** | [Integration Guide](https://app.dev.turbotwin.cloud/docs/unreal-plugin/integration-guide/) | C++ plugin for Unreal Engine 5.8: live twins, multiplayer, geospatial placement, built-in sign-in |
| **Server Modules (Rust)** | [shared-org-auth README](rust/shared-org-auth/) | `shared-org-auth` crate + vendored SpacetimeDB bindings for writing your own WASM modules |

### Claude Code

Needs Node.js 22 or later. In a terminal:

```bash
claude plugin marketplace add Arvikasoft/TurboTwin-SDK
claude plugin install turbotwin@turbotwin
```

Then, in Claude Code: `/tt-login --url <your instance URL>`.

The TypeScript SDK, Agent SDK, viewer-react, import-core, the Python SDK, the
`rust/shared-*` crates, the MCP server and the Claude Code plugin share one
release version, tagged `v<version>` here; see [the changelog](docs/changelog.md).
Each tag also holds the Unreal plugin of that release: pin your project to a tag.
The vendored SpacetimeDB SDKs keep their own versions.

## Repository Layout

```
typescript/
├── sdk/                  # TurboTwin TypeScript SDK
├── agent-sdk/            # AI Agent SDK (LangGraph tools)
├── mcp-server/           # MCP Server for Claude Code
└── spacetimedb-sdk/      # SpacetimeDB TypeScript SDK (Clockwork Labs)

rust/
├── shared-org-auth/      # Drop-in crate: set_workos_org_id reducer +
│                         #   verify_org_membership() connection gate
└── stdb/                 # Vendored SpacetimeDB Rust bindings subset
    └── crates/           #   (bindings, bindings-macro, bindings-sys,
                          #    lib, primitives, query-builder, sats)

.claude-plugin/           # Claude Code plugin marketplace (marketplace.json)
claude-plugin/            # Claude Code plugin (commands, skills, agents)
└── server/               #   Bundled MCP server (index.js, login.js, logout.js, token.js)
unreal-plugin/           # Unreal Engine 5 plugin
unreal-spacetimedb-sdk/   # SpacetimeDB Unreal SDK (Clockwork Labs)
docs/                     # Documentation and guides
```

## Documentation

- [TypeScript SDK — Connection Manager](https://app.dev.turbotwin.cloud/docs/typescript/connection-manager/)
- [TypeScript SDK — Temporal Queries](https://app.dev.turbotwin.cloud/docs/typescript/temporal-queries/)
- [Unreal Plugin — Module Reference](https://app.dev.turbotwin.cloud/docs/unreal-plugin/modules/)
- [Full Documentation Index](https://app.dev.turbotwin.cloud/docs/)

## Databases

Each project has its Core database. An org admin adds Telemetry, Simulator or Connector to a project when it needs them. Every organization shares Org, Multiplayer, Assets and Memory. Connect only to the databases your app uses.

| Module | Database | Purpose | Exists |
|--------|----------|---------|--------|
| **core** | `{org}-{project}-core` | Twins, models, relationships, properties | Every project |
| **telemetry** | `{org}-{project}-telemetry` | Streams, readings, temporal queries | Once an org admin deploys it |
| **simulator** | `{org}-{project}-simulator` | Device telemetry simulation | Once an org admin deploys it |
| **connector** | `{org}-{project}-connector` | MQTT, OPC UA and Modbus ingest | Once an org admin deploys it |
| **org** | `{org}-org` | Projects, members, which modules each project has | Every organization |
| **multiplayer** | `{org}-mp` | Presence, chat, sessions, annotations | Every organization |
| **asset** | `{org}-assets` | 3D models and files | Every organization |
| **memory** | `{org}-agents` | Agent notes and handoff (only agent features use it) | Every organization |
| **launcher** | set by your platform account | App download, launch, versions | One per platform account |
| **bug-report** | set by your platform account | In-app bug reports and feedback | Where your platform account offers it |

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
