"""Hermetic tests for turbotwin.schema.

Ground truth for the raw V10 wire shape is `crates/lib/src/db/raw_def/
v10.rs` + `crates/sats/src/{algebraic_type,product_type_element,
sum_type_variant,array_type,typespace}.rs` (see schema.py's module docstring
for the full citation trail) -- there is no live server in this test run, so
these fixtures are hand-authored raw-wire-format JSON, not literally captured
from a running module.

`tests/fixtures/{connector,simulator}.json` are recorded summaries of two real
modules -- NOT raw RawModuleDefV10 JSON, but the human-diffable rendered shape
(`{tables: {name: {columns: [{name,type}], ...}}, reducers: {name: ["param:
Type", ...]}, ...}`), so they can't be fed to this module's parser directly
(see schema.py's docstring). Instead they're used as a content ORACLE: this
file hand-builds a raw-wire-format module definition reproducing those two
modules' names/params/types, parses it with `turbotwin.schema`, renders the
result back to the same "name: Type" string convention (see
`_type_to_string`/`_param_strings` below), and asserts byte-for-byte agreement
against the recorded content. `connector` (the smaller fixture, 5 tables / 16
reducers / 0 procedures) gets FULL parity coverage; `simulator` gets a
representative SUBSET chosen to add breadth the connector module doesn't have:
a `ScheduleAt` column, `Option<T>` columns (including an Option of a wrapper
type), a 14-variant enum, and a procedure with a non-trivial return type.
"""
import json
import os
import unittest

import requests

from turbotwin.http import HttpError, HttpTransport
from turbotwin.sats import AlgebraicType, ProductType
from turbotwin.schema import (
    SchemaParseError,
    fetch_schema,
    parse_module_def_v10,
)

FIXTURES_DIR = os.path.join(os.path.dirname(__file__), "fixtures")


def _load_baseline(name: str) -> dict:
    with open(os.path.join(FIXTURES_DIR, f"{name}.json"), "r", encoding="utf-8") as f:
        return json.load(f)


# ---------------------------------------------------------------------------
# Raw-wire-format builder helpers (mirrors the real RawModuleDefV10 shape --
# see schema.py's module docstring for the field-name citations)
# ---------------------------------------------------------------------------


def scalar(kind: str) -> dict:
    return {kind: []}


def product(elements) -> dict:
    return {"Product": {"elements": elements}}


def sum_(variants) -> dict:
    return {"Sum": {"variants": variants}}


def field(name, ty) -> dict:
    return {"name": ({"some": name} if name is not None else {"none": []}), "algebraic_type": ty}


def unit_variant(name: str) -> dict:
    return field(name, product([]))


def enum_of(*names: str) -> dict:
    return sum_([unit_variant(n) for n in names])


def option(inner: dict) -> dict:
    return sum_([field("some", inner), field("none", product([]))])


IDENTITY = product([field("__identity__", scalar("U256"))])
TIMESTAMP = product([field("__timestamp_micros_since_unix_epoch__", scalar("I64"))])
TIME_DURATION = product([field("__time_duration_micros__", scalar("I64"))])
SCHEDULE_AT = sum_([field("Interval", TIME_DURATION), field("Time", TIMESTAMP)])


# ---------------------------------------------------------------------------
# Renders the PARSED (turbotwin.sats) type model back to the same "name: Type"
# string convention the recorded fixtures use, so its output can be diffed
# directly against their checked-in strings.
# ---------------------------------------------------------------------------


def _type_to_string(ty: AlgebraicType) -> str:
    if ty.kind == "Product":
        assert ty.product is not None
        elems = ", ".join(
            f"{f.name if f.name is not None else '_'}: {_type_to_string(f.type)}" for f in ty.product.elements
        )
        return "{" + elems + "}"
    if ty.kind == "Sum":
        assert ty.sum is not None
        variants = " | ".join(
            f"{v.name if v.name is not None else '_'}({_type_to_string(v.type)})" for v in ty.sum.variants
        )
        return "[" + variants + "]"
    if ty.kind == "Array":
        return f"Array<{_type_to_string(ty.elem)}>"
    if ty.kind == "Ref":
        return f"Ref({ty.ref})"
    return ty.kind


def _param_strings(params: ProductType):
    return [f"{f.name if f.name is not None else '_'}: {_type_to_string(f.type)}" for f in params.elements]


