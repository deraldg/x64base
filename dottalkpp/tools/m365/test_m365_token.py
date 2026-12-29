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

    def test_no_redirect_address(self):
        r = {"error": "invalid_request", "error_codes": [50011]}
        self.assertEqual(t.classify_failure(r, interactive=True), t.EXIT_APP_SETUP)
        with redirect_stderr(io.StringIO()) as err:
            t.report_failure(r, "sign-in", interactive=True)
        self.assertIn("add http://localhost", err.getvalue())
        self.assertNotIn("public client flows", err.getvalue())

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


class Login(unittest.TestCase):
    """Which sign-in runs, and what it says. MSAL is a mock."""

    def run_login(self, app, *argv):
        with mock.patch.object(t, "build_app", return_value=app), \
                mock.patch.object(t, "load_config", return_value={"client_id": "x", "tenant": "common"}), \
                redirect_stderr(io.StringIO()) as err:
            rc = t.main(["login", *argv])
        return rc, err.getvalue()

    def test_browser_is_the_default(self):
        app = mock.Mock()
        app.acquire_token_interactive.return_value = {
            "access_token": "TOKEN-VALUE", "id_token_claims": {"preferred_username": "someone@example.com"}}
        rc, err = self.run_login(app, "--scopes", "User.Read Calendars.Read")
        self.assertEqual(rc, t.EXIT_OK)
        app.initiate_device_flow.assert_not_called()
        kw = app.acquire_token_interactive.call_args.kwargs
        self.assertEqual(kw["scopes"], ["User.Read", "Calendars.Read"])
        self.assertEqual(kw["prompt"], "select_account")
        self.assertEqual(kw["timeout"], t.BROWSER_WAIT_S)
        self.assertIn("signed in as someone@example.com", err)
        self.assertNotIn("TOKEN-VALUE", err)

    def test_device_code_only_when_asked(self):
        app = mock.Mock()
        app.initiate_device_flow.return_value = {"user_code": "ABC", "message": "open the page and type ABC"}
        app.acquire_token_by_device_flow.return_value = {"access_token": "t"}
        rc, err = self.run_login(app, "--device-code")
        self.assertEqual(rc, t.EXIT_OK)
        app.acquire_token_interactive.assert_not_called()
        self.assertIn("type ABC", err)
        self.assertIn("never type one that somebody sent you", err)

    def test_device_flow_that_cannot_start_is_reported(self):
        app = mock.Mock()
        app.initiate_device_flow.return_value = {"error": "invalid_client", "error_codes": [70002]}
        rc, err = self.run_login(app, "--device-code")
        self.assertEqual(rc, t.EXIT_APP_SETUP)
        self.assertIn("Allow public client flows", err)

    def test_cancel_and_timeout_are_declined(self):
        class BrowserInteractionTimeoutError(RuntimeError):  # same name as MSAL's
            pass
        app = mock.Mock()
        app.acquire_token_interactive.return_value = {"error": "access_denied"}
        self.assertEqual(self.run_login(app)[0], t.EXIT_DECLINED)
        app.acquire_token_interactive.side_effect = BrowserInteractionTimeoutError("x")
        self.assertEqual(self.run_login(app)[0], t.EXIT_DECLINED)

    def test_other_errors_are_not_hidden(self):
        app = mock.Mock()
        app.acquire_token_interactive.side_effect = ValueError("port")
        rc, err = self.run_login(app)
        self.assertEqual(rc, t.EXIT_ERROR)
        self.assertIn("ValueError", err)

    def test_address_is_shown_when_no_browser_opens(self):
        with redirect_stderr(io.StringIO()) as err:
            t.show_address("https://login.example/authorize?x=1")
        self.assertIn("https://login.example/authorize?x=1", err.getvalue())
        self.assertIn("ON THIS MACHINE", err.getvalue())


@unittest.skipUnless(HAVE_MSAL_EXT, "msal not installed (pip install msal msal-extensions)")
class BrowserRoundTrip(unittest.TestCase):
    """The real MSAL against a pretend Microsoft on loopback.

    A thread plays the browser: it follows the address MSAL would open and posts
    the answer back to the port MSAL listens on. This fails if a new MSAL changes
    the arguments browser_login relies on.
    """

    def start(self):
        import base64
        import hashlib
        import threading
        from http.server import BaseHTTPRequestHandler, HTTPServer
        from urllib.parse import parse_qs
        seen = {}

        class Fake(BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                pass

            def reply(self, obj):
                body = json.dumps(obj).encode()
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_POST(self):
                form = parse_qs(self.rfile.read(int(self.headers["Content-Length"])).decode())
                seen["token"] = {k: v[0] for k, v in form.items()}
                digest = hashlib.sha256(form["code_verifier"][0].encode()).digest()
                seen["pkce"] = base64.urlsafe_b64encode(digest).rstrip(b"=").decode()
                self.reply({"access_token": "AT", "token_type": "Bearer", "expires_in": 3600, "scope": "User.Read"})

        srv = HTTPServer(("127.0.0.1", 0), Fake)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.server_close)
        self.addCleanup(srv.shutdown)
        return f"http://127.0.0.1:{srv.server_port}", seen

    def sign_in(self, answer):
        import threading
        import urllib.request
        from urllib.parse import parse_qs, urlencode, urlparse
        from msal.oauth2cli.oauth2 import Client
        base, seen = self.start()
        client = Client({"authorization_endpoint": base + "/authorize", "token_endpoint": base + "/token"}, "client-1")
        app = mock.Mock()
        app.acquire_token_interactive = lambda scopes, prompt, **kw: client.obtain_token_by_browser(
            redirect_uri="http://localhost:0", scope=scopes, auth_params={"prompt": prompt}, **kw)

        def browser(address, browser_name=None):
            q = {k: v[0] for k, v in parse_qs(urlparse(address).query).items()}
            seen["asked"] = q
            data = urlencode(answer(q)).encode()
            local = q["redirect_uri"].replace("localhost", "127.0.0.1")
            opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))

            def post():
                try:
                    opener.open(local, data, timeout=5).read()
                except OSError:
                    pass
            threading.Thread(target=post, daemon=True).start()
            return True
        with mock.patch("msal.oauth2cli.authcode._browse", browser), redirect_stderr(io.StringIO()):
            return t.browser_login(app, ["User.Read"], wait=4), seen

    def test_signed_in_with_pkce_on_localhost(self):
        result, seen = self.sign_in(lambda q: {"code": "C1", "state": q["state"]})
        self.assertEqual(result["access_token"], "AT")
        self.assertTrue(seen["asked"]["redirect_uri"].startswith("http://localhost:"))
        self.assertEqual(seen["asked"]["prompt"], "select_account")
        self.assertEqual(seen["asked"]["code_challenge_method"], "S256")
        self.assertEqual(seen["asked"]["code_challenge"], seen["pkce"])

    def test_answer_from_another_sign_in_is_not_used(self):
        result, seen = self.sign_in(lambda q: {"code": "C1", "state": "not-ours"})
        self.assertNotIn("access_token", result)
        self.assertNotIn("token", seen)

    def test_cancel_in_the_browser(self):
        result, _ = self.sign_in(lambda q: {"error": "access_denied", "state": q["state"]})
        self.assertEqual(t.classify_failure(result, interactive=True), t.EXIT_DECLINED)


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
