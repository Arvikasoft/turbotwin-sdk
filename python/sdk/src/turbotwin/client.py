"""turbotwin.client — the dynamic client surface: ``connect()``, ``Connection``,
and the ``reducers.<name>()``/``procedures.<name>()`` proxies synthesized from
a live module schema.

Design decisions:

  - **Kwargs validation reuses ``inspect.Signature.bind``.** Each synthesized
    callable carries a real ``inspect.Signature`` (keyword-only parameters,
    one per schema param, in schema order) built from the parsed schema.
    Calling ``sig.bind(**kwargs)`` before touching the wire gets a *bona fide*
    Python ``TypeError`` naming the bad/missing argument for free -- the exact
    same error shape a hand-written function would raise for a wrong keyword
    call -- rather than reimplementing that check. ``sats.encode_call_args``
    would also reject a bad kwargs dict, but with a ``SatsCodecError`` (a
    `TurbotwinError`, not a `TypeError`); this module's contract is
    specifically a `TypeError`, mirroring ordinary Python calling convention,
    so the signature-bind check runs first.
  - **``help(conn.reducers.create_twin)`` shows a schema-derived signature**
    because ``__signature__`` is set on the generated callable (what
    ``inspect.signature()``/``help()`` read); each parameter's ``annotation``
    is a short human-readable type name (``str``, ``int``, ``Optional[str]``,
    ...) from a purpose-built renderer rather than a byte-exact structural
    one -- ``help()`` output is for a human skimming a docstring, not for
    diffing.
  - **Procedures**: ``http.py``'s ``HttpTransport.call()`` already handles the
    JSON-string envelope double-decode and raises ``ProcedureError`` for a
    ``success: false`` payload (see that module). This layer adds exactly one
    thing on top: when the (already-decoded) result is a
    ``{"success": true, "data": ...}`` dict, unwrap it to just ``data``. A
    procedure that doesn't use that envelope convention (e.g. a bare
    string/number/struct return) passes through unchanged. Deliberately NOT
    re-run through ``sats.decode_value`` against the procedure's declared
    ``return_type``: many procedures are declared to return a plain ``String``
    whose *contents* are an ad-hoc JSON envelope opaque to SATS typing --
    forcing a second decode pass against ``return_type`` would be wrong for
    exactly those procedures, and right only for others, with no reliable way
    to tell them apart from the schema alone.
  - **``Rows`` from ``/sql``**: each per-statement result carries its own
    ``schema`` field (verified in ``http.py``'s existing test mock and this
    package's own transport tests: ``{"schema": {"elements": [...]}, "rows":
    [...], ...}``) -- the *exact* ``ProductType`` JSON shape ``schema.py``
    already knows how to parse, so ``schema.parse_product_type`` is reused
    as-is rather than duplicated. Rows across every statement in a
    (potentially multi-statement) SQL body are decoded and concatenated in
    order; ``Rows.columns`` reflects the first statement's column names (the
    common case is one `SELECT`). Ref-typed columns are resolved against the
    *connection's module* typespace, the only typespace available at this
    layer.
"""
from __future__ import annotations

import inspect
import keyword
import os
from typing import Any, Callable, Dict, Iterator, List, Optional

from . import resolve as resolve_module
from . import sats
from . import schema as schema_module
from . import watch as watch_module
from .auth import get_access_token
from .http import HttpTransport
from .schema import ModuleSchema, ProcedureDef, ReducerDef

__all__ = ["Connection", "Rows", "connect"]


# ---------------------------------------------------------------------------
# Short, human-readable type names for synthesized signatures/docstrings
# ---------------------------------------------------------------------------


def _is_option(ty: sats.AlgebraicType) -> Optional[sats.AlgebraicType]:
    if ty.kind != "Sum" or ty.sum is None or len(ty.sum.variants) != 2:
        return None
    a, b = ty.sum.variants
    if a.name == "some" and b.name == "none":
        return a.type
    return None


