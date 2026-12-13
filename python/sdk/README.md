# turbotwin

Runtime-dynamic Python client for TurboTwin, over the existing Spacetime
HTTP API. No WebSocket, no gRPC, no generated bindings: the client fetches
`/schema` and synthesizes reducer/procedure calls at runtime.

[Get started with Python](https://www.turbotwin.cloud/docs/python/getting-started/).
To connect, you need an invitation to a TurboTwin project and its instance URL.
[Request a demo](https://www.turbotwin.cloud/) if you need access.

## What's here

Auth + transport, the SATS JSON codec, the `/schema`-driven dynamic client
surface (`connect()`, `reducers.<name>()`/`procedures.<name>()`, `sql()`/
`Rows`), org/project resolution, and `watch()`.

A parameter named like a Python keyword takes a trailing `_`:
`conn.procedures.journal_history(from_=0, to=now, actor=None, limit=50, offset=0)`.

Keyword names come from the live module schema, which gives a digit its own
word part (SpacetimeDB 2.14.0 and later): a module parameter `condition_v2` is
the keyword `condition_v_2`. The attribute keeps the module's own name:
`conn.reducers.set_alert_condition_v2(rule_id=1, condition_v_2=...)`.

## Quick start (`TT_TOKEN` lane)

Interactive `turbotwin login` needs a WorkOS public client id in
`TT_PY_CLIENT_ID` (see `auth.py`). Without one, use a token minted some other
way via the `TT_TOKEN` environment variable — this lane needs no WorkOS client
ID at all. For a scheduled job or notebook that reads one database (live rows
and temporal history over `/sql`), register an **External reader** on the
portal's Admin → Services tab: a 90-day, read-only, per-database token
(**Show Token** reveals it again). Nothing renews it: rotate it in the same tab before it expires and update
the job's secret.

```bash
export TT_TOKEN=eyJhbGciOi...           # any valid Spacetime bearer JWT
export TT_SERVER=https://<your-instance> # your TurboTwin instance URL (required)
python -c "
import turbotwin
conn = turbotwin.connect(database='turbotwin-platform')
print(conn.sql('SELECT 1'))
"
```

`turbotwin.connect()` resolves the token via the full ladder (`TT_TOKEN` env ->
cache -> refresh), but with `TT_TOKEN` set it never touches disk or the
network for auth at all -- no `TT_PY_CLIENT_ID` required for this lane. The
server URL is required: the `server=` argument, else the `TT_SERVER`
environment variable. There is no default server; `connect()` raises
`TypeError` when neither is set. For the lower-level transport directly
(no schema fetch), see `turbotwin.auth` + `turbotwin.http.HttpTransport`.

## Asset round trip (`turbotwin.assets`, `turbotwin.twins`)

Upload a file as a published rendition, start processing, and pull it back.
Hashing needs the `assets` extra (`turbotwin[assets]`).

```python
import os
import turbotwin
from turbotwin import assets, twins
from turbotwin.resolve import mint_via_http

server, token = "https://<your-instance>", os.environ["TT_TOKEN"]
store = turbotwin.connect(org="acme", module="assets", server=server, token=token)   # acme-assets

up = assets.upload_asset(store, "site.glb", scope="mine-a")            # new asset (Admin/Uploader)
up = assets.upload_asset(store, "site.glb", asset_id=up.asset_id)      # new version of it
rid = assets.request_ingestion(store, up.asset_id, up.rendition_id, "lod_bake")
path = assets.download_asset(store, up.asset_id, "/tmp/out", format="glb")

core = turbotwin.connect(org="acme", project="mine-a", server=server, token=token,
                         scoped_token_fn=mint_via_http(server, "acme-org", lambda: token))
twins.set_line_string(core, "road-1", "centerline", [(-110.5, 31.4, 1500.0), (-110.6, 31.5, 1490.0)])
twins.add_node_path_binding(core, "truck-7", "/Truck/Bed")
```

The file is hashed (BLAKE3) and PUT as a stream, and stored under the
database's owned blob path. Over HTTP the reducers' new ids are read back
through procedures, which sets two limits on the cloud:

- **A new asset needs the Admin or Uploader role**; its id is only readable
  through `admin_list_assets`. A scope writer passes the `asset_id` of an
  asset made in the portal.
- **No ingestion status here.** Progress lives only in the
  `my_asset_ingestion_requests` view, which only a WebSocket client sees (the
  `/sql` claims gate refuses the caller's own token, and a minted token is a
  different identity). Poll it with the MCP `ingestion_status` tool.

LineString positions are `(lon, lat[, alt])`, GeoJSON order; a latitude
outside ±90 raises, which catches swapped axes.

## Licensing

**Apache-2.0** — see [`LICENSE`](LICENSE) (copyright Arvika Software Services
AB). This package talks to the Spacetime server over plain HTTP and includes none of its
code, so no SpacetimeDB licence applies to it.
