"""Hermetic tests for turbotwin.client -- mock HttpTransport (no live server).

Covers: dynamic reducer/procedure proxy synthesis (kwargs validation ->
Python TypeError, help()-visible signatures, encode-path wiring), Rows
decoding (incl. multi-statement concatenation and the to_pandas() ImportError
path), and connect()'s database/org+project argument handling.
"""
import inspect
import os
import unittest
from unittest import mock

from turbotwin.client import Connection, Rows, connect
from turbotwin.http import HttpTransport
from turbotwin.schema import ModuleSchema, ProcedureDef, ReducerDef
from turbotwin.sats import AlgebraicType, ProductField, ProductType, Typespace


def _schema_with(reducers=None, procedures=None, tables=None, typespace=Typespace(())):
    return ModuleSchema(
        version=10,
        typespace=typespace,
        tables=tables or {},
        reducers=reducers or {},
        procedures=procedures or {},
    )


class _RecordingTransport:
    """A minimal stand-in for HttpTransport that records calls instead of
    doing HTTP, and returns pre-programmed results."""

    def __init__(self, database="testdb"):
        self.database = database
        self.reducer_calls = []
        self.procedure_calls = []
        self.procedure_result = None
        self.sql_calls = []
        self.sql_result = []

    def call_reducer(self, name, args):
        self.reducer_calls.append((name, args))
        return None

    def call_procedure(self, name, args):
        self.procedure_calls.append((name, args))
        return self.procedure_result

    def sql(self, query):
        self.sql_calls.append(query)
        return self.sql_result


class ReducerProxyTests(unittest.TestCase):
    def _connection(self):
        params = ProductType(
            (ProductField("twin_id", AlgebraicType.string()), ProductField("dtmi", AlgebraicType.string()))
        )
        schema = _schema_with(reducers={"create_twin": ReducerDef(name="create_twin", params=params)})
        transport = _RecordingTransport()
        conn = Connection(transport, schema)
        return conn, transport

    def test_call_with_correct_kwargs_encodes_and_calls_reducer(self):
        conn, transport = self._connection()
        result = conn.reducers.create_twin(twin_id="x", dtmi="dtmi:x")
        self.assertIsNone(result)
        self.assertEqual(transport.reducer_calls, [("create_twin", ["x", "dtmi:x"])])

    def test_missing_kwarg_raises_type_error_naming_it(self):
        conn, _ = self._connection()
        with self.assertRaises(TypeError) as ctx:
            conn.reducers.create_twin(twin_id="x")
        self.assertIn("dtmi", str(ctx.exception))

    def test_unknown_kwarg_raises_type_error_naming_it(self):
        conn, _ = self._connection()
        with self.assertRaises(TypeError) as ctx:
            conn.reducers.create_twin(twin_id="x", dtmi="dtmi:x", bogus=1)
        self.assertIn("bogus", str(ctx.exception))

    def test_help_shows_schema_derived_signature(self):
        conn, _ = self._connection()
        sig = inspect.signature(conn.reducers.create_twin)
        self.assertEqual(list(sig.parameters), ["twin_id", "dtmi"])
        self.assertEqual(sig.parameters["twin_id"].annotation, "str")
        self.assertIn("create_twin", conn.reducers.create_twin.__doc__)

    def test_namespace_dict_like_access(self):
        conn, _ = self._connection()
        self.assertIn("create_twin", conn.reducers)
        self.assertEqual(len(conn.reducers), 1)
        self.assertIs(conn.reducers["create_twin"], conn.reducers.create_twin)
        with self.assertRaises(KeyError):
            conn.reducers["nope"]


