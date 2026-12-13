"""Hermetic tests for turbotwin.resolve -- mocked platform responses (no
live server, no turbotwin-platform connection)."""
import unittest
from unittest import mock

from turbotwin.http import HttpError, ProcedureError
from turbotwin.resolve import (
    OrgResolutionError,
    find_org_by_name,
    get_org_info,
    list_orgs,
    looks_like_workos_org_id,
    mint_via_http,
    resolve_database,
    resolve_module_names,
    resolve_org_only_modules,
    to_org_db_name,
)


class NamingFunctionTests(unittest.TestCase):
    def test_to_org_db_name_slugifies(self):
        self.assertEqual(to_org_db_name("Fortnite Testing"), "fortnite-testing")
        self.assertEqual(to_org_db_name("Acme, Inc."), "acme-inc")
        self.assertEqual(to_org_db_name("  leading/trailing--dashes  "), "leading-trailing-dashes")

    def test_to_org_db_name_idempotent_for_already_valid_slug(self):
        self.assertEqual(to_org_db_name("acme"), "acme")
        self.assertEqual(to_org_db_name("mine-a"), "mine-a")

    def test_resolve_module_names_matches_org_resolver_ts_shape(self):
        names = resolve_module_names("acme", "Mine A")
        self.assertEqual(names.core, "acme-mine-a-core")
        self.assertEqual(names.telemetry, "acme-mine-a-telemetry")
        self.assertEqual(names.memory, "acme-agents")
        self.assertEqual(names.multiplayer, "acme-mp")
        self.assertEqual(names.org, "acme-org")
        self.assertEqual(names.simulator, "acme-mine-a-simulator")
        self.assertEqual(names.connector, "acme-mine-a-connector")
        self.assertEqual(names.asset, "acme-assets")

    def test_resolve_org_only_modules(self):
        names = resolve_org_only_modules("acme")
        self.assertEqual(names.org, "acme-org")
        self.assertEqual(names.multiplayer, "acme-mp")
        self.assertEqual(names.asset, "acme-assets")
        self.assertEqual(names.memory, "acme-agents")
        self.assertIsNone(names.core)

    def test_looks_like_workos_org_id(self):
        self.assertTrue(looks_like_workos_org_id("org_01EXAMPLE0RG1D"))
        self.assertFalse(looks_like_workos_org_id("acme"))
        self.assertFalse(looks_like_workos_org_id("organization"))


def _string_col(name):
    return {"name": {"some": name}, "algebraic_type": {"String": []}}


# The platform module as /schema?version=10 serves it, cut down to list_orgs:
# `-> Option<Vec<OrgRegistry>>`, with OrgRegistry cut down to four columns.
_PLATFORM_SCHEMA = {
    "sections": [
        {"Typespace": {"types": [{"Product": {"elements": [
            _string_col(c) for c in ("display_name", "org_name", "workos_org_id", "stdb_database_name")
        ]}}]}},
        {"Procedures": [{
            "source_name": "list_orgs",
            "params": {"elements": []},
            "return_type": {"Sum": {"variants": [
                {"name": {"some": "some"}, "algebraic_type": {"Array": {"Ref": 0}}},
                {"name": {"some": "none"}, "algebraic_type": {"Product": {"elements": []}}},
            ]}},
            "visibility": {"ClientCallable": []},
        }]},
    ]
}


class _FakePlatformTransport:
    def __init__(self):
        # list_orgs rows; None is what a non-operator token gets.
        self.orgs = None
        self.procedure_result = None
        self.procedure_error = None
        self.sql_queries = []
        self.procedure_calls = []

    def sql(self, query):
        self.sql_queries.append(query)
        raise HttpError(400, "no such table")

    def schema(self, version):
        return _PLATFORM_SCHEMA

    def call_procedure(self, name, args):
        self.procedure_calls.append((name, args))
        if self.procedure_error is not None:
            raise self.procedure_error
        if name == "list_orgs":
            # /call serializes the return value untyped: a sum is [tag, value].
            return [1, []] if self.orgs is None else [0, self.orgs]
        return self.procedure_result


