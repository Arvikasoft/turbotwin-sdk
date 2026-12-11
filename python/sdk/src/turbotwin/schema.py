"""turbotwin.schema — parses the live ``GET /schema`` module definition
(``RawModuleDefV10``) into ``turbotwin.sats``'s type model
(``AlgebraicType``/``ProductType``/``SumType``/``Typespace``), and exposes
tables/reducers/procedures with resolved parameter types for ``client.py``'s
dynamic proxies.

Ground truth for the wire shape (verified against source, not assumed):
  - ``crates/lib/src/db/raw_def/v10.rs`` — ``RawModuleDefV10`` is a single
    ``sections: Vec<RawModuleDefV10Section>`` field; each section is a Rust
    enum variant (``Typespace(Typespace)``, ``Tables(Vec<RawTableDefV10>)``,
    ``Reducers(...)``, ``Procedures(...)``, ...), which SATS-JSON encodes as a
    single-key tagged object, e.g. ``{"Tables": [...]}``. Sections may appear
    in any order, and an empty/never-used section is *absent* from the list
    entirely (not present-with-an-empty-value).
  - ``crates/sats/src/{algebraic_type,product_type_element,sum_type_variant,
    array_type,typespace,algebraic_type_ref,raw_identifier}.rs`` — confirms
    the meta-schema's own wire shape: ``AlgebraicTypeRef`` and ``RawIdentifier``
    are transparent newtypes (bare ``u32`` / ``str`` on the wire, no wrapper
    object); ``ArrayType`` is transparent over its element type (so
    ``AlgebraicType::Array(ArrayType)`` -> ``{"Array": <elem AlgebraicType>}``,
    not ``{"Array": {"elem_ty": ...}}``); ``ProductTypeElement``/``SumTypeVariant``
    are both ``{name: Option<RawIdentifier>, algebraic_type: AlgebraicType}``
    (so an element's optional name wire-encodes exactly like any other
    ``Option<String>`` — ``{"some": "x"}`` / ``{"none": []}`` — reused here via
    ``sats.decode_value`` rather than re-implemented); ``ProductType.elements``
    and ``SumType.variants`` are the field names holding the element/variant
    lists; ``Typespace.types`` is the field holding the type list.
  - SpacetimeDB's ``crates/client-api/src/routes/database.rs`` (``schema`` handler,
    ~line 522-558) — confirms ``GET /v1/database/{db}/schema?version=10``
    serializes ``RawModuleDefV10`` **directly** (``axum::Json(sats::serde::
    SerdeWrapper(raw))``), i.e. the bare ``{"sections": [...]}`` object, with
    no further envelope.

**Two envelope shapes exist, and only one comes off the wire.**
``spacetimedb-standalone extract-schema`` serializes the *tagged* enum
``RawModuleDef::V10(RawModuleDefV10)``, so its output is wrapped:
``{"V10": {"sections": [...]}}``. The live ``GET /schema?version=10`` HTTP
route serializes the bare ``RawModuleDefV10`` struct directly (see the route
handler citation above) — **not** wrapped. This module targets the live
endpoint, so it parses the **bare** ``{"sections": [...]}`` shape, but
defensively unwraps a ``{"V10": ...}`` envelope too (see
``_unwrap_raw_module_def``) so an ``extract-schema`` capture also works
unmodified. Beware of any schema file that has no ``sections`` key at all:
tooling that renders schemas for human-readable diffing produces summary
shapes (``{columns: [{name, type: "<pretty string>"}], ...}``, reducers as
already-rendered ``"param: Type"`` strings) which look like plausible parser
fixtures and are not.

Design notes:
  - Parsing an ``AlgebraicType`` *descriptor* (this module's job) is a
    different problem than ``sats.py``'s ``encode_value``/``decode_value``
    (which decode a *value* given an already-known ``AlgebraicType``): here,
    the shape being decoded IS the type description, and that meta-schema is
    fixed/hardcoded (never data-dependent), so it's a small hand-written
    recursive-descent parser, not a call into the generic codec. The one place
    this module *does* reuse ``sats.decode_value`` is for a
    ``ProductTypeElement``/``SumTypeVariant``'s own ``name: Option<String>``
    field, which is an ordinary value of a fixed, already-known type.
  - Lifecycle/internal reducers (``init``, ``on_client_connected``, ...) are
    excluded from ``ModuleSchema.reducers``/``.procedures`` when their
    ``visibility`` is ``Private``. This module builds a *callable client
    surface*, so hiding module-internal-only entries is the right default.
  - Filtering fails **open**: if a reducer/procedure's ``visibility`` field
    is missing or an unrecognized shape, it is kept (never hidden) rather
    than risk silently dropping a real, callable entry point.
"""
from __future__ import annotations

