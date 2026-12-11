"""turbotwin.auth — WorkOS browser login (PKCE), on-disk credential cache, and
the token resolution ladder used by the rest of the package.

WARNING — refresh tokens rotate and are single-use. A refresh token is spent
the moment it is redeemed, and WorkOS issues a replacement. If two processes
refresh the same token, the second one finds it already spent and that session
dies. So: never copy a refresh token into another tool, and never point a
second process at another tool's credentials. The MCP server's
`~/.turbotwin/credentials.json` is now a mirror of its active login profile
that it rewrites whole (no refresh token; those live in its own
`profiles.json`), so this package keeps its login in its own file,
`~/.turbotwin/python-credentials.json`, under the same `"python"` key and with
its own WorkOS client id. It takes an exclusive file lock around the
read-check-refresh-write sequence so two concurrent Python processes can never
both spend the same token. The lock is cross-platform: `msvcrt.locking` on
Windows, `fcntl.flock` elsewhere.

Other implementation notes:

  1. `WORKOS_API_BASE` is the WorkOS **API** host, not an AuthKit hosted-UI
     domain. `/user_management/authorize?provider=authkit` makes WorkOS itself
     redirect the browser to the right AuthKit domain based on `client_id`, so
     no tenant-specific URL is needed here.
  2. A single fixed callback port (9878), which must be registered as
     `http://127.0.0.1:9878/callback` on the WorkOS client this package uses
     (see `resolve_client_id`).
  3. One proactive-refresh threshold (120s), checked inside `resolve_token()`
     on each call. A synchronous library used from short scripts and notebooks
     has no long-lived process in which to run a background refresh timer.
  4. `webbrowser.open()` (stdlib) rather than shelling out to
     `start`/`open`/`xdg-open`: same effect, no subprocess, no per-platform
     branching.
  5. The org's human-readable name is not resolved here. `login()` decodes
     `org_id` straight from the JWT (free, no extra request); mapping that to
     a display name is `turbotwin.resolve`'s job.
"""
from __future__ import annotations

import base64
import contextlib
import hashlib
import json
import os
import secrets
import stat
import threading
import time
import urllib.parse
import warnings
import webbrowser
from dataclasses import dataclass
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, HTTPServer
from typing import Optional

import requests

from .exceptions import TurbotwinError

__all__ = [
    "AuthError",
    "AuthConfigError",
    "AuthRequired",
    "Credentials",
    "ResolvedToken",
    "WORKOS_API_BASE",
    "CALLBACK_PORT",
    "resolve_client_id",
    "generate_code_verifier",
    "generate_code_challenge",
    "generate_state",
    "decode_jwt_claims",
    "decode_jwt_exp",
    "decode_jwt_org_id",
    "credentials_path",
    "load_credentials",
    "save_credentials",
    "clear_credentials",
    "is_token_expiring_soon",
    "refresh_access_token",
    "login",
    "resolve_token",
    "get_access_token",
    "print_login_summary",
]


class AuthError(TurbotwinError):
    """Base class for auth failures."""


class AuthConfigError(AuthError):
    """Raised when the interactive/refresh flow needs a WorkOS client id and
    none is configured — see `resolve_client_id`."""


class AuthRequired(AuthError):
    """Raised by `get_access_token()` (and transport code) when no token can
    be resolved at all: not `TT_TOKEN`, no usable cache, no refresh."""


# --- WorkOS configuration ----------------------------------------------------

# The WorkOS API host — NOT the AuthKit hosted-UI domain. Shared across every
# WorkOS project (WorkOS routes by client_id).
WORKOS_API_BASE = "https://api.workos.com"

# Must be registered as `http://127.0.0.1:9878/callback` on the WorkOS public
# client this package uses (see `resolve_client_id`).
CALLBACK_PORT = 9878

CALLBACK_TIMEOUT_SECONDS = 120

PROACTIVE_REFRESH_SECONDS = 120

CREDENTIALS_DIR = os.path.join(os.path.expanduser("~"), ".turbotwin")
CREDENTIALS_FILE = os.path.join(CREDENTIALS_DIR, "python-credentials.json")
LOCK_FILE = CREDENTIALS_FILE + ".lock"