def _type_repr(ty: sats.AlgebraicType) -> str:
    """A short type name for a synthesized parameter's ``annotation`` /
    docstring -- not a full structural renderer; nested/compound shapes
    collapse to ``dict``/``list`` since ``help()`` just needs something a
    human can skim."""
    if ty.kind == "Product" and ty.product is not None:
        wrapper = sats.product_wrapper_kind(ty.product)
        if wrapper == "identity":
            return "Identity"
        if wrapper == "connection_id":
            return "ConnectionId"
        if wrapper == "timestamp":
            return "datetime"
        if wrapper == "time_duration":
            return "timedelta"
        return "dict" if ty.product.elements else "None"
    if ty.kind == "Sum":
        assert ty.sum is not None
        inner = _is_option(ty)
        if inner is not None:
            return f"Optional[{_type_repr(inner)}]"
        return "dict"
    if ty.kind == "Ref":
        return "Any"
    if ty.kind == "Array":
        return "bytes" if ty.is_bytes() else "list"
    if ty.kind == "String":
        return "str"
    if ty.kind == "Bool":
        return "bool"
    if ty.kind in ("F32", "F64"):
        return "float"
    return "int"


# ---------------------------------------------------------------------------
# Reducer / procedure proxy synthesis
# ---------------------------------------------------------------------------


def _py_name(name: str) -> str:
    """A schema param named like a Python keyword (core's `from`) takes a trailing `_`."""
    return name + "_" if keyword.iskeyword(name) else name


def _wire_kwargs(params: sats.ProductType, kwargs: Dict[str, Any]) -> Dict[str, Any]:
    renamed = {_py_name(f.name): f.name for f in params.elements if f.name and keyword.iskeyword(f.name)}
    return {renamed.get(k, k): v for k, v in kwargs.items()}


def _build_signature(params: sats.ProductType) -> inspect.Signature:
    parameters = []
    for i, f in enumerate(params.elements):
        pname = _py_name(f.name or f"arg{i}")
        parameters.append(
            inspect.Parameter(pname, inspect.Parameter.KEYWORD_ONLY, annotation=_type_repr(f.type))
        )
    return inspect.Signature(parameters)


def _signature_str(sig: inspect.Signature) -> str:
    return ", ".join(f"{p.name}: {p.annotation}" for p in sig.parameters.values())


def _make_reducer_proxy(transport: HttpTransport, typespace: sats.Typespace, reducer: ReducerDef) -> Callable[..., None]:
    sig = _build_signature(reducer.params)

    def _call(**kwargs: Any) -> None:
        sig.bind(**kwargs)  # Python TypeError naming the bad/missing kwarg, before the wire
        args = sats.encode_call_args(_wire_kwargs(reducer.params, kwargs), reducer.params, typespace)
        transport.call_reducer(reducer.name, args)
        return None

    _call.__name__ = reducer.name
    _call.__qualname__ = f"reducers.{reducer.name}"
    _call.__signature__ = sig
    _call.__doc__ = (
        f"Reducer `{reducer.name}({_signature_str(sig)})`.\n\n"
        "Synthesized from the live module schema (turbotwin.schema). Returns "
        "None on success; raises turbotwin.http.ReducerError (HTTP 530) if "
        "the reducer aborted. A 200 response does not by itself prove the "
        "reducer had an effect -- read back with conn.sql() to confirm a "
        "write."
    )
    return _call


def _make_procedure_proxy(transport: HttpTransport, typespace: sats.Typespace, proc: ProcedureDef) -> Callable[..., Any]:
    sig = _build_signature(proc.params)

    def _call(**kwargs: Any) -> Any:
        sig.bind(**kwargs)
        args = sats.encode_call_args(_wire_kwargs(proc.params, kwargs), proc.params, typespace)
        result = transport.call_procedure(proc.name, args)
        if isinstance(result, dict) and result.get("success") is True and "data" in result:
            return result["data"]
        return result

    _call.__name__ = proc.name
    _call.__qualname__ = f"procedures.{proc.name}"
    _call.__signature__ = sig
    _call.__doc__ = (
        f"Procedure `{proc.name}({_signature_str(sig)}) -> {_type_repr(proc.return_type)}`.\n\n"
        "Synthesized from the live module schema (turbotwin.schema). "
        "turbotwin.http already double-decodes the JSON-string envelope and "
        "raises turbotwin.http.ProcedureError for a `success: false` payload; "
        'this wrapper additionally unwraps a `{"success": true, "data": ...}` '
        "envelope down to just `data` when the procedure uses that convention."
    )
    return _call


