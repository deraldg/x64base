"""AIF-198: the offline Canvas fixture server behaves the way the CANVAS
client's tests need (pagination, same-origin trap, throttling, auth)."""
from __future__ import annotations

import json
import sys
import time
import unittest
import urllib.error
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "labtalk" / "canvas" / "fixtures"))
import canvas_fixture_server as fx  # noqa: E402


def links(header: str) -> dict[str, str]:
    out = {}
    for part in header.split(","):
        url, _, rel = part.partition(";")
        out[rel.strip().split("=", 1)[1].strip('"')] = url.strip()[1:-1]
    return out


class FixtureServerTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.httpd = fx.serve(0)
        cls.base = f"http://127.0.0.1:{cls.httpd.server_address[1]}"

    @classmethod
    def tearDownClass(cls) -> None:
        cls.httpd.shutdown()

    def get(self, path: str, token: str | None = fx.FIXTURE_TOKEN):
        req = urllib.request.Request(path if path.startswith("http") else self.base + path)
        if token:
            req.add_header("Authorization", f"Bearer {token}")
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status, dict(r.headers), json.loads(r.read())
        except urllib.error.HTTPError as e:
            return e.code, dict(e.headers), json.loads(e.read())

    def test_self(self) -> None:
        status, headers, body = self.get("/api/v1/users/self")
        self.assertEqual(status, 200)
        self.assertEqual(body["id"], 4001)
        self.assertIn("X-Request-Cost", headers)

    def test_bad_token_is_401(self) -> None:
        status, headers, body = self.get("/api/v1/users/self", token="1~wrong")
        self.assertEqual(status, 401)
        self.assertIn("WWW-Authenticate", headers)
        self.assertEqual(body["errors"][0]["message"], "Invalid access token.")

    def test_access_token_in_url_is_refused(self) -> None:
        status, _h, _b = self.get(f"/api/v1/users/self?access_token={fx.FIXTURE_TOKEN}", token=None)
        self.assertEqual(status, 400)

    def test_pagination_follows_link_next(self) -> None:
        seen, url, pages = [], "/api/v1/courses/103/assignments?per_page=5", 0
        while url:
            status, headers, body = self.get(url)
            self.assertEqual(status, 200)
            seen += [a["id"] for a in body]
            pages += 1
            rel = links(headers["Link"])
            self.assertTrue(rel["first"].startswith(self.base))
            url = rel.get("next")
        self.assertEqual(pages, 3)
        self.assertEqual(seen, list(range(601, 613)))

    def test_foreign_next_link(self) -> None:
        _s, headers, _b = self.get("/api/v1/courses/666/assignments")
        self.assertTrue(links(headers["Link"])["next"].startswith("http://other.invalid/"))

    def test_redirect_points_elsewhere(self) -> None:
        import http.client
        conn = http.client.HTTPConnection("127.0.0.1", self.httpd.server_address[1], timeout=5)
        conn.request("GET", "/api/v1/courses/302/assignments",
                     headers={"Authorization": f"Bearer {fx.FIXTURE_TOKEN}"})
        r = conn.getresponse()
        r.read()
        conn.close()
        self.assertEqual(r.status, 302)
        self.assertTrue(r.getheader("Location", "").startswith("http://other.invalid/"))

    def test_throttle_429_then_ok(self) -> None:
        codes = [self.get("/api/v1/courses/429/assignments")[0] for _ in range(3)]
        self.assertEqual(codes, [429, 429, 200])

    def test_throttle_403_rate_limit_once(self) -> None:
        status, _h, body = self.get("/api/v1/courses/403/assignments")
        self.assertEqual((status, body["errors"][0]["message"]), (403, "Rate Limit Exceeded"))
        self.assertEqual(self.get("/api/v1/courses/403/assignments")[0], 200)

    def test_modules_with_items_and_submission(self) -> None:
        _s, _h, mods = self.get("/api/v1/courses/101/modules?include[]=items")
        self.assertEqual([len(m["items"]) for m in mods], [2, 1])
        _s, _h, sub = self.get("/api/v1/courses/101/assignments/501/submissions/self")
        self.assertEqual(sub["score"], 87.5)

    def test_request_log_never_holds_the_token(self) -> None:
        self.get("/api/v1/users/self")
        _s, _h, log = self.get("/__fixture/requests", token=None)
        self.assertNotIn(fx.FIXTURE_TOKEN, json.dumps(log))
        self.assertTrue(any(r["authorization"] for r in log))

    def test_write_methods_refused(self) -> None:
        req = urllib.request.Request(self.base + "/api/v1/calendar_events", method="POST", data=b"{}")
        with self.assertRaises(urllib.error.HTTPError) as cm:
            urllib.request.urlopen(req, timeout=5)
        self.assertEqual(cm.exception.code, 405)