import dataclasses
from typing import Any, Dict, FrozenSet, List, Optional, Tuple

import requests

from .exceptions import TurbotwinError
from .http import HttpTransport
from .sats import (
    EMPTY_TYPESPACE,
    AlgebraicType,
    ProductField,
    ProductType,
    SumVariant,
    Typespace,
    decode_value,
)

__all__ = [
    "SchemaParseError",
    "ReducerDef",
    "ProcedureDef",
    "TableDef",
    "ModuleSchema",
    "parse_algebraic_type",
    "parse_product_type",
    "parse_typespace",
    "parse_module_def_v10",
    "fetch_schema",
]


class SchemaParseError(TurbotwinError):
    """Raised on any structural mismatch while parsing a ``/schema`` response.
    Carries a JSON-ish path to the offending node, mirroring ``sats.SatsCodecError``."""

    def __init__(self, path: str, message: str):
        self.path = path
        self.message = message
        super().__init__(f"{path}: {message}")


def _at(path: str, name: str) -> str:
    return f"{path}.{name}"


def _idx(path: str, i: int) -> str:
    return f"{path}[{i}]"


# ---------------------------------------------------------------------------
# AlgebraicType / ProductType / SumType / Typespace — parsed from the wire
# ---------------------------------------------------------------------------

_SCALAR_KINDS = frozenset(
    {
        "Bool",
        "String",
        "I8",
        "U8",
        "I16",
        "U16",
        "I32",
        "U32",
        "I64",
        "U64",
        "I128",
        "U128",
        "I256",
        "U256",
        "F32",
        "F64",
    }
)

_NAME_OPTION_TYPE = AlgebraicType.option(AlgebraicType.string())


def _parse_name(raw: Any, path: str) -> Optional[str]:
    """``Option<RawIdentifier>`` — reuses the generic Option<String> codec
    rather than re-implementing ``{"some": ...}``/``{"none": []}`` handling."""
    try:
        return decode_value(raw, _NAME_OPTION_TYPE, EMPTY_TYPESPACE, path)
    except TurbotwinError as e:
        raise SchemaParseError(path, f"invalid Option<String> name: {e}") from e


def parse_algebraic_type(raw: Any, path: str = "type") -> AlgebraicType:
    """Parse one wire ``AlgebraicType`` descriptor. A meta-schema hand parser
    (see module docstring), not a call into ``sats.decode_value``."""
    if not isinstance(raw, dict) or len(raw) != 1:
        raise SchemaParseError(path, f"expected a single-key {{Variant: payload}} object, got {raw!r}")
    (kind, payload), = raw.items()

    if kind == "Ref":
        if not isinstance(payload, int) or isinstance(payload, bool):
            raise SchemaParseError(_at(path, "Ref"), f"expected an int ref index, got {payload!r}")
        return AlgebraicType.ref(payload)
    if kind == "Sum":
        return AlgebraicType.sum(_parse_variants(payload, _at(path, "Sum")))
    if kind == "Product":
        return AlgebraicType.product(_parse_elements(payload, _at(path, "Product")))
    if kind == "Array":
        return AlgebraicType.array(parse_algebraic_type(payload, _at(path, "Array")))
    if kind in _SCALAR_KINDS:
        return AlgebraicType(kind)
    raise SchemaParseError(path, f"unknown AlgebraicType variant {kind!r}")


