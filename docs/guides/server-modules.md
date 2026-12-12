# Server modules

Publish a Spacetime module when your app needs its own server-side
logic and real-time data. For example, an onboarding app could store
workflow state, advance each step with a reducer and show progress to
everyone signed in to your WorkOS organization.

Each module gets a database named `{your-org}-srv-{name}` shared across
your organization. If a bot only needs to call existing reducers, register
a [Custom service](services.md) instead.

## Prerequisites

- An **organization** on your platform account. The TurboTwin platform team
  can set one up and invite your first administrator.
- The TurboTwin `spacetime` CLI, at the same version as the platform's
  Spacetime server. Get it from the TurboTwin platform team.
  `GET <your instance URL>/v1/health` returns the server version in its
  `version` field. You need the CLI to generate client bindings and to run
  a local server. You can publish with `curl` alone.
- Rust at the version that `rust-version` in `rust/stdb/Cargo.toml` of the
  SDK names (Rust 1.97 or later today), and its `wasm32-unknown-unknown`
  target (`rustup target add wasm32-unknown-unknown`). The SDK vendors the
  Spacetime crates a module needs in `rust/stdb/`, so you build a module
  from the SDK alone.
- **OrgAdmin** role in the organization where you plan to publish.
  A project administrator needs this additional role.
- A signed-in WorkOS session for end-user testing — typically the same browser
  session you use for the webclient.

## Quickstart checklist

