"""turbotwin.http — thin transport over the SpacetimeDB HTTP API.

Deliberately SATS-agnostic: this module knows nothing about `AlgebraicType`.
It sends whatever JSON-serializable `args` it is given to `/call`, and
returns whatever JSON `/sql` and `/schema` hand back, unparsed beyond the
envelope semantics below. Callers (`client.py`/`schema.py`) are expected to
encode args via `turbotwin.sats.encode_call_args()` first and decode responses
via `turbotwin.sats.decode_value()`/`decode_sql_row()` afterwards.

Endpoints (ground truth: SpacetimeDB's `crates/client-api/src/routes/database.rs`):
  - `POST /v1/database/{db}/call/{name}` — reducers AND procedures share this
    route (the server tries the name as a reducer first, then a procedure).
    A successful **reducer** call is `200` with an **empty** body
    (`reducer_outcome_response`, ~line 414). A **failed** reducer is HTTP
    **530** with the error message as the plain-text body (~line 423) — a
    verified, non-standard status code, not a 4xx/5xx convention. A
    **procedure** call is always `200` with its return value JSON-encoded in
    the body (`procedure_outcome_response`, ~line 498) — if that return value
    is itself a `String` (common for ad-hoc procedures), it typically holds a
    JSON-encoded envelope and must be decoded a second time. Some procedures
    use a `{"success": bool, ...}` envelope in that inner payload — a
    `success: false` there is surfaced as `ProcedureError`, not a return value.
  - `POST /v1/database/{db}/sql` — body is the raw SQL text (not JSON; no
    `Content-Type: application/json` assertion server-side, see `sql_direct`),
    response is a JSON array of `SqlStmtResult` (`schema`, `rows`,
    `total_duration_micros`, `stats`), one per statement.
  - `GET /v1/database/{db}/schema?version=10` — the module definition
    (`RawModuleDefV10`), returned as-is for `schema.py` to parse.

Every request needs a bearer token: the server accepts no anonymous `/call`,
so `AuthRequired` is raised *before* any network call if none is available.
"""
from __future__ import annotations

import base64
import json
import time
from dataclasses import dataclass, field
from typing import Any, Callable, Optional

import requests

from .auth import AuthRequired
from .exceptions import TurbotwinError

__all__ = [
    "HttpError",
    "ReducerError",
    "ProcedureError",
    "OutcomeUnknown",
    "HttpTransport",
]


class HttpError(TurbotwinError):
    """A non-2xx HTTP response that isn't a reducer's 530 (see `ReducerError`)."""

    def __init__(self, status: int, body: str, message: Optional[str] = None):
        self.status = status
        self.body = body
        super().__init__(message or f"HTTP {status}: {body[:500]}")


class ReducerError(HttpError):
    """A reducer call that aborted (HTTP 530). `body` is the reducer's error
    message, verbatim."""

    def __init__(self, body: str):
        super().__init__(530, body, message=body)


class OutcomeUnknown(HttpError):
    """A `/call` that may or may not have run: HTTP 504 (the server's "outcome
    unknown" when the write was not durable in time, SpacetimeDB 2.13+), or no
    answer before the client timeout. It is not retried, because a second call
    can apply a non-idempotent reducer twice. Read the effect back, then call
    again only if it is missing."""


class ProcedureError(TurbotwinError):
    """A procedure call whose (possibly double-decoded) envelope carried
    `"success": false`."""

    def __init__(self, message: str, data: Any = None):
        self.data = data
        super().__init__(message)


# HTTP 530 is SpacetimeDB's (non-standard) "reducer aborted" status — never
# retried, since it means the reducer itself returned `Err`, not a transient
# infra failure. 402 (energy exhausted) is likewise a deterministic app-level
# failure, not something a retry fixes.
_REDUCER_ABORT_STATUS = 530
_NON_RETRYABLE_APP_STATUSES = {402}


def _jwt_exp(token: str) -> float:
    """JWT `exp` (epoch seconds), or 0 if unreadable -- which means never cached."""
    try:
        payload = token.split(".")[1]
        exp = json.loads(base64.urlsafe_b64decode(payload + "=" * (-len(payload) % 4))).get("exp")
        return float(exp) if isinstance(exp, (int, float)) else 0.0
    except (IndexError, ValueError, AttributeError):
        return 0.0


