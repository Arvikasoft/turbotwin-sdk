"""Hermetic tests for turbotwin.twins -- the LineString value is encoded
through the real SATS codec against the core module's ComplexValue shape."""
import unittest

from turbotwin.client import Connection
from turbotwin.sats import AlgebraicType as T, ProductField as F, ProductType, SumVariant as V, Typespace
from turbotwin.schema import ModuleSchema, ReducerDef
from turbotwin.twins import add_node_path_binding, line_string, set_line_string

# The core module's ComplexValue / GeospatialValue types, LineString arm only.
GEO_POSITION = T.product([F("longitude", T.f64()), F("latitude", T.f64()), F("altitude", T.option(T.f64()))])
GEOSPATIAL = T.sum([V("Point", T.unit()), V("MultiPoint", T.unit()),
                    V("LineString", T.product([F("coordinates", T.array(GEO_POSITION))]))])
COMPLEX_VALUE = T.sum([V("Array", T.unit()), V("Enum", T.unit()), V("Map", T.unit()), V("Object", T.unit()),
                       V("Geospatial", GEOSPATIAL)])


class _Transport:
    database = "acme-mine-a-core"

    def __init__(self):
        self.reducer_calls = []

    def call_reducer(self, name, args):
        self.reducer_calls.append((name, args))


class LineStringTests(unittest.TestCase):
    def test_encodes_to_the_core_complex_value_wire_shape(self):
        params = ProductType((F("twin_id", T.string()), F("property_name", T.string()), F("value", COMPLEX_VALUE)))
        schema = ModuleSchema(version=10, typespace=Typespace(()), tables={}, procedures={},
                              reducers={"update_property_complex": ReducerDef("update_property_complex", params)})
        transport = _Transport()
        set_line_string(Connection(transport, schema), "road-1", "centerline", [(-110.5, 31.4, 1500), (-110.6, 31.5)])
        self.assertEqual(transport.reducer_calls, [("update_property_complex", [
            "road-1", "centerline",
            {"Geospatial": {"LineString": {"coordinates": [
                {"longitude": -110.5, "latitude": 31.4, "altitude": {"some": 1500.0}},
                {"longitude": -110.6, "latitude": 31.5, "altitude": {"none": []}},
            ]}}},
        ])])

    def test_swapped_lat_lon_rejected(self):
        with self.assertRaises(ValueError):
            line_string([(31.4, -110.5), (31.5, -110.6)])

    def test_needs_two_positions_and_two_or_three_values(self):
        with self.assertRaises(ValueError):
            line_string([(1.0, 2.0)])
        with self.assertRaises(ValueError):
            line_string([(1.0,), (2.0, 3.0)])


class _CoreConn:
    def __init__(self, rows):
        self.rows, self.queries, self.added = rows, [], []

        class _Reducers:
            def add_twin_geometry_binding(_, twin_id, kind):
                self.added.append((twin_id, kind))
                self.rows.append({"binding_id": 9, "twin_id": twin_id, "kind": kind, "enabled": True})

        self.reducers = _Reducers()

    def sql(self, q):
        self.queries.append(q)
        return list(self.rows)


class NodePathBindingTests(unittest.TestCase):
    def test_adds_and_returns_the_new_binding_id(self):
        conn = _CoreConn([{"binding_id": 3, "twin_id": "t", "kind": {"NameMatch": "Wheel*"}}])
        self.assertEqual(add_node_path_binding(conn, "t", "/Truck/Bed"), 9)
        self.assertEqual(conn.added, [("t", {"NodePath": "/Truck/Bed"})])

    def test_existing_binding_is_reused(self):
        conn = _CoreConn([{"binding_id": 3, "twin_id": "t", "kind": {"NodePath": "/Truck/Bed"}}])
        self.assertEqual(add_node_path_binding(conn, "t", "/Truck/Bed"), 3)
        self.assertEqual(conn.added, [])

    def test_twin_id_is_sql_quoted(self):
        conn = _CoreConn([])
        add_node_path_binding(conn, "o'brien", "/A")
        self.assertEqual(conn.queries[0], "SELECT * FROM twin_geometry_binding WHERE twin_id = 'o''brien'")


if __name__ == "__main__":
    unittest.main()
