---
description: Show your sign-in and your org and project roles
allowed-tools: [Bash, mcp__turbotwin__get_connection_status, mcp__plugin_turbotwin_turbotwin__get_connection_status, mcp__turbotwin__get_project_config, mcp__plugin_turbotwin_turbotwin__get_project_config, mcp__turbotwin__query_table, mcp__plugin_turbotwin_turbotwin__query_table, mcp__turbotwin__list_projects, mcp__plugin_turbotwin_turbotwin__list_projects]
---

## Your Task

Show the current user's sign-in claims, their org role and their project roles.

Read the org's tables only with the MCP tools named below. They connect as the user, so the per-user views answer with the user's own rows. Never query the platform or org databases with `curl`: the server refuses SQL to a login that does not own the database, and the tables that hold projects and project roles are private.

## Step 1: Your login's claims

This command runs as **this session's login profile** (the one its TurboTwin MCP server is bound to). Never Read the credentials files. Decode the token's claims locally; the token is neither printed nor sent anywhere:

```bash
{ f="${CLAUDE_PLUGIN_ROOT}/server/token.js"; if [ -f "$f" ]; then node "$f" --json; else cd "$(git rev-parse --show-toplevel)/mcp-server" && npx tsx src/token.ts --json; fi; } | node -e 'let c;try{c=JSON.parse(require("fs").readFileSync(0,"utf8"))}catch{process.exit(1)}const p=JSON.parse(Buffer.from(String(c.access_token).split(".")[1]||"","base64url").toString()||"{}");console.log(JSON.stringify({profile:c.profile,server:c.server_url,platformDb:c.platform_db,email:p.email??null,workosUserId:p.sub??null,workosOrgId:p.org_id??null,workosRole:p.role??null},null,2))' || echo "No usable TurboTwin login - see the reason above"
```

If it prints that last line, tell the user to run `/tt-login` first and stop. Tell the user which profile the report is for; to report on another platform account they run `/tt-login <profile>` (or `switch_login_profile`) first. If `email` is null, the login carries no email claim: say so, and skip Steps 3 and 4.

## Step 2: Your session and org

Call `get_connection_status` and `get_project_config`.

- `profile` in `get_connection_status` must be the profile of Step 1. If it differs, the MCP server reads as another login: say so and stop.
- The org is `orgName` of `get_project_config`; its database is `modules.org.database` of `get_connection_status`.
- When `modules.org.isConnected` is false, the org module did not admit this login: show its `connectionError`, report "No org access" and skip Steps 3 and 4.

## Step 3: Your org role

Call `query_table` with `{ tableName: "admin_user", filterField: "username", filterValue: "<email>", fields: ["identity", "username", "role", "createdAt"] }`. The filter also matches part of a name, so keep only the row whose `username` equals the email, ignoring case. Its `role.tag` is the org role: `OrgAdmin`, `OrgViewer` or `Member`. Keep its `identity` exactly as returned, for Steps 4 and 5.

No such row: the org module has no member row for this email. Report "No org role" and skip Step 4.

## Step 4: Your project roles

Make these calls in parallel:

- `query_table` with `{ tableName: "my_project_users", filterField: "userIdentity", filterValue: "<identity from Step 3, unchanged>", fields: ["projectId", "role"], limit: 500 }`: your project roles. `role.tag` is `ProjectAdmin`, `ProjectWriter` or `ProjectReader`.
- `query_table` with `{ tableName: "my_projects", fields: ["id", "projectName", "displayName", "status", "isPublic"], limit: 500 }`: the projects you are a member of, and the public ones. A role's project is the row whose `id` is its `projectId`.
- For an OrgAdmin or OrgViewer only: `list_projects`, for the number of projects in the org.

The access each project gives you on its databases. The first row that matches applies: a project's databases check your project role before your org role, so an OrgAdmin who is ProjectReader on a project is Reader there.

| You have | Database access |
|----------|-----------------|
| ProjectAdmin or ProjectWriter | Writer |
| ProjectReader | Reader |
| No project role, and the OrgAdmin org role | Writer |
| No project role, on a public project | Reader |

## Step 5: Display your access

```
## Your access: user@example.com (profile default)

### Sign-in (WorkOS)
| Claim | Value |
|-------|-------|
| Email | user@example.com |
| WorkOS user ID | user_01ABC... |
| WorkOS org ID | org_01XYZ... |
| WorkOS role | admin |

### Org: acme (acme-org)
| Field | Value |
|-------|-------|
| Org role | **OrgAdmin** |
| Identity | c200a7f3...e41b |
| Member since | Feb 16, 2026 |

### Project access
| Project | Project role | Database access |
|---------|--------------|-----------------|
| Snowdon Demo (snowdondemo) | **ProjectAdmin** | Writer |
| Dev Module 1 (devmodule1) | **ProjectWriter** | Writer |

As an OrgAdmin you have Writer access to all 11 projects of the org.
```

- Identity: the `identity` of Step 3 in full, as 64 hex digits. `query_table` prints it as a decimal number; convert it with `node -e 'const v=process.argv[1];console.log(/^\d+$/.test(v)?BigInt(v).toString(16).padStart(64,"0"):v.replace(/^0x/,""))' "<identity>"`.
- List each project role with its database access from the table in Step 4. An OrgViewer or Member then gets a row for each public project they hold no role on: `none (public project)`, Reader.
- OrgAdmin: end the section with "As an OrgAdmin you have Writer access to all N projects of the org." When they are ProjectReader on some projects, end it instead with "As an OrgAdmin you have Writer access to all N projects of the org except <those projects>, where your ProjectReader role makes you Reader." An OrgAdmin with no project role gets only that line.
- OrgViewer: end the section with "As an OrgViewer you see all N projects of the org in its lists, read-only."
- A Member with no project role and no public project: "No project access".

## Step 6: Summary

```
---
**Summary**: OrgAdmin in acme; 2 project roles (ProjectAdmin on snowdondemo, ProjectWriter on devmodule1); Writer on every project of the org
```

The access at its end follows the closing line of Step 5: an OrgAdmin who is ProjectReader on some projects gets "Writer on every project of the org except <those projects>".