class _Namespace:
    """Attribute-style access to synthesized callables (``conn.reducers.create_twin(...)``),
    with dict-like fallback (``conn.reducers["create_twin"]``, ``in``, ``iter``,
    ``len``) for completeness -- SATS source names are free-form strings, not
    guaranteed to be valid Python identifiers, even though every reducer/procedure
    name seen in this codebase so far is snake_case and identifier-safe."""

    def __init__(self, entries: Dict[str, Callable[..., Any]], kind: str):
        self._entries = entries
        self._kind = kind
        for name, fn in entries.items():
            if name.isidentifier():
                setattr(self, name, fn)

    def __getitem__(self, name: str) -> Callable[..., Any]:
        try:
            return self._entries[name]
        except KeyError:
            raise KeyError(f"no such {self._kind} {name!r}") from None

    def __contains__(self, name: str) -> bool:
        return name in self._entries

    def __iter__(self):
        return iter(self._entries)

    def __len__(self) -> int:
        return len(self._entries)

    def __dir__(self):
        return sorted(set(self._entries) | set(super().__dir__()))

    def __repr__(self) -> str:
        return f"<{self._kind}s: {', '.join(sorted(self._entries))}>"


# ---------------------------------------------------------------------------
# Rows
# ---------------------------------------------------------------------------


class Rows:
    """The decoded result of ``Connection.sql()``: list-of-dicts semantics
    (iterable, ``len()``, indexable), with an optional ``.to_pandas()`` behind
    the ``pandas`` extra. See the module docstring for the multi-statement /
    column-naming convention."""

    def __init__(self, rows: List[dict], columns: List[str], raw: list):
        self._rows = rows
        self.columns = columns
        self.raw = raw

    def __len__(self) -> int:
        return len(self._rows)

    def __iter__(self) -> Iterator[dict]:
        return iter(self._rows)

    def __getitem__(self, index):
        return self._rows[index]

    def __eq__(self, other: object) -> bool:
        if isinstance(other, Rows):
            return self._rows == other._rows
        if isinstance(other, list):
            return self._rows == other
        return NotImplemented

    def __repr__(self) -> str:
        return f"<Rows: {len(self._rows)} row(s), columns={self.columns}>"

    def to_pandas(self):
        """Requires the optional ``pandas`` extra (``pip install turbotwin[pandas]``)."""
        try:
            import pandas as pd
        except ImportError as e:
            raise ImportError(
                "Rows.to_pandas() requires pandas, which is not installed. "
                "Install with: pip install turbotwin[pandas]"
            ) from e
        return pd.DataFrame(self._rows, columns=self.columns or None)


# ---------------------------------------------------------------------------
# Connection
# ---------------------------------------------------------------------------


class Connection:
    """A live connection to one SpacetimeDB database over its HTTP API, with
    ``reducers``/``procedures`` proxies synthesized from ``/schema``."""

    def __init__(self, transport: HttpTransport, module_schema: ModuleSchema):
        self._transport = transport
        self._schema = module_schema
        self.reducers: _Namespace
        self.procedures: _Namespace
        self._rebuild_proxies()

    def _rebuild_proxies(self) -> None:
        ts = self._schema.typespace
        self.reducers = _Namespace(
            {name: _make_reducer_proxy(self._transport, ts, r) for name, r in self._schema.reducers.items()},
            "reducer",
        )
        self.procedures = _Namespace(
            {name: _make_procedure_proxy(self._transport, ts, p) for name, p in self._schema.procedures.items()},
            "procedure",
        )

    @property
    def database(self) -> str:
        return self._transport.database

    @property
    def schema(self) -> ModuleSchema:
        return self._schema

    def refresh_schema(self) -> None:
        """Re-fetch ``/schema`` and rebuild the reducers/procedures proxies --
        useful in a long-lived process after a module republish changes
        reducer/procedure signatures."""
        self._schema = schema_module.fetch_schema(self._transport)
        self._rebuild_proxies()

    def sql(self, query: str) -> Rows:
        """Run (possibly temporal) SQL via ``POST /sql`` and decode the result.
        Temporal syntax (``AS OF``, ``BETWEEN ... SAMPLE``, ``EVERY``, ...)
        passes through unchanged -- the HTTP path has no special framing
        requirement, unlike the WebSocket SDKs' ``sqlTemporal()``."""
        stmt_results = self._transport.sql(query)
        rows: List[dict] = []
        columns: List[str] = []
        for i, stmt in enumerate(stmt_results):
            row_type = schema_module.parse_product_type(stmt.get("schema") or {"elements": []}, f"sql_result[{i}].schema")
            if i == 0:
                columns = [f.name if f.name is not None else f"#{j}" for j, f in enumerate(row_type.elements)]
            for row in stmt.get("rows", []):
                rows.append(sats.decode_sql_row(row, row_type, self._schema.typespace, f"sql_result[{i}].row"))
        return Rows(rows, columns, stmt_results)

    def watch(self, table: str, poll: float = 2.0, cursor: Optional[str] = None) -> Iterator[dict]:
        """Poll ``table`` for new rows -- see ``turbotwin.watch`` for the full
        cursor/backoff/energy-cap contract."""
        return watch_module.watch(self, table, poll=poll, cursor=cursor)

    def __repr__(self) -> str:
        return (
            f"<Connection database={self._transport.database!r} "
            f"reducers={len(self._schema.reducers)} procedures={len(self._schema.procedures)} "
            f"tables={len(self._schema.tables)}>"
        )


