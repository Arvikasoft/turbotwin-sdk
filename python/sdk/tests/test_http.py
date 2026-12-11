"""Hermetic tests for turbotwin.http's error semantics, against a real stdlib
`http.server` mock (no live SpacetimeDB server)."""
import json
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, HTTPServer

from turbotwin.auth import AuthRequired
from turbotwin.http import HttpError, HttpTransport, OutcomeUnknown, ProcedureError, ReducerError, _is_retryable_status


class _MockHandler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):  # silence
        pass

    def _read_body(self) -> bytes:
        length = int(self.headers.get("Content-Length", 0) or 0)
        return self.rfile.read(length) if length else b""

    def _send(self, status: int, body: bytes, content_type: str = "text/plain"):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if body:
            self.wfile.write(body)

    def do_POST(self):  # noqa: N802
        body = self._read_body()
        path = self.path.split("?", 1)[0]
        self.server.requests_log.append(("POST", path, self.headers.get("Authorization"), body))

        if path.endswith("/call/good_reducer"):
            self._send(200, b"")
        elif path.endswith("/call/bad_reducer"):
            self._send(530, b"reducer panicked: boom")
        elif path.endswith("/call/some_procedure"):
            inner = json.dumps({"success": True, "data": {"x": 1}})
            self._send(200, json.dumps(inner).encode(), "application/json")
        elif path.endswith("/call/failing_procedure"):
            inner = json.dumps({"success": False, "error": "nope"})
            self._send(200, json.dumps(inner).encode(), "application/json")
        elif path.endswith("/call/plain_string_procedure"):
            self._send(200, json.dumps("just a plain string").encode(), "application/json")
        elif path.endswith("/call/client_error"):
            self._send(404, b"no such reducer")
        elif path.endswith("/call/always_500"):
            self._send(500, b"server exploded")
        elif "/call/unknown_then_ok" in path:
            # 2.13: a write not durable in 5 s answers 504, and it may have run.
            name = path.rsplit("/", 1)[-1]
            n = self.server.retry_counts.get(name, 0) + 1
            self.server.retry_counts[name] = n
            self._send(504 if n == 1 else 200, b"outcome unknown" if n == 1 else b"")
        elif "/call/flaky_" in path:
            name = path.rsplit("/", 1)[-1]
            n = self.server.retry_counts.get(name, 0) + 1
            self.server.retry_counts[name] = n
            if n < 3:
                self._send(503, b"try again")
            else:
                self._send(200, b"")
        elif path.endswith("/sql"):
            if body != b"SELECT 1":
                self._send(400, f"unexpected sql body {body!r}".encode())
                return
            payload = [
                {
                    "schema": {"elements": []},
                    "rows": [["x", 1]],
                    "total_duration_micros": 5,
                    "stats": {"rows_inserted": 0, "rows_deleted": 0, "rows_updated": 0},
                }
            ]
            self._send(200, json.dumps(payload).encode(), "application/json")
        else:
            self._send(404, b"unknown route")

    def do_GET(self):  # noqa: N802
        path, _, query = self.path.partition("?")
        self.server.requests_log.append(("GET", path, self.headers.get("Authorization"), query))
        if path.endswith("/schema"):
            qs = urllib.parse.parse_qs(query)
            self._send(200, json.dumps({"sections": [], "version_seen": qs.get("version")}).encode(), "application/json")
        else:
            self._send(404, b"unknown route")


class HttpTransportTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.server = HTTPServer(("127.0.0.1", 0), _MockHandler)
        cls.server.requests_log = []
        cls.server.retry_counts = {}
        cls.thread = threading.Thread(target=cls.server.serve_forever, daemon=True)
        cls.thread.start()
        cls.base_url = f"http://127.0.0.1:{cls.server.server_port}"

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.thread.join(timeout=5)

    def setUp(self):
        self.server.requests_log.clear()
        self.server.retry_counts.clear()

    def _transport(self, **kwargs) -> HttpTransport:
        kwargs.setdefault("get_token", lambda: "tok")
        kwargs.setdefault("max_retries", 2)
        kwargs.setdefault("backoff_base", 0.01)
        return HttpTransport(self.base_url, "testdb", **kwargs)

    # -- auth ---------------------------------------------------------------

    def test_auth_required_raised_before_any_network_call(self):
        transport = self._transport(get_token=lambda: None)
        with self.assertRaises(AuthRequired):
            transport.call("good_reducer", [])
        self.assertEqual(self.server.requests_log, [])

    def test_bearer_header_is_sent(self):
        transport = self._transport(get_token=lambda: "my-jwt")
        transport.call("good_reducer", [])
        _, _, auth_header, _ = self.server.requests_log[0]
        self.assertEqual(auth_header, "Bearer my-jwt")

    # -- reducer semantics ----------------------------------------------------

    def test_successful_reducer_returns_none(self):
        transport = self._transport()
        self.assertIsNone(transport.call("good_reducer", ["x"]))

    def test_reducer_530_raises_reducer_error_with_body_text(self):
        transport = self._transport()
        with self.assertRaises(ReducerError) as ctx:
            transport.call("bad_reducer", [])
        self.assertEqual(ctx.exception.status, 530)
        self.assertIn("reducer panicked: boom", str(ctx.exception))

    # -- procedure semantics -------------------------------------------------

    def test_procedure_envelope_is_decoded_twice(self):
        transport = self._transport()
        result = transport.call("some_procedure", [])
        self.assertEqual(result, {"success": True, "data": {"x": 1}})

    def test_procedure_success_false_raises_procedure_error(self):
        transport = self._transport()
        with self.assertRaises(ProcedureError) as ctx:
            transport.call("failing_procedure", [])
        self.assertIn("nope", str(ctx.exception))
        self.assertEqual(ctx.exception.data["success"], False)

    def test_plain_string_return_value_is_not_forced_through_a_second_decode(self):
        transport = self._transport()
        self.assertEqual(transport.call("plain_string_procedure", []), "just a plain string")

    # -- retry semantics --------------------------------------------------------

    def test_no_retry_on_4xx(self):
        transport = self._transport()
        with self.assertRaises(HttpError) as ctx:
            transport.call("client_error", [])
        self.assertEqual(ctx.exception.status, 404)
        self.assertEqual(len(self.server.requests_log), 1)  # not retried

    def test_bounded_retry_with_backoff_then_success(self):
        transport = self._transport(max_retries=2)
        # Server fails the first 2 attempts (503) then succeeds on the 3rd.
        self.assertIsNone(transport.call("flaky_a", []))
        self.assertEqual(len(self.server.requests_log), 3)

    def test_a_500_call_is_not_retried(self):
        transport = self._transport(max_retries=2)
        with self.assertRaises(HttpError) as ctx:
            transport.call("always_500", [])
        self.assertEqual(ctx.exception.status, 500)
        self.assertEqual(len(self.server.requests_log), 1)  # it may have run

    def test_a_504_call_is_outcome_unknown_and_sent_once(self):
        transport = self._transport(max_retries=2)
        with self.assertRaises(OutcomeUnknown) as ctx:
            transport.call("unknown_then_ok", [])
        self.assertEqual(ctx.exception.status, 504)
        self.assertIn("outcome unknown", str(ctx.exception))
        self.assertEqual(len(self.server.requests_log), 1)  # never applied twice

    def test_call_retries_only_statuses_that_mean_it_did_not_run(self):
        for status in (429, 502, 503):
            self.assertTrue(_is_retryable_status(status, idempotent=False), status)
        for status in (400, 404, 500, 504, 530):
            self.assertFalse(_is_retryable_status(status, idempotent=False), status)
        # A read may retry any 5xx but a reducer abort.
        for status in (500, 502, 503, 504):
            self.assertTrue(_is_retryable_status(status), status)
        self.assertFalse(_is_retryable_status(530))

    def test_a_call_with_no_answer_is_outcome_unknown(self):
        import requests

        transport = self._transport(max_retries=2)
        sent = []

        def timeout(*a, **k):
            sent.append(a)
            raise requests.ReadTimeout("read timed out")

        transport.session.request = timeout
        with self.assertRaises(OutcomeUnknown):
            transport.call("good_reducer", [])
        self.assertEqual(len(sent), 1)

    def test_530_is_never_retried(self):
        transport = self._transport(max_retries=2)
        with self.assertRaises(ReducerError):
            transport.call("bad_reducer", [])
        self.assertEqual(len(self.server.requests_log), 1)

    # -- sql -------------------------------------------------------------------

    def test_sql_sends_raw_text_body_and_parses_stmt_results(self):
        transport = self._transport()
        result = transport.sql("SELECT 1")
        self.assertEqual(result[0]["rows"], [["x", 1]])
        _, _, _, body = self.server.requests_log[0]
        self.assertEqual(body, b"SELECT 1")

    # -- schema ------------------------------------------------------------------

    def test_schema_sends_version_query_param(self):
        transport = self._transport()
        result = transport.schema(version=10)
        self.assertEqual(result["version_seen"], ["10"])


def _jwt(exp):
    import base64
    body = base64.urlsafe_b64encode(json.dumps({"exp": exp}).encode()).decode().rstrip("=")
    return f"h.{body}.s"


class ScopedTokenCacheTests(unittest.TestCase):
    """The scoped bearer is minted once per scope and reused until 60 s before
    its `exp`; a 403 forces exactly one re-mint (not a resend of the cache)."""

    def _transport(self, tokens, statuses):
        minted = []

        def mint(db, scope):
            minted.append((db, scope))
            return tokens[len(minted) - 1]

        t = HttpTransport("http://x", "db", get_token=lambda: "user", scoped_token_fn=mint)
        sent, codes = [], list(statuses)

        class _R:
            def __init__(self, code):
                self.status_code, self.text = code, ""

            def json(self):
                return []

        def fake(method, url, headers, **kw):
            sent.append(headers["Authorization"])
            return _R(codes.pop(0))

        t._request_with_retry = fake
        return t, minted, sent

    def test_reuses_token_per_scope_and_mints_per_new_scope(self):
        import time
        far = time.time() + 3600
        t, minted, sent = self._transport([_jwt(far), _jwt(far)], [200, 200, 200])
        t.sql("SELECT 1")
        t.sql("SELECT 1")
        t.schema()
        self.assertEqual(minted, [("db", "temporal:read"), ("db", "read")])
        self.assertEqual(sent[0], sent[1])

    def test_token_inside_the_60s_margin_or_unreadable_is_reminted(self):
        import time
        t, minted, _ = self._transport([_jwt(time.time() + 30), "opaque", "opaque2"], [200, 200, 200])
        for _ in range(3):
            t.sql("SELECT 1")
        self.assertEqual(len(minted), 3)

    def test_403_remints_instead_of_resending_the_cached_token(self):
        import time
        far = time.time() + 3600
        t, minted, sent = self._transport([_jwt(far), _jwt(far + 1)], [403, 200])
        t.sql("SELECT 1")
        self.assertEqual(len(minted), 2)
        self.assertNotEqual(sent[0], sent[1])


if __name__ == "__main__":
    unittest.main()
