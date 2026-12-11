# Getting Started with the TurboTwin Python SDK

The TurboTwin Python SDK (`turbotwin`) is a runtime-dynamic client for TurboTwin's SpacetimeDB HTTP API. There is no WebSocket, no gRPC, and no code generation step: the client fetches a database's `/schema` on connect and synthesizes `reducers.<name>()` / `procedures.<name>()` calls from it, so it always has the same information the generated TypeScript/C#/Rust bindings do, without a regen step.

## What the SDK Provides

- **`connect()`** -- resolves a database by name, or by `org=`/`project=` against the `turbotwin-platform` control plane, and fetches its schema over HTTP.
- **Schema-synthesized `reducers.<name>()` / `procedures.<name>()`** -- keyword-only calls validated against the live schema *before* they hit the wire, so a bad argument raises a plain Python `TypeError` naming it, not an opaque 400/530.
- **`sql()` / `Rows`** -- runs (possibly temporal) SQL over `POST /sql` and decodes the result; `Rows.to_pandas()` behind the optional `pandas` extra.
- **`watch()`** -- a cursor-polling generator for "give me new rows as they land," built on `/sql`, not a subscription.
- **Org/project resolution** -- `connect(org=..., project=...)` resolves database names the same way the platform names them (see Database Naming below), so callers don't need to hardcode `{org}-{project}-core`-style strings.

## Prerequisites

- **Python 3.10+**
- Access to a **TurboTwin platform account**, and its server URL: the `STDB_URI` of a service's **Connection Details** (**Organization → Services**) with `https://` in place of `wss://`, e.g. `https://your-instance.turbotwin.cloud`. It is not the address you sign in at.
- An **authentication token** -- either from interactive `turbotwin login`, or a token supplied via the `TT_TOKEN` environment variable (see Authentication below)

## Installation

<!-- registry: python-install -->
Install the package from PyPI:

```bash
pip install turbotwin
```

Add the optional `pandas` extra for `Rows.to_pandas()`:

```bash
pip install "turbotwin[pandas]"
```
<!-- /registry -->

## Authentication

### Interactive login

```bash
turbotwin login
```

This runs a browser PKCE flow and saves credentials to `~/.turbotwin/python-credentials.json`, the package's own file. It never reads or writes the MCP server's login profiles, since WorkOS refresh tokens are single-use and a second consumer would fork/kill the other client's session.

### The `TT_TOKEN` machine lane

For scripts, notebooks, and CI, set a bearer token directly and skip the browser entirely:

```bash
export TT_TOKEN=eyJhbGciOi...   # any valid SpacetimeDB bearer JWT
```

With `TT_TOKEN` set, `connect()` never touches disk or the network for auth -- no WorkOS client id needed. This is the only auth lane some environments (CI, headless service scripts) support; see `turbotwin.auth.resolve_token`'s ladder (`TT_TOKEN` env -> cached credentials -> refresh -> `None`) for the full resolution order used when `TT_TOKEN` is *not* set.

## Quick Start

A three-line round trip -- connect, call a reducer, run SQL into a DataFrame. The server is required: pass `server=`, or set the `TT_SERVER` environment variable and omit it. There is no default server.

```python
import turbotwin

conn = turbotwin.connect(org="acme", project="mine-a", server="https://your-instance.turbotwin.cloud")
conn.reducers.add_twin(twin_data={"twin_id": "sensor-001", "dtmi": "dtmi:com:example:TemperatureSensor;1"})
conn.sql("SELECT * FROM digital_twin").to_pandas()
```

`connect()` also accepts a database name directly, skipping org/project resolution:

```python
conn = turbotwin.connect(database="acme-mine-a-core", server="https://your-instance.turbotwin.cloud")
```

### Reducer and procedure calls use keyword arguments

Like the other SpacetimeDB 2.x SDKs, every reducer/procedure parameter is passed by name, synthesized from the live schema:

```python
# Correct -- kwargs, validated against the schema before the wire. `add_twin`
# declares a single struct parameter (`TwinCreationData`), so its fields are
# passed as a plain dict, keyed by their snake_case schema names.
conn.reducers.add_twin(twin_data={"twin_id": "sensor-001", "dtmi": "dtmi:com:example:TemperatureSensor;1"})

# Wrong -- positional args are not accepted
conn.reducers.add_twin({"twin_id": "sensor-001", "dtmi": "dtmi:com:example:TemperatureSensor;1"})

# A missing or unexpected kwarg raises a plain Python TypeError naming it,
# before any network request is made:
conn.reducers.add_twin()
# TypeError: missing a required argument: 'twin_data'

# A missing *field* of a struct argument is caught by the SATS codec instead,
# as a turbotwin.TurbotwinError naming the path:
conn.reducers.add_twin(twin_data={"twin_id": "sensor-001"})
# turbotwin.sats.SatsCodecError: args[0]: missing required field(s): dtmi
```

`help(conn.reducers.add_twin)` shows the full schema-derived signature, including each parameter's type.

