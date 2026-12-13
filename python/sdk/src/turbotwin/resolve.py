"""turbotwin.resolve — org/project -> database-name resolution against the
``turbotwin-platform`` control-plane module. The same naming rules and lookups
the TurboTwin MCP server uses, over plain HTTP.

Database naming convention:

| Pattern | Example |
|---|---|
| ``turbotwin-platform`` / ``turbotwin-launcher`` | Global modules |
| ``{org}-org``, ``{org}-mp``, ``{org}-assets``, ``{org}-agents`` | Per-org shared modules |
| ``{org}-{project}-core``, ``-telemetry``, ``-simulator``, ``-connector`` | Per-project modules |

How ``connect(org=..., project=...)`` finds the org:

  - The naming functions (``to_org_db_name``, ``resolve_module_names``,
    ``resolve_org_only_modules``) are pure string manipulation.
  - The lookups are two platform procedures, each one plain ``POST /call``
    against ``turbotwin-platform``, resolved once when ``connect()`` runs
    (no WebSocket, no session state): ``get_org_info`` (keyed by a WorkOS
    org id) and ``list_orgs`` (the org registry, used to match an org slug).
  - ``get_org_info``'s call args are **positional** (``[org_id]``). That is
    the ``/call`` route's own convention (see ``sats.encode_call_args``),
    not a ``turbotwin.schema``-driven kwarg encoding: the database to
    connect to is resolved before any module schema has been fetched.
  - The org registry is restricted: for most tokens ``list_orgs`` returns an
    empty list, by design. So when the registry comes back empty or cannot
    be read, the given ``org=`` string is taken as the database-name slug,
    and this raises unless it already is one (a display name is never
    slugified into a guess). A non-empty registry with no exact slug match
    raises. A string that looks like a WorkOS org id (``org_XXXXXXXX...``) is
    never reinterpreted as a slug: if ``get_org_info`` fails for one, that is
    a real error (bad id or no access).
"""
from __future__ import annotations

import dataclasses
import re
from typing import Callable, Dict, List, Optional

from . import sats
from . import schema as schema_module
from .exceptions import TurbotwinError
from .http import HttpError, HttpTransport, ProcedureError

__all__ = [
    "OrgResolutionError",
    "ModuleNames",
    "to_org_db_name",
    "resolve_module_names",
    "resolve_org_only_modules",
    "list_orgs",
    "find_org_by_name",
    "get_org_info",
    "resolve_database",
    "mint_via_http",
    "PLATFORM_DB_DEFAULT",
    "ORG_MODULES",
    "PROJECT_MODULES",
]

PLATFORM_DB_DEFAULT = "turbotwin-platform"

# Database-name suffixes from the naming table above: `{org}-{suffix}` for the
# per-org modules, `{org}-{project}-{suffix}` for the per-project ones.
ORG_MODULES = ("org", "mp", "assets", "agents")
PROJECT_MODULES = ("core", "telemetry", "simulator", "connector")

# WorkOS organization ids are `org_` followed by letters and digits -- used to
# decide whether `org=` should go through get_org_info or the name-lookup path.
_WORKOS_ORG_ID_RE = re.compile(r"^org_[A-Za-z0-9]+$")


class OrgResolutionError(TurbotwinError):
    """Raised when an ``org=``/``project=`` pair could not be resolved to a
    database name."""


def looks_like_workos_org_id(value: str) -> bool:
    return bool(_WORKOS_ORG_ID_RE.match(value))


# ---------------------------------------------------------------------------
# Pure naming functions (the same rules the MCP server uses)
# ---------------------------------------------------------------------------

_SLUG_RUN_RE = re.compile(r"[^a-z0-9]+")


def to_org_db_name(org_name: str) -> str:
    """Org name to database slug: lowercase, each run of
    non-alphanumeric characters collapses to one hyphen, leading/trailing
    hyphens trimmed. Idempotent for an already-valid slug."""
    slug = _SLUG_RUN_RE.sub("-", org_name.lower())
    return slug.strip("-")


