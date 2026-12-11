# @turbotwin/mcp-server

The TurboTwin MCP server. It lets AI assistants (Claude Code and other MCP clients) read and change the twins, telemetry and models of your TurboTwin platform account. Its tools search and call reducers, query tables, run time-travel queries and report connection health.

## Access is invite-only

TurboTwin is in a private beta. You need a TurboTwin login before this server can do anything: request access with **Request Access** on [www.turbotwin.cloud](https://www.turbotwin.cloud). The TurboTwin team creates your organization and invites its first admin. You cannot sign up from this package.

## Add it to your MCP client

> **Available after the first npm release.** `@turbotwin/mcp-server` is not on npm yet, so every `npx` and `npm install -g` command on this page fails with an npm 404 until then. Today, install the [Claude Code plugin](https://app.dev.turbotwin.cloud/docs/claude-plugin/installation/): it bundles this server prebuilt, and its `/tt-login`, `/tt-status` and `/tt-logout` commands replace the ones below.

Node.js 22 or later. The package has no dependencies to install.

Claude Code:

```
claude mcp add turbotwin -- npx -y @turbotwin/mcp-server
```

Other MCP clients (stdio):

```json
{
  "mcpServers": {
    "turbotwin": {
      "command": "npx",
      "args": ["-y", "@turbotwin/mcp-server"]
    }
  }
}
```

With a global install (`npm install -g @turbotwin/mcp-server`), start the server as `turbotwin-mcp`. The package also has an `mcp-server` command: it is the same server, and it is the name `npx` runs.

## Sign in

Sign in once per platform account, with the instance URL your invitation names:

```
npx -y -p @turbotwin/mcp-server tt-login --url <your instance URL>
```

It prints a sign-in URL and a code and opens your browser. Confirm the code there. The login is saved as a **login profile** in `~/.turbotwin/` and the server refreshes it on its own. More commands:

```
npx -y -p @turbotwin/mcp-server tt-login --status     # list login profiles
npx -y -p @turbotwin/mcp-server tt-logout [profile]   # remove a login profile
npx -y -p @turbotwin/mcp-server tt-token [--profile <name>] [--json]   # a script's token: this Claude session's profile
```

The server starts without a login. Until you sign in, each tool answers with the login command to run. Then pick your org and project with the `list_my_orgs`, `switch_org` and `switch_project` tools.

For headless use (CI, containers), set `STDB_TOKEN`, `STDB_URI`, `STDB_ORG` and `STDB_PROJECT` from the service token that **Admin > Services** shows. The server reads no `.env` file.

## License

Apache-2.0. The package bundles third-party code under its own licenses: see `THIRD-PARTY-NOTICES.txt` and `LICENSE-spacetimedb-sdk.txt`.
