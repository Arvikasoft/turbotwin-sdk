# Authentication

Choose who will connect before you create credentials. People sign in through [WorkOS AuthKit](https://workos.com/docs/user-management/authkit). A background service uses its own identity. Both send a token when opening a Spacetime connection.

| I want to… | Start here |
| --- | --- |
| Open a project in the web app | [Sign in with an invitation](getting-access.md) |
| Let someone read a project | [Choose how to share access](#sharing-a-project) |
| Sign people in to my own app | [Register a browser client](typescript/browser-client.md) |
| Use a coding assistant as myself | [Create a login profile](#login-profiles) |
| Run a worker without a browser | [Register a service](#service-tokens-headless-apps-and-agents) |
| Replace a token that may have leaked | [Rotate or revoke it](#revocation) |
| Restore a connection | [Troubleshooting](#troubleshooting) |

## Sharing a project

**For a colleague**, give them [Project Reader](typescript/org-module.md#project-level-roles) access. A project share link works for someone who already belongs to your organization. They sign in to redeem it. The link's expiry and use limit control who can redeem it. To remove an existing reader, change their project access.

**For a partner**, invite them to your organization first. If you only want them to see one project, check their organization role as well. An organization-wide role can give them access to other projects.

**For a public website**, anyone who can open the page can copy the data it receives. The hosted project viewer requires sign-in. To show a few public values in your own app, have your backend read them with a dedicated service identity and return only the data you intend to publish. For example, a lobby display can show a temperature and a timestamp. It has no reason to receive the building's entire database.

Keep the service token on your server. Anyone who copies it from a web bundle, a downloadable app or a URL can use its permissions outside your app. Even a read-only token can expose more than the page shows. Limit requests and response sizes, set a spending limit on your backend and provide a way to stop public reads. If you accidentally publish a token, [revoke it](#revocation) and replace it. Removing it from the page leaves copies in circulation.

## Browser Login (Interactive Apps)

The web app uses `@workos-inc/authkit-react` to handle the PKCE sign-in flow. The browser redirects to WorkOS, where you sign in with email, SSO or a social account. WorkOS sends an authorization code back to the app. The app exchanges it for an access token and a refresh token.

For Claude Code, run the following command with the address you use to sign in.

```text
/tt-login --url <your instance URL>
```

Your browser opens a confirmation page. Check the device code and confirm it within five minutes. If the browser doesn’t open, use the URL the command prints. Use `--browser` for a loopback callback on port 9876 instead. For other MCP clients, see [MCP setup](mcp-server/setup.md).

The tools share [login profiles](#login-profiles). Treat the directory as private. On Unix, use mode `700` for directories and `600` for files.

| Location | Contents |
| --- | --- |
| `~/.turbotwin/profiles.json` | All login profiles, including **refresh tokens**. Never share this file. |
| `~/.turbotwin/credentials.json` | A copy of the active profile for scripts outside Claude Code. It includes `access_token`, `expires_at`, `profile`, `server_url` and `platform_db`. It omits the refresh token. |
| `~/.turbotwin/sessions/` | Profile names for Claude Code sessions. These let scripts and restarted or resumed MCP servers find the right login. The files contain no tokens. |

Scripts running inside Claude Code can use `TT_TOKEN=$(node "${CLAUDE_PLUGIN_ROOT}/server/token.js")` to get the session’s token. With the MCP package installed, use `tt-token`. Add `--profile <name>` to select a profile or `--json` to include `server_url` and `platform_db`. Send tokens only to the matching platform account.

Let the tools refresh the session. WorkOS refresh tokens are single-use, and the tools coordinate access so two clients don’t try to refresh the same token at once.

## Service Tokens (Headless Apps and Agents)

For a worker, unattended agent or CI pipeline, ask an organization administrator to register a service. Keep its credentials on the server.

### Creating a Service Token

Open **Organization → Services → Register Service**. [Choose a service type](guides/services.md) and grant only the project roles the service needs.

### Connection Details

For a container, copy `SERVICE_CONFIG_JSON` from **Connection Details**. Version 2 replaces the older `AGENT_CONFIG_JSON` and `CONNECTOR_CONFIG_JSON`. This example uses placeholder values.

```json
{
  "version": 2,
  "org": "myorg",
  "service": { "name": "My Service", "token": "replace-with-service-token", "id": 42 },
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["myproject"],
    "modules": {
      "connector": "myorg-myproject-connector",
      "telemetry": "myorg-myproject-telemetry",
      "org": "myorg-org"
    }
  },
  "agent": { "displayName": "My Service", "agentType": "connector" }
}
```

For a self-hosted process, the dialog also offers individual environment variables. Store the real values in your secret manager. Keep them out of source control, browser bundles and logs.

```bash
STDB_URI=wss://your-instance.turbotwin.cloud
STDB_TOKEN=replace-with-service-token
STDB_ORG=myorg
STDB_PROJECT=myproject
```

The MCP server reads this block directly. Leave `STDB_PROJECT` empty only for an organization-level service. The TypeScript SDK expects [database names](getting-access.md#database-naming-convention). The Agent SDK and MCP server also accept `STDB_CORE_MODULE` and `STDB_TELEMETRY_MODULE` overrides.

### Re-revealing a Token

Open the service and choose **Show Token** to retrieve the stored value. This does not extend its lifetime. Simulator and asset-processing tokens go directly to their modules, so those services have no **Show Token** button.

### Using the Token

Set `STDB_TOKEN` in the process environment. The MCP server uses it in preference to a personal login. For the TypeScript SDK, pass the token explicitly.

#### TypeScript SDK Example

This Node.js example reads the four values above and connects only to Core. Use a project service with read access.

```typescript
import { ConnectionManager } from '@turbotwin/sdk';

const { STDB_URI, STDB_TOKEN, STDB_ORG, STDB_PROJECT } = process.env;
if (!STDB_URI || !STDB_TOKEN || !STDB_ORG || !STDB_PROJECT) {
  throw new Error('Check the service connection details.');
}

const manager = new ConnectionManager({
  stdbUri: STDB_URI,
  stdbToken: STDB_TOKEN,
  stdbCoreModule: `${STDB_ORG}-${STDB_PROJECT}-core`,
  stdbCoreTables: ['digital_twin'],
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
});
const connections = await manager.connect();
if (!manager.isModuleConnected('core')) throw new Error('Core is unavailable.');
```

For HTTP calls, supply the service token as a Bearer token over HTTPS. A successful connection alone does not grant access to raw SQL. For a project member, start with [typed procedures](typescript/temporal-queries.md).

### Service Secrets

Open the service’s **Secrets** tab to store additional credentials, such as a connector’s API key. The `update_service_secrets` reducer stores values in the private `service_secret` table. Only the key names appear on `RegisteredService`. The platform passes the values to the container when it deploys the service.

### Rotating and Revoking

| Situation | Action |
| --- | --- |
| A copied token is nearing expiry | [Renew with the same identity](#renewing-a-token-you-copied-out) and replace your copy. |
| A token may have leaked | Select **Rotate Token** and confirm. Replace external copies immediately. Check [revocation](#revocation) for timing and exceptions. |
| The service is retired | **Deregister** the service. Server Module publish tokens require [a separate procedure](#revocation). |

Rotation creates a new identity and redeploys managed containers. If issuance fails, the old token still works. Retry rotation or deregister the service. If a Simulator cannot receive its new token, it stops sending readings. The platform retries delivery within seconds and then daily.

## Module Access Control

Check both the identity on the token and its access to the target database. A connection can succeed while a particular write still fails.

### Per-Project Modules (Core, Telemetry, Simulator, Connector)

A Reader can read project data. A Writer can also edit it. The organization propagates these grants to the project’s modules. Administrators, members reading a public project and users with a short-lived token issued for that database may also have access. See [roles and permissions](concepts.md#roles-and-permissions).

### Per-Org Modules (Multiplayer, Asset, Agent Memory)

Sign in with the correct organization. A personal token must have the matching `org_id`. An organization-issued service token uses the service’s grants. Tokens scoped to another database, including External reader tokens, cannot be used here. Other server-issued tokens are rejected.

### Launcher Module (Global, Shared by All Organizations)

The Launcher uses one database across organizations. It grants new signed-in users the User role in their organization. An unregistered service starts as a User without an organization and cannot upload.

| Role | Access |
| --- | --- |
| User | Download and launch apps for the organization |
| Uploader | Upload versions for the organization, including from CI |
| Admin | Manage the organization’s apps and grant Uploader or User |
| PlatformAdmin | Assign launcher roles and manage platform-wide apps |

Members of the platform admin organization with any launcher role except NoRole can create and maintain platform apps and choose maintainer organizations. A maintainer’s Admin can manage the app. Its Uploader can upload versions. Both act for the organization they signed in to.

### Platform Module

The platform module accepts these identities.

- Valid OIDC JWT with platform org membership
- Pre-registered service identity
- Platform service identity (bootstrap)

## Token Lifetimes and Renewal

### Checked when a connection opens

An open connection can keep working after its token expires. A reconnect or a new request needs a valid token. If the first failure appears after a network interruption or restart, check the expiry time.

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

Each token belongs to a Spacetime identity. Whether a new token keeps it:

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

If a service token leaks, **rotate it or deregister the service immediately**. Check **Audit** to confirm the ban. If the audit calls for operator action, TurboTwin handles that step. Contact support if you need confirmation.

1. Once rotation succeeds, or after deregistration or revocation, the platform removes project roles, multiplayer and memory access, agent presence, upload rights and chat memberships in the background. It retries unavailable modules.
2. The server usually bans the token within a minute, closes its open connections and invalidates tokens it created. Until then, a service can retain basic asset and memory access. An External reader keeps its database read access until the ban.
3. Signed file links issued earlier remain valid until they expire, for up to six hours.

**Database owners need a separate step.** The server waits until the identity owns no databases before banning it. A Server Module publish token owns its database and has no expiry. If that token leaks, follow [Revoke a Server Module](guides/server-modules.md#revoke-a-server-module). An organization administrator must use the org module’s `revoke_server_module` reducer over HTTP. The MCP `call_reducer` tool refuses this operation.

Deregistering the service alone leaves the Server Module registered and can leave membership updates running. Register a replacement, move the clients and arrange a transfer or retirement of the old database. Until ownership ends, the leaked token can still republish it. The ban follows within a day of giving up the last database.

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

Check the service’s roles before deciding what it can do. Most scope values describe the intended target. The `asset:upload` scope also grants uploads when your organization issued the token. See [module access control](#module-access-control) for connection rules.

An External reader token identifies one database (`db`) and has the scope `temporal:read`. The server checks both on every read.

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

Unreal uses a name such as `User-a1b2c3d4` if it connects before your profile loads or can’t find a name or email in it. Check your profile and ask your administrator to verify the display name in WorkOS.

## Token Resolution Order

1. If `STDB_TOKEN` is set, the MCP server uses that token. Set `STDB_URI` to the matching server.
2. Otherwise, the server uses `TT_PROFILE` if set. It falls back to the profile bound to this Claude Code session, then to the active profile. It refreshes the selected login automatically.
3. If you have no valid login, tools that need one return a sign-in command. You can still use `read_guide`.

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

Each profile belongs to one platform account and WorkOS client. Choose a new name and supply `--url` for another platform account.

- **One session.** A new Claude Code session starts with `TT_PROFILE` if set, or the active profile. It keeps that choice when you resume it. Use `switch_login_profile` to move that session to another saved login.
- **Two organizations at once.** Use a separate profile per organization. Run `/tt-login <name> --org <org_id>` for each saved profile, then open each window with `TT_PROFILE=<name> claude`. The `switch_org` tool changes the organization for the whole profile. Other sessions keep their original organization until their tokens expire. To follow the switch, call `switch_login_profile` with the same profile name in each session.
- **Outside Claude Code.** The active profile supplies `credentials.json`. Check the destination against `server_url` and `platform_db` before connecting.

A running MCP server refreshes its own profile, the active profile and profiles idle for more than 12 hours. If your WorkOS session expires, sign in again.

## Redirect URIs

TurboTwin configures redirects for its built-in clients. The default device-code login needs no redirect URI. For your own browser app, [register the origin and redirect URI](typescript/browser-client.md).

| Component | Redirect URI | Port |
|---|---|---|
| Hosted web client | The configured redirect URI, normally the web app’s origin followed by `/callback` | Usually 443 (HTTPS) |
| Web client in local development | For example, `http://localhost:5173/callback` | 5173 in this example |
| MCP server / CLI login with `--browser` | `http://127.0.0.1:9876/callback` or `http://127.0.0.1:9877/callback` | 9876, 9877 |
| Unreal plugin | `http://127.0.0.1:<port>/auth/callback` | First free port from 4000 to 4010 |

For a production WorkOS environment, use `127.0.0.1` for plain HTTP loopback redirects. Older plugins use `localhost`, so staging environments can keep those entries during an upgrade.

## Logging Out

To remove a specific login, pass its name. If you omit the name, the command checks `TT_PROFILE`, then this Claude Code session’s profile, then the active profile.

```text
/tt-logout [profile]
```

Logging out of the active profile leaves no active profile until you run `/tt-login <profile>`.

## Organization Switching

Use the organization switcher in the breadcrumb bar. WorkOS issues a token for the selected organization. The web app closes the previous connections, connects to the new organization and reloads open views.

Your last project is saved separately for each organization. Check the project name after switching, especially before importing data.

## Session Lifecycle

### Token refresh

The web app renews the access token in the background while your session is active.

### Page refresh (F5)

A refresh reconnects to the Spacetime database and restores the current organization if the session is still valid.

### Session expiry

An open connection may keep working after expiry. To open another connection or switch organization, choose **Re-authenticate** on the expiry banner. After sign-in the app restores your previous organization and URL.

### Closing the tab

Closing a tab disconnects that tab. The browser can cache organization details for up to 24 hours to speed up the next connection.

## Connection recovery

Unreal retries dropped connections automatically. If you launched without a project, read the warning in the startup menu and select **Try again**. In a project, use the action shown in the connection panel.

| Action | When to use it |
| --- | --- |
| **Re-authenticate** | Sign-in or permissions failed. This clears cached credentials and opens a fresh browser sign-in. Check your account and project access. |
| **Retry** | The network or server was unavailable. Reuse your current credentials. |
| **Connect** | The previous connection ended. Open a new one. |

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
