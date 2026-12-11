# Getting Access

This guide covers how to get a TurboTwin account, understand the platform structure, and find the configuration values you need.

## Getting an Account

TurboTwin access is managed by your organization administrator. To get started:

1. Ask your org admin to invite you to TurboTwin
2. You get an invitation email from TurboTwin (none if you already have an account: you are added at once)
3. Follow the link in the email to create your account, then sign in at your instance URL (the web address you sign in at). If you already have an account and still get an invitation email, opening its link while you are signed in with the address it was sent to adds you to the organization and switches you to it.
4. Your admin adds you to one or more **organizations** and **projects** (in the webclient: **People** in the organization sidebar → **Invite people**)

A new **organization** is created by the TurboTwin platform team, not by you: contact them. They create it and invite its first admin. If you already have an account, you get no invitation email: the platform adds you to the organization at once.

## While access is by invitation

For now, you get access only by invitation. First you use our development instance, and later the production instance. Two things are important in this period:

- **The development instance changes with each update we make.** There is no notice period. A change that can break an app is marked "(breaking)" in the changelog of the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK), with the table it changes.
- **Turn on automatic updates of the Claude Code plugin.** They are off by default. Without them your plugin stays on an old version while the instance moves ahead. See [Plugin Installation, step 2](claude-plugin/installation.md#install).

## Platform Structure

TurboTwin is organized into three levels:

| Level | Description | Example |
|-------|-------------|---------|
| **Platform** | Your platform account, at your instance URL (the web address you sign in at) | `app.your-instance.turbotwin.cloud` |
| **Organization** | A company or team with its own users and projects | `mycompany` |
| **Project** | A set of digital twins within an org | `factory-floor` |

Each level has its own SpacetimeDB databases (modules). The SDK connects to project-level and org-level modules simultaneously.

## Database Naming Convention

TurboTwin databases follow a hierarchical naming pattern. You will need these names when configuring the SDK or MCP server.

| Level | Pattern | Example |
|-------|---------|---------|
| **Org-level** | `{org}-{type}` | `mycompany-org`, `mycompany-mp`, `mycompany-agents`, `mycompany-assets` |
| **Project-level** | `{org}-{project}-{type}` | `mycompany-factory-core`, `mycompany-factory-telemetry` |

For a project called `factory` in the org `mycompany`, the typical database names are:

| Config Field | Database Name |
|-------------|---------------|
| `STDB_CORE_MODULE` | `mycompany-factory-core` |
| `STDB_TELEMETRY_MODULE` | `mycompany-factory-telemetry` |
| `STDB_MULTIPLAYER_MODULE` | `mycompany-mp` |
| `STDB_MEMORY_MODULE` | `mycompany-agents` |

For example, a deployment might use names like `acme-inc-plant-demo-core` for the project "plant-demo" in the org "acme-inc".

## Server URI

The server URI is the address of the database server behind your platform account. It is not your instance URL (the address you sign in at). The **Connection Details** dialog of a service (**Organization → Services**) shows it as `STDB_URI`.

| Environment | URI |
|-------------|-----|
| Cloud | `wss://your-instance.turbotwin.cloud` |
| Another platform account | the `STDB_URI` its **Connection Details** dialog shows |
| Local development | `ws://localhost:3000` |

Use the `wss://` scheme for cloud deployments and `ws://` for local servers.

## Finding Your Values

There are several ways to find your org name, project name, and database names:

1. **Services page (recommended for headless apps)** — go to **Organization → Services** in the web client and register a new service. The **Connection Details** dialog provides a ready-to-use `.env` block with `STDB_URI`, `STDB_TOKEN`, `STDB_ORG`, and `STDB_PROJECT` for your project. The MCP server reads that block as is. For the TypeScript SDK and agent-SDK, derive the database names from `{STDB_ORG}-{STDB_PROJECT}-{type}`, or set `STDB_CORE_MODULE` / `STDB_TELEMETRY_MODULE` directly. See [Service Tokens](authentication.md#service-tokens-headless-apps-and-agents) for details.
2. **Web client sidebar** — after logging in, the TurboTwin web app displays your current organization name in the sidebar header and the project name in the project selector. These are the exact slugs used in database names.
3. **Derive from naming conventions** — if you know your org slug (e.g., `mycompany`) and project slug (e.g., `factory`), you can construct all database names using the patterns in the table above. For example: `mycompany-factory-core`, `mycompany-factory-telemetry`, `mycompany-mp`, `mycompany-agents`.
4. **Check existing config** — look for `.env.local` or `.mcp.json` files in your project or home directory that may already have the values from a previous setup.
5. **Ask your org admin** — they can see all org and project slugs on the organization's **Projects** page (**Organization → Projects**), and can provide your exact values if the above methods are not available.

## Next Steps

- [Authentication](authentication.md) — how to obtain tokens for browser and headless use
- [Install the SDK Packages](typescript/packages.md) — where the TypeScript packages come from, and the version to use
- [TypeScript SDK](typescript/getting-started.md) — build applications with the SDK
- [MCP Server](mcp-server/setup.md) — give AI assistants access to your twins
