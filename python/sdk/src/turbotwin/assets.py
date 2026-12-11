"""turbotwin.assets — the asset round trip over HTTP: upload a file as a
published rendition version, download it back, and start cloud processing
(LOD bake, mesh tiling, conversion).

Every function takes a ``Connection`` to the org's asset database
(``turbotwin.connect(org="acme", module="assets")`` -> ``acme-assets``).

The reducer/procedure chain is the one the TurboTwin MCP server
drives over WebSocket: create_asset -> create_rendition ->
create_rendition_version -> get_asset_upload_url -> blob PUT ->
register_file -> finalize_publish. What differs comes from HTTP:

  - **Ids are read back through procedures, not awaited.** The asset
    reducers report new ids on ``*_event`` tables, which are transient and
    never reach ``/sql``. Renditions / versions / files are read back with
    ``get_asset_detail``; a new asset's id with ``admin_list_assets``
    (Admin/Uploader). Domain failures (name taken, not Draft, bad blob path)
    also live only on those event rows, so a reducer that returned 200 but
    wrote nothing is caught by the read-back and raised as ``AssetError``.
  - **No ``/sql`` on the cloud.** The claims gate refuses ``/sql`` with the
    caller's own token (HTTP 403),
    and a ``mint_db_token`` token is a fresh identity, so the sender-filtered
    ``my_*`` views return nothing for it. Hence: a NEW asset needs the
    Admin/Uploader role; a scope writer passes the ``asset_id`` of an asset made in
    the portal. And there is no ingestion status read here at all: the only
    reader is the ``my_asset_ingestion_requests`` view (the table is private),
    which only a WebSocket client (the MCP ``ingestion_status`` tool) sees.
  - **Owned blob paths.** ``get_asset_upload_url`` returns the database's
    ``blob_owner``; when it is set the file is re-presigned under
    ``{owner}/whole/...`` (the asset module's writer contract).
  - **Referenced blobs are not uploaded again.** For a path that a row of
    the module references (a file, a thumbnail or a tiles mirror) the module
    answers ``exists: true`` and no ``url`` (an Admin or Uploader is
    always given a URL). Blob paths are content-addressed, so the stored blob
    is the bytes about to be sent: the PUT is skipped and the file is
    registered with the answer's ``blob_path``.

HTTP ``/call`` runs reducers and procedures as the bearer's identity
(SpacetimeDB's ``crates/client-api/src/routes/database.rs`` ``call``: ``caller_identity
= auth.claims.identity`` for both ``call_reducer`` and ``call_procedure``), so
the sender-gated procedures (presigns, ``get_asset_detail``,
``admin_list_assets``, ``request_asset_ingestion``) work here; their "invoke
over WS" doc comments predate that.

Blob hashing is BLAKE3 (the content address every other writer uses) and
needs the optional extra: ``pip install turbotwin[assets]``.
"""
from __future__ import annotations

import dataclasses
import os
import secrets
import tempfile
from typing import Any, Optional
from urllib.parse import urlparse

import requests

from .exceptions import TurbotwinError
from .http import ProcedureError

__all__ = [
    "AssetError",
    "UploadResult",
    "upload_asset",
    "download_asset",
    "request_ingestion",
    "is_plain_file_name",
]

_WINDOWS_DEVICES = {"CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$"}


def is_plain_file_name(name: str) -> bool:
    """True when ``name`` is one plain file name: a name that stays a file in
    its folder on any client OS. This is the rule of the asset module's
    ``register_file``, which refuses a name only after the bytes are uploaded:
    no ``/``, ``\\``, ``:`` or control character, no ``.`` or space at the end,
    and no Windows device name such as ``NUL`` or ``COM1.pak``."""
    if not name or name[-1] in ". ":
        return False
    if any(c in "/\\:" or ord(c) < 0x20 or 0x7F <= ord(c) <= 0x9F for c in name):
        return False
    # The part before the first '.', with ASCII letters only in upper case
    # (str.upper() would also turn a dotless i into I).
    stem = "".join(c.upper() if "a" <= c <= "z" else c for c in name.split(".")[0].rstrip(" "))
    port = len(stem) == 4 and stem[:3] in ("COM", "LPT") and stem[3] in "0123456789¹²³"
    return stem not in _WINDOWS_DEVICES and not port


