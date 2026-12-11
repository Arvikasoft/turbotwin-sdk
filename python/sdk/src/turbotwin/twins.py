"""turbotwin.twins — typed helpers for twin writes the generic reducers make
easy to get wrong. Every function takes a ``Connection`` to a project's core
database (``turbotwin.connect(org="acme", project="mine-a")``).

  - ``set_line_string``: a Geospatial ``LineString`` property via
    ``update_property_complex``. The value is the core module's
    ``ComplexValue::Geospatial(GeospatialValue::LineString(GeoLineString))``:
    positions are named ``longitude`` / ``latitude`` / optional
    ``altitude``, in that GeoJSON order.
  - ``add_node_path_binding``: a ``twin_geometry_binding`` row claiming a node
    subtree of the twin's asset (``add_twin_geometry_binding`` with
    ``GeometryBindingKind::NodePath``), idempotent so a republish does not
    stack duplicate rows. It reads ``twin_geometry_binding`` over ``/sql``,
    which the cloud only answers for a scoped token: connect with
    ``scoped_token_fn=turbotwin.resolve.mint_via_http(server, "{org}-org",
    get_token)``. Writes keep the caller's own token either way.
"""
from __future__ import annotations

from typing import Iterable, Optional, Sequence

from .exceptions import TurbotwinError

__all__ = ["line_string", "set_line_string", "add_node_path_binding"]


def line_string(coords: Iterable[Sequence[float]]) -> dict:
    """The ``ComplexValue`` for a LineString through ``coords``: each a
    ``(lon, lat)`` or ``(lon, lat, alt)`` tuple, GeoJSON order. Raises
    ValueError for fewer than two positions or a coordinate out of range (the
    usual sign of lat/lon swapped)."""
    positions = []
    for i, c in enumerate(coords):
        if len(c) not in (2, 3):
            raise ValueError(f"coords[{i}]: expected (lon, lat) or (lon, lat, alt), got {len(c)} values")
        lon, lat = float(c[0]), float(c[1])
        if not (-180.0 <= lon <= 180.0 and -90.0 <= lat <= 90.0):
            raise ValueError(f"coords[{i}]: ({lon}, {lat}) is not (lon, lat) in degrees; swapped?")
        positions.append(
            {"longitude": lon, "latitude": lat, "altitude": float(c[2]) if len(c) == 3 else None}
        )
    if len(positions) < 2:
        raise ValueError("a LineString needs at least two positions")
    return {"Geospatial": {"LineString": {"coordinates": positions}}}


def set_line_string(conn, twin_id: str, property_name: str, coords: Iterable[Sequence[float]]) -> None:
    """Write ``coords`` (lon, lat[, alt]) as the twin's LineString property."""
    conn.reducers.update_property_complex(
        twin_id=twin_id, property_name=property_name, value=line_string(coords)
    )


def _node_path_binding_id(conn, twin_id: str, node_path: str) -> Optional[int]:
    quoted = "'" + twin_id.replace("'", "''") + "'"
    for row in conn.sql(f"SELECT * FROM twin_geometry_binding WHERE twin_id = {quoted}"):
        if row.get("kind") == {"NodePath": node_path}:
            return int(row["binding_id"])
    return None


def add_node_path_binding(conn, twin_id: str, node_path: str) -> int:
    """Bind ``twin_id`` to the node subtree at ``node_path`` (the full node
    path in the twin's nearest asset) and return the binding id. An existing
    NodePath row with the same path is returned as-is."""
    existing = _node_path_binding_id(conn, twin_id, node_path)
    if existing is not None:
        return existing
    conn.reducers.add_twin_geometry_binding(twin_id=twin_id, kind={"NodePath": node_path})
    binding_id = _node_path_binding_id(conn, twin_id, node_path)
    if binding_id is None:
        raise TurbotwinError(f"add_twin_geometry_binding({twin_id!r}, {node_path!r}) wrote no row")
    return binding_id