### Temporal queries

Temporal SQL (`AS OF`, `BETWEEN ... SAMPLE`, `EVERY`, ...) passes straight through `sql()` -- the HTTP `/sql` endpoint has no special framing requirement for temporal queries (unlike the WebSocket SDKs' separate `sqlTemporal()` call). The endpoint needs the database owner or a scoped `temporal:read` token -- an **External reader** token as `TT_TOKEN`, or a `scoped_token_fn` passed to `connect()`; your own SSO token is refused with `HTTP 403`:

```python
rows = conn.sql("SELECT * FROM digital_twin AS OF '2026-07-01T00:00:00Z'")
```

### `watch()` is polling, not a subscription

```python
for change in conn.watch("sensor_data", poll=2.0):
    print(change)
```

`watch()` is a **cursor-polling generator over `/sql`**, not a WebSocket subscription -- there is no push transport in this SDK (HTTP only, by design). Each poll runs `WHERE <cursor> > <last_seen>` against a high-water-mark column (by default the table's single auto_inc primary key; pass `cursor=` explicitly for tables without one, e.g. a monotonic `event_time` column).

This has real, stated costs:

- **The default interval is 2 seconds, with a hard floor of 1 second** -- `watch(poll=0.1)` still polls at 1s, not 0.1s. This floor is enforced unconditionally, independent of what `poll=` asks for.
- **Per-org databases meter compute against a Credits allowance**, and a tight polling loop is a real budget cost, not merely a rate limit the server enforces on your behalf -- there is no server-side guardrail here, only this client's own default. A `watch()` left running in a notebook or long-lived script keeps spending Credits for as long as it iterates. When they are used up, writes fail with HTTP `402` "Module energy budget exhausted." (the server's wording for "the database's owner used its Credits").
- On a `/sql` error, `watch()` backs off exponentially (doubling, capped) and keeps retrying indefinitely rather than raising -- a permanent error (e.g. a typo'd table/column name) shows up as ever-slower retries in your logs, not a clean exception.

## Error Model

Every error the package raises deliberately is a `turbotwin.TurbotwinError`, so `except turbotwin.TurbotwinError` catches all of them if you don't need to distinguish. The three you'll see most:

```python
import turbotwin
from turbotwin.http import ReducerError, ProcedureError

try:
    conn.reducers.delete_twin(twin_id="does-not-exist")
except ReducerError as e:
    # HTTP 530 -- SpacetimeDB's non-standard "reducer aborted" status, not a
    # 4xx/5xx convention. `e.body` is the reducer's error message, verbatim.
    print(f"reducer aborted: {e}")
except ProcedureError as e:
    # A procedure's (possibly double-decoded) envelope carried `success: false`.
    print(f"procedure reported failure: {e}")
```

```python
# A pre-wire TypeError -- never reaches the network. Missing/unexpected
# kwargs are checked against the schema before any HTTP request is sent.
try:
    conn.reducers.add_twin()  # missing `twin_data`
except TypeError as e:
    print(e)  # missing a required argument: 'twin_data'
```

```python
# The call may or may not have run: HTTP 504 (the server could not confirm the
# write in time) or no answer before the client timeout. It is not retried,
# because a second call can apply a non-idempotent reducer twice.
from turbotwin.http import OutcomeUnknown

try:
    conn.reducers.add_twin(twin_data=data)
except OutcomeUnknown:
    rows = conn.sql("SELECT twin_id FROM digital_twin WHERE twin_id = 'pump-1'")
    if not rows:
        conn.reducers.add_twin(twin_data=data)  # the effect is missing: call again
```

Reducer calls retry only answers that mean the call did not run (429, 502, 503). `sql()` and schema reads are safe to repeat and retry any 5xx except 530.

**A `200` response from a reducer call does not by itself prove the reducer had an effect.** Read back with `conn.sql(...)` to confirm a write actually happened -- this is a documented SpacetimeDB HTTP API gotcha, not a Python SDK quirk, and it has caused real CI false-greens in this codebase before.

## Database Naming Convention

`connect(org=..., project=...)` resolves database names the same way every other TurboTwin client does:

| Level | Pattern | Example |
|-------|---------|---------|
| Global | `turbotwin-platform`, `turbotwin-launcher` | -- |
| Org-level | `{org}-org`, `{org}-mp`, `{org}-assets`, `{org}-agents` | `acme-org`, `acme-mp` |
| Project-level | `{org}-{project}-core`, `-telemetry`, `-simulator`, `-connector` | `acme-mine-a-core` |

Omitting `project=` resolves to the org's own `{org}-org` module instead of a project's `-core` database.

## Next Steps

- [Core Concepts](../concepts.md) -- key terms and definitions
- [Temporal Queries](../typescript/temporal-queries.md) -- the full time-travel SQL syntax (`AS OF`, `BETWEEN ... SAMPLE`, `EVERY`), shared across every TurboTwin client
- [TypeScript SDK](../typescript/getting-started.md) -- the Node.js client, for comparison