_CHUNK = 1 << 20
# (connect, read) seconds; the read timeout is per socket read, not the total.
_BLOB_TIMEOUT = (30, 300)
# Target format each re-processing operation produces (convert takes one).
_OPERATION_FORMAT = {"lod_bake": "glb", "tile_mesh": "3dtiles"}


class AssetError(TurbotwinError):
    """An asset operation that did not take effect (blob transfer failed, or
    a reducer returned 200 but its read-back finds nothing)."""


@dataclasses.dataclass(frozen=True)
class UploadResult:
    asset_id: int
    rendition_id: int
    version_id: int
    file_id: int
    hash: str
    blob_path: str


def _request_id() -> int:
    # 64 random bits in a u128 slot; the module only needs per-caller
    # uniqueness, and a u64-sized JSON number is what earlier HTTP tooling sent.
    return secrets.randbits(64)


def _blake3_file(path: str) -> str:
    try:
        import blake3
    except ImportError as e:
        raise ImportError(
            "turbotwin.assets.upload_asset needs blake3 to hash the file. "
            "Install with: pip install turbotwin[assets]"
        ) from e
    h = blake3.blake3()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(_CHUNK), b""):
            h.update(chunk)
    return h.hexdigest()


def _same_name(a: Any, b: str) -> bool:
    # create_asset's uniqueness rule: trimmed, ASCII-case-insensitive per scope.
    return isinstance(a, str) and a.strip().lower() == b.strip().lower()


def _find_asset_id(conn, scope: str, name: str) -> Optional[int]:
    try:
        rows = conn.procedures.admin_list_assets()["assets"]
    except ProcedureError as e:
        # Not Admin/Uploader. No my_asset fallback: on the cloud /sql either
        # 403s or (minted scoped token = fresh identity) returns [] for the
        # sender-filtered view, which would let create_asset write and then
        # report "no asset" for an asset that exists.
        raise AssetError(
            "creating an asset over HTTP needs the Admin or Uploader role (the new asset's id "
            "is not readable otherwise); create it in the portal and pass asset_id=..."
        ) from e
    for row in rows:
        if row.get("scope") == scope and _same_name(row.get("name"), name):
            return int(row["asset_id"])
    return None


def _detail(conn, asset_id: int) -> dict:
    return conn.procedures.get_asset_detail(asset_id=asset_id)


def _presign_upload(conn, blob_path: str) -> dict:
    """Presign ``blob_path`` for a PUT, and again under ``{owner}/`` once the
    module reports its owner.

    The answer has ``exists: True`` and no ``url`` when a row of the module
    already references the path (an Admin or Uploader is never answered
    so). Paths are content-addressed, so there is nothing to upload: the caller
    registers the answer's ``blob_path`` as it is, whether that is the path it
    asked for first or the owned one."""
    up = conn.procedures.get_asset_upload_url(blob_path=blob_path)
    if up.get("exists"):
        return up
    owner = up.get("blob_owner") or ""
    if owner and not blob_path.startswith(f"{owner}/"):
        up = conn.procedures.get_asset_upload_url(blob_path=f"{owner}/{blob_path}")
    return up


def _put_blob(url: str, path: str, size: int, content_type: str) -> None:
    with open(path, "rb") as f:
        # A file object streams from disk; Put Blob rejects chunked encoding,
        # so the length goes in explicitly.
        # A single Put Blob (5000 MiB cap), same as the MCP tool; move
        # to Put Block + Put Block List if a file ever gets near it.
        resp = requests.put(
            url,
            data=f,
            headers={
                "x-ms-blob-type": "BlockBlob",
                "Content-Type": content_type,
                "Content-Length": str(size),
            },
            timeout=_BLOB_TIMEOUT,
        )
    if resp.status_code >= 300:
        raise AssetError(f"blob PUT failed: HTTP {resp.status_code}: {resp.text[:500]}")


# The schema names enum variants in camelCase (snake_case case policy); the
# server refuses the Rust name "Model3D".
_MODEL_3D = {"model3D": []}


