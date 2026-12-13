# @turbotwin/mcp-server

Connect Codex, Claude Code or another MCP client to TurboTwin. Ask your agent to trace a sensor reading, inspect a twin’s history or update a model. The agent has the permissions of your login or service token.

## Project access

You can read the [MCP guide](https://www.turbotwin.cloud/docs/mcp-server/setup/), start the server and ask your agent to call `read_guide` without signing in. To connect to a development project, you need an invitation. [Request a demo](https://www.turbotwin.cloud/) to contact the team.

## Add it to your MCP client

Use Node.js 22 or later. These examples run version 0.14.0 from npm. Choose a login profile name and use it in place of `work` throughout.

### Codex CLI

```bash
codex mcp add turbotwin --env TT_PROFILE=work -- npx -y -p @turbotwin/mcp-server@0.14.0 turbotwin-mcp
```

This pins the server to your profile. [Sign in](#sign-in) and restart Codex. Check the organization and project before approving changes.

If your SDK checkout includes the optional Codex skills, run the installer from your project folder. Replace `<SDK>` with the full path to the checkout.

```bash
node "<SDK>/typescript/mcp-server/codex/install.mjs"
```

Restart Codex in that folder. Try `$turbotwin Find the latest reading for pump-1. Read only.` or `$turbotwin-app Build a dashboard with sample pump data.` The installer adds skills to `.agents/skills` in this folder only. You can also use the server without installing skills.

### Claude Code

The [Claude Code plugin](https://www.turbotwin.cloud/docs/claude-plugin/installation/) bundles the server. If you use the plugin, sign in with `/tt-login` and skip the commands below. To add just the server, run this command.

```bash
claude mcp add turbotwin -- npx -y -p @turbotwin/mcp-server@0.14.0 turbotwin-mcp
```

### Other MCP clients

Add this stdio configuration.

```json
{
  "mcpServers": {
    "turbotwin": {
      "command": "npx",
      "args": ["-y", "-p", "@turbotwin/mcp-server@0.14.0", "turbotwin-mcp"],
      "env": { "TT_PROFILE": "work" }
    }
  }
}
```

With a global install (`npm install -g @turbotwin/mcp-server@0.14.0`), use `turbotwin-mcp` or `mcp-server` directly.

## Sign in

Replace `<instance URL>` with the URL in your invitation. Confirm the code in your browser. TurboTwin saves the profile in `~/.turbotwin/` and refreshes the session automatically.

```bash
npx -y -p @turbotwin/mcp-server@0.14.0 tt-login work --url "<instance URL>"
```

Ask your agent to call `get_connection_status`. Once you recognize the instance, profile and organization, use `switch_project` to select your project and `get_project_config` to verify it. If the organization is wrong, check `list_my_orgs` first. Calling `switch_org` changes the organization saved in your profile.

```bash
npx -y -p @turbotwin/mcp-server@0.14.0 tt-login --status   # list profiles
npx -y -p @turbotwin/mcp-server@0.14.0 tt-logout work      # remove a login profile
```

Scripts can use `tt-token --profile work` to obtain a token. Keep tokens out of prompts and logs. For CI and containers, set `STDB_TOKEN`, `STDB_URI`, `STDB_ORG` and `STDB_PROJECT` from **Organization > Services**. A service token takes precedence over login profiles. The server reads no `.env` file.

## License

Apache-2.0. See `THIRD-PARTY-NOTICES.txt` and `LICENSE-spacetimedb-sdk.txt` for third-party licenses.