# ---------------------------------------------------------------------------
# `connector` -- full parity (smallest real fixture: 5 tables, 16 reducers,
# 0 procedures)
# ---------------------------------------------------------------------------

_STATUS_ENUM = enum_of("online", "offline", "error", "starting")
_PROTOCOL_ENUM = enum_of("modbus", "mqtt", "opcUa", "lightstreamer")
_ROLE_ENUM = enum_of("reader", "writer")


def _table(name, columns, pk_positions):
    return {
        "source_name": name,
        "product_type_ref": None,  # filled in by _finish_module
        "_row_elements": [field(cname, cty) for cname, cty in columns],
        "primary_key": pk_positions,
    }


def _reducer(name, params, private=False):
    return {
        "source_name": name,
        "params": {"elements": [field(pname, pty) for pname, pty in params]},
        "visibility": {"Private": []} if private else {"ClientCallable": []},
    }


def _procedure(name, params, return_type, private=False):
    return {
        "source_name": name,
        "params": {"elements": [field(pname, pty) for pname, pty in params]},
        "return_type": return_type,
        "visibility": {"Private": []} if private else {"ClientCallable": []},
    }


def _finish_module(tables, reducers, procedures):
    """Assigns each table's row product type a slot in a shared Typespace and
    wires up `product_type_ref`, matching how a real RawModuleDefV10 indexes
    table row types through `AlgebraicTypeRef`s."""
    types = []
    finished_tables = []
    for t in tables:
        idx = len(types)
        types.append(product(t["_row_elements"]))
        finished_tables.append({"source_name": t["source_name"], "product_type_ref": idx, "primary_key": t["primary_key"]})
    return {
        "sections": [
            {"Typespace": {"types": types}},
            {"Tables": finished_tables},
            {"Reducers": reducers},
            {"Procedures": procedures},
        ]
    }


def _build_connector_raw_v10() -> dict:
    tables = [
        _table(
            "connector_instance",
            [
                ("instance_id", scalar("U64")),
                ("connector_identity", IDENTITY),
                ("instance_name", scalar("String")),
                ("status", _STATUS_ENUM),
                ("active_configs", scalar("String")),
                ("binary_version", scalar("String")),
                ("hostname", scalar("String")),
                ("total_readings_sent", scalar("U64")),
                ("total_errors", scalar("U64")),
                ("last_error", scalar("String")),
                ("last_heartbeat_at", TIMESTAMP),
                ("started_at", TIMESTAMP),
            ],
            [0],
        ),
        _table(
            "connector_config",
            [
                ("config_id", scalar("U64")),
                ("name", scalar("String")),
                ("description", scalar("String")),
                ("protocol", _PROTOCOL_ENUM),
                ("config_json", scalar("String")),
                ("enabled", scalar("Bool")),
                ("created_at", TIMESTAMP),
                ("created_by", IDENTITY),
                ("updated_at", TIMESTAMP),
            ],
            [0],
        ),
        _table("module_user", [("identity", IDENTITY), ("role", _ROLE_ENUM)], [0]),
        _table(
            "project_tenant_config",
            [
                ("id", scalar("U32")),
                ("workos_org_id", scalar("String")),
                ("is_public", scalar("Bool")),
                ("configured_at", TIMESTAMP),
            ],
            [0],
        ),
        _table("module_service_config", [("id", scalar("U32")), ("admin_identity", IDENTITY)], [0]),
    ]

    reducers = [
        _reducer(
            "create_connector_config",
            [
                ("name", scalar("String")),
                ("description", scalar("String")),
                ("protocol", _PROTOCOL_ENUM),
                ("config_json", scalar("String")),
                ("enabled", scalar("Bool")),
            ],
        ),
        _reducer("delete_connector_config", [("config_id", scalar("U64"))]),
        _reducer("deregister_connector_instance", []),
        _reducer("get_module_info", []),
        _reducer(
            "heartbeat",
            [
                ("active_configs", scalar("String")),
                ("total_readings_sent", scalar("U64")),
                ("total_errors", scalar("U64")),
                ("last_error", scalar("String")),
            ],
        ),
        _reducer("init", [], private=True),
        _reducer("on_client_connected", [], private=True),
        _reducer("on_client_disconnected", [], private=True),
        _reducer("register_admin_service", []),
        _reducer(
            "register_connector_instance",
            [("instance_name", scalar("String")), ("binary_version", scalar("String")), ("hostname", scalar("String"))],
        ),
        _reducer("remove_connector_instance", [("instance_id", scalar("U64"))]),
        _reducer("remove_module_user", [("target_identity", IDENTITY)]),
        _reducer("set_module_user_role", [("target_identity", IDENTITY), ("role", _ROLE_ENUM)]),
        _reducer("set_project_tenant_config", [("workos_org_id", scalar("String")), ("is_public", scalar("Bool"))]),
        _reducer("transfer_admin_service", [("new_identity", IDENTITY)]),
        _reducer(
            "update_connector_config",
            [
                ("config_id", scalar("U64")),
                ("name", scalar("String")),
                ("description", scalar("String")),
                ("protocol", _PROTOCOL_ENUM),
                ("config_json", scalar("String")),
                ("enabled", scalar("Bool")),
            ],
        ),
    ]

    return _finish_module(tables, reducers, [])


