# Install the SDK Packages

<!-- registry: packages -->
The TypeScript packages of the TurboTwin SDK are on the public npm registry, in the `@turbotwin` scope. You install them with npm or pnpm. The install needs no token. Your app needs a TurboTwin account to connect: see [Getting Access](../getting-access.md).

## The packages

| You import | Package on npm | What it is |
|---|---|---|
| `@turbotwin/sdk` | `@turbotwin/sdk` | The TypeScript SDK ([Getting Started](getting-started.md)) |
| `@turbotwin/agent-sdk` | `@turbotwin/agent-sdk` | The Agent SDK ([Agent SDK](agent-sdk.md)) |
| `spacetimedb` | `@turbotwin/spacetimedb` | The TurboTwin build of the SpacetimeDB TypeScript SDK. It is **not** the package `spacetimedb` on npm: it adds SQL and temporal SQL over the socket, and replay. |
| (a command, no import) | `@turbotwin/mcp-server` | The MCP server ([MCP Server Setup](../mcp-server/setup.md)) |

`@turbotwin/sdk` and `@turbotwin/agent-sdk` have the same version number, and the Agent SDK depends on the SDK at exactly that version. Always use one version for both.

## Add the packages

```bash
npm install --save-exact @turbotwin/sdk
```

For an agent, add the Agent SDK at the same version as the SDK. `npm view @turbotwin/sdk version` prints the newest version.

```bash
npm install --save-exact @turbotwin/sdk@<version> @turbotwin/agent-sdk@<version>
```

### The `spacetimedb` line

Add it when your own code, or bindings you generated with `spacetime generate --lang typescript`, import `spacetimedb`. It gives them the same client that the SDK uses. Two different copies of that client in one app do not work together.

The SDK names the version of its client:

```bash
npm view @turbotwin/sdk@<version> dependencies.spacetimedb
```

Put the value it prints in `package.json`, under the name `spacetimedb`:

```json
{
  "dependencies": {
    "@turbotwin/sdk": "<version>",
    "spacetimedb": "npm:@turbotwin/spacetimedb@<client version>"
  }
}
```

The client version has the form `<upstream version>-tt.N`, for example `2.17.0-tt.1`. N counts the builds of this package only. It is not the N in the version of the TurboTwin server.

## Versions and updates

- Pin the exact version. Do not use a range such as `^`.
- To update, change the version of every TurboTwin package in every `package.json` to the new one, run the `npm view` command again for the `spacetimedb` line, then install again.
- The parts of the SDK that are not packages (below) come from the SDK repository. Take them at the release tag of your package version, `v<version>`, so that all parts come from one state of the SDK.

## Parts of the SDK that are not packages

| Part | How you get it |
|---|---|
| Python SDK (`turbotwin`) | `pip install turbotwin`, from PyPI: [Python SDK](../python/getting-started.md) |
| React components that embed the 3D viewer (`@turbotwin/viewer-react`) | Not on npm. The source is in `typescript/viewer-react/` of the [SDK repository](https://github.com/Arvikasoft/TurboTwin-SDK). They speak the [viewer protocol](viewer-protocol.md). |
| Rust crates for server modules (`shared-org-auth` and others) | A path dependency into a clone: [Server Modules](../guides/server-modules.md) |
| Unreal plugin | A git submodule: [Integration Guide](../unreal-plugin/integration-guide.md) |
| Claude Code plugin, with the MCP server | The plugin marketplace: [Plugin Installation](../claude-plugin/installation.md) |

## Troubleshooting

| What you see | Cause and fix |
|---|---|
| Two copies of `@turbotwin/sdk` or `spacetimedb` in `node_modules`, or type errors between them | The TurboTwin packages in your `package.json` files do not all have the same version, or the `spacetimedb` line names another client version than the SDK. Run the `npm view` command again. |
| Your generated bindings import the package `spacetimedb` from npm, not the TurboTwin build | Your `package.json` has no `spacetimedb` line, or it names `spacetimedb` without `npm:@turbotwin/`. Add the line above. |
<!-- /registry -->