1. [Register the module](#step-1-register-the-module) and copy the database name.
2. [Store the publish token](#step-2-reveal-credentials) in a private header file. It never expires and can't be rotated.
3. [Build the module](#step-3-scaffold-your-module). Seed the admin seat in `init`, [check membership](#wire-the-connection-gate-yourself) in `client_connected` and [test locally](#run-your-module-on-a-local-server).
4. [Publish and bootstrap](#step-4-publish-then-bootstrap). The server accepts WASM files up to 32 MiB.
5. [Generate bindings and connect your client](#step-5-connect-your-client). Regenerate bindings whenever you change tables or reducers.
6. Before going live, review [players and identities](players-and-identities.md) and [server module operations](server-module-operations.md).

!!! danger "Keep data when publishing"
    `--delete-data`, `-c`, `--clear-database` and the HTTP option `?clear=true`
    erase the database, including the admin seat and WorkOS configuration.
    [Preview the migration](#check-a-publish-before-you-run-it) first.

## Step 1 — Register the module

As an **OrgAdmin**, open **Organization → Services → Register Service**
and choose **Server Module**.

| Field | What to enter |
|---|---|
| **Name** | A stable, unique identifier such as `onboarding-agent`. |
| **Database name** | The suffix after `{your-org}-srv-`. Use lowercase letters, digits and single hyphens. Avoid a trailing hyphen or a reserved ending such as `core` or `launcher`. |
| **Display name** | Optional label for dashboards. |
| **Description** | Optional explanation of the module's purpose. |

Choose **Register**. The new row appears in Services as TurboTwin creates
a Spacetime identity and token.

## Step 2 — Reveal credentials

Open the service and choose **Show Token**. Under **Publish credentials**,
copy the database name and find the service token and publish commands.

!!! warning "The publish token owns this database"
    Store it outside your source tree. You can't rotate it. If it leaks,
    follow the [recovery steps](#what-a-leaked-publish-token-can-do-and-cant).
    Clients should sign in with their own credentials.

Create a private header file for `curl`. This keeps the token out of
command arguments and shell history.

```bash
mkdir -p ~/.config/turbotwin && chmod 700 ~/.config/turbotwin
# Paste the token, press Enter, then Ctrl-D. printf is a shell builtin,
# so the token is in no process argument list.
( umask 077; printf 'Authorization: Bearer %s\n' "$(cat)" \
    > ~/.config/turbotwin/srv-auth.header )
```

Set `TT` to the host in your `STDB_URI`, using `https://`. Keep this
shell open for the [publish step](#step-4-publish-then-bootstrap).

```bash
TT=https://your-instance.turbotwin.cloud
```

Use the same file for [`/call` and `/sql`](server-module-operations.md).
The console's HTTP snippet uses `TT_SRV_TOKEN`. The examples below use
the header file.

### If you publish with the CLI

`spacetime publish` uses the credential cached by `spacetime login --token`.
Logging in this way replaces any saved credential and exposes the token
on the command line. The HTTP example in step 4 avoids that exposure.

Omit `?organization=` and the CLI's `--org` option. The publish token owns
the database but isn't a member of the organization. Bootstrap resolves
the WorkOS organization ID on the server, so you can reuse the same
WASM across organizations.

## Step 3 — Scaffold your module

Initialize a normal Rust Spacetime module:

```bash
spacetime init --lang rust my-onboarding-module
cd my-onboarding-module
```

### Add `shared-org-auth`

The TurboTwin SDK includes `shared-org-auth` and the Spacetime crates
your module needs. Adjust both paths in your module's `Cargo.toml` to
point at your SDK checkout.

```toml
[dependencies]
spacetimedb     = { path = "../path/to/turbotwin-sdk/rust/stdb/crates/bindings" }
shared-org-auth = { path = "../path/to/turbotwin-sdk/rust/shared-org-auth" }
```

Look for these directories in your checkout.

```
turbotwin-sdk/rust/
├── shared-org-auth/        # WorkOS JWT verification helper
└── stdb/
    ├── Cargo.toml          # trimmed workspace
    └── crates/
        ├── bindings/       # → `spacetimedb` crate
        ├── bindings-macro/
        ├── bindings-sys/
        ├── lib/
        ├── primitives/
        ├── query-builder/
        └── sats/
```

These crates support compilation. For a local server build, contact
the TurboTwin team. Adding `shared-org-auth` introduces the public
`org_module_user` table and its reducers. Regenerate client bindings
afterward.

### Wire the connection gate yourself

Register two lifecycle reducers before publishing.

- In `init`, call `seed_admin_on_init`. A fresh database needs this initial administrator so Bootstrap can configure it.
- In `client_connected`, call `verify_org_membership` to admit your organization's users and services. For custom admission rules such as guest access, implement them here. The cloud still requires a valid token from every caller.

!!! warning "Adding the dependency alone leaves the module open"
    Without a connection check, any client the server authenticates can
    connect. Neither publication nor Bootstrap verifies your gate.

```rust
use spacetimedb::{reducer, ReducerContext};
use shared_org_auth::{seed_admin_on_init, verify_org_membership};

#[reducer(init)]
pub fn init(ctx: &ReducerContext) {
    // Seat the publisher (this Server Module's token) as the admin, so a fresh
    // or cleared database is never without one. Bootstrap, and its hourly
    // re-run, hand the seat to your org.
    seed_admin_on_init(ctx);
}

#[reducer(client_connected)]
pub fn on_connect(ctx: &ReducerContext) -> Result<(), String> {
    // Check organization users and service identities.
    // The expected org_id is set by the platform during Bootstrap (Step 4).
    verify_org_membership(ctx)
}

#[reducer]
pub fn say_hello(ctx: &ReducerContext, name: String) -> Result<(), String> {
    // Optional per-reducer check. Add any role checks your app needs here.

    verify_org_membership(ctx)?;
    log::info!("Hello, {}!", name);
    Ok(())
}
```

Do not gate `init`, `client_disconnected` or a scheduled reducer: the server
can call them without a client token, and then the check fails. A failed
`init` fails the publish, and a failed `client_disconnected` leaves your rows
behind (see [Presence](server-module-operations.md#presence)).

`shared-org-auth` exposes `set_workos_org_id(workos_org_id,
expected_caller_hex)`, the admin-seat reducers and the connection-time
`WorkosOrgConfig` table; all are auto-registered when you list the crate as a
dependency. The Bootstrap step in section 4 below uses them server-side — never
call them from your module's reducers, and never write the seat table
(`org_module_service_config`) yourself: whoever holds the seat decides who may
connect.

### What `verify_org_membership` actually does

The helper evaluates these cases in order.

| Caller | `verify_org_membership` result |
|---|---|
| Identity is a registered `org_module_user`, or the admin | Ok |
| The module has no admin seat (no `init` seed) | **Err**, for everyone else |
| No JWT, `workos_org_config` not set yet (before Bootstrap), or a JWT whose payload does not parse | **Err** |
| Server-minted token (self-signed) whose `created_by` is the admin, not scoped to another database | Ok |
| Any other self-signed token (its `token_type`, `org_id` and `scope` claims never admit) | **Err** |
| WorkOS JWT whose `org_id` claim matches `workos_org_config` and that carries no `created_by` | Ok |
| Any other WorkOS JWT, or any other issuer | **Err** |

After Bootstrap the admin is your organization's Spacetime identity, which also
mints your Server Module's token and the other service tokens of your
organization, so those connect.

The expected production posture: your customer-facing client always presents a
WorkOS JWT with an `org_id` claim, and your module rejects mismatches. If you
need stricter rules (e.g. admit only the service identities your module
expects), add the checks in your own `client_connected` reducer before calling
`verify_org_membership`.

### Run your module on a local server

A local server has no Bootstrap, so the database never gets a
`workos_org_config` row. `verify_org_membership` then admits only the
publisher (the admin seat) and refuses every other caller with
"Connection rejected: this org module is not configured yet". To test with
other identities on a local server, put the gate behind a Cargo feature that
only local builds turn on:

```toml
# Cargo.toml
[features]
local-dev = []   # admits every caller: never publish this build to the cloud
```

```rust
#[reducer(client_connected)]
pub fn on_connect(ctx: &ReducerContext) -> Result<(), String> {
    if cfg!(feature = "local-dev") {
        return Ok(()); // a local server has no WorkOS configuration
    }
    verify_org_membership(ctx)
}
```

Build and publish the local build:

```bash
cargo build --release --target wasm32-unknown-unknown --features local-dev
spacetime publish my-module \
  --bin-path target/wasm32-unknown-unknown/release/my_module.wasm \
  -s http://localhost:3000
```

Build the cloud WASM without `--features local-dev`.

### Publish credentials and end-user credentials

| Credential | Issuer | Purpose |
|---|---|---|
| Publish token | `iss=localhost` (Spacetime) | Owns the database and publishes WASM. Find it under **Publish credentials**. |
| End-user JWT | `iss=https://api.workos.com/user_management/<client_id>` | WorkOS issues it at sign-in. The server verifies it and the module checks `org_id`. The client ID belongs to the environment's default app. |

## Step 4 — Publish, then Bootstrap

From the module directory, build **without** `local-dev`. Use the database
name from step 2 and replace `my_module.wasm` with the compiled filename.
Cargo changes hyphens in the crate name to underscores. If you're updating
an existing database, [check the migration](#check-a-publish-before-you-run-it)
before running the upload.

```bash
cargo build --release --target wasm32-unknown-unknown
curl -X PUT "$TT/v1/database/{your-org}-srv-{name}" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -H "Content-Type: application/wasm" \
  --data-binary @target/wasm32-unknown-unknown/release/my_module.wasm
```

Open the service in the web client and click **Bootstrap**. Watch the
status advance from **Pending** to **Bootstrapping** to **Active**.

The initial publish seats the publisher as administrator. Bootstrap
transfers that role to your organization if needed. It verifies the
seat before calling `set_workos_org_id`. Only the seat holder can set
that ID, and the first value sticks.

!!! note "Membership can take effect automatically"
    Every hour, the platform checks all registered modules except revoked
    ones. It fills an empty configuration, so organization members can
    gain access within an hour even if you skip the button. An existing
    WorkOS organization ID stays in place.

### If Bootstrap fails

Read `lastError`, resolve the issue and choose **Bootstrap** again.
The hourly check also retries failed modules. For active modules it
records errors without changing the status.

| Message or symptom | What to do |
|---|---|
| Database does not exist | Check the database name and finish publishing. |
| Organization module lacks its WorkOS ID | Contact support. |
| **Provisioning token…** | Wait a few seconds for the service identity. |
| Database published under another identity | Check for a token from an earlier registration or duplicate database names. Have the current administrator call `transfer_org_admin_service` with your organization's Spacetime identity. |
| No admin seat | Add `seed_admin_on_init` to `init` and publish a fresh database through a new registration. Clearing the existing database deletes its data. |
| “the database is configured already, and the hourly heal cannot check for which WorkOS org” | Confirm the database belongs to your organization and click **Bootstrap** manually. |

### Republishing the module

Normal republishes preserve the admin seat and `workos_org_config`.
Clearing the database deletes both along with all data. After a clear,
`seed_admin_on_init` must seat the publisher so Bootstrap can configure
the database again. Click **Bootstrap** when available or wait for the
next hourly check.

### Check a publish before you run it

The server can plan a publish without running it: `pre_publish` compares the
new WASM with the module that runs in the database now and answers with the
migration plan. It changes nothing. Send the same header file and WASM that
you publish with:

```bash
curl -sS -X POST "$TT/v1/database/{your-org}-srv-{name}/pre_publish?style=NoColor" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -H "Content-Type: application/wasm" \
  --data-binary @target/wasm32-unknown-unknown/release/my_module.wasm
```

The answer has one of three shapes:

- `{"AutoMigrate": {..., "break_clients": false}}`: the server migrates the
  database by itself and connected clients keep working. `migrate_plan` lists
  the changes. Publish as usual.
- `{"AutoMigrate": {..., "break_clients": true}}`: the server migrates the
  data, but connected clients are disconnected and clients built with the
  old bindings break. Generate the bindings again and ship the clients with
  the module.
- `{"ManualMigrate": {"reason": "..."}}`: the server cannot migrate this
  change, and it refuses the publish. `reason` names the change, for example
  a reordered table. Change the module so the server can migrate it (add a
  new table, or add a column at the end of a table with a default value), or
  publish to a fresh database with `--delete-data`, which deletes the data,
  the admin seat and the WorkOS configuration (see
  [Republishing the module](#republishing-the-module)).

An HTTP `404` means that no database of that name exists on `$TT`. If you
expected one, check the name and `$TT`. Otherwise the first publish creates
it, so there is nothing to migrate.

A plain `curl -X PUT` publish refuses a client-breaking change as well as a
manual one. To ship a client-breaking change on purpose, run `pre_publish`,
then add its `token` and the `BreakClients` policy to the publish URL:

```bash
curl -X PUT "$TT/v1/database/{your-org}-srv-{name}?token=<AutoMigrate.token>&policy=BreakClients" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -H "Content-Type: application/wasm" \
  --data-binary @target/wasm32-unknown-unknown/release/my_module.wasm
```

The token is valid only for this pair of the old and the new module. When
either one changes, run `pre_publish` again.

`spacetime publish` runs this check itself: it prints the plan, stops on a
manual migration, and asks before it breaks clients. `--break-clients`
answers yes to that question; it never deletes data.

## Step 5 — Connect your client

Use a client SDK matching the server version. Regenerate bindings after
each schema or reducer change.

### TypeScript (browser) — SpacetimeDB SDK 2.x

Use the client in `typescript/spacetimedb-sdk` from the TurboTwin SDK.
The Rust client uses `snake_case` method names. Use `wss://` for streaming.

## Observability

With the CLI signed in as the module owner, follow the logs or run
a one-off SQL query.

```bash
spacetime generate --lang typescript --out-dir ./generated --module-path .
```

```typescript
import { DbConnection } from "./generated";

// Supply getAccessToken() from your app's sign-in provider.

const conn = DbConnection.builder()
  .withUri("wss://your-instance.turbotwin.cloud")
  .withDatabaseName("acme-srv-onboarding")
  .withToken(await getAccessToken())
  .withTokenProvider(() => getAccessToken())
  .onConnect((c, identity, _t) => {
    console.log("Connected as", identity.toHexString());
  })
  .onConnectError((_c, err) => {
    console.error("Connect failed", err);
  })
  .build();
```

If your app uses the TurboTwin TypeScript SDK, its `ConnectionManager` can
manage this connection for you. Give it your generated bindings with
[`registerExternalModule`](../typescript/connection-manager.md#external-customer-modules).
It then connects with the current token, subscribes, reconnects with backoff,
and uses the new token after `updateToken()`.

### Rust — SpacetimeDB SDK 2.x

Use the `spacetimedb-sdk` crate at the server's version. The TurboTwin SDK
does not ship it: ask the TurboTwin platform team which source to use.

```rust
use spacetimedb_sdk::DbContext;

let conn = DbConnection::builder()
    .with_uri("wss://your-instance.turbotwin.cloud")
    .with_database_name("acme-srv-onboarding")
    .with_token(Some(user_jwt))
    .on_connect(|_ctx, identity, _token| {
        println!("Connected as {}", identity);
    })
    .build()?;
```

The upstream SpacetimeDB Rust client keeps `snake_case` method names
(idiomatic to Rust), unlike the TS SDK which uses camelCase from v2.x onward.
Use `wss://` for streaming connections; `https://` requires a different setup
that's beyond this guide.

## Multiplayer sessions from your module

Your organization lists every live Server Module with its multiplayer module
(`{your-org}-mp`), so the module's token can create and run multiplayer
sessions for your players over HTTP:
`POST /v1/database/{your-org}-mp/call/{procedure}` with the token as Bearer and
the arguments as a positional JSON array. Each procedure returns a JSON string
`{success, data, error}`. A module reaches only the sessions it created.

| Procedure | What it does |
|---|---|
| `find_or_create_managed_session(external_key, scope, session_type, access, title, participant_identities, metadata_json)` | Creates a session, or returns the one your module already made under `external_key` (your own id for the room, 1 to 256 bytes). Safe to retry: one key is always one session. Returns `{session_id, created, status}`. |
| `list_my_managed_sessions(after_session_id, limit)` | One page (up to 200) of the sessions your module created, each with its `external_key`, status and participants. Start at `0` and pass `next_after` until it is `null`. Use it to reconcile your own tables with multiplayer. |
| `create_managed_session(scope, session_type, access, title, participant_identities, metadata_json)` | Creates a new session on every call. |
| `add_managed_session_participant(session_id, participant_identity)` | Adds a player. A repeat call does nothing. |
| `close_managed_session(session_id)` | Closes a session. A repeat call does nothing. |

The key belongs to your module's identity: another module that uses the same
key gets its own session. The first call decides the session: a repeat call
with other arguments returns the same session unchanged. A closed session
stays closed: the same key returns it with `status: "Closed"`, so use a new key
for a new room. A new token for the module is a new identity, so it does not
see the sessions made under the old one. The same holds for a service token
that an org admin rotates: the rotated token is a new identity.

Over `/call`, an enum or an `Option` is a tagged object:

```json
["room-42", {"some": "scope"}, {"onboarding": {}}, {"private": {}}, {"none": {}}, [], {"none": {}}]
```

## Observability

Your Server Module runs on the TurboTwin cloud's Spacetime server, so the
standard `spacetime` CLI commands work against it directly:

```bash
# Live tail of your module's log output (everything you log::info!).
spacetime logs {your-org}-srv-{name} -s https://your-instance.turbotwin.cloud --follow

# One-off SQL against your module's tables — same syntax as any other
# Spacetime database.
spacetime sql {your-org}-srv-{name} \
  "SELECT * FROM my_table WHERE created_at > NOW() - 1h" \
  -s https://your-instance.turbotwin.cloud
```

There's no per-Server-Module Grafana dashboard yet. If you need long-term
metrics, log structured JSON from your reducers and ship the logs to your
own collector via a separate process.

## What a leaked publish token can do (and can't)

The publish token is a long-lived Spacetime bearer token that owns your `{your-org}-srv-{name}`
database. If it ever leaks publicly:

| Capability | Possible? |
|---|---|
| Re-publish your WASM with malicious code | **Yes** — same as you, for as long as the token is valid: until it owns no database after you revoke the Server Module. |
| Squat unused `{your-org}-srv-*` database names | **Yes** — the holder can `PUT /v1/database/{any-name}` and become the owner of a new DB under your prefix. Same blast radius as registering a new Server Module under your org. |
| Hijack a *different* customer's existing DB | **No** — the Spacetime server rejects `PUT /v1/database/{name}` if the caller isn't the existing owner. |
| Read your module's tables | **Yes**, but only inside its own DB — see "What a Server Module can't do" below. |
| Read sibling project modules (core / telemetry) | **No** — those gate on a separate `module_user` allowlist that doesn't include your service identity. |
| Connect to your organization's shared modules (multiplayer, agent memory, assets) | **Yes**, like any service token of your organization, until you revoke the Server Module: then multiplayer refuses it within seconds, and agent memory and assets once the token is banned. An organization on an older platform release may also have given it write access to multiplayer; the current release takes that back within the hour. |
| Mint other Spacetime identities | **Yes**, like any valid token, but a new identity has no grants anywhere. |

**Revocation alone doesn't disable the token.** TurboTwin removes
the access your organization granted, but the token retains ownership
of its databases until you delete or transfer every one of them.

### Recover from a leaked token

1. Revoke the Server Module: call your org module's `revoke_server_module`
   reducer with its Server Module id, as an org admin. See
   [Revoke a Server Module](#revoke-a-server-module). **Deregister** in
   **Organization → Services** is not enough: it removes the access your organization
   granted the identity, but leaves the Server Module registered, so it still
   counts toward your limit and, with membership updates on, the platform keeps
   sending your members' emails and project names to the database the token
   owns. `revoke_server_module` after a Deregister still marks it revoked.
2. Register a new Server Module. It gets a new identity, a new token and a new
   `{your-org}-srv-*` database name. Publish your WASM there, bootstrap it and
   migrate any state you need.
3. Point your clients at the new database and stop relying on the old one:
   treat its data and its behaviour as controlled by the token holder. Your end
   users keep their WorkOS sessions and connect to the new database as usual.
4. Delete the old database, or transfer it to a new owner. Within a day of the
   leaked token owning no database, TurboTwin bans it on the server: it stops
   working everywhere. The **Audit** tab of its service in **Organization → Services**
   shows the ban. Contact TurboTwin support if it does not appear.

### Revoke a Server Module

Use your own organization administrator sign-in token over HTTP. The
web client has no revoke button, and the SDK blocks `revoke_server_module`
through MCP by default (`DEFAULT_BLOCKED_REDUCERS`).

1. Find the Server Module id: the `id` column of the `server_module` table in
   `{your-org}-org` (for example with the MCP server's `query_table` tool).
2. Sign in to your organization with `/tt-login`. The `access_token` in
   `~/.turbotwin/credentials.json` is then your sign-in token.
3. Replace `7` with the module ID from step 1. Send the token to `curl` on standard input.

```bash
jq -r '"Authorization: Bearer " + .access_token' ~/.turbotwin/credentials.json |
  curl -X POST "$TT/v1/database/{your-org}-org/call/revoke_server_module" \
    -H @- -H "Content-Type: application/json" \
    -d '{"server_module_id": 7}'
```

The sign-in token expires (see `expires_at` in the same file). If the call
answers 401, run `/tt-login` again.

A repeat call does nothing. A caller that is not an org admin gets an error.

## What a Server Module can't do

Each module runs within one organization and has its own owner.
The following actions are unavailable.

- **Read sibling module tables directly**. Your module doesn't share a
  process with `{your-org}-{project}-core`,
  `{your-org}-{project}-telemetry`, `{your-org}-mp`, etc. If you
  need data from those, query them over HTTP (the platform exposes
  `POST /v1/database/{db}/sql` for any database whose owner you can
  authenticate as) or model the data inside your own tables.
- **Install platform-provided UI**. Server Modules don't show up in the
  TurboTwin webclient's project tabs — they're addressed by their db name
  via the Spacetime SDK, not via the platform's Twin/Telemetry/Multiplayer
  surface. Bring your own client (TypeScript SDK, Unity SDK, etc.).
- **Connect to other Server Modules in the same org as a privileged
  identity**. Each Server Module has its own owner identity; cross-module
  calls authenticate as a regular end-user JWT.

## Limits and gotchas

- **Server Module cap**: An org can register up to 10 Server Modules.
- **Admission is your module's job**: the platform does not enforce the
  connection gate. A module whose `client_connected` reducer does not call
  `verify_org_membership` admits every client that the server authenticates.
  The gate is your choice; `verify_org_membership` is the recommended default.
  See [Wire the connection gate yourself](#wire-the-connection-gate-yourself).
- **Publish size**: the server refuses a publish whose WASM is larger than
  32 MiB.
- **An HTTP `/call` can end with an unknown outcome** (`504` after 5
  seconds), and it runs `client_connected` and `client_disconnected` each
  time. See [Calls over HTTP](server-module-operations.md#calls-over-http).
- **Each call has a fuel ceiling**: one reducer call has a fixed instruction
  budget (roughly one minute of computation). A reducer call that goes past it
  is rolled back and fails with HTTP `402` "Module energy budget exhausted.",
  the same text as when the database's owner has used its Credits.
  An `init` that goes past it makes the publish fail. A procedure or HTTP
  handler that goes past it stops with HTTP `500`, and the transactions that a
  procedure committed before that point stay committed. Split large work into
  batches. See
  [Billing and Usage](../concepts.md#billing-and-usage).
- **DB-name squatting**: a leaked publish token can create new
  `{your-org}-srv-*` databases until it is banned, and a database it creates
  holds the ban back too (see
  [What a leaked publish token can do](#what-a-leaked-publish-token-can-do-and-cant)).
- **Temporal queries**: temporal history is always on. Every database answers
  `AS OF` queries from the moment it is published; there is no publish flag and
  no per-module toggle.
- **Publish tokens cannot rotate.** [Recover from a leak](#recover-from-a-leaked-token) by revoking and re-registering, then deleting or transferring the old database.
- **No project context**: Server Modules are org-scoped. They can't be
  installed into a specific TurboTwin project. If you need per-project
  data, model that inside your module's own tables.

## Reference: what the platform does for you

When you click **Bootstrap**, and once an hour, the platform first makes sure
your org's identity holds the admin seat: it calls `register_org_admin_service`
as the org, and only when that fails, `transfer_org_admin_service` with this
Server Module's token and then `register_org_admin_service` again. A refusal
stops the run before any configuration. Then your database receives:

```
POST /v1/database/{your-org}-srv-{name}/call/set_workos_org_id
Authorization: Bearer <ORG_STDB_TOKEN>
Content-Type: application/json

{"workos_org_id": "<WORKOS_ORG_ID>", "expected_caller_hex": "<ORG_STDB_IDENTITY>"}
```

`shared-org-auth::set_workos_org_id` verifies that the caller is the admin and
that `ctx.sender().to_hex() == expected_caller_hex`, then writes the single-row
`workos_org_config` table.
Subsequent end-user connections trigger `client_connected`, which calls
`verify_org_membership(ctx)` and compares the JWT's `org_id` claim to that
configured value. Mismatches reject the connection.