class ListOrgsTests(unittest.TestCase):
    def test_list_orgs_decodes_rows(self):
        # The list_orgs procedure judges this call's token. The all_orgs
        # view it replaces judged the identity's latest connect, any tab's.
        transport = _FakePlatformTransport()
        transport.orgs = [
            ["Acme Corp", "acme", "org_ACME123", "acme-org"],
            ["Contoso", "contoso", "org_CONTOSO1", "contoso-org"],
        ]
        orgs = list_orgs(transport)
        self.assertEqual(len(orgs), 2)
        self.assertEqual(orgs[0]["display_name"], "Acme Corp")
        self.assertEqual(orgs[1]["stdb_database_name"], "contoso-org")
        self.assertEqual(transport.procedure_calls, [("list_orgs", [])])
        self.assertEqual(transport.sql_queries, [])

    def test_list_orgs_empty_for_non_operator_token(self):
        transport = _FakePlatformTransport()
        self.assertEqual(list_orgs(transport), [])
        self.assertEqual(transport.procedure_calls, [("list_orgs", [])])

    def test_find_org_by_name_matches_the_slug_only(self):
        # Display names are not unique, and one org's display name can be
        # another org's slug.
        orgs = [{"display_name": "b", "org_name": "a"}, {"display_name": "Acme Corp", "org_name": "b"}]
        self.assertEqual(find_org_by_name(orgs, "b")["org_name"], "b")
        self.assertIsNone(find_org_by_name(orgs, "Acme Corp"))
        self.assertIsNone(find_org_by_name(orgs, "B"))
        self.assertIsNone(find_org_by_name(orgs, "nope"))


class GetOrgInfoTests(unittest.TestCase):
    def test_extracts_org_name_and_strips_org_suffix_from_db_name(self):
        transport = _FakePlatformTransport()
        transport.procedure_result = {"success": True, "data": {"stdb_database_name": "acme-org", "org_name": "Acme Corp"}}
        info = get_org_info(transport, "org_ACME123")
        self.assertEqual(info, {"org_name": "Acme Corp", "org_db_name": "acme"})
        self.assertEqual(transport.procedure_calls, [("get_org_info", ["org_ACME123"])])

    def test_falls_back_to_derived_name_when_org_name_missing(self):
        transport = _FakePlatformTransport()
        transport.procedure_result = {"data": {"stdb_database_name": "contoso-org"}}
        info = get_org_info(transport, "org_X")
        self.assertEqual(info["org_db_name"], "contoso")
        self.assertEqual(info["org_name"], "contoso")

    def test_falls_back_to_to_org_db_name_when_no_db_name_given(self):
        transport = _FakePlatformTransport()
        transport.procedure_result = {"data": {"name": "Fortnite Testing"}}
        info = get_org_info(transport, "org_X")
        self.assertEqual(info["org_db_name"], "fortnite-testing")

    def test_raises_org_resolution_error_on_procedure_failure(self):
        transport = _FakePlatformTransport()
        transport.procedure_error = ProcedureError("nope")
        with self.assertRaises(OrgResolutionError):
            get_org_info(transport, "org_X")

    def test_raises_org_resolution_error_on_empty_data(self):
        transport = _FakePlatformTransport()
        transport.procedure_result = {"data": {}}
        with self.assertRaises(OrgResolutionError):
            get_org_info(transport, "org_X")


