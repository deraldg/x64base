#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: m365_token.py offline checks
# project: project.x64base.runtime
# lane: m365_command
# owner: member.derald
# status: experimental
"""Offline tests for m365_token.py (AIF-199 S1). No network, no Microsoft account.

Run: python dottalkpp/tools/m365/test_m365_token.py
"""

import io
import json
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stderr
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))
import m365_token as t  # noqa: E402

try:
    import msal_extensions  # noqa: F401
    HAVE_MSAL_EXT = True
except ImportError:
    HAVE_MSAL_EXT = False


class Classify(unittest.TestCase):
    def test_public_client_off(self):
        self.assertEqual(t.classify_failure({"error": "invalid_client", "error_codes": [70002]}), t.EXIT_APP_SETUP)

    def test_admin_consent(self):
        for code in (90094, 90095):
            self.assertEqual(t.classify_failure({"error": "invalid_grant", "error_codes": [code]}), t.EXIT_ADMIN_CONSENT)

    def test_not_consented_depends_on_context(self):
        r = {"error": "invalid_grant", "error_codes": [65001]}
        self.assertEqual(t.classify_failure(r), t.EXIT_INTERACTION)
        self.assertEqual(t.classify_failure(r, interactive=True), t.EXIT_ADMIN_CONSENT)

    def test_declined_and_expired(self):
        self.assertEqual(t.classify_failure({"error": "authorization_declined"}), t.EXIT_DECLINED)
        self.assertEqual(t.classify_failure({"error": "expired_token"}), t.EXIT_DECLINED)

    def test_interaction(self):
        self.assertEqual(t.classify_failure({"error": "invalid_grant"}), t.EXIT_INTERACTION)

    def test_other(self):
        self.assertEqual(t.classify_failure({"error": "server_error"}), t.EXIT_ERROR)


class Inputs(unittest.TestCase):
    def test_reserved_scopes_dropped(self):
        self.assertEqual(t.split_scopes("User.Read offline_access openid, profile Calendars.Read"),
                         ["User.Read", "Calendars.Read"])

    def test_tenant_words_and_ids(self):
        for ok in ("common", "Organizations", "consumers", "74535604-3099-42b3-bd4b-55166d04710b", "contoso.onmicrosoft.com"):
            self.assertTrue(t.valid_tenant(ok), ok)
        for bad in ("", "a b", "x;rm", "x&y", "%PATH%", "a\"b", "x" * 101):
            self.assertFalse(t.valid_tenant(bad), bad)