def _parse_elements(payload: Any, path: str) -> List[ProductField]:
    if not isinstance(payload, dict) or not isinstance(payload.get("elements"), list):
        raise SchemaParseError(path, f"expected {{'elements': [...]}}, got {payload!r}")
    out: List[ProductField] = []
    for i, e in enumerate(payload["elements"]):
        p = _idx(_at(path, "elements"), i)
        if not isinstance(e, dict):
            raise SchemaParseError(p, f"expected a ProductTypeElement object, got {e!r}")
        name = _parse_name(e.get("name"), _at(p, "name"))
        ty = parse_algebraic_type(e.get("algebraic_type"), _at(p, "algebraic_type"))
        out.append(ProductField(name, ty))
    return out


def _parse_variants(payload: Any, path: str) -> List[SumVariant]:
    if not isinstance(payload, dict) or not isinstance(payload.get("variants"), list):
        raise SchemaParseError(path, f"expected {{'variants': [...]}}, got {payload!r}")
    out: List[SumVariant] = []
    for i, v in enumerate(payload["variants"]):
        p = _idx(_at(path, "variants"), i)
        if not isinstance(v, dict):
            raise SchemaParseError(p, f"expected a SumTypeVariant object, got {v!r}")
        name = _parse_name(v.get("name"), _at(p, "name"))
        ty = parse_algebraic_type(v.get("algebraic_type"), _at(p, "algebraic_type"))
        out.append(SumVariant(name, ty))
    return out


def parse_product_type(payload: Any, path: str = "product") -> ProductType:
    """Parse a bare ``ProductType`` JSON blob (``{"elements": [...]}``) — used
    for reducer/procedure ``params``, and reused as-is by ``client.py`` for a
    ``/sql`` per-statement result's ``schema`` field, which is the exact same
    shape."""
    return ProductType(tuple(_parse_elements(payload, path)))


def parse_typespace(payload: Any, path: str = "typespace") -> Typespace:
    if not isinstance(payload, dict) or not isinstance(payload.get("types"), list):
        raise SchemaParseError(path, f"expected {{'types': [...]}}, got {payload!r}")
    return Typespace(tuple(parse_algebraic_type(t, _idx(path, i)) for i, t in enumerate(payload["types"])))


# ---------------------------------------------------------------------------
# Module-level descriptors
# ---------------------------------------------------------------------------


@dataclasses.dataclass(frozen=True)
class ReducerDef:
    name: str
    params: ProductType


@dataclasses.dataclass(frozen=True)
class ProcedureDef:
    name: str
    params: ProductType
    return_type: AlgebraicType


@dataclasses.dataclass(frozen=True)
class TableDef:
    name: str
    row_type: ProductType
    primary_key: Tuple[str, ...]
    # Column names with an associated sequence (used by watch.py to decide
    # whether a single-column primary key is a safe default high-water
    # cursor -- a PK alone doesn't imply monotonic/auto_inc).
    sequence_columns: FrozenSet[str] = dataclasses.field(default_factory=frozenset)

    @property
    def columns(self) -> Tuple[str, ...]:
        return tuple(f.name for f in self.row_type.elements if f.name is not None)


