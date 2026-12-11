"""Hermetic tests for turbotwin.auth's ladder logic, with all HTTP calls
mocked (no live WorkOS/SpacetimeDB traffic) and the credentials file
redirected to a per-test temp directory."""
import base64
import hashlib
import json
import os
import shutil
import tempfile
import time
import unittest
from unittest import mock

from turbotwin import auth


def _fake_jwt(payload: dict) -> str:
    def seg(obj) -> str:
        return base64.urlsafe_b64encode(json.dumps(obj).encode()).rstrip(b"=").decode()

    return f"{seg({'alg': 'none'})}.{seg(payload)}.sig"


class CredentialsFileIsolation(unittest.TestCase):
    """Redirects auth's on-disk paths to a scratch dir per test so tests never
    touch a real ~/.turbotwin/credentials.json."""

    def setUp(self):
        self._tmpdir = tempfile.mkdtemp(prefix="turbotwin-auth-test-")
        self._patches = [
            mock.patch.object(auth, "CREDENTIALS_DIR", self._tmpdir),
            mock.patch.object(auth, "CREDENTIALS_FILE", os.path.join(self._tmpdir, "credentials.json")),
            mock.patch.object(auth, "LOCK_FILE", os.path.join(self._tmpdir, "credentials.json.lock")),
        ]
        for p in self._patches:
            p.start()
        self._env_patch = mock.patch.dict(os.environ, {}, clear=False)
        self._env_patch.start()
        os.environ.pop("TT_TOKEN", None)
        os.environ.pop("TT_PY_CLIENT_ID", None)

    def tearDown(self):
        for p in self._patches:
            p.stop()
        self._env_patch.stop()
        shutil.rmtree(self._tmpdir, ignore_errors=True)


class PkceTests(unittest.TestCase):
    def test_verifier_and_challenge_are_base64url_no_padding(self):
        verifier = auth.generate_code_verifier()
        challenge = auth.generate_code_challenge(verifier)
        for s in (verifier, challenge, auth.generate_state()):
            self.assertNotIn("=", s)
            self.assertNotIn("+", s)
            self.assertNotIn("/", s)

    def test_challenge_is_deterministic_sha256_of_verifier(self):
        verifier = "abc123"
        c1 = auth.generate_code_challenge(verifier)
        c2 = auth.generate_code_challenge(verifier)
        self.assertEqual(c1, c2)
        self.assertEqual(c1, base64.urlsafe_b64encode(hashlib.sha256(b"abc123").digest()).rstrip(b"=").decode())


class RedirectUriTests(unittest.TestCase):
    def test_loopback_redirect_is_127_0_0_1(self):
        # WorkOS production takes plain http only on 127.0.0.1, never localhost.
        self.assertEqual(auth._redirect_uri(), "http://127.0.0.1:9878/callback")


class JwtDecodeTests(unittest.TestCase):
    def test_decode_claims_exp_org_id(self):
        token = _fake_jwt({"email": "a@b.com", "sub": "user_1", "org_id": "org_1", "exp": 12345})
        claims = auth.decode_jwt_claims(token)
        self.assertEqual(claims["email"], "a@b.com")
        self.assertEqual(auth.decode_jwt_exp(token), 12345)
        self.assertEqual(auth.decode_jwt_org_id(token), "org_1")

    def test_decode_garbage_returns_empty_not_raise(self):
        self.assertEqual(auth.decode_jwt_claims("not-a-jwt"), {})
        self.assertIsNone(auth.decode_jwt_exp("not-a-jwt"))
        self.assertIsNone(auth.decode_jwt_org_id("not-a-jwt"))


class ResolveClientIdTests(unittest.TestCase):
    def test_explicit_argument_wins(self):
        self.assertEqual(auth.resolve_client_id("client_explicit"), "client_explicit")

    def test_env_var_used_when_no_argument(self):
        with mock.patch.dict(os.environ, {"TT_PY_CLIENT_ID": "client_env"}):
            self.assertEqual(auth.resolve_client_id(), "client_env")

    def test_raises_helpful_error_when_absent(self):
        with mock.patch.dict(os.environ, {}, clear=True):
            with self.assertRaises(auth.AuthConfigError) as ctx:
                auth.resolve_client_id()
            msg = str(ctx.exception)
            self.assertIn("TT_PY_CLIENT_ID", msg)
            self.assertIn("TT_TOKEN", msg)


class CredentialsFileMergeTests(CredentialsFileIsolation):
    def test_save_and_load_round_trip(self):
        creds = auth.Credentials(access_token="tok1", refresh_token="ref1", expires_at=time.time() + 3600)
        auth.save_credentials(creds)
        loaded = auth.load_credentials()
        self.assertEqual(loaded.access_token, "tok1")
        self.assertEqual(loaded.refresh_token, "ref1")

    def test_never_clobbers_sibling_top_level_keys(self):
        # Simulate the MCP server's FLAT credentials file already existing at
        # the same path (its shape has no top-level "mcp" key — it IS the
        # credentials object). Saving Python's creds must not erase it.
        with open(auth.CREDENTIALS_FILE, "w", encoding="utf-8") as f:
            json.dump({"access_token": "mcp-token", "refresh_token": "mcp-refresh"}, f)

        auth.save_credentials(auth.Credentials(access_token="py-token", refresh_token="py-refresh"))

        with open(auth.CREDENTIALS_FILE, encoding="utf-8") as f:
            raw = json.load(f)
        self.assertEqual(raw["access_token"], "mcp-token")  # MCP's flat field untouched
        self.assertEqual(raw["python"]["access_token"], "py-token")  # ours under its own key

    def test_clear_credentials_only_removes_python_key(self):
        with open(auth.CREDENTIALS_FILE, "w", encoding="utf-8") as f:
            json.dump({"access_token": "mcp-token", "python": {"access_token": "py-token"}}, f)
        auth.clear_credentials()
        with open(auth.CREDENTIALS_FILE, encoding="utf-8") as f:
            raw = json.load(f)
        self.assertEqual(raw["access_token"], "mcp-token")
        self.assertNotIn("python", raw)

    def test_load_returns_none_when_missing(self):
        self.assertIsNone(auth.load_credentials())