class ResolveDatabaseTests(unittest.TestCase):
    def _patch_transport(self, fake):
        return mock.patch("turbotwin.resolve.HttpTransport", return_value=fake)

    def test_workos_org_id_resolves_via_get_org_info_then_project_core(self):
        fake = _FakePlatformTransport()
        fake.procedure_result = {"data": {"stdb_database_name": "acme-org", "org_name": "Acme"}}
        with self._patch_transport(fake):
            db = resolve_database("https://tt.example.invalid", "org_ACME123", "Mine A", get_token=lambda: "tok")
        self.assertEqual(db, "acme-mine-a-core")

    def test_workos_org_id_without_project_resolves_org_module(self):
        fake = _FakePlatformTransport()
        fake.procedure_result = {"data": {"stdb_database_name": "acme-org", "org_name": "Acme"}}
        with self._patch_transport(fake):
            db = resolve_database("https://tt.example.invalid", "org_ACME123", get_token=lambda: "tok")
        self.assertEqual(db, "acme-org")

    def test_plain_name_matched_against_the_org_registry(self):
        fake = _FakePlatformTransport()
        fake.orgs = [["Acme Corp", "acme", "org_ACME123", "acme-legacy-org"]]
        with self._patch_transport(fake):
            db = resolve_database("https://tt.example.invalid", "acme", "mine-a", get_token=lambda: "tok")
        self.assertEqual(db, "acme-legacy-mine-a-core")

    def test_a_display_name_never_picks_another_orgs_database(self):
        # Org `a` is displayed as "b"; org `b` is the slug asked for.
        fake = _FakePlatformTransport()
        fake.orgs = [["b", "a", "org_A1", "a-org"], ["B", "b", "org_B1", "b-org"]]
        with self._patch_transport(fake):
            db = resolve_database("https://tt.example.invalid", "b", "mine-a", get_token=lambda: "tok")
        self.assertEqual(db, "b-mine-a-core")

    def test_a_display_name_is_not_slugified_onto_another_org(self):
        # Org xs-a is displayed as "XS B", whose slugified form is org xs-b's slug.
        fake = _FakePlatformTransport()
        fake.orgs = [["XS B", "xs-a", "org_A1", "xs-a-org"], ["Other", "xs-b", "org_B1", "xs-b-org"]]
        with self._patch_transport(fake):
            with self.assertRaises(OrgResolutionError):
                resolve_database("s", "XS B", "p", get_token=lambda: "tok")

    def test_a_non_slug_with_an_empty_registry_raises(self):
        fake = _FakePlatformTransport()
        with self._patch_transport(fake):
            with self.assertRaises(OrgResolutionError):
                resolve_database("s", "Acme Corp", "p", get_token=lambda: "tok")

    def test_plain_name_with_no_registry_match_falls_back_to_slug(self):
        fake = _FakePlatformTransport()
        with self._patch_transport(fake):
            db = resolve_database("https://tt.example.invalid", "acme", "mine-a", get_token=lambda: "tok")
        self.assertEqual(db, "acme-mine-a-core")

    def test_plain_name_when_registry_query_itself_fails_falls_back_to_slug(self):
        fake = _FakePlatformTransport()
        with self._patch_transport(fake), mock.patch(
            "turbotwin.resolve.list_orgs", side_effect=HttpError(500, "boom")
        ):
            db = resolve_database("https://tt.example.invalid", "acme", "mine-a", get_token=lambda: "tok")
        self.assertEqual(db, "acme-mine-a-core")

    def test_module_picks_org_or_project_database_by_suffix(self):
        fake = _FakePlatformTransport()
        with self._patch_transport(fake):
            self.assertEqual(resolve_database("s", "acme", module="assets", get_token=lambda: "t"), "acme-assets")
            self.assertEqual(resolve_database("s", "acme", "Mine A", module="assets", get_token=lambda: "t"), "acme-assets")
            self.assertEqual(
                resolve_database("s", "acme", "Mine A", module="telemetry", get_token=lambda: "t"), "acme-mine-a-telemetry"
            )

    def test_bad_module_raises_before_any_lookup(self):
        fake = _FakePlatformTransport()
        with self._patch_transport(fake):
            with self.assertRaises(ValueError):
                resolve_database("s", "acme", module="core", get_token=lambda: "t")  # per-project, no project
            with self.assertRaises(ValueError):
                resolve_database("s", "acme", module="bogus", get_token=lambda: "t")
        self.assertEqual(fake.procedure_calls, [])

    def test_workos_org_id_failure_is_not_silently_reinterpreted_as_a_slug(self):
        fake = _FakePlatformTransport()
        fake.procedure_error = ProcedureError("org not found")
        with self._patch_transport(fake):
            with self.assertRaises(OrgResolutionError):
                # A realistic WorkOS org id (alnum only after `org_` -- no
                # underscores, matching e.g. `org_01EXAMPLE0RG1D`).
                resolve_database("https://tt.example.invalid", "org_DOESNOTEXIST123", "mine-a", get_token=lambda: "tok")


class MintViaHttpTests(unittest.TestCase):
    def test_mints_on_the_org_db_with_positional_args(self):
        fake = _FakePlatformTransport()
        fake.procedure_result = {"success": True, "data": {"token": "scoped"}}
        with mock.patch("turbotwin.resolve.HttpTransport", return_value=fake) as ctor:
            mint = mint_via_http("https://s", "acme-org", get_token=lambda: "user")
            self.assertEqual(mint("acme-mine-a-core", "read"), "scoped")
        self.assertEqual(ctor.call_args.args[:2], ("https://s", "acme-org"))
        self.assertEqual(fake.procedure_calls, [("mint_db_token", ["acme-mine-a-core", "read"])])

    def test_envelope_without_token_raises(self):
        fake = _FakePlatformTransport()
        fake.procedure_result = {"success": True, "data": {}}
        with mock.patch("turbotwin.resolve.HttpTransport", return_value=fake):
            with self.assertRaises(ProcedureError):
                mint_via_http("https://s", "acme-org", get_token=lambda: "user")("db", "read")


if __name__ == "__main__":
    unittest.main()