@dataclasses.dataclass
class ModuleSchema:
    version: int
    typespace: Typespace
    tables: Dict[str, TableDef] = dataclasses.field(default_factory=dict)
    reducers: Dict[str, ReducerDef] = dataclasses.field(default_factory=dict)
    procedures: Dict[str, ProcedureDef] = dataclasses.field(default_factory=dict)

    def table(self, name: str) -> TableDef:
        try:
            return self.tables[name]
        except KeyError:
            raise KeyError(f"no such table {name!r} in the module schema") from None

    def reducer(self, name: str) -> ReducerDef:
        try:
            return self.reducers[name]
        except KeyError:
            raise KeyError(f"no such reducer {name!r} in the module schema") from None

    def procedure(self, name: str) -> ProcedureDef:
        try:
            return self.procedures[name]
        except KeyError:
            raise KeyError(f"no such procedure {name!r} in the module schema") from None


# ---------------------------------------------------------------------------
# V10 parsing
# ---------------------------------------------------------------------------


def _unwrap_raw_module_def(raw: Any) -> Any:
    """Accept both the live endpoint's bare ``{"sections": [...]}`` and the
    ``extract-schema`` CLI's ``{"V10": {...}}``-wrapped
    ``RawModuleDef`` enum (see module docstring's divergence note)."""
    if isinstance(raw, dict) and isinstance(raw.get("V10"), dict):
        return raw["V10"]
    return raw


def _sections_by_tag(sections: Any, path: str = "sections") -> Dict[str, Any]:
    if not isinstance(sections, list):
        raise SchemaParseError(path, f"expected a list of tagged sections, got {sections!r}")
    out: Dict[str, Any] = {}
    for i, s in enumerate(sections):
        if not isinstance(s, dict) or len(s) != 1:
            raise SchemaParseError(_idx(path, i), f"expected a single-key tagged section object, got {s!r}")
        (tag, payload), = s.items()
        out[tag] = payload
    return out


def _is_client_callable(visibility_raw: Any) -> bool:
    """``FunctionVisibility`` is a unit-variant sum: ``{"Private": []}`` or
    ``{"ClientCallable": []}``. Fails open (keeps the entry) on any
    unrecognized shape -- see module docstring."""
    if not isinstance(visibility_raw, dict) or len(visibility_raw) != 1:
        return True
    return "Private" not in visibility_raw


def _build_table_def(
    name: Any,
    product_type_ref: Any,
    primary_key_positions: Any,
    sequences: Any,
    typespace: Typespace,
    path: str,
) -> TableDef:
    if not isinstance(name, str):
        raise SchemaParseError(path, f"expected a string table name, got {name!r}")
    if not isinstance(product_type_ref, int) or isinstance(product_type_ref, bool):
        raise SchemaParseError(_at(path, "product_type_ref"), f"expected an int ref, got {product_type_ref!r}")
    if not (0 <= product_type_ref < len(typespace.types)):
        raise SchemaParseError(
            _at(path, "product_type_ref"),
            f"ref {product_type_ref} out of range for typespace of size {len(typespace.types)}",
        )
    row_ty = typespace.types[product_type_ref]
    if row_ty.kind != "Product":
        raise SchemaParseError(
            _at(path, "product_type_ref"), f"table {name!r}'s row type is not a Product (got {row_ty.kind!r})"
        )
    row_type = row_ty.product
    assert row_type is not None

    def _col_name(pos: Any) -> Optional[str]:
        if not isinstance(pos, int) or isinstance(pos, bool) or not (0 <= pos < len(row_type.elements)):
            return None
        return row_type.elements[pos].name

    pk_names = tuple(n for n in (_col_name(p) for p in (primary_key_positions or [])) if n is not None)

    seq_cols = set()
    for s in sequences or []:
        col = s.get("column") if isinstance(s, dict) else None
        n = _col_name(col)
        if n is not None:
            seq_cols.add(n)

    return TableDef(name=name, row_type=row_type, primary_key=pk_names, sequence_columns=frozenset(seq_cols))