class TokenExpiryTests(unittest.TestCase):
    def test_not_expiring_soon(self):
        creds = auth.Credentials(access_token="t", expires_at=time.time() + 1000)
        self.assertFalse(auth.is_token_expiring_soon(creds))

    def test_expiring_within_proactive_window(self):
        creds = auth.Credentials(access_token="t", expires_at=time.time() + 30)
        self.assertTrue(auth.is_token_expiring_soon(creds))

    def test_unknown_expiry_treated_as_valid(self):
        creds = auth.Credentials(access_token="not-a-jwt", expires_at=None)
        self.assertFalse(auth.is_token_expiring_soon(creds))


class ResolveTokenLadderTests(CredentialsFileIsolation):
    def test_env_var_takes_priority(self):
        os.environ["TT_TOKEN"] = "env-token"
        auth.save_credentials(auth.Credentials(access_token="cache-token", expires_at=time.time() + 3600))
        resolved = auth.resolve_token()
        self.assertEqual(resolved.token, "env-token")
        self.assertEqual(resolved.source, "env")

    def test_no_creds_returns_none(self):
        self.assertIsNone(auth.resolve_token())

    def test_fresh_cache_used_without_refresh(self):
        auth.save_credentials(
            auth.Credentials(access_token="fresh-token", refresh_token="r", expires_at=time.time() + 3600)
        )
        with mock.patch.object(auth, "refresh_access_token") as fake_refresh:
            resolved = auth.resolve_token()
            fake_refresh.assert_not_called()
        self.assertEqual(resolved.token, "fresh-token")
        self.assertEqual(resolved.source, "cache")

    def test_expiring_soon_triggers_refresh(self):
        auth.save_credentials(
            auth.Credentials(
                access_token="stale-token", refresh_token="r1", client_id="c1", expires_at=time.time() + 10
            )
        )
        new_token = _fake_jwt({"exp": time.time() + 3600})
        fake_response = mock.Mock(ok=True)
        fake_response.json.return_value = {"access_token": new_token, "refresh_token": "r2"}
        with mock.patch.object(auth.requests, "post", return_value=fake_response) as fake_post:
            resolved = auth.resolve_token()
        fake_post.assert_called_once()
        self.assertEqual(resolved.source, "refreshed")
        self.assertEqual(resolved.token, new_token)
        # Refresh must have persisted the rotated refresh token.
        self.assertEqual(auth.load_credentials().refresh_token, "r2")

    def test_refresh_failure_falls_back_to_still_valid_cache(self):
        auth.save_credentials(
            auth.Credentials(access_token="stale-token", refresh_token="r1", client_id="c1", expires_at=time.time() + 10)
        )
        fake_response = mock.Mock(ok=False, status_code=401, text="revoked")
        with mock.patch.object(auth.requests, "post", return_value=fake_response):
            resolved = auth.resolve_token()
        self.assertEqual(resolved.source, "cache")
        self.assertEqual(resolved.token, "stale-token")

    def test_refresh_failure_and_hard_expired_returns_none(self):
        auth.save_credentials(
            auth.Credentials(access_token="dead-token", refresh_token="r1", client_id="c1", expires_at=time.time() - 5)
        )
        fake_response = mock.Mock(ok=False, status_code=401, text="revoked")
        with mock.patch.object(auth.requests, "post", return_value=fake_response):
            resolved = auth.resolve_token()
        self.assertIsNone(resolved)

    def test_refresh_pins_org_and_refuses_token_for_another_org(self):
        auth.save_credentials(
            auth.Credentials(
                access_token="stale", refresh_token="r1", client_id="c1", org_id="org_A", expires_at=time.time() - 5
            )
        )
        fake_response = mock.Mock(ok=True)
        fake_response.json.return_value = {
            "access_token": _fake_jwt({"exp": time.time() + 3600, "org_id": "org_B"}),
            "refresh_token": "r2",
        }
        with mock.patch.object(auth.requests, "post", return_value=fake_response) as fake_post:
            with self.assertWarns(UserWarning):
                resolved = auth.resolve_token()
        self.assertEqual(fake_post.call_args.kwargs["json"]["organization_id"], "org_A")
        self.assertIsNone(resolved)
        self.assertEqual(auth.load_credentials().access_token, "stale")

    def test_no_refresh_token_cannot_refresh(self):
        auth.save_credentials(auth.Credentials(access_token="stale", refresh_token=None, expires_at=time.time() + 5))
        resolved = auth.resolve_token()
        # Not hard-expired yet -> still usable from cache.
        self.assertEqual(resolved.source, "cache")


class GetAccessTokenTests(CredentialsFileIsolation):
    def test_raises_auth_required_when_nothing_resolves(self):
        with self.assertRaises(auth.AuthRequired):
            auth.get_access_token()

    def test_returns_env_token(self):
        os.environ["TT_TOKEN"] = "env-token"
        self.assertEqual(auth.get_access_token(), "env-token")


if __name__ == "__main__":
    unittest.main()