class ProcedureProxyTests(unittest.TestCase):
    def _connection(self):
        params = ProductType((ProductField("asset_id", AlgebraicType.u32()),))
        schema = _schema_with(
            procedures={
                "get_asset_detail": ProcedureDef(name="get_asset_detail", params=params, return_type=AlgebraicType.string())
            }
        )
        transport = _RecordingTransport()
        conn = Connection(transport, schema)
        return conn, transport

    def test_success_envelope_unwrapped_to_data(self):
        conn, transport = self._connection()
        transport.procedure_result = {"success": True, "data": {"name": "widget"}}
        result = conn.procedures.get_asset_detail(asset_id=42)
        self.assertEqual(result, {"name": "widget"})
        self.assertEqual(transport.procedure_calls, [("get_asset_detail", [42])])

    def test_non_envelope_result_passed_through(self):
        conn, transport = self._connection()
        transport.procedure_result = "just a plain string"
        result = conn.procedures.get_asset_detail(asset_id=42)
        self.assertEqual(result, "just a plain string")

    def test_kwargs_validated_before_wire(self):
        conn, transport = self._connection()
        with self.assertRaises(TypeError):
            conn.procedures.get_asset_detail(wrong_name=42)
        self.assertEqual(transport.procedure_calls, [])

    def test_help_shows_return_type_in_doc(self):
        conn, _ = self._connection()
        self.assertIn("-> str", conn.procedures.get_asset_detail.__doc__)

    def test_keyword_param_name_takes_a_trailing_underscore(self):
        # core's journal_history has a parameter named `from`.
        params = ProductType((ProductField("from", AlgebraicType.u32()), ProductField("to", AlgebraicType.u32())))
        schema = _schema_with(
            procedures={"journal_history": ProcedureDef(name="journal_history", params=params, return_type=AlgebraicType.string())}
        )
        transport = _RecordingTransport()
        conn = Connection(transport, schema)
        transport.procedure_result = "ok"
        conn.procedures.journal_history(from_=1, to=2)
        self.assertEqual(transport.procedure_calls, [("journal_history", [1, 2])])
        self.assertIn("from_", str(inspect.signature(conn.procedures.journal_history)))


class RowsTests(unittest.TestCase):
    def _connection_with_sql(self, stmt_results):
        schema = _schema_with()
        transport = _RecordingTransport()
        transport.sql_result = stmt_results
        conn = Connection(transport, schema)
        return conn, transport

    def test_single_statement_decodes_to_list_of_dicts(self):
        stmt = {
            "schema": {"elements": [{"name": {"some": "twin_id"}, "algebraic_type": {"String": []}}, {"name": {"some": "count"}, "algebraic_type": {"U32": []}}]},
            "rows": [["a", 1], ["b", 2]],
        }
        conn, transport = self._connection_with_sql([stmt])
        rows = conn.sql("SELECT twin_id, count FROM t")
        self.assertEqual(len(rows), 2)
        self.assertEqual(rows.columns, ["twin_id", "count"])
        self.assertEqual(list(rows), [{"twin_id": "a", "count": 1}, {"twin_id": "b", "count": 2}])
        self.assertEqual(rows[0], {"twin_id": "a", "count": 1})
        self.assertEqual(transport.sql_calls, ["SELECT twin_id, count FROM t"])

    def test_multi_statement_rows_concatenated_in_order(self):
        stmt1 = {"schema": {"elements": [{"name": {"some": "a"}, "algebraic_type": {"U8": []}}]}, "rows": [[1]]}
        stmt2 = {"schema": {"elements": [{"name": {"some": "b"}, "algebraic_type": {"String": []}}]}, "rows": [["x"], ["y"]]}
        conn, _ = self._connection_with_sql([stmt1, stmt2])
        rows = conn.sql("SELECT a FROM t1; SELECT b FROM t2")
        self.assertEqual(list(rows), [{"a": 1}, {"b": "x"}, {"b": "y"}])
        # .columns reflects the FIRST statement only (documented convention).
        self.assertEqual(rows.columns, ["a"])

    def test_empty_result(self):
        conn, _ = self._connection_with_sql([])
        rows = conn.sql("SELECT * FROM empty_table WHERE 1=0")
        self.assertEqual(len(rows), 0)
        self.assertEqual(list(rows), [])

    def test_to_pandas_without_pandas_raises_clear_import_error(self):
        rows = Rows([{"a": 1}], ["a"], [])
        with mock.patch.dict("sys.modules", {"pandas": None}):
            with self.assertRaises(ImportError) as ctx:
                rows.to_pandas()
        self.assertIn("pip install turbotwin[pandas]", str(ctx.exception))

    def test_to_pandas_with_pandas_available(self):
        try:
            import pandas  # noqa: F401
        except ImportError:
            self.skipTest("pandas not installed in this environment")
        rows = Rows([{"a": 1}, {"a": 2}], ["a"], [])
        df = rows.to_pandas()
        self.assertEqual(list(df["a"]), [1, 2])