def upload_asset(
    conn,
    path: str,
    *,
    asset_id: Optional[int] = None,
    scope: Optional[str] = None,
    name: Optional[str] = None,
    format: Optional[str] = None,
    content_type: str = "application/octet-stream",
    release_notes: str = "turbotwin-py upload",
) -> UploadResult:
    """Upload ``path`` as the published primary file of a new version of the
    asset's ``format`` rendition.

    Without ``asset_id`` a new asset named ``name`` (default: the file name)
    is created in ``scope`` (required; the project/org slug the caller can
    write). An existing asset of that name is an error rather than a silent
    new version: pass its ``asset_id`` for that. ``format`` defaults to the
    file extension. The file is hashed and PUT as a stream, never read whole.
    """
    filename = os.path.basename(path)
    if not is_plain_file_name(filename):
        raise ValueError(
            f"the file name {filename!r} cannot be uploaded: no '\\', ':' or control character, "
            "no '.' or space at the end, and no Windows device name such as NUL or COM1.pak"
        )
    size = os.path.getsize(path)
    ext = (filename.rsplit(".", 1)[-1] if "." in filename else "bin").lower()
    format = (format or ext).lower()
    digest = _blake3_file(path)

    if asset_id is None:
        if not scope:
            raise ValueError("scope is required to create a new asset (or pass asset_id for a new version)")
        name = name or filename
        existing = _find_asset_id(conn, scope, name)
        if existing is not None:
            raise AssetError(
                f"scope {scope!r} already has an asset named {name!r} (id {existing}); "
                f"pass asset_id={existing} to publish a new version of it"
            )
        conn.reducers.create_asset(
            request_id=_request_id(),
            name=name,
            scope=scope,
            category=_MODEL_3D,
            description="",
            tags="",
            thumbnail_url=None,
            format=None,
        )
        asset_id = _find_asset_id(conn, scope, name)
        if asset_id is None:
            raise AssetError(f"create_asset({name!r}, scope {scope!r}) wrote no asset visible to this caller")

    # Find-or-create server-side: an existing (asset, format) slot comes back
    # as-is, so a new version of an existing asset takes the same call.
    conn.reducers.create_rendition(
        request_id=_request_id(),
        asset_id=asset_id,
        format=format,
        category=_MODEL_3D,
        source_rendition_id=None,
    )
    detail = _detail(conn, asset_id)
    rendition = next((r for r in detail.get("renditions", []) if r.get("format") == format), None)
    if rendition is None:
        raise AssetError(f"create_rendition(asset {asset_id}, {format!r}) wrote no rendition")
    rendition_id = int(rendition["rendition_id"])
    prior = [int(v["version_id"]) for v in detail.get("versions", []) if v.get("rendition_id") == rendition_id]

    conn.reducers.create_rendition_version(
        request_id=_request_id(), rendition_id=rendition_id, release_notes=release_notes
    )
    # The newest version of the rendition is taken as ours; two
    # concurrent uploads to one rendition could swap. Fine for one author.
    new = [
        v
        for v in _detail(conn, asset_id).get("versions", [])
        if v.get("rendition_id") == rendition_id and int(v["version_id"]) > max(prior, default=0)
    ]
    version = max(new, key=lambda v: int(v["version_id"]), default=None)
    if version is None or version.get("status") != "Draft":
        raise AssetError(f"create_rendition_version(rendition {rendition_id}) wrote no Draft version")
    version_id = int(version["version_id"])

    up = _presign_upload(conn, f"whole/{digest}.{ext}")
    blob_path = up["blob_path"]
    if not up.get("exists"):  # exists: a row already references the path, nothing to upload
        if not up.get("url"):
            raise AssetError("get_asset_upload_url answered neither a url nor exists")
        _put_blob(up["url"], path, size, content_type)

    conn.reducers.register_file(
        request_id=_request_id(),
        version_id=version_id,
        filename=filename,
        relative_path=filename,
        is_primary=True,
        size_bytes=size,
        hash=digest,
        content_type=content_type,
        blob_path=blob_path,
        chunk_size=0,
        chunk_count=0,
    )
    file = next(
        (
            f
            for f in _detail(conn, asset_id).get("files", [])
            if f.get("version_id") == version_id and f.get("blob_path") == blob_path
        ),
        None,
    )
    if file is None:
        raise AssetError(f"register_file(version {version_id}, {blob_path!r}) wrote no file")

    conn.reducers.finalize_publish(version_id=version_id)
    return UploadResult(asset_id, rendition_id, version_id, int(file["file_id"]), digest, blob_path)