@dataclasses.dataclass(frozen=True)
class ModuleNames:
    """Database names for one org (and project). Fields not resolved
    for the current call (e.g. project-scoped names when only an org was
    given) stay ``None``."""

    core: Optional[str] = None
    telemetry: Optional[str] = None
    memory: Optional[str] = None
    multiplayer: Optional[str] = None
    org: Optional[str] = None
    simulator: Optional[str] = None
    connector: Optional[str] = None
    asset: Optional[str] = None


def resolve_module_names(org_slug: str, project_name: str) -> ModuleNames:
    """Database names for a project's modules plus its org's shared ones.

    Names every module whether it exists or not: a new project has only core,
    and telemetry, simulator and connector exist once an org admin deploys them."""
    project = to_org_db_name(project_name)
    return dataclasses.replace(
        resolve_org_only_modules(org_slug),
        core=f"{org_slug}-{project}-core",
        telemetry=f"{org_slug}-{project}-telemetry",
        simulator=f"{org_slug}-{project}-simulator",
        connector=f"{org_slug}-{project}-connector",
    )


def resolve_org_only_modules(org_slug: str) -> ModuleNames:
    """Database names for the org-level modules only (before a project is
    selected)."""
    return ModuleNames(
        org=f"{org_slug}-org",
        multiplayer=f"{org_slug}-mp",
        asset=f"{org_slug}-assets",
        memory=f"{org_slug}-agents",
    )


# ---------------------------------------------------------------------------
# Platform control-plane lookups
# ---------------------------------------------------------------------------


def list_orgs(platform_transport: HttpTransport) -> List[dict]:
    """Call the platform's ``list_orgs`` procedure. The registry is
    restricted: for most tokens an **empty list is the correct, secure
    answer**, not a bug -- ``resolve_database``
    treats that as "no match" and falls back accordingly rather than erroring.
    ``/call`` serializes the return value untyped (positional rows), so it is
    decoded against the procedure's declared return type from ``/schema``."""
    result = platform_transport.call_procedure("list_orgs", [])
    module = schema_module.fetch_schema(platform_transport)
    return sats.decode_value(result, module.procedure("list_orgs").return_type, module.typespace) or []


def find_org_by_name(orgs: List[dict], name: str) -> Optional[dict]:
    """The registry row whose org slug (``org_name``) is exactly ``name``.
    The slug is unique in the registry. A display name is not, and one org's
    display name can be another org's slug, so it is never matched."""
    return next((o for o in orgs if o.get("org_name") == name), None)


_TRAILING_ORG_SUFFIX_RE = re.compile(r"-org$")


def get_org_info(platform_transport: HttpTransport, org_id: str) -> Dict[str, str]:
    """A ``get_org_info`` procedure call with a positional ``[org_id]`` args
    array. ``http.py``'s transport already double-decodes the JSON-string
    procedure envelope; this unwraps ``data`` (when present) and extracts
    ``stdb_database_name`` or ``org_name``/``name``, stripping the ``-org``
    suffix from a returned database name."""
    try:
        result = platform_transport.call_procedure("get_org_info", [org_id])
    except ProcedureError as e:
        raise OrgResolutionError(
            f"get_org_info({org_id!r}) failed: {e}. The platform answers only the org of a WorkOS "
            "login token. With a service token, pass the org slug (org=\"acme\") instead."
        ) from e
    except HttpError as e:
        raise OrgResolutionError(f"get_org_info({org_id!r}) failed: {e}") from e

    data = result.get("data", result) if isinstance(result, dict) else result
    if not isinstance(data, dict):
        raise OrgResolutionError(f"get_org_info({org_id!r}) returned an unexpected shape: {result!r}")

    org_db_name = data.get("stdb_database_name")
    org_name = data.get("org_name") or data.get("name")
    if not org_db_name and not org_name:
        raise OrgResolutionError(
            f"get_org_info({org_id!r}) returned neither stdb_database_name nor org_name/name: {data!r}"
        )

    if org_db_name:
        stripped = _TRAILING_ORG_SUFFIX_RE.sub("", org_db_name)
        return {"org_name": org_name or stripped, "org_db_name": stripped}

    assert org_name
    return {"org_name": org_name, "org_db_name": to_org_db_name(org_name)}