class WriteTokenTest(unittest.TestCase):
    def test_slug_matches_the_engine(self) -> None:
        self.assertEqual(fx.site_slug("http://127.0.0.1:8790"), "127-0-0-1-8790")
        self.assertEqual(fx.site_slug("http://localhost:8791/"), "localhost-8791")
        self.assertEqual(fx.site_slug("https://canvas.example.edu"), "canvas-example-edu")

    def test_write_token_is_private_and_dated(self) -> None:
        import os
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            old = os.environ.get("X64BASE_CANVAS_STATE")
            os.environ["X64BASE_CANVAS_STATE"] = d
            try:
                tok = fx.write_token("http://127.0.0.1:8790")
            finally:
                if old is None:
                    os.environ.pop("X64BASE_CANVAS_STATE")
                else:
                    os.environ["X64BASE_CANVAS_STATE"] = old
            self.assertEqual(tok.name, "127-0-0-1-8790.token")
            self.assertEqual(tok.read_text().strip(), fx.FIXTURE_TOKEN)
            if os.name != "nt":
                self.assertEqual(tok.stat().st_mode & 0o777, 0o600)
            exp = (Path(d) / "127-0-0-1-8790.expires").read_text().strip()
            self.assertRegex(exp, r"^\d{4}-\d{2}-\d{2}$")


class _NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):  # noqa: ANN002, ANN003
        return None


