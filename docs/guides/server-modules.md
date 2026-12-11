# Server Modules

Server Modules let you publish your own SpacetimeDB module under your TurboTwin
organization and gate it by the same WorkOS JWT every end-user already carries.
A Server Module is org-scoped, not project-scoped: one customer module per
business domain (e.g. an onboarding workflow, a custom analytics surface) gets
a database named `{your-org}-srv-{name}`, runs alongside the platform-provided
modules, and authenticates connections via the shared `shared-org-auth` crate.

## Prerequisites

- An **organization** on your platform account. The TurboTwin platform team
  creates it and invites its first admin: contact them.
- The TurboTwin `spacetime` CLI, at the same version as the platform's
  SpacetimeDB server. Get it from the TurboTwin platform team.
  `GET <your instance URL>/v1/health` returns the server version in its
  `version` field. You need the CLI to generate client bindings and to run
  a local server. You can publish with `curl` alone.
- Rust at the version that `rust-version` in `rust/stdb/Cargo.toml` of the
  SDK names (Rust 1.97 or later today), and its `wasm32-unknown-unknown`
  target (`rustup target add wasm32-unknown-unknown`). The SDK vendors the
  SpacetimeDB crates a module needs in `rust/stdb/`, so you build a module
  from the SDK alone.
- **OrgAdmin** role in the TurboTwin webclient for the org you're publishing
  into. Project-level Admin is not enough.
- A signed-in WorkOS session for end-user testing — typically the same browser
  session you use for the webclient.

## When you'd use this

- You need server-side logic the platform doesn't ship (custom reducers,
  workflow state, batched computation) and you want it close to the rest of
  your org's data.
- You want real-time data flow into your own UI, gated by the same WorkOS
  organization that already authorizes your team for the platform.
- You don't want to fork the TurboTwin platform or build a separate cloud
  service.

If all you need is an identity-only integration (a CI bot calling reducers),
use a regular **Custom** service instead.

## Quickstart checklist

Do these steps in this sequence. Each step links to its details.

1. **Get an organization.** The TurboTwin platform team creates it and
   invites your first admin. Your players and your bots are members or
   services of this organization (see
   [Players and Identities](players-and-identities.md)).