def download_asset(
    conn,
    asset_id: int,
    dest_dir: Optional[str] = None,
    *,
    format: Optional[str] = None,
    version_id: Optional[int] = None,
) -> str:
    """Download the primary file of the asset's ``format`` rendition (default:
    the source rendition) at its current version, or of ``version_id``, to
    ``dest_dir`` (default: a new temp dir). Streams to disk; returns the path.
    A failed transfer removes the partial file."""
    if version_id is not None:
        file = next(
            (
                f
                for f in _detail(conn, asset_id).get("files", [])
                if f.get("version_id") == version_id and f.get("is_primary")
            ),
            None,
        )
        if file is None:
            raise AssetError(f"asset {asset_id} version {version_id} has no primary file")
        url = conn.procedures.get_blob_download_url(blob_path=file["blob_path"])["url"]
    else:
        url = conn.procedures.get_asset_download_url(
            asset_id=asset_id, format=format.lower() if format else None
        )["url"]

    # Named from ids + the blob's extension, never the uploader-written
    # filename, so a stored name cannot pick the directory.
    suffix = f"-v{version_id}" if version_id is not None else ""
    filename = f"asset-{asset_id}{suffix}{os.path.splitext(urlparse(url).path)[1]}"
    dest_dir = dest_dir or tempfile.mkdtemp(prefix="tt-asset-")
    os.makedirs(dest_dir, exist_ok=True)
    dest = os.path.join(dest_dir, filename)

    with requests.get(url, stream=True, timeout=_BLOB_TIMEOUT) as resp:
        if resp.status_code >= 300:
            raise AssetError(f"blob GET failed: HTTP {resp.status_code}: {resp.text[:500]}")
        try:
            with open(dest, "wb") as out:
                for chunk in resp.iter_content(_CHUNK):
                    out.write(chunk)
        except BaseException:
            if os.path.exists(dest):
                os.remove(dest)
            raise
    return dest


def request_ingestion(
    conn,
    asset_id: int,
    rendition_id: int,
    operation: str,
    *,
    format: Optional[str] = None,
    lod_spec: str = "",
    geo_origin: str = "",
) -> int:
    """Queue a cloud job on a published rendition via
    ``request_asset_ingestion`` (the web app's rendition-mode call):
    ``"lod_bake"`` (glb -> LOD chain as a new version of the same rendition),
    ``"tile_mesh"`` (glb -> 3dtiles rendition; ``geo_origin="lon,lat,h"``
    georeferences it), ``"convert"`` to ``format``, or ``"inspect"`` (a CAD
    source: lists its layers as the ``import/inspect`` metadata of the source
    version, and produces no rendition). Returns the request id
    (the MCP ``ingestion_status`` tool reads its progress; see the module
    doc for why this SDK cannot). Raises ``turbotwin.http.ProcedureError``
    when the module refuses (no write access, wrong source format, ...)."""
    if operation not in ("convert", "inspect", "lod_bake", "tile_mesh"):
        raise ValueError(f"operation must be convert, inspect, lod_bake or tile_mesh, got {operation!r}")
    target = format if operation == "convert" else _OPERATION_FORMAT.get(operation)
    if operation == "convert" and not target:
        raise ValueError("convert needs a target format")
    # The procedure requires the asset's own scope.
    detail = _detail(conn, asset_id)
    scope = detail["asset"]["scope"]
    if operation == "inspect":
        # Inspect names the source's own format; the module checks it.
        target = next((r["format"] for r in detail.get("renditions", []) if int(r["rendition_id"]) == rendition_id), "")
    request_id = _request_id()
    conn.procedures.request_asset_ingestion(
        request_id=request_id,
        source_url="",
        target_module="",
        format=target.lower(),
        scope=scope,
        converter="blender",
        asset_id=asset_id,
        source_rendition_id=rendition_id,
        # The web app sends "" for a plain conversion.
        operation="" if operation == "convert" else operation,
        lod_spec=lod_spec,
        geo_origin=geo_origin,
    )
    return request_id
