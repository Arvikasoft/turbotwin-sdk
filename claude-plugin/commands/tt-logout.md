---
description: Log out of TurboTwin (remove a saved login profile)
argument-hint: [profile]
allowed-tools: [Bash]
disable-model-invocation: true
---

# TurboTwin Logout

Remove one login profile (default: this session's).

## Steps

1. Run the logout command:

```bash
f="${CLAUDE_PLUGIN_ROOT}/server/logout.js"; if [ -f "$f" ]; then node "$f" $ARGUMENTS; else cd "$(git rev-parse --show-toplevel)/mcp-server" && npx tsx src/logout.ts $ARGUMENTS; fi
```

2. Tell the user what it printed. Without a name it logs out of this session's
   profile. Logging out of the active profile leaves no active profile: new
   sessions and scripts outside Claude stay logged out until
   `/tt-login <profile>`. Running MCP sessions bound to that profile, and the
   scripts they run, lose access when their current token expires.