class ConnectionMiscTests(unittest.TestCase):
    def test_repr_and_database_property(self):
        schema = _schema_with(reducers={"r": ReducerDef("r", ProductType(()))})
        transport = _RecordingTransport(database="acme-mine-a-core")
        conn = Connection(transport, schema)
        self.assertEqual(conn.database, "acme-mine-a-core")
        self.assertIn("acme-mine-a-core", repr(conn))

    def test_refresh_schema_rebuilds_proxies(self):
        schema = _schema_with(reducers={"r1": ReducerDef("r1", ProductType(()))})
        transport = _RecordingTransport()
        conn = Connection(transport, schema)
        self.assertIn("r1", conn.reducers)

        new_schema = _schema_with(reducers={"r2": ReducerDef("r2", ProductType(()))})
        with mock.patch("turbotwin.client.schema_module.fetch_schema", return_value=new_schema):
            conn.refresh_schema()
        self.assertNotIn("r1", conn.reducers)
        self.assertIn("r2", conn.reducers)


SERVER = "https://tt.example.invalid"


class ConnectArgumentTests(unittest.TestCase):
    def test_requires_a_server(self):
        # No default server: neither server= nor TT_SERVER is a clear TypeError.
        with mock.patch.dict(os.environ, {}, clear=True), \
             mock.patch("turbotwin.client.schema_module.fetch_schema") as fetch:
            with self.assertRaisesRegex(TypeError, "TT_SERVER"):
                connect(database="db", token="tok")
        fetch.assert_not_called()

    def test_server_from_tt_server_env(self):
        with mock.patch.dict(os.environ, {"TT_SERVER": SERVER}, clear=True), \
             mock.patch("turbotwin.client.schema_module.fetch_schema", return_value=_schema_with()):
            conn = connect(database="db", token="tok")
        self.assertEqual(conn.database, "db")

    def test_requires_database_or_org(self):
        with self.assertRaises(TypeError):
            connect()

    def test_rejects_database_and_org_together(self):
        with self.assertRaises(TypeError):
            connect(database="x", org="acme")

    def test_direct_database_form_skips_resolve(self):
        fake_schema = _schema_with()
        with mock.patch("turbotwin.client.schema_module.fetch_schema", return_value=fake_schema) as fetch, \
             mock.patch("turbotwin.client.resolve_module.resolve_database") as resolve_db:
            conn = connect(database="acme-mine-a-core", server=SERVER, token="tok")
        resolve_db.assert_not_called()
        fetch.assert_called_once()
        self.assertEqual(conn.database, "acme-mine-a-core")

    def test_org_project_form_uses_resolve(self):
        fake_schema = _schema_with()
        with mock.patch("turbotwin.client.schema_module.fetch_schema", return_value=fake_schema), \
             mock.patch("turbotwin.client.resolve_module.resolve_database", return_value="acme-mine-a-core") as resolve_db:
            conn = connect(org="acme", project="mine-a", server=SERVER, token="tok")
        resolve_db.assert_called_once()
        self.assertEqual(conn.database, "acme-mine-a-core")

    def test_fixed_token_used_as_get_token(self):
        captured = {}

        class _CapturingTransport(HttpTransport):
            def __post_init__(self):
                super().__post_init__()
                captured["get_token"] = self.get_token

        fake_schema = _schema_with()
        with mock.patch("turbotwin.client.HttpTransport", _CapturingTransport), \
             mock.patch("turbotwin.client.schema_module.fetch_schema", return_value=fake_schema):
            connect(database="db", server=SERVER, token="my-token")
        self.assertEqual(captured["get_token"](), "my-token")


if __name__ == "__main__":
    unittest.main()