# Top-level key inside python-credentials.json, this package's own file (the
# MCP's credentials.json is a mirror it rewrites whole). A login saved by an
# older version lived in credentials.json and needs `turbotwin login` again.
CREDENTIALS_KEY = "python"


# --- PKCE utilities -----------------------------------------------------------


def _b64url(data: bytes) -> str:
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode("ascii")


def generate_code_verifier() -> str:
    return _b64url(secrets.token_bytes(64))


def generate_code_challenge(verifier: str) -> str:
    return _b64url(hashlib.sha256(verifier.encode("ascii")).digest())


def generate_state() -> str:
    return _b64url(secrets.token_bytes(32))


# --- JWT decoding (no signature verification — same trust boundary as the
# TS port: the token was already handed to us over TLS by WorkOS/the server) --


def _b64url_decode(segment: str) -> bytes:
    padding = "=" * (-len(segment) % 4)
    return base64.urlsafe_b64decode(segment + padding)


def decode_jwt_claims(token: str) -> dict:
    try:
        parts = token.split(".")
        if len(parts) != 3:
            return {}
        payload = json.loads(_b64url_decode(parts[1]))
        return payload if isinstance(payload, dict) else {}
    except Exception:
        return {}


def decode_jwt_exp(token: str) -> Optional[float]:
    exp = decode_jwt_claims(token).get("exp")
    return exp if isinstance(exp, (int, float)) else None


def decode_jwt_org_id(token: str) -> Optional[str]:
    org_id = decode_jwt_claims(token).get("org_id")
    return org_id if isinstance(org_id, str) else None


# --- Credentials -------------------------------------------------------------

_CREDENTIALS_FIELDS = (
    "access_token",
    "refresh_token",
    "expires_at",
    "token_type",
    "api_base",
    "client_id",
    "redirect_uri",
    "created_at",
    "org_id",
)


@dataclass
class Credentials:
    access_token: str
    refresh_token: Optional[str] = None
    expires_at: Optional[float] = None
    token_type: str = "Bearer"
    api_base: str = WORKOS_API_BASE
    client_id: str = ""
    redirect_uri: str = ""
    created_at: Optional[float] = None
    org_id: Optional[str] = None

    def to_dict(self) -> dict:
        return {k: getattr(self, k) for k in _CREDENTIALS_FIELDS if getattr(self, k) is not None}

    @classmethod
    def from_dict(cls, d: dict) -> "Credentials":
        return cls(**{k: d[k] for k in _CREDENTIALS_FIELDS if k in d})


@dataclass
class ResolvedToken:
    token: str
    source: str  # "env" | "cache" | "refreshed"


def resolve_client_id(client_id: Optional[str] = None) -> str:
    """Resolve the WorkOS client id for the *interactive* login/refresh flows.

    Deliberately NOT needed for the `TT_TOKEN` env-var lane, or for using an
    already-cached token that isn't expiring soon — those never call this.
    """
    cid = client_id or os.environ.get("TT_PY_CLIENT_ID")
    if cid:
        return cid
    raise AuthConfigError(
        "No WorkOS client id configured. Set TT_PY_CLIENT_ID=client_... (or "
        "pass client_id=...) naming a WorkOS public client that has "
        f"http://127.0.0.1:{CALLBACK_PORT}/callback registered as a "
        "redirect_uri. To skip interactive login entirely, set the TT_TOKEN "
        "environment variable to a bearer token instead -- that lane needs no "
        "client id at all."
    )


def _ensure_credentials_dir() -> None:
    os.makedirs(CREDENTIALS_DIR, exist_ok=True)
    try:
        os.chmod(CREDENTIALS_DIR, 0o700)
    except OSError:
        pass  # best-effort; not all filesystems (e.g. some Windows setups) honor this