_LIFECYCLE_REDUCER_NAMES = {"init", "on_client_connected", "on_client_disconnected"}


class ConnectorFullParityTests(unittest.TestCase):
    """Full parity check against the real `connector` baseline (16 reducers,
    3 of them lifecycle/private -- see schema.py's docstring on why those are
    excluded from `ModuleSchema.reducers`)."""

    @classmethod
    def setUpClass(cls):
        cls.baseline = _load_baseline("connector")
        cls.parsed = parse_module_def_v10(_build_connector_raw_v10())

    def test_table_count_matches_baseline(self):
        self.assertEqual(set(self.parsed.tables), set(self.baseline["tables"]))

    def test_every_table_columns_and_types_and_pk_match_baseline(self):
        for name, tbl in self.baseline["tables"].items():
            t = self.parsed.table(name)
            self.assertEqual(list(t.columns), [c["name"] for c in tbl["columns"]])
            self.assertEqual([_type_to_string(f.type) for f in t.row_type.elements], [c["type"] for c in tbl["columns"]])
            self.assertEqual(list(t.primary_key), tbl["primaryKey"])

    def test_reducer_count_excludes_lifecycle_reducers(self):
        expected = set(self.baseline["reducers"]) - _LIFECYCLE_REDUCER_NAMES
        self.assertEqual(set(self.parsed.reducers), expected)
        self.assertEqual(len(self.parsed.reducers), 13)

    def test_every_client_callable_reducer_params_match_baseline(self):
        for name, r in self.parsed.reducers.items():
            self.assertEqual(_param_strings(r.params), self.baseline["reducers"][name])

    def test_no_procedures(self):
        self.assertEqual(self.parsed.procedures, {})


# ---------------------------------------------------------------------------
# `simulator` -- partial/subset coverage: ScheduleAt, Option<T> (incl. Option
# of a wrapper type), a 14-variant enum, and a procedure. Not full parity
# (only a subset of simulator.json's 13 tables / 28 reducers is reproduced).
# ---------------------------------------------------------------------------

_DATA_TYPE_ENUM = enum_of(
    "double",
    "float",
    "decimal",
    "byte",
    "short",
    "integer",
    "long",
    "unsignedByte",
    "unsignedShort",
    "unsignedInteger",
    "unsignedLong",
    "bool",
    "string",
    "location",
)


def _build_simulator_subset_raw_v10() -> dict:
    tables = [
        _table(
            "simulation_tick_schedule",
            [
                ("scheduled_id", scalar("U64")),
                ("scheduled_at", SCHEDULE_AT),
                ("simulation_id", scalar("U64")),
                ("config_id", scalar("U64")),
            ],
            [0],
        ),
        _table(
            "active_simulation",
            [
                ("simulation_id", scalar("U64")),
                ("last_error_at", option(TIMESTAMP)),
            ],
            [0],
        ),
    ]

    reducers = [
        _reducer("start_simulation", [("config_id", scalar("U64")), ("interval_ms", scalar("U64")), ("max_iterations", scalar("U64"))]),
    ]

    procedures = [
        _procedure(
            "execute_simulation_tick",
            [
                (
                    "arg",
                    product(
                        [
                            field("scheduled_id", scalar("U64")),
                            field("scheduled_at", SCHEDULE_AT),
                            field("simulation_id", scalar("U64")),
                            field("config_id", scalar("U64")),
                        ]
                    ),
                )
            ],
            product([]),
        )
    ]

    return _finish_module(tables, reducers, procedures)