def connect(
    database: Optional[str] = None,
    server: Optional[str] = None,
    *,
    org: Optional[str] = None,
    project: Optional[str] = None,
    module: Optional[str] = None,
    token: Optional[str] = None,
    get_token: Optional[Callable[[], Optional[str]]] = None,
    client_id: Optional[str] = None,
    scoped_token_fn: Optional[Callable[[str, str], str]] = None,
) -> Connection:
    """Connect to a TurboTwin database over its HTTP API and fetch its schema.

    Two forms:
      - ``connect(database="acme-mine-a-core")`` -- direct, no resolution.
      - ``connect(org="acme", project="mine-a")`` -- resolves the database
        name via ``turbotwin.resolve`` (the ``turbotwin-platform`` control
        plane), per the database naming convention documented there. Omitting
        ``project`` resolves to the org's own ``{org}-org`` module instead of
        a project's ``-core`` database. ``module=`` picks another database
        of that org/project by suffix, e.g. ``connect(org="acme",
        module="assets")`` -> ``acme-assets`` (see ``resolve_database``).

    ``server`` is your instance's URL, e.g. ``https://<your-instance>``. It is
    required: pass it, or set the ``TT_SERVER`` environment variable. There is
    no default server; ``connect()`` raises ``TypeError`` when neither is set.

    Auth: ``get_token`` (a zero-arg callable returning a bearer token, or
    None) takes priority; else ``token`` (a fixed string, mainly for
    ``TT_TOKEN``-style scripts/tests); else ``turbotwin.auth.get_access_token``
    (the full env/cache/refresh ladder), optionally pinned to a specific
    WorkOS ``client_id``.

    ``scoped_token_fn(db, scope)`` is optional: when given, ``/sql`` and
    ``/schema`` bear a short-lived scoped token instead of ``TT_TOKEN`` (see
    ``turbotwin.http.HttpTransport``). ``/call`` always keeps the caller's own
    token.
    """
    server = server or os.environ.get("TT_SERVER")
    if database is not None and (org is not None or project is not None or module is not None):
        raise TypeError("connect() takes either database=... or org=[project=..., module=...], not both")
    if database is None and org is None:
        raise TypeError(
            "connect() requires either database=... or org=... (optionally with project=...)."
        )
    if not server:
        raise TypeError(
            "connect() requires a server: pass server=... or set TT_SERVER to your "
            "instance URL, e.g. https://<your-instance>."
        )

    if get_token is None:
        if token is not None:
            fixed_token = token
            get_token = lambda: fixed_token  # noqa: E731
        else:
            get_token = lambda: get_access_token(client_id)  # noqa: E731

    if database is None:
        assert org is not None
        database = resolve_module.resolve_database(server, org, project, get_token=get_token, module=module)

    transport = HttpTransport(server, database, get_token=get_token, scoped_token_fn=scoped_token_fn)
    module_schema = schema_module.fetch_schema(transport)
    return Connection(transport, module_schema)