def parse_module_def_v10(raw: Any) -> ModuleSchema:
    """Parse a V10 ``RawModuleDef`` JSON blob (as served by
    ``GET /schema?version=10``, or the ``extract-schema`` CLI's
    ``{"V10": {...}}``-wrapped form) into a ``ModuleSchema``."""
    raw = _unwrap_raw_module_def(raw)
    if not isinstance(raw, dict) or not isinstance(raw.get("sections"), list):
        keys = sorted(raw) if isinstance(raw, dict) else raw
        raise SchemaParseError("root", f"expected a V10 RawModuleDef with a 'sections' list, got keys {keys!r}")
    by_tag = _sections_by_tag(raw["sections"])

    typespace = parse_typespace(by_tag.get("Typespace") or {"types": []})

    # /call takes only the canonical name: the server converts `usage_v2` to
    # `usage_v_2` unless the module names it explicitly. The source name stays the key.
    canonical: Dict[str, str] = {}
    for e in (by_tag.get("ExplicitNames") or {}).get("entries") or []:
        fn = e.get("Function") if isinstance(e, dict) else None
        if isinstance(fn, dict) and isinstance(fn.get("source_name"), str) and isinstance(fn.get("canonical_name"), str):
            canonical[fn["source_name"]] = fn["canonical_name"]

    tables: Dict[str, TableDef] = {}
    for i, t in enumerate(by_tag.get("Tables") or []):
        path = _idx("Tables", i)
        if not isinstance(t, dict):
            raise SchemaParseError(path, f"expected a RawTableDefV10 object, got {t!r}")
        table_def = _build_table_def(
            t.get("source_name"), t.get("product_type_ref"), t.get("primary_key"), t.get("sequences"), typespace, path
        )
        tables[table_def.name] = table_def

    reducers: Dict[str, ReducerDef] = {}
    for i, r in enumerate(by_tag.get("Reducers") or []):
        path = _idx("Reducers", i)
        if not isinstance(r, dict) or not isinstance(r.get("source_name"), str):
            raise SchemaParseError(path, f"expected a RawReducerDefV10 object, got {r!r}")
        if not _is_client_callable(r.get("visibility")):
            continue
        params = parse_product_type(r.get("params") or {"elements": []}, _at(path, "params"))
        reducers[r["source_name"]] = ReducerDef(name=canonical.get(r["source_name"], r["source_name"]), params=params)

    procedures: Dict[str, ProcedureDef] = {}
    for i, p in enumerate(by_tag.get("Procedures") or []):
        path = _idx("Procedures", i)
        if not isinstance(p, dict) or not isinstance(p.get("source_name"), str):
            raise SchemaParseError(path, f"expected a RawProcedureDefV10 object, got {p!r}")
        if not _is_client_callable(p.get("visibility")):
            continue
        params = parse_product_type(p.get("params") or {"elements": []}, _at(path, "params"))
        return_type = parse_algebraic_type(p.get("return_type") or {"Product": {"elements": []}}, _at(path, "return_type"))
        procedures[p["source_name"]] = ProcedureDef(
            name=canonical.get(p["source_name"], p["source_name"]), params=params, return_type=return_type
        )

    return ModuleSchema(version=10, typespace=typespace, tables=tables, reducers=reducers, procedures=procedures)


# ---------------------------------------------------------------------------
# Fetch + parse
# ---------------------------------------------------------------------------


def fetch_schema(transport: HttpTransport) -> ModuleSchema:
    """Fetch and parse ``/schema`` as V10, the only shape modules emit. A failed
    request raises ``HttpError``, a body this parser cannot read raises
    ``SchemaParseError``. The two ``try`` blocks stay apart so that a bug in a
    caller's token callback is not reported as a bad body."""
    try:
        raw = transport.schema(version=10)
    except requests.exceptions.JSONDecodeError as e:
        raise SchemaParseError("root", f"/schema body is not JSON: {e}") from e
    try:
        return parse_module_def_v10(raw)
    except (TypeError, AttributeError) as e:  # a section's payload has the wrong type
        raise SchemaParseError("root", f"malformed V10 RawModuleDef: {e}") from e