class SimulatorSubsetTests(unittest.TestCase):
    """Subset cross-check against the real `simulator` baseline, chosen for
    type-shape breadth the connector module doesn't exercise."""

    @classmethod
    def setUpClass(cls):
        cls.baseline = _load_baseline("simulator")
        cls.parsed = parse_module_def_v10(_build_simulator_subset_raw_v10())

    def test_schedule_at_column_matches_baseline_rendering(self):
        t = self.parsed.table("simulation_tick_schedule")
        idx = t.columns.index("scheduled_at")
        rendered = _type_to_string(t.row_type.elements[idx].type)
        self.assertEqual(rendered, self.baseline["tables"]["simulation_tick_schedule"]["columns"][1]["type"])
        self.assertIn("Interval({__time_duration_micros__: I64})", rendered)
        self.assertIn("Time({__timestamp_micros_since_unix_epoch__: I64})", rendered)

    def test_option_of_timestamp_column_matches_baseline(self):
        t = self.parsed.table("active_simulation")
        idx = t.columns.index("last_error_at")
        rendered = _type_to_string(t.row_type.elements[idx].type)
        baseline_col = next(
            c for c in self.baseline["tables"]["active_simulation"]["columns"] if c["name"] == "last_error_at"
        )
        self.assertEqual(rendered, baseline_col["type"])

    def test_procedure_params_and_return_type_match_baseline(self):
        p = self.parsed.procedure("execute_simulation_tick")
        baseline_proc = self.baseline["procedures"]["execute_simulation_tick"]
        self.assertEqual(_param_strings(p.params), baseline_proc["params"])
        self.assertEqual(_type_to_string(p.return_type), baseline_proc["returns"])

    def test_reducer_param_matches_baseline(self):
        r = self.parsed.reducer("start_simulation")
        self.assertEqual(_param_strings(r.params), self.baseline["reducers"]["start_simulation"])

    def test_large_enum_renders_all_fourteen_variants(self):
        # Cross-checks this test's own _DATA_TYPE_ENUM constant (used nowhere
        # else in this subset) against the real baseline's data_type column
        # from the full simulator.json, for 14-variant-enum breadth.
        baseline_col = next(
            c for c in self.baseline["tables"]["simulation_config"]["columns"] if c["name"] == "data_type"
        )
        rendered = _type_to_string(
            parse_module_def_v10(_finish_module([_table("t", [("data_type", _DATA_TYPE_ENUM)], [])], [], []))
            .table("t")
            .row_type.elements[0]
            .type
        )
        self.assertEqual(rendered, baseline_col["type"])


# ---------------------------------------------------------------------------
# Structural parsing edge cases (V10)
# ---------------------------------------------------------------------------


class V10StructuralTests(unittest.TestCase):
    def test_unwraps_extract_schema_style_v10_envelope(self):
        raw = _finish_module([], [], [])
        wrapped = {"V10": raw}
        parsed = parse_module_def_v10(wrapped)
        self.assertEqual(parsed.version, 10)
        self.assertEqual(parsed.tables, {})

    def test_call_name_is_the_canonical_name_from_explicit_names(self):
        # The server converts `usage_v2` to `usage_v_2`, and /call accepts only
        # that canonical name. The attribute keeps the source name.
        raw = _finish_module(
            [], [_reducer("usage_v2", []), _reducer("noop", [])], [_procedure("fetch_v3", [], product([]))]
        )
        raw["sections"].append(
            {
                "ExplicitNames": {
                    "entries": [
                        {"Function": {"source_name": "usage_v2", "canonical_name": "usage_v_2"}},
                        {"Function": {"source_name": "fetch_v3", "canonical_name": "fetch_v_3"}},
                    ]
                }
            }
        )
        parsed = parse_module_def_v10(raw)
        self.assertEqual(parsed.reducers["usage_v2"].name, "usage_v_2")
        self.assertEqual(parsed.procedures["fetch_v3"].name, "fetch_v_3")
        self.assertEqual(parsed.reducers["noop"].name, "noop")

    def test_missing_sections_key_raises(self):
        with self.assertRaises(SchemaParseError):
            parse_module_def_v10({"not_sections": []})

    def test_ref_out_of_range_raises(self):
        raw = {"sections": [{"Typespace": {"types": []}}, {"Tables": [{"source_name": "t", "product_type_ref": 5, "primary_key": []}]}]}
        with self.assertRaises(SchemaParseError):
            parse_module_def_v10(raw)

    def test_table_pointing_at_non_product_type_raises(self):
        raw = {
            "sections": [
                {"Typespace": {"types": [scalar("U32")]}},
                {"Tables": [{"source_name": "t", "product_type_ref": 0, "primary_key": []}]},
            ]
        }
        with self.assertRaises(SchemaParseError):
            parse_module_def_v10(raw)

    def test_malformed_algebraic_type_raises(self):
        raw = {
            "sections": [
                {"Typespace": {"types": [{"NotARealVariant": []}]}},
                {"Tables": [{"source_name": "t", "product_type_ref": 0, "primary_key": []}]},
            ]
        }
        with self.assertRaises(SchemaParseError):
            parse_module_def_v10(raw)

    def test_empty_module_parses_to_empty_schema(self):
        parsed = parse_module_def_v10(_finish_module([], [], []))
        self.assertEqual(parsed.tables, {})
        self.assertEqual(parsed.reducers, {})
        self.assertEqual(parsed.procedures, {})

    def test_sections_may_be_entirely_absent(self):
        # A module with no Procedures section at all (not an empty one).
        parsed = parse_module_def_v10({"sections": [{"Typespace": {"types": []}}]})
        self.assertEqual(parsed.procedures, {})
        self.assertEqual(parsed.tables, {})
        self.assertEqual(parsed.reducers, {})

    def test_sequence_column_detected_for_auto_inc_watch_default(self):
        raw = _finish_module([_table("counters", [("id", scalar("U64")), ("value", scalar("U32"))], [0])], [], [])
        # Wire in a `sequences` entry on column 0 by hand (the _table/_finish_module
        # helpers above don't model sequences -- only tested here).
        raw["sections"][1]["Tables"][0]["sequences"] = [{"column": 0}]
        parsed = parse_module_def_v10(raw)
        t = parsed.table("counters")
        self.assertEqual(t.primary_key, ("id",))
        self.assertIn("id", t.sequence_columns)
        self.assertNotIn("value", t.sequence_columns)