def _read_all_credentials() -> dict:
    try:
        with open(CREDENTIALS_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
        return data if isinstance(data, dict) else {}
    except (FileNotFoundError, json.JSONDecodeError, OSError):
        return {}


def _write_all_credentials(data: dict) -> None:
    """Atomic-ish write (tmp + replace) that never touches sibling top-level
    keys other than the one being set/cleared by the caller."""
    _ensure_credentials_dir()
    tmp_path = CREDENTIALS_FILE + ".tmp"
    with open(tmp_path, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2)
    os.replace(tmp_path, CREDENTIALS_FILE)
    try:
        os.chmod(CREDENTIALS_FILE, stat.S_IRUSR | stat.S_IWUSR)  # 0600, where honored
    except OSError:
        pass


def credentials_path() -> str:
    return CREDENTIALS_FILE


def load_credentials() -> Optional[Credentials]:
    sub = _read_all_credentials().get(CREDENTIALS_KEY)
    if not isinstance(sub, dict) or not sub.get("access_token"):
        return None
    return Credentials.from_dict(sub)


def save_credentials(creds: Credentials) -> None:
    data = _read_all_credentials()
    data[CREDENTIALS_KEY] = creds.to_dict()
    _write_all_credentials(data)


def clear_credentials() -> None:
    data = _read_all_credentials()
    if CREDENTIALS_KEY in data:
        del data[CREDENTIALS_KEY]
        _write_all_credentials(data)


# --- Exclusive file lock (around refresh) — msvcrt on Windows, fcntl elsewhere,
# stdlib only. Guards the read-check-refresh-write sequence so two concurrent
# Python processes never both spend the same rotating refresh token. ----------


def _lock_file_handle(f) -> None:
    if os.name == "nt":
        import msvcrt

        # Ensure at least one byte exists to lock (msvcrt.locking locks byte
        # ranges of the *current position*, seek(0) first).
        f.seek(0, os.SEEK_END)
        if f.tell() == 0:
            f.write(b"0")
            f.flush()
        f.seek(0)
        msvcrt.locking(f.fileno(), msvcrt.LK_LOCK, 1)
    else:
        import fcntl

        fcntl.flock(f.fileno(), fcntl.LOCK_EX)


def _unlock_file_handle(f) -> None:
    if os.name == "nt":
        import msvcrt

        try:
            f.seek(0)
            msvcrt.locking(f.fileno(), msvcrt.LK_UNLCK, 1)
        except OSError:
            pass
    else:
        import fcntl

        fcntl.flock(f.fileno(), fcntl.LOCK_UN)


@contextlib.contextmanager
def _credentials_lock():
    _ensure_credentials_dir()
    f = open(LOCK_FILE, "a+b")
    try:
        _lock_file_handle(f)
        yield
    finally:
        _unlock_file_handle(f)
        f.close()


# --- Token expiry -------------------------------------------------------------


def is_token_expiring_soon(creds: Credentials, buffer: float = PROACTIVE_REFRESH_SECONDS) -> bool:
    exp = creds.expires_at if creds.expires_at is not None else decode_jwt_exp(creds.access_token)
    if exp is None:
        return False  # can't determine; assume valid (matches the TS fallback)
    return time.time() >= exp - buffer


def _is_hard_expired(creds: Credentials) -> bool:
    exp = creds.expires_at if creds.expires_at is not None else decode_jwt_exp(creds.access_token)
    if exp is None:
        return False
    return time.time() >= exp


# --- Refresh -------------------------------------------------------------------


def refresh_access_token(creds: Credentials) -> Optional[Credentials]:
    """Plain `grant_type=refresh_token` POST — public client, no secret.
    Returns `None` (never raises) on any failure, as the MCP server's
    refresh does: it swallows the HTTP status and treats any
    non-2xx/exception as "couldn't refresh, caller decides what's next."

    The request names the org the login was made for (WorkOS otherwise may
    hand back a token for whichever org the user's session switched to last),
    and a token for any other org is refused: every module would answer 403."""
    if not creds.refresh_token:
        return None
    body = {
        "client_id": creds.client_id,
        "grant_type": "refresh_token",
        "refresh_token": creds.refresh_token,
    }
    if creds.org_id:
        body["organization_id"] = creds.org_id
    try:
        resp = requests.post(
            f"{creds.api_base}/user_management/authenticate",
            json=body,
            headers={"Accept": "application/json"},
            timeout=15,
        )
    except requests.RequestException:
        return None
    if not resp.ok:
        return None
    try:
        data = resp.json()
    except ValueError:
        return None
    access_token = data.get("access_token")
    if not access_token:
        return None
    new_org = decode_jwt_org_id(access_token)
    if creds.org_id and new_org != creds.org_id:
        warnings.warn(
            f"Token renewal returned org {new_org!r}, not the signed-in org {creds.org_id!r}. "
            "Run `turbotwin login` again for this org.",
            stacklevel=2,
        )
        return None
    new_creds = Credentials(
        access_token=access_token,
        refresh_token=data.get("refresh_token") or creds.refresh_token,
        expires_at=decode_jwt_exp(access_token),
        token_type="Bearer",
        api_base=creds.api_base,
        client_id=creds.client_id,
        redirect_uri=creds.redirect_uri,
        created_at=creds.created_at,
        org_id=creds.org_id,
    )
    save_credentials(new_creds)
    return new_creds


# --- Interactive browser PKCE login -------------------------------------------

_SUCCESS_HTML = """<!DOCTYPE html>
<html><head><meta charset="utf-8"><title>TurboTwin - Login Successful</title></head>
<body style="font-family:sans-serif;text-align:center;margin-top:15%">
<h1>Login Successful</h1><p>You can close this tab and return to your terminal.</p>
</body></html>"""


def _error_html(message: str) -> str:
    return (
        "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
        "<title>TurboTwin - Login Failed</title></head>"
        '<body style="font-family:sans-serif;text-align:center;margin-top:15%">'
        f"<h1>Login Failed</h1><p>{message}</p></body></html>"
    )


@dataclass
class _CallbackResult:
    code: Optional[str] = None
    error: Optional[str] = None


def _redirect_uri(port: int = CALLBACK_PORT) -> str:
    return f"http://127.0.0.1:{port}/callback"


def _make_callback_handler(state: str, result: _CallbackResult, done: threading.Event):
    class Handler(BaseHTTPRequestHandler):
        def log_message(self, fmt, *args):  # silence default stderr logging
            pass

        def _respond(self, html: str) -> None:
            body = html.encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):  # noqa: N802 (stdlib-mandated name)
            parsed = urllib.parse.urlparse(self.path)
            if parsed.path != "/callback":
                self.send_response(404)
                self.end_headers()
                return
            qs = urllib.parse.parse_qs(parsed.query)

            err = qs.get("error", [None])[0]
            if err:
                result.error = qs.get("error_description", [err])[0]
                self._respond(_error_html(result.error))
                done.set()
                return

            if qs.get("state", [None])[0] != state:
                result.error = "Invalid state parameter. Possible CSRF attack."
                self._respond(_error_html(result.error))
                done.set()
                return

            code = qs.get("code", [None])[0]
            if not code:
                result.error = "No authorization code received."
                self._respond(_error_html(result.error))
                done.set()
                return

            result.code = code
            self._respond(_SUCCESS_HTML)
            done.set()

    return Handler


