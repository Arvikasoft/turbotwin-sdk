"""turbotwin — runtime-dynamic Python client for TurboTwin's SpacetimeDB HTTP API.

Modules: `turbotwin.auth` (token ladder), `turbotwin.http` (transport),
`turbotwin.sats` (the SATS JSON codec), `turbotwin.schema` (parses the live
`/schema` module definition), `turbotwin.client` (the dynamic
`reducers.<name>()`/`procedures.<name>()` surface + `Rows`/`sql()` + top-level
`connect()`), `turbotwin.resolve` (org/project -> database-name resolution),
`turbotwin.watch` (cursor-polling generator), `turbotwin.assets` (asset
upload / download / processing) and `turbotwin.twins` (typed twin writes).

    import turbotwin
    conn = turbotwin.connect(org="acme", project="mine-a",   # or database="acme-mine-a-core"
                             server="https://your-instance.turbotwin.cloud")  # or TT_SERVER
    conn.reducers.create_twin(twin_id="x", dtmi="dtmi:...")
    conn.procedures.get_asset_detail(asset_id=42)
    rows = conn.sql("SELECT * FROM digital_twin AS OF '2026-07-01T00:00:00Z'")
    for change in conn.watch("sensor_data", poll=2.0):
        ...
"""
from .client import Connection, connect
from .exceptions import TurbotwinError

__version__ = "0.14.0"

__all__ = ["TurbotwinError", "Connection", "connect", "__version__"]