2. **Register** the module: **Organization → Services → Register Service**, type
   *Server Module*. The dialog locks the `{your-org}-srv-` prefix of the
   database name. See [Step 1](#step-1-register-the-module).
3. **Store the token.** Click **Show Token** and put the token in a file
   that only you can read. The token does not expire and you cannot rotate
   it. See [Step 2](#step-2-reveal-credentials).
4. **Write the module.** Add `shared-org-auth`, seed the admin seat in
   `init` with `seed_admin_on_init`, and put your connection gate in
   `client_connected`. See [Step 3](#step-3-scaffold-your-module).
5. **Decide your gate.** The gate is your choice. `verify_org_membership`
   is the recommended default. See
   [Wire the connection gate yourself](#wire-the-connection-gate-yourself).
6. **Test on a local server** with a `local-dev` Cargo feature: a local
   server has no WorkOS configuration, so the gate refuses everyone but the
   publisher. See [Run your module on a local server](#run-your-module-on-a-local-server).
7. **Publish** the WASM with `curl` and the token file. Do not add
   `?organization=` to the URL. The server refuses a WASM larger than
   32 MiB. See [Step 4](#step-4-publish-then-bootstrap).
8. **Bootstrap** from the Services row. Until then, the gate admits only the
   publisher.
9. **Generate client bindings** with `spacetime generate`, and again each
   time you change your tables or reducers. `shared-org-auth` adds the public
   table `org_module_user` and its reducers to your module, so generate the
   bindings again after you add it.
10. **Connect your client.** For a browser app, see
    [Browser Client](../typescript/browser-client.md).
11. **Read the operations notes** before you go live: deploy windows, rate
    limits, HTTP `/call` behaviour and limits. See
    [Server Module Operations](server-module-operations.md).

Two traps:

- `spacetime publish --delete-data` (also `-c` and `--clear-database`)
  deletes the data, the admin seat and the WorkOS configuration. So does
  `?clear=true` on the `curl` publish: do not add it by accident. Without
  `seed_admin_on_init` in `init`, the cleared database admits no one. See
  [Republishing the module](#republishing-the-module).
- `?organization=` (`--org` on the CLI) is not used: your Server Module's
  token is not a member of your organization, so that publish fails.

## Step 1 — Register the module

Open the TurboTwin webclient as an **OrgAdmin**, go to **Organization → Services**,
click **Register Service**, and pick **Server Module** as the type. Fill in:

- **Name** — internal identifier used as a dedup key. Pick something stable
  per deployment (e.g. `onboarding-agent`).
- **Database name** — the suffix shown after the locked
  `{your-org}-srv-` prefix. Use lowercase letters, digits and single
  hyphens. It cannot end with a hyphen or with a database kind such as
  `core` or `launcher`.
- **Display name** — optional branded label shown in dashboards.
- **Description** — optional.

Hit **Register**. The platform mints an STDB identity + service token in the
background. You'll see the row in the Services list within a second or two.

## Step 2 — Reveal credentials

Click the row, then **Show Token**. For a Server Module you'll see two
sections instead of the usual agent-config JSON:

**Publish credentials** — the database name, the service token, and two
publish snippets.

Keep the token out of command lines and shell history. Put it in a header
file that only you can read, and give `curl` the file with `-H @file`:

```bash
mkdir -p ~/.config/turbotwin && chmod 700 ~/.config/turbotwin
# Paste the token, press Enter, then Ctrl-D. printf is a shell builtin,
# so the token is in no process argument list.
( umask 077; printf 'Authorization: Bearer %s\n' "$(cat)" \
    > ~/.config/turbotwin/srv-auth.header )
```

Publish with that file. The server URL is the host of your `STDB_URI`, with
`https://`:

```bash
TT=https://your-instance.turbotwin.cloud
cargo build --release --target wasm32-unknown-unknown
curl -X PUT "$TT/v1/database/{your-org}-srv-{name}" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -H "Content-Type: application/wasm" \
  --data-binary @target/wasm32-unknown-unknown/release/my_module.wasm
```

Cargo names the WASM file after your crate, with `-` changed to `_`. The same
header file works for `/call` and `/sql` (see
[Server Module Operations](server-module-operations.md)). Before you publish
a new version over a live database, check what it does to your tables: see
[Check a publish before you run it](#check-a-publish-before-you-run-it).

The reveal panel also shows a CLI snippet. `spacetime publish` has no
`--token` flag; the CLI uses the credentials that `spacetime login --token`
caches (this replaces any token the CLI saved before). That command puts the
token on the command line:

```bash
spacetime login --token <SERVICE_TOKEN>
spacetime publish {your-org}-srv-{name} -s https://your-instance.turbotwin.cloud
```

Your Server Module's token owns the database. Do not publish with
`?organization=` or `--org`: the token is not a member of your organization,
so that publish fails.

Copy your database name from the reveal panel. Its HTTP snippet reads the token from the `TT_SRV_TOKEN` variable; the header file above keeps the token out of your shell too. Treat the token like a long-lived password: it owns the customer's
module-database identity and is **non-rotateable**. If it ever leaks,
revoke this Server Module (`revoke_server_module`) and register a new one; the
replacement will get a fresh `{your-org}-srv-*` database name (you'll need to
re-publish your WASM and migrate any state by hand). The leaked token is banned
only once it owns no database, so delete or transfer the old database too: see
[What a leaked publish token can do](#what-a-leaked-publish-token-can-do-and-cant).

There is no WorkOS config to copy: the server verifies end-user JWTs, and
your module only checks their `org_id` claim.

> The `workos_org_id` is **not** displayed. The Bootstrap step in section 4
> below resolves it server-side, so your module stays org-agnostic — the same
> compiled WASM could be reused in a sibling org without modification.

## Step 3 — Scaffold your module

Initialize a normal Rust SpacetimeDB module:

```bash
spacetime init --lang rust my-onboarding-module
cd my-onboarding-module
```

### Add `shared-org-auth`

`shared-org-auth` is a crate published in the TurboTwin SDK that wires up the
WorkOS JWT verification. The SDK holds `shared-org-auth` and every SpacetimeDB
crate the build needs (under `rust/stdb/crates/`), so you need no other copy
of SpacetimeDB. Point both dependencies at the SDK, and `cargo build` resolves
everything locally:

```toml
[dependencies]
spacetimedb     = { path = "../path/to/turbotwin-sdk/rust/stdb/crates/bindings" }
shared-org-auth = { path = "../path/to/turbotwin-sdk/rust/shared-org-auth" }
```

The SDK staging tree looks like:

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

The vendored stdb subset is **module-compilation only** — it doesn't include
the server (datastore, core, cli, standalone, …), so this SDK can't be used
to run your own SpacetimeDB instance. For a local server, ask the TurboTwin
platform team for a server build. To build and publish a Server Module, the
SDK alone is enough.

`shared-org-auth` adds the public table `org_module_user` and its reducers to
your module. Generate your client bindings again after you add it.

### Wire the connection gate yourself

`shared-org-auth` provides `verify_org_membership(ctx)` and the
`set_workos_org_id` reducer, but it does **not** automatically reject
connections. You must declare a `client_connected` reducer in your own module
and call the helper from it — without this reducer, your module is open to
any authenticated SpacetimeDB client. The platform does not check this for
you: Bootstrap does not check that your module declares the gate, and the
server does not inspect your WASM. Your module's `client_connected` reducer is
the only admission check. Your module's lifecycle `init` must also
seed the admin seat: without a seat the gate admits no one, and nothing can
seat the database after it is published.

Which callers you admit is your decision. We recommend
`verify_org_membership` as the default: it admits only your organization's
members and the tokens your organization minted. Your module may also admit
other callers by its own `client_connected` rules, for example guest players
that your own backend signs in. Your module then owns the security of every
caller it admits. Every caller still needs a token that the server accepts:
the cloud refuses a connection that has no token.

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
    // Reject any connection whose WorkOS JWT doesn't match this org.
    // The expected org_id is set by the platform during Bootstrap (Step 4).
    verify_org_membership(ctx)
}

#[reducer]
pub fn say_hello(ctx: &ReducerContext, name: String) -> Result<(), String> {
    // Belt-and-suspenders: also gate each reducer that clients call. The
    // connection gate above is the primary line of defense; per-reducer checks
    // are optional but useful when you want to log or apply per-user role logic.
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

In the order it checks:

| Caller | `verify_org_membership` result |
|---|---|
| Identity is a registered `org_module_user`, or the admin | Ok |
| The module has no admin seat (no `init` seed) | **Err**, for everyone else |
| No JWT, `workos_org_config` not set yet (before Bootstrap), or a JWT whose payload does not parse | **Err** |
| Server-minted token (self-signed) whose `created_by` is the admin, not scoped to another database | Ok |
| Any other self-signed token (its `token_type`, `org_id` and `scope` claims never admit) | **Err** |
| WorkOS JWT whose `org_id` claim matches `workos_org_config` and that carries no `created_by` | Ok |
| Any other WorkOS JWT, or any other issuer | **Err** |

After Bootstrap the admin is your organization's STDB identity, which also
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

### Two issuer concepts — don't confuse them

Your Server Module touches two different JWT issuers. Only the publish token
appears in the Services UI:

| Concept | Issuer | Used by | Where it appears in the UI |
|---|---|---|---|
| **Publish token** | `iss=localhost` (STDB-minted service token) | `spacetime publish` once, to upload the WASM | "Publish credentials" panel |
| **End-user JWT** | `iss=https://api.workos.com/user_management/<client_id>` (WorkOS; the environment's default app's client id, the same for every app) | Verified by the server; `shared-org-auth` checks its `org_id` claim on every client connect | — (not shown) |

The publish token is **long-lived and non-rotateable** — it *is* the STDB
owner identity of your published database, so rotating it would orphan the
DB. If it ever leaks, the recovery is **revoke + re-register** (you'll get
a fresh `{org}-srv-*` database name and need to re-publish + migrate any
state), then delete or transfer the old database: the leaked token stays valid
until it owns no database, see below. End-user JWTs are minted by WorkOS for each human/agent that
connects.

## Step 4 — Publish, then Bootstrap

From your module directory, run the `spacetime publish` command you copied in
Step 2. The CLI uploads the WASM, the platform stands up the database, and
your `init` seats the publisher as admin. Until Bootstrap configures the
WorkOS org_id, `verify_org_membership` admits only that admin, so run
Bootstrap right after the publish.

**Registering a Server Module opens it to your org's own users.** Every hour,
your org runs Bootstrap again on each Server Module that is not revoked. So
within an hour of the first publish, the module admits the WorkOS users of
your org, even if nobody clicks Bootstrap. Click it to do this at once. The
hourly run only fills an empty configuration: it never moves a database that
is already configured to a different WorkOS org.

Back in the webclient, open the Services row and click **Bootstrap**. The
platform makes sure your org's STDB identity holds the admin seat. It hands
the seat over from your Server Module's identity only when your org does not
hold it yet. If your org does not end up holding it, Bootstrap stops and
configures nothing. Then it calls `set_workos_org_id` as your org. Only the
seat holder may call `set_workos_org_id`, and it is first-call-wins, so once
Bootstrap has run nobody else can change the configured org.

The status chip flips from `Pending` → `Bootstrapping` → `Active`. If it
goes to `Failed` instead, `lastError` is shown inline — typical causes:

- The customer DB doesn't exist yet (`spacetime publish` hasn't been run).
  The row shows `Failed` ("… does not exist") until the publish; the first
  hourly run after it turns the row `Active`.
- The WorkOS org_id hasn't been set on the org module (platform-side
  configuration error, contact support).
- The token hasn't finished provisioning yet (you'll see
  `Provisioning token…` on the button; the platform mints the identity a few
  seconds after Register, asynchronously).
- Customer DB exists but was published by a different STDB identity (a token
  from an earlier registration, or you accidentally pointed two registrations
  at the same db name).
- The org does not hold the module's admin seat. If your module has no `init`
  that calls `seed_admin_on_init`, add it and publish a fresh database
  (`spacetime publish --delete-data`, or a new registration). If you published with
  another identity, that identity calls `transfer_org_admin_service` with your
  org's STDB identity; then Bootstrap again.

Bootstrap is **re-runnable from `Failed`** — fix whatever caused the failure
and click again, or wait for the hourly run. The UI disables the button once
the row is Active; the hourly run still checks an Active module and writes any
error to `lastError` (the row stays Active). One `Failed` message asks for a
person: "the database is configured already, and the hourly heal cannot check
for which WorkOS org". The hourly run found a configuration it did not write,
so click Bootstrap to confirm the database belongs to this org.

### Republishing the module

After a successful Bootstrap, you can re-run `spacetime publish` whenever you
ship a new WASM version. The admin seat and the `workos_org_config` row inside
the customer DB survive republishes, so the WorkOS gate stays armed without
another Bootstrap click. The exception is `spacetime publish --delete-data` (or `?clear=true`), which
wipes the database, the seat and the configuration included. Publish with this
Server Module's token and call `shared_org_auth::seed_admin_on_init` in your
`init`, so the fresh database has a seat that the hourly run can hand to your
org; the hourly run then configures it again within the hour. Without that
seed, a fresh database admits no one.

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

The customer module is a plain SpacetimeDB module. Use a client SDK at the
server's version.

### TypeScript (browser) — SpacetimeDB SDK 2.x

Use the `spacetimedb` client package that ships in the TurboTwin SDK
(`typescript/spacetimedb-sdk`), not the `spacetimedb` package from npm. With
only a token provider, the npm package opens its first connection without
your token. The full browser recipe, with sign-in and the TurboTwin
`ConnectionManager`, is in [Browser Client](../typescript/browser-client.md).

The SDK is camelCase from v2.x onward (`.withUri`, `.withDatabaseName`,
`.withToken`, etc.). Generate your module's bindings with
`spacetime generate --lang typescript --out-dir ./generated --module-path .`
and then:

```typescript
import { DbConnection } from "./generated";

// getAccessToken() returns the WorkOS JWT of the current end-user, from your
// auth provider (WorkOS AuthKit, for example). Set both:
// - `withToken` gives the token for the first connect. The `spacetimedb` npm
//   package asks the token provider only after one connect succeeded, so
//   without `withToken` the first connect is anonymous, and the module
//   refuses it.
// - `withTokenProvider` gives a token for each later reconnect. A token string
//   alone is frozen when you build the connection, and is sent again after it
//   expires.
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

If your webapp also uses the TurboTwin TS SDK, its `ConnectionManager` can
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

## Observability

Your Server Module runs on the TurboTwin cloud's SpacetimeDB instance, so the
standard `spacetime` CLI commands work against it directly:

```bash
# Live tail of your module's log output (everything you log::info!).
spacetime logs {your-org}-srv-{name} -s https://your-instance.turbotwin.cloud --follow

# One-off SQL against your module's tables — same syntax as any other
# SpacetimeDB database.
spacetime sql {your-org}-srv-{name} \
  "SELECT * FROM my_table WHERE created_at > NOW() - 1h" \
  -s https://your-instance.turbotwin.cloud
```

The token you pass to `spacetime login` is the same long-lived publish token
you used in Step 4 — it owns the DB so it can read logs + run SQL.

There's no per-Server-Module Grafana dashboard yet. If you need long-term
metrics, log structured JSON from your reducers and ship the logs to your
own collector via a separate process.

## What a leaked publish token can do (and can't)

The publish token is a long-lived STDB bearer that owns your `{your-org}-srv-{name}`
database. If it ever leaks publicly:

| Capability | Possible? |
|---|---|
| Re-publish your WASM with malicious code | **Yes** — same as you, for as long as the token is valid: until it owns no database after you revoke the Server Module. |
| Squat unused `{your-org}-srv-*` database names | **Yes** — the holder can `PUT /v1/database/{any-name}` and become the owner of a new DB under your prefix. Same blast radius as registering a new Server Module under your org. |
| Hijack a *different* customer's existing DB | **No** — STDB rejects `PUT /v1/database/{name}` if the caller isn't the existing owner. |
| Read your module's tables | **Yes**, but only inside its own DB — see "What a Server Module can't do" below. |
| Read sibling project modules (core / telemetry) | **No** — those gate on a separate `module_user` allowlist that doesn't include your service identity. |
| Connect to your organization's shared modules (multiplayer, agent memory, assets) | **Yes**, like any service token of your organization, until you revoke the Server Module: then multiplayer refuses it within seconds, and agent memory and assets once the token is banned. An organization on an older platform release may also have given it write access to multiplayer; the current release takes that back within the hour. |
| Mint other STDB identities | **Yes**, like any valid token, but a new identity has no grants anywhere. |

**The token is banned only once it owns no database.** It has no expiry,
and a ban of a database owner would lock that database for good, so TurboTwin
bans a revoked Server Module's token only after its identity owns no database.
Until then whoever holds it keeps owning, and can republish, your
`{your-org}-srv-{name}` database. Revoking the Server Module removes the access
your organization granted its identity at once; it does not touch the database
the token owns.

**Containment**:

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

There is no button for it yet. The MCP server's `call_reducer` tool refuses
`revoke_server_module`: the SDK blocks it by default
(`DEFAULT_BLOCKED_REDUCERS`). Call it over HTTP, as an org admin, with your
own sign-in token:

1. Find the Server Module id: the `id` column of the `server_module` table in
   `{your-org}-org` (for example with the MCP server's `query_table` tool).
2. Sign in to your organization with `/tt-login`. The `access_token` in
   `~/.turbotwin/credentials.json` is then your sign-in token.
3. Send the call. The token goes to `curl` on standard input, not on the
   command line:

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

Server Modules are intentionally **org-scoped sandboxes**. They can't:

- **Read sibling module tables directly**. Your module doesn't share a
  process with `{your-org}-{project}-core`,
  `{your-org}-{project}-telemetry`, `{your-org}-mp`, etc. If you
  need data from those, query them over HTTP (the platform exposes
  `POST /v1/database/{db}/sql` for any database whose owner you can
  authenticate as) or model the data inside your own tables.
- **Install platform-provided UI**. Server Modules don't show up in the
  TurboTwin webclient's project tabs — they're addressed by their db name
  via the SpacetimeDB SDK, not via the platform's Twin/Telemetry/Multiplayer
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
- **Tokens are non-rotateable**: see the Publish credentials note above.
  Revoke (`revoke_server_module`) + re-register, then delete or transfer the old
  database, is the recovery path; you'll get a fresh `{your-org}-srv-*` database
  name on the new registration.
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
