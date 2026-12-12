# Server module operations

Plan for brief disconnects during deployments and for HTTP calls that
can commit even if the client sees a timeout. This guide covers how to
handle both, check compatibility and read back your data.

The examples use the token header file and `TT` server URL from
[Step 2 of the server modules guide](server-modules.md#step-2-reveal-credentials).

## Server version and module compatibility

Read `version` from the public health endpoint.

```bash
curl -s "$TT/v1/health"    # {"version":"2.13.0", ...}
```

Build with the Spacetime bindings in `rust/stdb` in the TurboTwin SDK.
The server checks the module's WebAssembly interface (ABI). Its major
version must match the server's, and its minor version can be the same
or lower.

A server upgrade within the same major version keeps your module
running without a republish. Newer bindings may require an unsupported
ABI, producing “abi version … is not supported”. Before updating a live
module, [preview the migration](server-modules.md#check-a-publish-before-you-run-it).

## Server deploys

Server deployments can happen without advance notice. During a restart,
WebSockets close and HTTP requests may return `502` for up to about two
minutes. The TypeScript SDK's `ConnectionManager` reconnects with backoff.
[Check the outcome of an HTTP call](#calls-over-http) before retrying it.

### Connections open at a stop

Deployments, leader changes and crashes can close every connection to
your database, including in-flight HTTP requests. How the server handles
cleanup depends on the version running on your platform account.

- **Earlier versions** skip `client_disconnected` for those connections. Rows written by `client_connected` can remain.
- **With restart cleanup** the database runs `client_disconnected` for each closed connection when it next starts.

Design your handler for the following conditions.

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

The upgrade itself skips cleanup for existing connections and leaves
rows from earlier stops intact. There's no upgrade notification. Check
your tables after a restart to see whether closed connections disappear.
See [Presence](#presence) for a handler that works in both cases and
steps to clean up stale rows.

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

If a bot uses HTTP, each call briefly marks it online and then offline.
For continuous presence, use a WebSocket. A user may also have several
connections at once. Track one row per connection so an HTTP request
can't mark an active WebSocket user offline.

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

Keep `client_disconnected` safe to repeat. Skip token and membership
checks in that handler because [restart cleanup](#connections-open-at-a-stop)
has no JWT. Delete by connection ID and let missing rows succeed. An
error rolls back your cleanup even though the server removes its record.
After a restart, `ctx.timestamp` gives the startup time, so you can't
calculate the user's session duration or last activity from it.

#### Remove stale presence rows

After a confirmed stop, every row written before the restart belongs
to a closed connection. Choose a cutoff a few minutes **before the stop**
to allow for clock differences and delayed detection. Some stale rows
may remain.

!!! warning "Check the timestamps before deleting"
    Rows created before you added `connected_at` have the default value.
    A cutoff alone can't distinguish those rows from live connections.
    [Preview the migration](server-modules.md#check-a-publish-before-you-run-it)
    if you need to add the column.

Use the owner token and replace the example time with your cutoff.
Inspect the selected rows first.

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d "SELECT * FROM online WHERE connected_at < '2025-06-01T12:00:00Z'"
```

Once you confirm all selected connections are closed, delete those rows with the same condition.

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d "DELETE FROM online WHERE connected_at < '2025-06-01T12:00:00Z'"
```

### Unknown outcome: `504` after 5 seconds

A `200` confirms the transaction is durable. If confirmation takes more
than five seconds, the server returns `504` with “outcome unknown”.
A `500` containing the same phrase also means the change may have committed.

**Retry only with deduplication.** For example, include the expected
state version in each request. The reducer rejects a stale version
before applying any change.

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

After a `504`, retry with the **same** `expected_seq`. If the first call
committed, the retry returns “stale move” and changes nothing. Read the
game state again before deciding on the next move.

The Python SDK raises `OutcomeUnknown` for a `504` and does not send the call
again (see [Python SDK](../python/getting-started.md#error-model)).

### `/sql`

On a Server Module, `/sql` admits the database owner: the Server Module's
publish token. Your players and your other service tokens get `403`. Give
clients the data through public tables, views or reducers.

## Rate limits

Clients sharing an IP address also share its request limits. The platform
counts `/call`, `/sql` and `/v1/identity` separately. WebSocket sign-in
uses `/v1/identity`. An open subscription has no request limit.

On `429`, wait before retrying. Ask the TurboTwin team for your platform
account's limits. To restrict an expensive reducer, track calls yourself,
for example with a counter in a table.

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

Use the owner token with `/sql` to read each table, including private
tables. The server has no dedicated export route.

```bash
curl -X POST "$TT/v1/database/{your-org}-srv-{name}/sql" \
  -H @"$HOME/.config/turbotwin/srv-auth.header" \
  -d 'SELECT * FROM game'
```

Past states are readable with `AS OF` (see
[Temporal Queries](../typescript/temporal-queries.md)). To stop, delete the
database with the owner token (`DELETE /v1/database/{your-org}-srv-{name}`),
then [revoke the Server Module](server-modules.md#revoke-a-server-module).