def login(
    client_id: Optional[str] = None,
    organization_id: Optional[str] = None,
    timeout: float = CALLBACK_TIMEOUT_SECONDS,
    open_browser: bool = True,
) -> Credentials:
    """Full interactive browser PKCE flow: bind the local callback server,
    open the browser, wait for the redirect, exchange the code, save
    credentials under `~/.turbotwin/python-credentials.json`'s `"python"` key.

    Raises `AuthConfigError` if no WorkOS client id is configured, or
    `AuthError` for anything that goes wrong during the flow itself.
    """
    cid = resolve_client_id(client_id)
    verifier = generate_code_verifier()
    challenge = generate_code_challenge(verifier)
    state = generate_state()
    redirect_uri = _redirect_uri()

    result = _CallbackResult()
    done = threading.Event()
    handler_cls = _make_callback_handler(state, result, done)
    try:
        server = HTTPServer(("127.0.0.1", CALLBACK_PORT), handler_cls)
    except OSError as e:
        raise AuthError(
            f"Could not bind the login callback server on 127.0.0.1:{CALLBACK_PORT} ({e}). "
            "The Python SDK uses a single fixed port (see module docstring) -- "
            "free it and retry."
        ) from e

    server_thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.2}, daemon=True)
    server_thread.start()

    params = {
        "client_id": cid,
        "redirect_uri": redirect_uri,
        "response_type": "code",
        "provider": "authkit",
        "code_challenge": challenge,
        "code_challenge_method": "S256",
        "state": state,
    }
    if organization_id:
        params["organization_id"] = organization_id
    auth_url = f"{WORKOS_API_BASE}/user_management/authorize?{urllib.parse.urlencode(params)}"

    print("Opening browser for authentication...")
    print(f"Waiting for callback on {redirect_uri} ...")
    print()
    print(f"Sign-in URL:\n  {auth_url}")
    print()
    if open_browser:
        try:
            webbrowser.open(auth_url)
        except Exception:
            print(f"Could not open a browser automatically. Please visit:\n  {auth_url}")

    try:
        finished = done.wait(timeout)
    finally:
        server.shutdown()
        server_thread.join(timeout=5)

    if not finished:
        raise AuthError(f"Timed out waiting for the login callback ({timeout}s).")
    if result.error:
        raise AuthError(f"Login failed: {result.error}")

    token_resp = requests.post(
        f"{WORKOS_API_BASE}/user_management/authenticate",
        json={
            "code": result.code,
            "client_id": cid,
            "grant_type": "authorization_code",
            "code_verifier": verifier,
        },
        headers={"Accept": "application/json"},
        timeout=15,
    )
    if not token_resp.ok:
        raise AuthError(f"Token exchange failed ({token_resp.status_code}): {token_resp.text}")
    data = token_resp.json()
    access_token = data["access_token"]

    creds = Credentials(
        access_token=access_token,
        refresh_token=data.get("refresh_token"),
        expires_at=decode_jwt_exp(access_token),
        token_type="Bearer",
        api_base=WORKOS_API_BASE,
        client_id=cid,
        redirect_uri=redirect_uri,
        created_at=time.time(),
        org_id=decode_jwt_org_id(access_token) or organization_id,
    )
    save_credentials(creds)
    return creds