# ---------------------------------------------------------------------------
# fetch_schema: V10 only (mock transport, no live server)
# ---------------------------------------------------------------------------

# The server still serves V9, so a client that retried would quietly get this.
_VALID_V9_BODY = {"typespace": {"types": []}, "tables": []}


class _FakeTransport:
    def __init__(self, v10_raises=None, v10_response=None, v9_response=None):
        self.v10_raises = v10_raises
        self.v10_response = v10_response
        self.v9_response = v9_response
        self.calls = []

    def schema(self, version):
        self.calls.append(version)
        if version == 10:
            if self.v10_raises is not None:
                raise self.v10_raises
            return self.v10_response
        return self.v9_response


class FetchSchemaTests(unittest.TestCase):
    def test_parses_v10(self):
        transport = _FakeTransport(v10_response=_finish_module([], [_reducer("a", [])], []))
        result = fetch_schema(transport)
        self.assertEqual(result.version, 10)
        self.assertIn("a", result.reducers)
        self.assertEqual(transport.calls, [10])

    def test_v10_parse_error_raises_without_trying_another_version(self):
        transport = _FakeTransport(v10_response={"garbage": True}, v9_response=_VALID_V9_BODY)
        with self.assertRaisesRegex(SchemaParseError, "expected a V10 RawModuleDef"):
            fetch_schema(transport)
        self.assertEqual(transport.calls, [10])

    def test_v10_http_error_raises_without_trying_another_version(self):
        transport = _FakeTransport(v10_raises=HttpError(404, "no v10 here"), v9_response=_VALID_V9_BODY)
        with self.assertRaises(HttpError) as caught:
            fetch_schema(transport)
        self.assertEqual(caught.exception.status, 404)
        self.assertEqual(transport.calls, [10])

    def test_non_json_body_raises_schema_parse_error(self):
        resp = requests.Response()
        resp.status_code, resp._content = 200, b"<html>gateway</html>"
        transport = HttpTransport("http://x", "db", get_token=lambda: "user")
        transport._request_with_retry = lambda *a, **kw: resp
        with self.assertRaisesRegex(SchemaParseError, "not JSON"):
            fetch_schema(transport)

    def test_section_of_the_wrong_type_raises_schema_parse_error(self):
        for section in ({"Tables": 5}, {"Reducers": 3}, {"Procedures": 3}, {"ExplicitNames": "x"}):
            with self.subTest(section=section):
                with self.assertRaisesRegex(SchemaParseError, "malformed V10"):
                    fetch_schema(_FakeTransport(v10_response={"sections": [section]}))


if __name__ == "__main__":
    unittest.main()
