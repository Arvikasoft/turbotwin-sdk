# Getting Started with the TurboTwin Python SDK

Connect to a project, inspect the operations it supports and query its history from a Python script or notebook. The SDK reads the database schema over HTTP when you connect. You can use new reducers and procedures after reconnecting without generating code.

## What the SDK Provides

| Task | Method |
|---|---|
| Open an organization or project database | `turbotwin.connect()` |
| Change data or call a procedure | `conn.reducers.<name>()` or `conn.procedures.<name>()` |
| Run a query and optionally create a DataFrame | `conn.sql()` and `Rows.to_pandas()` |
| Poll for new rows | `conn.watch()` |

## Prerequisites

- Python 3.10 or later.
- [Access to a TurboTwin project](../getting-access.md).
- Your instance's HTTP address. In **Organization → Services → Connection Details**, take `STDB_URI` and replace `wss://` with `https://`. The sign-in page can have a different address.

## Installation

<!-- registry: python-install -->
Install the package from PyPI.

```bash
pip install turbotwin
```

If you plan to use `Rows.to_pandas()`, include the optional `pandas` extra.

```bash
pip install "turbotwin[pandas]"
```
<!-- /registry -->

## Authentication

### Interactive login

Ask your TurboTwin contact for the Python SDK's WorkOS public client ID. Its redirect URI must include `http://127.0.0.1:9878/callback`. Replace the example ID below, or pass it directly with `turbotwin login --client-id`.

```bash
export TT_PY_CLIENT_ID=client_your_python_client
turbotwin login
```

Complete sign-in in your browser. The SDK stores credentials in `~/.turbotwin/python-credentials.json`. Keep this file separate from MCP login profiles. WorkOS refresh tokens are single-use, so sharing one can interrupt the other client's session.

### The `TT_TOKEN` machine lane

For a headless script or CI job, supply a valid bearer token through the `TT_TOKEN` environment variable. This option works without a WorkOS client ID. Use your secret manager to set it. While it's set, the SDK skips the local credential cache and browser login. Unset it when you want to use your interactive login again.

## Quick Start

Replace the organization, project and server with your own values. You can also set `TT_SERVER` and omit `server=`. The SDK requires one of the two.

```python
import turbotwin

server = "https://your-instance.turbotwin.cloud"
conn = turbotwin.connect(org="acme", project="mine-a", server=server)
print(conn.database)
help(conn.reducers.add_twin)
```

You should see your Core database name and the signature of `add_twin`. This checks your connection without changing the project. If you already know the database name, you can skip project lookup.

```python
conn = turbotwin.connect(database="acme-mine-a-core", server=server)
```

### Reducer and procedure calls use keyword arguments

To create a twin, choose a project where you have write access. Replace the example model ID with one that exists in that project and choose an unused twin ID.

```python
data = {
    "twin_id": "sensor-001",
    "dtmi": "dtmi:com:example:TemperatureSensor;1",
}
conn.reducers.add_twin(twin_data=data)
```

`add_twin` takes one argument, `twin_data`. Pass a dictionary with the schema's snake_case field names. The SDK checks argument names and required fields before it sends the request.

### Temporal queries

Use `conn.sql()` for both current and historical data. The cloud SQL endpoint requires the database owner or a token with `temporal:read`. A regular SSO token alone returns HTTP 403.

With an interactive login, use `mint_via_http` to request short-lived tokens if your role allows it. Replace `acme-org` with your organization's database name and choose a time within your project's recorded history.

```python
from turbotwin.auth import get_access_token
from turbotwin.resolve import mint_via_http

conn = turbotwin.connect(
    database="acme-mine-a-core",
    server=server,
    scoped_token_fn=mint_via_http(server, "acme-org", get_access_token),
)
rows = conn.sql("SELECT * FROM digital_twin AS OF '2026-07-01T00:00:00Z'")
for row in rows:
    print(row["twin_id"])
```

The SDK calls `scoped_token_fn(database, scope)` for schema and SQL reads. The scoped identity can read public tables. Your personal `my_*` views depend on your original identity, which the SDK still uses for reducer and procedure calls. You can also supply an **External reader** token as `TT_TOKEN` for SQL reads.

### `watch()` is polling, not a subscription

Use `watch()` on an append-only table with a steadily increasing cursor. Replace `sensor_data` with a table in your database. The default cursor is a single auto-incrementing primary key. For other tables, pass a suitable column with `cursor=`.

```python
for row in conn.watch("sensor_data", poll=2.0):
    print(row)
```

The first poll returns **every existing row**, oldest first. Later polls fetch rows whose cursor exceeds the last value you saw. You won't see deletes, edits that leave the cursor unchanged or late arrivals with an older cursor.

- **Cost.** Each query uses Credits. Stop the loop when you're done, especially in notebooks. If the organization runs out of Credits, writes fail with HTTP 402, `Module energy budget exhausted.`
- **Frequency.** The default interval is two seconds. The shortest interval is one second.
- **Failures.** SQL errors trigger repeated retries with exponential backoff, capped at 60 seconds by default. Try the query once with `conn.sql()` first. A misspelled column can otherwise leave the loop retrying indefinitely.

## Error Model

| Exception | What to check |
|---|---|
| `TypeError` | A positional, missing or unexpected argument. Use `help(conn.reducers.add_twin)` to see the signature. |
| `SatsCodecError` | A nested field is missing or has the wrong type. The message includes the field path. |
| `ReducerError` | The reducer aborted (HTTP 530). Read `e.body` for the server message. |
| `ProcedureError` | The procedure reported failure. Check its response for details. |
| `OutcomeUnknown` | The client timed out or the server returned HTTP 504. The write may have succeeded. |

Catch `turbotwin.TurbotwinError` for SDK errors as a group. Handle Python argument errors separately.

**Check the result before repeating a write.** HTTP 200 alone doesn't confirm that a row changed. If the outcome is uncertain, use a read with the same twin ID, provided you have SQL access. For the example above, you can check with this query.

```python
rows = conn.sql("SELECT * FROM digital_twin WHERE twin_id = 'sensor-001'")
for row in rows:
    print(row)
```

A timed-out operation may still be running. Repeating it can apply a change twice. The SDK retries reducer calls only on HTTP 429, 502 and 503. SQL and schema reads can retry other 5xx responses except 530.

## Database Naming Convention

Use this table to check the database name printed by `conn.database`.

| Level | Pattern | Example |
|-------|---------|---------|
| Platform account | `{account}-platform`, `{account}-launcher` (the `platform_db` you connect with) | `turbotwin-platform` |
| Org-level | `{org}-org`, `{org}-mp`, `{org}-assets`, `{org}-agents` | `acme-org`, `acme-mp` |
| Project-level | `{org}-{project}-core`, `-telemetry`, `-simulator`, `-connector` | `acme-mine-a-core` |

With `org=` alone you connect to `{org}-org`. Add `project=` to open Core or specify a module such as `module="telemetry"` to select another project database. A new project has only Core: `module="telemetry"` works once an org admin deploys Telemetry.

## Next Steps

- [Core Concepts](../concepts.md) explains how models, twins and telemetry fit together.
- [Temporal Queries](../typescript/temporal-queries.md) covers the SQL syntax shared across clients.
- [TypeScript SDK](../typescript/getting-started.md) supports live WebSocket subscriptions.