class Config(unittest.TestCase):
    def test_env_overrides_file(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "m365_app.json"
            p.write_text(json.dumps({"client_id": "from-file", "tenant": "consumers"}), encoding="utf-8")
            env = {"DOTTALK_M365_CONFIG": str(p), "DOTTALK_M365_CLIENT_ID": "from-env"}
            with mock.patch.dict(os.environ, env, clear=False):
                os.environ.pop("DOTTALK_M365_TENANT", None)
                cfg = t.load_config()
        self.assertEqual(cfg, {"client_id": "from-env", "tenant": "consumers"})

    def test_shipped_config_has_public_client_id(self):
        cfg = json.loads((Path(t.__file__).with_name("m365_app.json")).read_text(encoding="utf-8"))
        self.assertRegex(cfg["client_id"], r"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$")
        self.assertEqual(cfg["tenant"], "common")
        self.assertNotIn("secret", json.dumps(cfg).lower().replace("no secret", ""))


@unittest.skipUnless(HAVE_MSAL_EXT, "msal-extensions not installed (pip install msal msal-extensions)")
class CacheStore(unittest.TestCase):
    def test_plaintext_refused_without_opt_in(self):
        with tempfile.TemporaryDirectory() as d, \
                mock.patch.dict(os.environ, {"X64BASE_M365_STATE": d}, clear=False), \
                mock.patch("msal_extensions.build_encrypted_persistence", side_effect=RuntimeError("no store")):
            os.environ.pop("DOTTALK_M365_ALLOW_PLAINTEXT_CACHE", None)
            with redirect_stderr(io.StringIO()) as err, self.assertRaises(SystemExit) as ex:
                t.build_cache()
        self.assertEqual(ex.exception.code, t.EXIT_NO_SECURE_STORE)
        self.assertIn("refusing a plaintext cache", err.getvalue())

    def test_plaintext_allowed_with_opt_in_warns(self):
        with tempfile.TemporaryDirectory() as d, \
                mock.patch.dict(os.environ, {"X64BASE_M365_STATE": d, "DOTTALK_M365_ALLOW_PLAINTEXT_CACHE": "1"}), \
                mock.patch("msal_extensions.build_encrypted_persistence", side_effect=RuntimeError("no store")):
            with redirect_stderr(io.StringIO()) as err:
                cache = t.build_cache()
        self.assertIsNotNone(cache)
        self.assertIn("PLAINTEXT", err.getvalue())


class Acquire(unittest.TestCase):
    def test_token_goes_to_stdout_only(self):
        app = mock.Mock()
        app.get_accounts.return_value = [{"username": "someone@example.com"}]
        app.acquire_token_silent_with_error.return_value = {"access_token": "TOKEN-VALUE", "expires_in": 3600}
        out, err = io.StringIO(), io.StringIO()
        with mock.patch.object(t, "build_app", return_value=app), \
                mock.patch.object(t, "load_config", return_value={"client_id": "x", "tenant": "common"}), \
                mock.patch("sys.stdout", out), redirect_stderr(err):
            rc = t.cmd_acquire(mock.Mock(scopes="User.Read", force_refresh=False))
        self.assertEqual(rc, t.EXIT_OK)
        exp, tok = out.getvalue().split()
        self.assertEqual(tok, "TOKEN-VALUE")
        self.assertGreater(int(exp), 0)
        self.assertNotIn("TOKEN-VALUE", err.getvalue())

    def test_no_account(self):
        app = mock.Mock()
        app.get_accounts.return_value = []
        with mock.patch.object(t, "build_app", return_value=app), \
                mock.patch.object(t, "load_config", return_value={"client_id": "x", "tenant": "common"}), \
                redirect_stderr(io.StringIO()):
            self.assertEqual(t.cmd_acquire(mock.Mock(scopes="User.Read", force_refresh=False)), t.EXIT_NO_ACCOUNT)


class DeviceFlowPoll(unittest.TestCase):
    class FakeApp:
        def __init__(self, failures, exc):
            self.calls, self.failures, self.exc = 0, failures, exc

        def acquire_token_by_device_flow(self, flow):
            self.calls += 1
            if self.calls <= self.failures:
                raise self.exc
            return {"access_token": "t"}

    def test_transient_drop_is_retried_with_same_flow(self):
        app = self.FakeApp(1, ConnectionResetError("Remote end closed connection without response"))
        slept = []
        r = t.poll_device_flow(app, {"expires_at": 9e18}, sleep=slept.append, now=lambda: 0)
        self.assertEqual(r, {"access_token": "t"})
        self.assertEqual(app.calls, 2)
        self.assertEqual(len(slept), 1)

    def test_requests_style_error_counts_as_transient(self):
        class ConnectionError(OSError):  # same name as requests.exceptions.ConnectionError
            pass
        self.assertTrue(t.is_transient(ConnectionError("x")))
        self.assertFalse(t.is_transient(ValueError("x")))

    def test_gives_up_after_retries(self):
        app = self.FakeApp(99, TimeoutError("t"))
        with self.assertRaises(TimeoutError):
            t.poll_device_flow(app, {"expires_at": 9e18}, sleep=lambda s: None, now=lambda: 0)
        self.assertEqual(app.calls, t.POLL_RETRIES + 1)

    def test_no_retry_after_flow_expired(self):
        app = self.FakeApp(1, TimeoutError("t"))
        with self.assertRaises(TimeoutError):
            t.poll_device_flow(app, {"expires_at": 10}, sleep=lambda s: None, now=lambda: 20)
        self.assertEqual(app.calls, 1)

    def test_other_errors_not_retried(self):
        app = self.FakeApp(1, ValueError("bad"))
        with self.assertRaises(ValueError):
            t.poll_device_flow(app, {}, sleep=lambda s: None, now=lambda: 0)
        self.assertEqual(app.calls, 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
