# Server Module Operations

What to know before a [Server Module](server-modules.md) runs live: server
versions and deploys, HTTP calls, rate limits, limits, and how to get your
data out.

The examples use the token header file and the `TT` server URL from
[Step 2 of the Server Modules guide](server-modules.md#step-2-reveal-credentials).

## Server version and module compatibility

The server tells its version in the `version` field of `GET /v1/health`. The
route needs no token:

```bash
curl -s "$TT/v1/health"    # {"version":"2.13.0", ...}
```

A module calls the server through a versioned WASM interface (the ABI). The
server loads a module when the module's ABI has the same major version as the
server's and a minor version that is the same or lower. So:

- Build with the SpacetimeDB bindings in the TurboTwin SDK (`rust/stdb`).
  They have the same version as the server.
- A server upgrade in the same major version keeps loading your module. You
  do not have to publish again.
- Bindings newer than the server can need an ABI that the server does not
  have. Then the publish fails with "abi version … is not supported".

To see what a new version of your module does to the live database before
you publish it, see
[Check a publish before you run it](server-modules.md#check-a-publish-before-you-run-it).

## Server deploys

When the platform deploys a new server version, the server restarts. For a
short time, up to about two minutes, HTTP requests can fail with `502` and
WebSocket connections close. Server Module owners get no notice before a
deploy yet.

Make your clients reconnect and send failed calls again (see
[Calls over HTTP](#calls-over-http) before you send a call again). The
TurboTwin TypeScript SDK's `ConnectionManager` reconnects with backoff.

### Connections open at a stop

The server also stops for a leader change or a crash. A stop closes every
connection to your database: the WebSocket connections and the HTTP calls in
progress.

Until your platform account gets the server update that brings the change
below, your `client_disconnected` does not run for these connections. Rows
that your module writes in `client_connected` and deletes in
`client_disconnected` stay after the stop.

After that update, the first start of your database after a stop runs
`client_disconnected` once for each connection that the stop closed:

- It runs before your database accepts a new connection and before scheduled
  reducers start. Each call is its own transaction, and the calls come in no
  fixed order.
- `ctx.sender()` and `ctx.connection_id()` are those of the closed
  connection. The call has no token: `ctx.sender_auth().jwt()` is `None` and
  `ctx.sender_auth().has_jwt()` is `false`.
- `ctx.timestamp` is the time of the start, not the time the client went
  away. Nothing tells your module when the stop was.
- It can run a second time for the same connection, when your module has no
  row for it any more.
- It does not run for a connection that your `client_connected` refused. A
  refused connect leaves no record, so no disconnect follows it.
- If it returns an error or panics, the server still removes its own record
  of the connection, and the start goes on. Only your module's rows stay.

Connections that are open at the stop of the update itself get no call, and
the update does not delete rows left by earlier stops. To write a handler
that is safe in both cases, and to delete the old rows, see
[Presence](#presence).

You get no notice when the update reaches your platform account. The sign is
in your own tables: after a stop, the rows of connections that the stop
closed are gone once the update is there, and they stay before it.

## Calls over HTTP

`POST /v1/database/{db}/call/{reducer}` opens a short connection for each
request, with a new connection id:

1. The server runs your `client_connected`. If it returns an error, the answer
   is `403` with your module's message, and the reducer does not run.
2. The reducer runs. An error from the reducer is `530` with its message.
3. The server runs your `client_disconnected`, also when the reducer failed.

`/sql` opens the same kind of connection, so it runs both lifecycle reducers
too.

Each HTTP call writes its connect and its disconnect to your database's
stored history. A WebSocket connection writes one connect, and at most one
disconnect, for its whole life. A client that calls often should hold one WebSocket
connection instead of sending many HTTP calls.

### Presence

A module that marks a caller online in `client_connected` and offline in
`client_disconnected` sees each HTTP call as a connect and a disconnect. A bot
that calls over HTTP then shows as offline after each call. Use one of these:

- Callers whose presence you track connect over the WebSocket. The connection
  stays open, so the lifecycle reducers run for the connection, not for each
  call.
- Keep one row for each connection, keyed on the connection id. An HTTP call
  then adds and removes only its own row:

```rust
use spacetimedb::{reducer, ConnectionId, Identity, ReducerContext, Table, Timestamp};

#[spacetimedb::table(accessor = online, public)]
pub struct Online {
    #[primary_key]
    connection_id: ConnectionId,
    identity: Identity,
    connected_at: Timestamp,
}

#[reducer(client_connected)]
pub fn on_connect(ctx: &ReducerContext) -> Result<(), String> {
    shared_org_auth::verify_org_membership(ctx)?;
    if let Some(connection_id) = ctx.connection_id() {
        ctx.db.online().insert(Online {
            connection_id,
            identity: ctx.sender(),
            connected_at: ctx.timestamp,
        });
    }
    Ok(())
}

#[reducer(client_disconnected)]
pub fn on_disconnect(ctx: &ReducerContext) {
    // No gate here: after a server stop this call has no token.
    if let Some(connection_id) = ctx.connection_id() {
        // Finds no row for an unknown connection or a second call: no change.
        ctx.db.online().connection_id().delete(connection_id);
    }
}
```

An identity is online when it has at least one row.

Rules for `client_disconnected`, each with its reason:

- Do not read claims, and do not run a membership or role check such as
  `verify_org_membership`. After a server stop the call has no token (see
  [Connections open at a stop](#connections-open-at-a-stop)), so the check
  refuses every caller that it admitted by its token, and your cleanup rolls
  back.
- Key rows for a connection by the connection id, not by the identity alone.
  An HTTP call by the same user also runs `client_connected` and
  `client_disconnected`, with its own connection id. A delete by identity
  then removes the row of that user's open WebSocket connection.
- Make it safe for a connection that it does not know, and safe to run twice
  for the same connection. After a server stop the call can come a second time, and it can come after
  you deleted the row yourself.
- Do not return an error. The server removes the connection anyway, and the
  error only rolls back your module's cleanup.
- Do not compute a session length or a "last seen" time from `ctx.timestamp`.
  After a server stop it is the time of the start, not the time the client
  went away.

Rows left by a stop: a stop closes every connection, and new rows get a
`connected_at` at or after the time your database started again. So each row
whose `connected_at` is older than that start belongs to a closed connection.
The cutoff must be earlier than the start by the server's clock. Your own
clock can run ahead of the server's, and a client can notice a lost
connection late, after other clients have connected again. So take a time a
few minutes before the stop. Rows of connections opened in those minutes
stay.

First see which rows the cutoff selects, with the owner token:

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d "SELECT * FROM online WHERE connected_at < '2025-06-01T12:00:00Z'"
```

Then delete them with the same condition:

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d "DELETE FROM online WHERE connected_at < '2025-06-01T12:00:00Z'"
```

Run this after a stop. It is safe before and after the server update: after
the update, a stop leaves no rows, so it deletes only rows left by the stops
before the update and by the stop of the update itself.

A table that is already published without a time column needs one first: add
it at the end of the table with a default value (see
[Check a publish before you run it](server-modules.md#check-a-publish-before-you-run-it)).
Rows written before the new column get the default value, so the cutoff
cannot tell them apart from the rows of live connections.

### Unknown outcome: `504` after 5 seconds

The server answers `200` only after the reducer's transaction is durable. If
it cannot confirm that within 5 seconds, it answers `504` with the text
"durability confirmation timed out; outcome unknown, do not retry without
deduplication". A `500` whose text says "outcome unknown" has the same
meaning. The reducer can have committed. If you send the call again, the
reducer can run two times.

Make each reducer that a client can send again idempotent. One pattern: the
caller sends the state version that it expects, and the reducer refuses a
call for an old version:

```rust
#[spacetimedb::table(accessor = game, public)]
pub struct Game {
    #[primary_key]
    id: u64,
    /// The number of moves applied. Each move names the value it expects.
    seq: u64,
    last_move: String,
}

#[reducer]
pub fn play_move(ctx: &ReducerContext, game_id: u64, expected_seq: u64, mv: String) -> Result<(), String> {
    let mut game = ctx.db.game().id().find(game_id).ok_or("no such game")?;
    if game.seq != expected_seq {
        // A retry of a move that is already applied lands here: nothing changes.
        return Err(format!("stale move: the game is at seq {}", game.seq));
    }
    game.seq += 1;
    game.last_move = mv;
    ctx.db.game().id().update(game);
    Ok(())
}
```

After a `504`, the client sends the same call again. If the first call
committed, the second one gets "stale move" and changes nothing.

The Python SDK raises `OutcomeUnknown` for a `504` and does not send the call
again (see [Python SDK](../python/getting-started.md#error-model)).

### `/sql`

On a Server Module, `/sql` admits the database owner: the Server Module's
publish token. Your players and your other service tokens get `403`. Give
clients the data through public tables, views or reducers.

## Rate limits

The ingress limits requests for each client IP address, with separate limits
for `/call`, `/sql` and `/v1/identity` (the WebSocket sign-in also uses
`/v1/identity`). Above a limit, the answer is `429`: wait and send again. All
clients behind one shared IP address (an office network, a NAT gateway) share
one limit. An open WebSocket subscription has no request limit. The numbers
are settings of your platform account: ask the TurboTwin platform team.

There is no per-reducer rate limit yet. Until a helper exists, guard an
expensive reducer yourself, for example with a counter in a table.

## Limits

- **Publish size**: the server refuses a WASM larger than 32 MiB.
- **Fuel per call**: each reducer, procedure and view call has a fixed
  instruction budget. Each run of a scheduled reducer is one call. See
  [Billing and Usage](../concepts.md#billing-and-usage). A Server Module
  database is owned by its own identity, so your organization's energy grant
  does not apply to it directly. The module owner gets its own energy grant,
  set to the hard cap of your organization's energy allowance (a cap of 0 is
  no cap), and a change to the organization's energy cap reaches it too.
  On some platform accounts this grant is not set automatically yet: ask your
  platform operator to set it.
- **Schedules**: the server refuses a schedule time more than about two years
  in the future.
- **Outbound HTTP from a procedure**: the default timeout is 30 seconds, and
  the server clamps a longer timeout to 180 seconds. The server refuses
  private and special-purpose addresses. Send requests outside `with_tx`.
- **Storage and memory**: your tables are held in memory on the server. There
  is no published per-database limit yet. Tell the TurboTwin platform team
  before you plan a large data set.

## Get your data out

There is no export route yet. The owner reads every table, private tables
included, with `/sql`:

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d 'SELECT * FROM game'
```

Past states are readable with `AS OF` (see
[Temporal Queries](../typescript/temporal-queries.md)). To stop, delete the
database with the owner token (`DELETE /v1/database/{your-org}-srv-{name}`),
then [revoke the Server Module](server-modules.md#revoke-a-server-module).