class FixtureOAuthTest(unittest.TestCase):
    """AIF-198 C4: the fake sign-in endpoints."""

    @classmethod
    def setUpClass(cls) -> None:
        cls.httpd = fx.serve(0)
        cls.base = f"http://127.0.0.1:{cls.httpd.server_address[1]}"
        cls.opener = urllib.request.build_opener(_NoRedirect)

    @classmethod
    def tearDownClass(cls) -> None:
        cls.httpd.shutdown()

    REDIRECT = "http://127.0.0.1:5999/callback"

    def authorize(self, kind: str, verifier: str | None = "v" * 43, extra: dict | None = None) -> dict:
        import base64, hashlib
        from urllib.parse import parse_qs, urlencode, urlsplit
        q = {"client_id": fx.CLIENT_BY_KIND[kind], "response_type": "code",
             "redirect_uri": self.REDIRECT, "state": "s1"}
        if verifier:
            q["code_challenge"] = base64.urlsafe_b64encode(
                hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
            q["code_challenge_method"] = "S256"
        q.update(extra or {})
        try:
            self.opener.open(self.base + "/login/oauth2/auth?" + urlencode(q), timeout=5)
        except urllib.error.HTTPError as e:
            self.assertEqual(e.code, 302)
            loc = e.headers["Location"]
            self.assertTrue(loc.startswith(self.REDIRECT))
            return {k: v[0] for k, v in parse_qs(urlsplit(loc).query).items()}
        self.fail("no redirect")

    def token(self, form: dict):
        from urllib.parse import urlencode
        req = urllib.request.Request(self.base + "/login/oauth2/token", data=urlencode(form).encode(), method="POST")
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status, json.loads(r.read())
        except urllib.error.HTTPError as e:
            return e.code, json.loads(e.read())

    def exchange(self, kind: str, code: str, verifier: str = "v" * 43, secret: str | None = None):
        form = {"grant_type": "authorization_code", "client_id": fx.CLIENT_BY_KIND[kind],
                "redirect_uri": self.REDIRECT, "code": code, "code_verifier": verifier}
        if secret:
            form["client_secret"] = secret
        return self.token(form)

    def bearer_get(self, tok: str) -> int:
        req = urllib.request.Request(self.base + "/api/v1/users/self")
        req.add_header("Authorization", f"Bearer {tok}")
        try:
            with urllib.request.urlopen(req, timeout=5) as r:
                return r.status
        except urllib.error.HTTPError as e:
            return e.code

    def test_public_pkce_round_trip_and_rotation(self) -> None:
        back = self.authorize("public")
        self.assertEqual(back["state"], "s1")
        status, body = self.exchange("public", back["code"])
        self.assertEqual(status, 200, body)
        self.assertEqual(body["user"]["id"], 4001)
        self.assertEqual(self.bearer_get(body["access_token"]), 200)
        # single-use code
        self.assertEqual(self.exchange("public", back["code"])[0], 400)
        # refresh rotates the refresh token
        status, again = self.token({"grant_type": "refresh_token", "client_id": fx.CLIENT_BY_KIND["public"],
                                    "refresh_token": body["refresh_token"]})
        self.assertEqual(status, 200, again)
        self.assertNotEqual(again["refresh_token"], body["refresh_token"])
        status, _b = self.token({"grant_type": "refresh_token", "client_id": fx.CLIENT_BY_KIND["public"],
                                 "refresh_token": body["refresh_token"]})
        self.assertEqual(status, 400)

    def test_wrong_verifier_is_refused(self) -> None:
        back = self.authorize("public")
        status, body = self.exchange("public", back["code"], verifier="w" * 43)
        self.assertEqual(status, 400)
        self.assertEqual(body["error"], "invalid_grant")

    def test_public_without_pkce_is_refused(self) -> None:
        back = self.authorize("public", verifier=None)
        self.assertEqual(back["error"], "invalid_request")

    def test_confidential_needs_secret(self) -> None:
        back = self.authorize("confidential")
        self.assertEqual(self.exchange("confidential", back["code"])[0], 401)
        back = self.authorize("confidential")
        status, body = self.exchange("confidential", back["code"], secret=fx.FIXTURE_SECRET)
        self.assertEqual(status, 200, body)

    def test_deny_and_revoke(self) -> None:
        back = self.authorize("public", extra={"x_fixture": "deny"})
        self.assertEqual(back["error"], "access_denied")
        self.assertEqual(back["state"], "s1")
        back = self.authorize("public")
        _s, body = self.exchange("public", back["code"])
        req = urllib.request.Request(self.base + "/login/oauth2/token", method="DELETE")
        req.add_header("Authorization", f"Bearer {body['access_token']}")
        with urllib.request.urlopen(req, timeout=5) as r:
            self.assertEqual(r.status, 200)
        self.assertEqual(self.bearer_get(body["access_token"]), 401)

    def test_short_token_expires(self) -> None:
        back = self.authorize("short")
        _s, body = self.exchange("short", back["code"])
        self.assertEqual(body["expires_in"], 5)

    def test_write_client(self) -> None:
        import os, tempfile
        with tempfile.TemporaryDirectory() as d:
            old = os.environ.get("X64BASE_CANVAS_STATE")
            os.environ["X64BASE_CANVAS_STATE"] = d
            try:
                c = fx.write_client("http://127.0.0.1:8790", "confidential")
                self.assertEqual(json.loads(c.read_text())["client_id"], fx.CLIENT_BY_KIND["confidential"])
                self.assertEqual((Path(d) / "127-0-0-1-8790.secret").read_text().strip(), fx.FIXTURE_SECRET)
                fx.write_client("http://127.0.0.1:8790", "public")
                self.assertFalse((Path(d) / "127-0-0-1-8790.secret").exists())
            finally:
                if old is None:
                    os.environ.pop("X64BASE_CANVAS_STATE")
                else:
                    os.environ["X64BASE_CANVAS_STATE"] = old


if __name__ == "__main__":
    unittest.main()