# A `/call` is retried only on statuses that mean it did not run: 429 (the
# rate limit in front of the server), 502 (the gateway reached no server) and
# 503 (the module was not there, client-api `map_reducer_error`). A 500 or 504
# can follow a call that ran, so a call never retries those.
_CALL_RETRYABLE_STATUSES = {429, 502, 503}


def _is_retryable_status(status: int, idempotent: bool = True) -> bool:
    if not idempotent:
        return status in _CALL_RETRYABLE_STATUSES
    if status == _REDUCER_ABORT_STATUS or status in _NON_RETRYABLE_APP_STATUSES:
        return False
    return status >= 500


@dataclass
class HttpTransport:
    """A minimal HTTP client for one `(base_url, database)` pair.

    `get_token` is called for every request; pass `turbotwin.auth.get_access_token`
    (bound to a specific client id) or a plain `lambda: "..."` for `TT_TOKEN`-only
    usage. Kept as an injectable callable rather than baked-in auth so this
    module stays testable against a stdlib mock server with no real auth flow.

    `scoped_token_fn(db, scope)` is optional. When set, the `/sql` and `/schema`
    lanes bear a short-lived scoped token minted for `(database, scope)` instead
    of `get_token()`, so a read job need not send its long-lived token there
    (`turbotwin.resolve.mint_via_http` is one such function). Unset (the default)
    is exactly the previous behaviour: the caller's own `TT_TOKEN`. It is NEVER
    used for `/call`: a minted token carries a brand-new random identity, so a
    reducer would attribute the write to a stranger.
    """

    base_url: str
    database: str
    get_token: Callable[[], Optional[str]]
    scoped_token_fn: Optional[Callable[[str, str], str]] = None
    session: Optional[requests.Session] = None
    max_retries: int = 3
    backoff_base: float = 0.5
    timeout: float = 30.0
    _scoped: dict = field(default_factory=dict, init=False, repr=False)

    def __post_init__(self) -> None:
        self.base_url = self.base_url.rstrip("/")
        if self.session is None:
            self.session = requests.Session()

    # -- internals -----------------------------------------------------------

    def _auth_header(self) -> dict:
        token = self.get_token()
        if not token:
            raise AuthRequired("No SpacetimeDB auth token available. Run `turbotwin login` or set TT_TOKEN.")
        return {"Authorization": f"Bearer {token}"}

    def _read_auth_header(self, scope: str, fresh: bool = False) -> dict:
        """Bearer for the two read lanes (`/sql`, `/schema`). The scoped token
        is cached per scope until 60 s before its JWT `exp` (the same policy
        as the TypeScript SDK); `fresh` forces a re-mint for the 403 retry."""
        if self.scoped_token_fn is None:
            return self._auth_header()
        hit = self._scoped.get(scope)
        if fresh or hit is None or time.time() >= hit[1]:
            token = self.scoped_token_fn(self.database, scope)
            hit = self._scoped[scope] = (token, _jwt_exp(token) - 60)
        return {"Authorization": f"Bearer {hit[0]}"}

    def _url(self, path: str) -> str:
        return f"{self.base_url}/v1/database/{self.database}{path}"

    def _request_with_retry(
        self,
        method: str,
        url: str,
        *,
        headers: dict,
        data: Any = None,
        params: Optional[dict] = None,
        idempotent: bool = True,
    ) -> requests.Response:
        attempt = 0
        while True:
            try:
                resp = self.session.request(
                    method, url, headers=headers, data=data, params=params, timeout=self.timeout
                )
            except requests.ReadTimeout as e:
                if not idempotent:  # sent, no answer: it may have run
                    raise OutcomeUnknown(0, str(e), message=f"outcome unknown: no answer within {self.timeout}s: {e}") from e
                attempt += 1
                if attempt > self.max_retries:
                    raise HttpError(0, str(e), message=f"connection error after {attempt} attempt(s): {e}") from e
                time.sleep(self.backoff_base * (2 ** (attempt - 1)))
                continue
            except requests.RequestException as e:
                attempt += 1
                if attempt > self.max_retries:
                    raise HttpError(0, str(e), message=f"connection error after {attempt} attempt(s): {e}") from e
                time.sleep(self.backoff_base * (2 ** (attempt - 1)))
                continue

            if resp.status_code < 400:
                return resp
            if not _is_retryable_status(resp.status_code, idempotent):
                return resp
            attempt += 1
            if attempt > self.max_retries:
                return resp
            time.sleep(self.backoff_base * (2 ** (attempt - 1)))

    # -- public API ------------------------------------------------------------

    def call(self, name: str, args: Any) -> Any:
        """Call a reducer or procedure by name (they share this route).

        Returns `None` for a successful reducer call (empty 200 body), or the
        decoded return value for a procedure call. Raises `ReducerError` (530),
        `ProcedureError` (`success: false` inside the envelope), `OutcomeUnknown`
        (504 or no answer: the call may have run), or `HttpError` (any other
        non-2xx status). Only 429/502/503 are retried here.
        """
        headers = self._auth_header()
        headers["Content-Type"] = "application/json"
        headers["Accept"] = "application/json"
        resp = self._request_with_retry(
            "POST", self._url(f"/call/{name}"), headers=headers, data=json.dumps(args), idempotent=False
        )

        if resp.status_code == _REDUCER_ABORT_STATUS:
            raise ReducerError(resp.text)
        if resp.status_code == 504:
            raise OutcomeUnknown(504, resp.text, message=f"outcome unknown (HTTP 504, {name} may have run): {resp.text[:500]}")
        if resp.status_code >= 400:
            raise HttpError(resp.status_code, resp.text)

        body = resp.text
        if not body or not body.strip():
            return None  # reducer commit: 200 with an empty body

        try:
            decoded = json.loads(body)
        except ValueError:
            # Not JSON at all — hand back the raw text rather than crash.
            return body

        # Procedure envelopes are a JSON string inside the 200; decode again
        # when that's what we got. A plain string return value that doesn't
        # itself parse as JSON is kept as-is (not every procedure returns an
        # envelope).
        if isinstance(decoded, str):
            try:
                decoded = json.loads(decoded)
            except ValueError:
                return decoded

        if isinstance(decoded, dict) and decoded.get("success") is False:
            raise ProcedureError(str(decoded.get("error") or "procedure reported failure"), data=decoded)

        return decoded

    # Named aliases: same wire call, clearer intent at call sites (the
    # `conn.reducers.<name>()` / `conn.procedures.<name>()` proxies want to say
    # which they mean even though the HTTP route doesn't care).
    def call_reducer(self, name: str, args: Any) -> None:
        self.call(name, args)

    def call_procedure(self, name: str, args: Any) -> Any:
        return self.call(name, args)

    def sql(self, query: str) -> list:
        """POST raw SQL text; returns the parsed JSON array of per-statement
        `{"schema": ..., "rows": [...], "total_duration_micros": ..., "stats": {...}}`."""
        def send(fresh: bool = False) -> requests.Response:
            headers = self._read_auth_header("temporal:read", fresh)
            headers["Content-Type"] = "text/plain"
            headers["Accept"] = "application/json"
            return self._request_with_retry("POST", self._url("/sql"), headers=headers, data=query.encode("utf-8"))

        resp = send()
        if resp.status_code == 403 and self.scoped_token_fn is not None:
            resp = send(fresh=True)  # re-mint once, retry once, then surface the error

        if resp.status_code == _REDUCER_ABORT_STATUS:
            raise ReducerError(resp.text)
        if resp.status_code >= 400:
            raise HttpError(resp.status_code, resp.text)
        return resp.json()

    def schema(self, version: int = 10) -> dict:
        """GET the module definition (`RawModuleDefV10` by default). Returned as
        raw parsed JSON — `schema.py` owns interpreting it."""
        def send(fresh: bool = False) -> requests.Response:
            headers = self._read_auth_header("read", fresh)
            headers["Accept"] = "application/json"
            return self._request_with_retry(
                "GET", self._url("/schema"), headers=headers, params={"version": str(version)}
            )

        resp = send()
        if resp.status_code == 403 and self.scoped_token_fn is not None:
            resp = send(fresh=True)  # re-mint once, retry once, then surface the error
        if resp.status_code >= 400:
            raise HttpError(resp.status_code, resp.text)
        return resp.json()
