# Install the SDK Packages

<!-- registry: packages -->
Start with `@turbotwin/sdk`. Add the Agent SDK for AI tools or the React components for a map or embedded viewer. You can install published packages from npm without a token. You'll need [a TurboTwin account](../getting-access.md) to connect.

**Check availability before you start.** The `/generated/<module>` imports and `@turbotwin/viewer-react` require SDK 0.15.0 or later. Check npm for matching releases before using them. If a package is missing or your registry still lists an earlier version, use the [SDK source](getting-started.md#from-source) at a release that includes the feature or wait for the matching packages.

## The packages

| You import | Package on npm | What it is |
|---|---|---|
| `@turbotwin/sdk` | `@turbotwin/sdk` | The TypeScript SDK ([Getting Started](getting-started.md)) |
| `@turbotwin/agent-sdk` | `@turbotwin/agent-sdk` | The Agent SDK ([Agent SDK](agent-sdk.md)) |
| `spacetimedb` | `@turbotwin/spacetimedb` | TurboTwin’s Spacetime client adds WebSocket SQL, temporal queries and replay. Use the alias below so generated imports resolve to this build. |
| `@turbotwin/viewer-react` | `@turbotwin/viewer-react` | React components for the 3D viewer and the map. They speak the [viewer protocol](viewer-protocol.md). |
| (a command, no import) | `@turbotwin/mcp-server` | The MCP server ([MCP Server Setup](../mcp-server/setup.md)) |

Pin `@turbotwin/sdk`, `@turbotwin/agent-sdk` and `@turbotwin/viewer-react` to the same exact version. The Agent SDK depends on that version and the React components require it as a peer dependency.

**Hosting the 3D viewer.** The React components load the viewer from your instance at `bevyUrl`, which defaults to `/bevy/index.html` on the current origin. The instance restricts framing to its own origin, so serve your page from that instance. You can use the map components (`@turbotwin/viewer-react/map`) in any app.

## Module bindings and types

For a connection class, import `CoreDbConnection`, `TelemetryDbConnection`, `MemoryDbConnection`, `MultiplayerDbConnection`, `OrgDbConnection` or `SimulatorDbConnection` from `@turbotwin/sdk`. The last two require 0.15.0 or later.

For a module's full API, import `@turbotwin/sdk/generated/<module>`. Each module exports `DbConnection`, `tables`, `reducers`, `procedures`, row and enum types, and argument types.

```typescript
import { OrgDbConnection } from '@turbotwin/sdk';
import { CommandType, tables } from '@turbotwin/sdk/generated/multiplayer';
```

The modules are `asset`, `bugReport`, `connector`, `core`, `launcher`, `memory`, `multiplayer`, `org`, `simulator` and `telemetry`.

Use only the public entry points at the package root, `/generated/<module>`, `/service`, `/viewer-protocol`, `/icons`, `/bug-report` and `/bug-report-args`.

## Add the packages

```bash
npm install --save-exact @turbotwin/sdk
```

To start an agent project, check which versions both packages offer. The last command installs the latest SDK and the Agent SDK at that exact version. Run it once you've confirmed the versions match.

```bash
npm view @turbotwin/sdk version
npm view @turbotwin/agent-sdk version
npm view @turbotwin/viewer-react version
```

```bash
VERSION=$(npm view @turbotwin/sdk version) &&
  npm install --save-exact "@turbotwin/sdk@$VERSION" "@turbotwin/agent-sdk@$VERSION"
```

### The `spacetimedb` line

If your code or generated bindings import `spacetimedb`, give them the same client as the SDK. Mixing two copies can cause type errors. Run this from the directory where you installed the SDK to look up its exact dependency.

```bash
VERSION=$(node -p "require('./node_modules/@turbotwin/sdk/package.json').version") &&
  npm view "@turbotwin/sdk@$VERSION" dependencies.spacetimedb
```

Use the full value it prints for `spacetimedb` in `package.json`. Here's the expected format.

```json
{
  "dependencies": {
    "@turbotwin/sdk": "<version>",
    "spacetimedb": "npm:@turbotwin/spacetimedb@<client version>"
  }
}
```

In a version such as `2.17.0-tt.1`, the number after `tt.` identifies the client build. The server has its own build number.

## Versions and updates

1. Pin the SDK, Agent SDK and viewer components to one exact release in every workspace that uses them. Avoid ranges such as `^`.
2. Check the `spacetimedb` dependency for the new version and update the alias if you use it.
3. Reinstall dependencies. For code from the SDK repository, use the matching `v<version>` tag.

## Parts of the SDK that are not packages

| Part | How you get it |
|---|---|
| Python SDK (`turbotwin`) | `pip install turbotwin`, from PyPI: [Python SDK](../python/getting-started.md) |
| Rust crates for server modules (`shared-org-auth` and others) | A path dependency into a clone: [Server Modules](../guides/server-modules.md) |
| Unreal plugin | A git submodule: [Integration Guide](../unreal-plugin/integration-guide.md) |
| Claude Code plugin, with the MCP server | The plugin marketplace: [Plugin Installation](../claude-plugin/installation.md) |

## Troubleshooting

| What you see | Cause and fix |
|---|---|
| Two copies of `@turbotwin/sdk` or `spacetimedb` in `node_modules`, or type errors between them | Run `npm ls @turbotwin/sdk spacetimedb`. Align the SDK versions and check the client alias against the SDK dependency. |
| Generated bindings resolve to the upstream `spacetimedb` package | Set the `spacetimedb` dependency to the complete `npm:@turbotwin/…` alias shown above and reinstall. |
<!-- /registry -->