def print_login_summary(creds: Credentials) -> None:
    claims = decode_jwt_claims(creds.access_token)
    expires = (
        datetime.fromtimestamp(creds.expires_at, tz=timezone.utc).isoformat() if creds.expires_at else "unknown"
    )
    user = claims.get("email") or claims.get("sub") or "unknown"
    print("Login successful!")
    print(f"  User: {user}")
    if creds.org_id:
        print(f"  Org ID: {creds.org_id}")
    print(f"  Token expires: {expires}")
    print(f"  Credentials saved to {credentials_path()}")


# --- Token resolution ladder ---------------------------------------------------


def resolve_token(client_id: Optional[str] = None) -> Optional[ResolvedToken]:
    """`TT_TOKEN` env -> cached (not expiring soon) -> refresh (locked,
    double-checked) -> `None` (caller should prompt for `login()`).

    Deliberately never triggers the *interactive* flow itself — that's a
    conscious choice (unlike `resolveToken()`'s TS sibling, which is also
    non-interactive): a library call shouldn't block on opening a browser
    without the caller opting in explicitly via `login()`.
    """
    env_token = os.environ.get("TT_TOKEN")
    if env_token:
        return ResolvedToken(token=env_token, source="env")

    creds = load_credentials()
    if creds is None:
        return None

    if not is_token_expiring_soon(creds):
        return ResolvedToken(token=creds.access_token, source="cache")

    with _credentials_lock():
        # Re-read: another process may have refreshed while we waited for the lock.
        current = load_credentials()
        if current is None:
            return None
        if not is_token_expiring_soon(current):
            return ResolvedToken(token=current.access_token, source="cache")

        refreshed = refresh_access_token(current)
        if refreshed is not None:
            return ResolvedToken(token=refreshed.access_token, source="refreshed")

        # Refresh failed (network blip, revoked token, or the client id is
        # not configured server-side). If the cached token hasn't actually
        # expired yet, keep using it rather than fail outright inside the
        # 120s-early warning window.
        if not _is_hard_expired(current):
            return ResolvedToken(token=current.access_token, source="cache")
        return None


def get_access_token(client_id: Optional[str] = None) -> str:
    resolved = resolve_token(client_id)
    if resolved is None:
        raise AuthRequired("No SpacetimeDB auth token available. Run `turbotwin login` or set TT_TOKEN.")
    return resolved.token
