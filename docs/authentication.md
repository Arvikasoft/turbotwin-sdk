# Authentication

TurboTwin uses [WorkOS AuthKit](https://workos.com/docs/user-management/authkit) for authentication. All SpacetimeDB connections require a JWT token. How you obtain that token depends on your use case.

## Browser Login (Interactive Apps)

For browser-based apps and interactive tools, use the WorkOS PKCE flow:

1. The app redirects to the WorkOS sign-in page
2. The user authenticates (email, SSO, or social login)
3. WorkOS redirects back with an authorization code
4. The code is exchanged for access and refresh tokens

The **web client** handles this automatically via `@workos-inc/authkit-react`.

The **MCP server** and **Claude Code plugin** use the `/tt-login` command. By default it signs you in with a WorkOS device code: it prints a sign-in URL and a code, opens your browser on a confirmation page, and continues once you confirm the code (it expires after 5 minutes). `--browser` uses a localhost callback on port 9876 instead. The first login to your platform account names your instance URL:

```
/tt-login --url <your instance URL>
```

The login is saved as a **login profile** (see [Login Profiles](#login-profiles)). Files, all `chmod 600` in a `chmod 700` directory:

| File | Contents |
|------|----------|
| `~/.turbotwin/profiles.json` | Every login profile, including its **refresh token**. Secret: never copy or share it. |
| `~/.turbotwin/credentials.json` | A read-only copy of the **active** profile for scripts run outside Claude Code: `access_token`, `expires_at`, `profile`, `server_url`, `platform_db`. No refresh token. |
| `~/.turbotwin/sessions/` | Which profile the MCP servers of each Claude Code session use, so the session's scripts, and its MCP server after a restart or `--resume`, find the session's profile. No token. |

A script that a Claude Code session runs gets that session's token from `tt-token`. With the Claude Code plugin it is `TT_TOKEN=$(node "${CLAUDE_PLUGIN_ROOT}/server/token.js")`. The npm form, `TT_TOKEN=$(npx -y -p @turbotwin/mcp-server tt-token)`, works after the package's first npm release. `--json` adds `server_url` and `platform_db`, and `--profile <name>` picks another profile. It never reads another session's profile, and it refreshes the token when needed.

WorkOS refresh tokens rotate and are single-use. Only the TurboTwin tools refresh them, one process at a time under a lock, so any number of MCP servers and scripts can share the same logins.

## Service Tokens (Headless Apps and Agents)

For headless applications, CI pipelines, and AI agents that cannot open a browser, use a **service token**. Service tokens are provisioned by your organization admin through the web UI.

### Creating a Service Token

Register a service in **Organization → Services** with **Register Service**. The steps, each field and service type, and how to deploy it as a container: [Create, register and deploy a service](guides/services.md). After you click **Register**, a **Connection Details** dialog shows ready-to-use environment variables.

### Connection Details

The dialog provides all the values your service needs. For Docker deployments, the recommended approach is the unified `SERVICE_CONFIG_JSON` environment variable (version 2 format):

```json
{
  "version": 2,
  "org": "my-org",
  "service": { "name": "My Service", "token": "eyJhbGciOi...", "id": 42 },
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["my-project"],
    "modules": {
      "connector": "myorg-myproject-connector",
      "telemetry": "myorg-myproject-telemetry",
      "org": "myorg-org"
    }
  },
  "agent": { "displayName": "My Service", "agentType": "connector" }
}
```

`SERVICE_CONFIG_JSON` is the unified config format for all service containers (agents, connectors, MCP servers). It replaced the older `AGENT_CONFIG_JSON` and `CONNECTOR_CONFIG_JSON` variables.

Alternatively, the dialog also provides individual environment variables as a `.env` block:

```bash
STDB_URI=wss://your-instance.turbotwin.cloud
STDB_TOKEN=eyJhbGciOi...
STDB_ORG=myorg
STDB_PROJECT=myproject
```

- **`STDB_URI`** — WebSocket URI, derived from your deployment (not hardcoded)
- **`STDB_TOKEN`** — the service identity token
- **`STDB_ORG` / `STDB_PROJECT`** — org and project identifiers. The
  database names derive from them: `{org}-{project}-core`,
  `{org}-{project}-telemetry`, `{org}-org`, `{org}-mp`, etc. (see the
  [database naming convention](getting-access.md#database-naming-convention)).

The MCP server (and with it the Claude Code plugin) reads this block as is.
For a service that belongs to no project, `STDB_PROJECT` is empty, and the MCP
server connects to your organization's modules only.
The TypeScript SDK and the agent SDK take database names instead: build them
from `STDB_ORG` and `STDB_PROJECT`, or set `STDB_CORE_MODULE` and
`STDB_TELEMETRY_MODULE`, which the agent SDK and the MCP server read from the
environment.

Each value has a **copy button**, and there is a **Copy All** button for the entire block.

### Re-revealing a Token

Tokens can be viewed again at any time — they are not one-time-only. Open the service in **Organization → Services** and click **Show Token**. Simulator and Asset Service tokens have no **Show Token**: the platform hands them to the module that uses them.

### Using the Token

Set the `STDB_TOKEN` environment variable:

```bash
export STDB_TOKEN="your-service-token-here"
```

When `STDB_TOKEN` is set, all SDK components use it directly and skip the credential file entirely.

#### TypeScript SDK Example

```typescript
import { ConnectionManager, type SdkConfig } from '@turbotwin/sdk';

const config: SdkConfig = {
  stdbUri: process.env.STDB_URI ?? 'wss://your-instance.turbotwin.cloud',
  stdbToken: process.env.STDB_TOKEN ?? '',
  stdbCoreModule: process.env.STDB_CORE_MODULE ?? 'myorg-myproject-core',
  stdbTelemetryModule: process.env.STDB_TELEMETRY_MODULE ?? 'myorg-myproject-telemetry',
  stdbOrgModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
};

const connections = new ConnectionManager(config);
// ConnectionManager connects to each module using DbConnection.builder().withToken().withTokenProvider()
// and subscribes to tables automatically.
```

For HTTP API calls (e.g., temporal queries), use the same token as a Bearer token:

```bash
curl -X POST https://your-instance.turbotwin.cloud/v1/database/myorg-myproject-telemetry/sql \
  -H "Authorization: Bearer $STDB_TOKEN" \
  -H "Content-Type: text/plain" \
  -d "SELECT * FROM primitive_telemetry_double AS OF '2025-12-01T10:00:00Z'"
```

### Service Secrets

Services (agents, connectors, MCP servers) often need additional secrets such as API keys. These are stored as persistent secrets on the `RegisteredService` record via the `update_service_secrets` reducer, accessible in the web app: **Organization → Services**, open the service, its **Secrets** tab.

Service secrets (e.g., `OPENAI_API_KEY`) are injected into the service container at runtime. Store secrets here rather than as CI or GitHub secrets -- the deployment lifecycle is managed through the org module, not through CI workflows.

### Rotating and Revoking

- **Renew (same identity)** — issues a fresh token for the same service identity. The copy you handed out keeps working until its own expiry, so you can replace it at your own pace. This is the routine way to renew a token you copied out. See [Renewing a token you copied out](#renewing-a-token-you-copied-out).
- **Rotate Token** — issues a new token, with a new service identity, and retires the old one: once the new token is issued, the old identity loses the access your organization granted it, and the old token stops working about a minute later. Use it when a token may have leaked. Containers the platform runs for the service are redeployed with the new token; any copy you made yourself must be replaced at once. Use the service detail dialog, which asks you to confirm first. If the platform cannot issue the new token, the old one keeps working: rotate again, or deregister the service to cut it off. If the platform cannot hand a **Simulator** its new token straight away, the old token still loses its access: the simulator stops sending telemetry until the platform delivers the new token, which it retries within seconds and then daily. See [Token Lifetimes and Renewal](#token-lifetimes-and-renewal).
- **Deregister** — permanently revokes the service and its token. See [Revocation](#revocation).

> **Note:** All service containers (agents, connectors, MCP servers) use the `SERVICE_CONFIG_JSON` environment variable for connection configuration. This replaced the older `AGENT_CONFIG_JSON` and `CONNECTOR_CONFIG_JSON` variables.

## Module Access Control

Every SpacetimeDB module in TurboTwin enforces connection-level access control. Unauthorized identities are rejected before they can subscribe to any data.

### Per-Project Modules (Core, Telemetry, Simulator, Connector)

Access is managed via the org module's role propagation system:
- **Reader** — can subscribe to tables
- **Writer** — can subscribe and call reducers

Users are added to modules by the org admin. Connections without a registered role are rejected.

### Per-Org Modules (Multiplayer, Asset, Agent Memory)

Access is verified at connection time:
- A sign-in token (WorkOS JWT) whose `org_id` matches your organization → allowed
- A sign-in token with another `org_id`, or with none → rejected
- A service token your organization issued (**Organization → Services**) → allowed.
  The roles your organization granted the service and the token's scope decide
  what it can do there.
- A token scoped to one other database (an External reader token, for example)
  → rejected
- Any other server-minted token → rejected, whatever claims it carries

### Launcher Module (Global, Multi-Tenant)

The launcher is shared across all organizations. Access is scoped by org_id:
- **PlatformAdmin** — manages platform-wide apps
- **Admin** — manages apps for their org
- **Uploader** — CI tokens, can upload versions for their org
- **User** — can download and launch apps for their org

Launcher roles themselves are assigned by a PlatformAdmin (an Admin can grant Uploader and User within its own organization). Platform apps have two more ways in. Members of the platform admin organization
(any launcher role but NoRole) can create platform apps, maintain them and set
their maintainer organizations. An Admin of a maintainer organization can
manage the app and an Uploader of one can upload versions, each for the
organization they are signed into.

Anyone who connects with a valid token is registered with the User role on first connect, scoped to the organization in their sign-in token. A service token gets its launcher role (for example Uploader) when your organization registers it; a service token the launcher does not know is only a User with no organization and no upload rights.

### Platform Module

Requires either:
- Valid OIDC JWT with platform org membership
- Pre-registered service identity
- Platform service identity (bootstrap)

## Token Lifetimes and Renewal

### Checked when a connection opens

A token is checked when a connection opens and when a request is sent. A connection that is already open keeps working after its token expires; the next reconnect needs a current token. An expired token therefore often shows up later, when an unrelated network drop or restart makes the client reconnect.

### Your sign-in (people)

- Access tokens are short-lived: minutes, set per WorkOS application, so the web client, the launcher and the Unreal plugin can differ.
- The web client, the MCP server and Claude Code plugin, the launcher and the Unreal plugin renew them in the background with your WorkOS refresh token. Your identity stays the same.
- The sign-in itself ends when your WorkOS session reaches its maximum length or inactivity timeout, or is revoked. Then you sign in again.

### Service tokens

Every service token lives **90 days**, except Server Module publish tokens, which do not expire. Who renews it depends on where the token is used:

| Where the token is used | Who renews it |
|---|---|
| A container the platform runs for the service (deployed from **Organization → Services**) | The platform, 7 to 10 days before expiry. It redeploys running containers with the new token. A stopped deployment is not redeployed: start it again with **Redeploy**, not **Start** or **Restart**, which keep the token it was deployed with. |
| A **Simulator** service, and the platform's asset-processing service | The platform, automatically: it hands the new token to the module that uses it. |
| A copy you took with **Show Token**: your CI pipeline, a self-hosted agent or connector, an MCP server started with `STDB_TOKEN`, a launcher CI upload token | **You.** Renew it before it expires and replace your copy. |
| An **External reader** token | **You**, the same way. |
| A Server Module publish token | Nobody: it does not expire, and it cannot be rotated or renewed. |

The service card in **Organization → Services** shows the days until expiry. Tokens you copy out are not renewed for you, even when the same service also runs in a platform container, so give each outside use its own service.

### Renewing a token you copied out

1. In **Organization → Services**, open the service and click **Renew (same identity)**. The new token keeps the service's identity and access, and the copy you have keeps working until its own expiry.
2. Click **Show Token** and copy the new token (or the `.env` block).
3. Replace your copy (CI secret, environment variable, secret scope) and restart the process that uses it.

The same steps work after a token has already expired. **Show Token** on its own renews nothing: it shows the stored token with the expiry it already has.

Renew an **External reader** token the same way.

If **Renew** answers that the token could not be renewed for the same identity, use **Rotate Token** instead: it issues a token for a new identity, and the old copy stops working about a minute later, so update its holder straight away. Use **Rotate Token** too when a token may have leaked.

### A renewal can change the service's identity

Each token belongs to a SpacetimeDB identity. Whether a new token keeps it:

- **Renew (same identity)** keeps the identity.
- **Rotate Token** always issues a token for a **new identity**.
- The platform's renewal of a token used by a container it runs keeps the **same identity**. Only if the platform cannot renew it that way before the token expires does it issue a token for a new identity, so the container keeps running.
- The platform's renewal of a **Simulator** token, or of its asset-processing service's token, issues a token for a new identity.

The platform grants a new identity the service's access rights, and the service keeps its name. What stays with the old identity:

- rows your own code keyed on the service's identity (key them on the service name instead);
- after a renewal that changed the identity, the old identity's presence, which shows as offline (**Rotate Token** removes an agent's old presence).

An agent keeps its memory notes under a new identity: they belong to your organization's agents together, not to one identity.

### CI Upload Tokens

- Generated from Launcher page → CI Upload; passed via `--token` to the launcher CLI
- A service token you copy out: 90 days, and you renew it (see above)

### Revocation

**Deregister**, revoking a token, and **Rotate Token** once the new token is issued take away the access your organization granted the old identity: its project module roles, its multiplayer and agent-memory access (including an agent's presence), its launcher upload role and its project chat memberships. The removal runs in the background within moments and is retried if a module is briefly unavailable.

The token itself is also banned on the server, usually within a minute: it stops working everywhere, its open connections are closed, and tokens it created stop working with it. Until then it remains a valid sign-in without the access it had:

- Project modules reject its new connections, and so does the multiplayer module. The launcher still admits it, but only as an ordinary user with no organization and no upload role.
- It can still connect to your organization's agent-memory and asset modules with the access any connected service has there.
- An **External reader** token carries its read access in the token: it keeps it until the ban.

Signed file links obtained with the token before the ban keep working until they expire, at most 6 hours.

A token whose identity owns a database is banned only once it owns none, so that its owner is never locked out of a database:

- A **Server Module** publish token does not expire and owns the database it published. If one leaks, revoke the Server Module: as an org admin, call the org module's `revoke_server_module` reducer with the Server Module's id over HTTP (see [Revoke a Server Module](guides/server-modules.md#revoke-a-server-module); the MCP server's `call_reducer` tool refuses it). **Deregister** alone leaves it registered, and with membership updates on it keeps receiving them. Register a new Server Module (a new token and a new database) and move your clients to it. Then delete the old database or transfer it to a new owner: the leaked token is banned within a day of owning no database, and until then it can still republish it.

If a token leaks, rotate it (or deregister the service) straight away. The service's **Audit** tab shows when the token was banned. If it says an operator must revoke the token, TurboTwin does that for you; nothing is needed on your side. Contact TurboTwin support if you need to confirm that a leaked token is cut off.

### Custom JWT Claims

Service tokens carry custom claims embedded in the JWT:

| Claim | Description | Example |
|-------|-------------|---------|
| `org_id` | Your organization's WorkOS id | `"org_01…"` |
| `scope` | One label per target module the service was registered with (comma-separated) | `"project:core,project:telemetry"` |
| `service_name` | Human-readable token name | `"ci-upload-factory"` |
| `token_type` | Token category | `"service"` |
| `created_by` | Identity of the token creator (auto-set) | `"0x1234..."` |

**Scope values:** `launcher:upload` for the **Launcher** target module, `asset:upload` for **Asset**, and `project:<module>` for every other one (`project:core`, `project:telemetry`, `project:multiplayer`, …).

Scopes are labels, not permissions. The one that has an effect is `asset:upload`, which lets the service upload to your organization's asset store; it counts only on a token your organization issued. Everything else a service token can do comes from the roles your organization grants the service, and no module refuses a connection because of its `scope`. What admits a connection ([Module Access Control](#module-access-control)): on a project module, a role your organization granted the identity (or, for a person, an admin sign-in, a public project, or a short-lived database token the platform mints for that database); on the shared modules, a sign-in of your organization or a service token your organization issued; on the launcher, any valid token (a service token your organization has not registered there gets in only as an ordinary user with no organization).

An **External reader** token carries different claims: the one database it reads (`db`) and the scope `temporal:read`. The server checks those on every read.

## Unreal Engine

The TurboTwin Unreal Plugin has its own authentication system via the WorkOSAuth module. It uses OAuth PKCE flow with encrypted local token storage. See the [Unreal Integration Guide](unreal-plugin/integration-guide.md) for details.

An app launched without a project signs you in through your browser and then shows a globe project selector: pick a project and press **Enter** (see [What the user sees](unreal-plugin/level-paks.md#what-the-user-sees)). **Log out** in the selector's account corner signs you out. An app launched with a project (`-TurboTwinProject=<name>`) connects to it directly.

## Display Names

Your display name in TurboTwin (shown in the player list, chat, and multiplayer indicators) comes from your authentication profile. It is sent to the server when you join a multiplayer session and stored in your presence record.

### How Your Display Name Is Resolved

| Client | Primary Source | Fallback |
|--------|---------------|----------|
| **Web client** | Your WorkOS profile name | `"Anonymous"` |
| **Unreal client** | Your WorkOS profile name, then email | `User-<identity>` (hex prefix) |

### Why You Might See `User-<hex>`

If you see a name like `User-a1b2c3d4` in the player list or chat, it means the Unreal client could not retrieve a display name from the authentication token at the time it connected to the multiplayer session. This can happen when:

- The authentication token hasn't fully loaded before the multiplayer session starts
- Your WorkOS profile does not have a name or email set

To fix this, ensure your WorkOS profile has a display name configured. Your admin can verify this in the WorkOS dashboard.

## Token Resolution Order

The MCP server resolves its token in this order:

1. **`STDB_TOKEN` environment variable** — if set, takes priority
2. **A login profile** — the one named by `TT_PROFILE`, else the active profile; refreshed automatically before it expires
3. **Error** — every tool answers with the `tt-login` command to run

The Python SDK uses `TT_TOKEN`, then its own login (see [Python SDK](python/getting-started.md)).

## Login Profiles

A login profile is one saved login for one platform account (and one org at a time), with its own refresh chain. The MCP server, the Claude Code plugin and the CLI commands share them:

```
/tt-login --url <your instance URL>               # first login
/tt-login                                         # this session's profile; silent while its login lives
/tt-login work --url <your instance URL>          # first login to another platform account, as profile "work"
/tt-login work                                    # make it active again later, no browser while its login lives
/tt-login --status                                # list profiles (never prints a token)
/tt-logout [profile]                              # remove one profile (default: this session's)
```

- A profile keeps its platform account and WorkOS client. `tt-login` refuses to re-point one, and a new profile name needs `--url`.
- **One profile per Claude Code session.** A session starts on the **active** profile (the last one `/tt-login` signed in to) and keeps it: another session's `/tt-login` or switch never moves it, nor the scripts it runs (`tt-token`). The `switch_login_profile` tool moves one session to another saved profile.
- Start a session on a chosen profile with `TT_PROFILE=<name> claude`: its MCP servers and its scripts stay on that profile, so two platform accounts can be used side by side.
- **Two windows, two orgs, two profiles.** A profile holds one org, and `switch_org` changes that org for every session on the profile. A session that was already connected refuses to follow a switch it did not make, and so does a restarted or resumed one. Windows that work in different orgs each need their own profile: `/tt-login <name> --org <org_id>`, then start each window with `TT_PROFILE=<name> claude`.
- `credentials.json` mirrors the active profile for scripts outside Claude Code. A token's `server_url` and `platform_db` name the platform account it belongs to: send it nowhere else.
- A running MCP server refreshes its profile before the access token expires, keeps the active profile fresh, and refreshes any profile idle for more than 12 hours so its login outlives the inactivity timeout.

## Redirect URIs

Different components use different redirect URIs for the PKCE flow:

| Component | Redirect URI | Port |
|-----------|-------------|------|
| Web client | `http://localhost:5173/callback` | 5173 |
| MCP server / CLI login with `--browser` | `http://127.0.0.1:9876/callback` (and `:9877`) | 9876, 9877 |
| Unreal plugin | `http://127.0.0.1:<port>/auth/callback` | the first free port from 4000 to 4010 |

TurboTwin registers these URIs for your instance: you register nothing. The default device-code login needs no redirect URI. A WorkOS production environment accepts plain `http` only on `127.0.0.1`, never on `localhost`. Older plugin releases send `localhost`, so a staging environment keeps the `localhost` entries too until every client has updated.

## Logging Out

To remove one login profile (default: the active one):

```
/tt-logout [profile]
```

Logging out of the active profile leaves no active profile until you run `/tt-login <profile>`.

## Organization Switching

If you belong to multiple organizations, you can switch between them without signing out.

The **org switcher** is located in the breadcrumb bar at the top of the web client. Click it to see a list of organizations you have access to.

When you switch organizations:

1. You are briefly redirected to WorkOS to re-authenticate with the new organization
2. WorkOS issues a new token scoped to the selected organization
3. You are redirected back to the TurboTwin web client

During the switch, the app disconnects from all SpacetimeDB modules belonging to your previous organization and reconnects to the new organization's modules. This means any in-progress views (dashboards, twin explorers, etc.) will reload with data from the new org.

Your **project selection is remembered per organization**. If you were working on "factory-floor" in Org A and switch to Org B, you'll see Org B's last-used project. Switching back to Org A restores "factory-floor" automatically.

## Session Lifecycle

Understanding how sessions work helps you know what to expect during normal usage.

### Token Refresh

Access tokens are short-lived and **refresh automatically** in the background shortly before they expire. You do not need to do anything — the app handles this silently.

### Page Refresh (F5)

Refreshing the page re-establishes all SpacetimeDB connections automatically. The app remembers which organization you were on and restores your session without requiring you to sign in again.

### Session Expiry

If your session expires (e.g., after being away for an extended period), a "Your session has expired" banner appears. Connections that are already open keep working; connecting to anything new, or switching organizations, needs a new sign-in. Click **Re-authenticate** on the banner to sign in again. After signing back in:

- The app detects which organization you were previously using and switches back to it automatically
- Your last-visited URL is restored so you return to where you left off

### Closing the Tab

Closing the browser tab closes its connections. Your organization data stays cached for up to 24 hours, so reopening the app in a new tab reconnects quickly without re-resolving your organization from scratch.

## Connection Recovery

If the Unreal client loses its connection to TurboTwin, it will attempt to reconnect automatically. In an app launched without a project, a failed sign-in or connect shows a warning card with the reason and **Try again** in the bootstrap menu. In an app launched with a project, when automatic recovery is not possible, the connect panel shows contextual recovery options:

- **"Re-authenticate" button** — appears when the connection failure is due to an authentication or permissions issue (for example, the signed-in account does not have access to the selected project). Clicking it clears your cached credentials and opens a fresh browser sign-in, allowing you to sign in with a different account.
- **"Retry" button** — appears for general connection failures (server unreachable, network interruption). Clicking it retries the connection with your existing credentials.
- **"Connect" button** — appears when you are in a disconnected state (for example, after the session was intentionally ended). Clicking it initiates a new connection.

These buttons appear automatically based on the type of failure. No manual diagnosis is required.

## Troubleshooting

| Problem | Solution |
|---------|----------|
| "TurboTwin needs a login for profile …" | Run the `tt-login` command it names, or set `STDB_TOKEN` |
| The login code expired | Run `tt-login` again and confirm the code in the browser within 5 minutes |
| `--browser` login times out (120s) | Another program may hold port 9876 (for example the Blender MCP add-on). Use the default device-code login |
| "Something went wrong" in browser | Try incognito mode — stale cookies can cause issues |
| "Log in again" after a long break | The WorkOS session reached its maximum length or inactivity timeout. One `tt-login <profile>` restores it |
| Permission denied on credential files | Check that `~/.turbotwin/` is `chmod 700` and its files `chmod 600` |

## Next Steps

- [Getting Access](getting-access.md) — how to get a TurboTwin account
- [MCP Server Setup](mcp-server/setup.md) — configure the MCP server
- [Claude Plugin Installation](claude-plugin/installation.md) — set up the Claude Code plugin
