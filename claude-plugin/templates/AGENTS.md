<!-- TurboTwin app template: copy to the root of your app repo as AGENTS.md and fill in the <...> values.
     For Claude Code, also add a CLAUDE.md that holds the one line: @AGENTS.md -->

# <App name>

This app reads and changes live digital twins on TurboTwin.

## Platform account

| Value | |
|---|---|
| Instance URL | `<your instance URL>` |
| Org | `<org>` |
| Project | `<project>` |
| Databases | `<org>-<project>-core`; `<org>-<project>-telemetry` once an org admin deploys it; org-wide `<org>-mp`, `<org>-assets` (and `<org>-agents` for agent memory) |

Access is invite-only. An org admin invites users and registers service tokens (**Admin > Services**). Never tell a contributor to sign up or to create an org or a TurboTwin token on their own. A person without access requests it from the TurboTwin platform team.

## Stack

- SDKs: TypeScript `@turbotwin/sdk`, Python `turbotwin`, agent SDK `@turbotwin/agent-sdk`. There is no Rust client SDK.
<!-- registry: agents-stack -->
- The TypeScript packages come from the public npm registry: `@turbotwin/sdk` and `@turbotwin/agent-sdk`, at one exact version. The Spacetime client is the `spacetimedb` dependency, imported as `spacetimedb`. Its value is exactly what `npm view @turbotwin/sdk@<version> dependencies.spacetimedb` prints (`npm:@turbotwin/spacetimedb@...`). Install steps: https://app.dev.turbotwin.cloud/docs/typescript/packages/
- The Python SDK is `turbotwin` on PyPI.
<!-- /registry -->
- Docs: https://app.dev.turbotwin.cloud/docs/

## Rules

- Tokens come from the environment (`STDB_URI`, `STDB_TOKEN`, `STDB_ORG`, `STDB_PROJECT`, or `TT_TOKEN` for Python). Never commit a token.
- Before you write a call, look up the real reducer and table: with the TurboTwin MCP server, `search_reducers` → `get_reducer_info`, and `list_tables` → `get_table_info`. Never guess a name.
- Reducer calls take one object in TypeScript (`addTwin({ twinData: { twinId, dtmi } })`) and keyword arguments in Python.
- Table names in SQL are snake_case (`digital_twin`). BigInt fields come back as strings.
- History (`AS OF`, `BETWEEN`) over HTTP needs a scoped token (an External reader token), not a person's sign-in token.