def resolve_database(
    server: str,
    org: str,
    project: Optional[str] = None,
    *,
    get_token: Callable[[], Optional[str]],
    platform_db: str = PLATFORM_DB_DEFAULT,
    module: Optional[str] = None,
) -> str:
    """Resolve ``org=``/``project=`` to a concrete database name via the
    ``{platform_db}`` control plane. Returns the project's ``core`` database
    when ``project`` is given, else the org's own ``{slug}-org`` module.
    ``module`` picks another database by its name suffix: one of
    ``ORG_MODULES`` (``"assets"`` -> ``{slug}-assets``) or ``PROJECT_MODULES``
    (``"telemetry"`` -> ``{slug}-{project}-telemetry``, needs ``project``).

    Resolution order for ``org`` (see module docstring for the full
    rationale):
      1. Looks like a WorkOS org id (``org_...``) -> ``get_org_info``.
      2. Else, an exact slug (``org_name``) match against the platform's
         ``list_orgs`` registry. Never a display name.
      3. Else, if the registry came back empty (the usual case) or
         could not be read, ``org`` itself is the slug. It must already be
         one (``to_org_db_name(org) == org``), or this raises.
      4. Else (a non-empty registry with no exact slug) raise "not found".
    """
    if module is None:
        module = "core" if project else "org"
    if module not in ORG_MODULES + PROJECT_MODULES:
        raise ValueError(f"unknown module {module!r}; expected one of {ORG_MODULES + PROJECT_MODULES}")
    if module in PROJECT_MODULES and not project:
        raise ValueError(f"module {module!r} is per-project: pass project=...")

    platform_transport = HttpTransport(server, platform_db, get_token=get_token)

    if looks_like_workos_org_id(org):
        info = get_org_info(platform_transport, org)
        org_slug = info["org_db_name"]
    else:
        try:
            orgs = list_orgs(platform_transport)
        except TurbotwinError:  # HTTP, procedure, /schema or decode failure
            orgs = []
        match = find_org_by_name(orgs, org)
        if match is not None:
            db_name = match.get("stdb_database_name") or match.get("org_name")
            org_slug = to_org_db_name(_TRAILING_ORG_SUFFIX_RE.sub("", db_name)) if db_name else to_org_db_name(org)
        elif orgs or to_org_db_name(org) != org:
            # A non-empty registry with no exact slug has no such org, and a
            # string that is not a slug would be a guess from a name.
            raise OrgResolutionError(f"no org with slug {org!r}: pass the org slug or the WorkOS org id")
        else:
            org_slug = org

    if module in PROJECT_MODULES:
        return f"{org_slug}-{to_org_db_name(project)}-{module}"  # type: ignore[arg-type]
    return f"{org_slug}-{module}"


def mint_via_http(server: str, org_db: str, get_token: Callable[[], Optional[str]]) -> Callable[[str, str], str]:
    """A ``scoped_token_fn`` for ``connect()``: mints a short-lived ``/sql``
    token for one database through ``{org}-org``'s ``mint_db_token`` over
    HTTP ``/call`` with the caller's own bearer (as the TypeScript SDK
    does). The cloud's claims gate refuses ``/sql`` without one.
    The minted token is a fresh identity, so it reads public tables, not the
    caller's sender-filtered ``my_*`` views. Mints on every call: the
    transport caches the token per scope until shortly before it expires."""
    org_transport = HttpTransport(server, org_db, get_token=get_token)

    def mint(db: str, scope: str) -> str:
        result = org_transport.call_procedure("mint_db_token", [db, scope])
        token = result.get("data", {}).get("token") if isinstance(result, dict) else None
        if not token:
            raise ProcedureError(f"mint_db_token({db!r}, {scope!r}) returned no token", data=result)
        return token

    return mint
