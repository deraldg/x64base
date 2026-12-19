#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: labtalk.lms
# layer: helper
# owns: offline Canvas REST fixture server for the CANVAS command (AIF-198, ruling CV-l)
# project: project.x64base.runtime
# lane: canvas_command
# owner: member.derald
# status: candidate
# entry: python labtalk/canvas/fixtures/canvas_fixture_server.py [--port 8790]
"""A tiny, offline stand-in for the Canvas REST API, for tests only.

It answers the GET calls the CANVAS command makes (the same paths as
src/cli/cmd_canvas.cpp kEndpoints and the canvas_endpoints: block in
labtalk/registries/lms.yaml) with FAKE data: course CNV101, one teacher, one
student. It is not Canvas and copies nothing from canvas-lms (AGPL-3.0); the
JSON shapes follow the public API documentation's field names only.

Why it exists: a real Canvas will not, on demand, send a Link header that
points at another host, throttle a request, or say a token expired. Those are
exactly the paths the CANVAS client must get right (doc section 6), so the
fixture server makes them happen:

  - every list endpoint pages with per_page (default 10) and an absolute
    Link header (rel current, next, prev, first, last);
  - /api/v1/courses/666/assignments sends rel="next" to http://other.invalid
    (the same-origin trap: the client must stop and NOT send the token);
  - /api/v1/courses/429/assignments answers 429 with Retry-After: 1 the first
    two times, then 200 (throttle back-off);
  - /api/v1/courses/403/assignments answers 403 "Rate Limit Exceeded" once
    (older sites throttle with 403);
  - /api/v1/courses/302/assignments answers 302 with Location on
    http://other.invalid (the redirect trap: the client must not follow it
    with the token);
  - a request whose token is not the fixture token gets 401 and
    WWW-Authenticate, as Canvas does;
  - a request that carries access_token in the URL is refused with 400, so a
    test can prove the client never puts the token there.

OAuth2 (AIF-198 C4). The server also plays Canvas's sign-in endpoints, so
CANVAS LOGIN can be tested with no school and no browser:

  - GET /login/oauth2/auth checks the client id, response_type=code, a
    loopback redirect, and PKCE (S256; required for a public client), then
    "consents" at once and answers 302 to the redirect with code and state.
    Add x_fixture=deny to the address to get error=access_denied instead.
  - POST /login/oauth2/token takes grant_type authorization_code (single-use
    code, redirect and code_verifier checked) or refresh_token. A
    confidential client must send its secret; a public one rotates its
    refresh token on every refresh, as Canvas does.
  - DELETE /login/oauth2/token revokes the bearer token.
  - Three fake developer keys (FIXTURE_CLIENTS): public, confidential, and a
    public one whose access tokens last 5 seconds (so the refresh path runs).
    Issued access tokens are accepted by every read endpoint.

It listens on 127.0.0.1 only. GET /__fixture/requests (no token) returns the
requests seen so far (path, query keys, whether Authorization was present;
never the token value; for the OAuth2 endpoints, the form and query keys
only), so a test can check what the client sent.
"""
from __future__ import annotations

import argparse
import base64
import hashlib
import hmac
import json
import os
import secrets
import threading
import time
from datetime import date, timedelta
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlencode, urlsplit, urlunsplit

FIXTURE_TOKEN = "7~fixture0token0for0x64base0tests0only"

# Fake developer keys (AIF-198 C4). The secret is a published fake that only
# this server accepts.
FIXTURE_SECRET = "fixture0client0secret0for0x64base0tests"
FIXTURE_CLIENTS = {
    "10000000000001": {"kind": "public", "secret": None, "ttl": 3600},
    "10000000000002": {"kind": "confidential", "secret": FIXTURE_SECRET, "ttl": 3600},
    "10000000000003": {"kind": "short", "secret": None, "ttl": 5},
}
CLIENT_BY_KIND = {v["kind"]: k for k, v in FIXTURE_CLIENTS.items()}

USER = {"id": 4001, "name": "Casey Student (fake)", "sortable_name": "Student (fake), Casey",
        "short_name": "Casey", "login_id": "cstudent", "locale": "en", "time_zone": "America/Los_Angeles"}
PROFILE = dict(USER, primary_email=None, bio=None)

TERM = {"id": 1, "name": "Fall 2026 (fake)"}
COURSES = [
    {"id": 101, "name": "CNV101 -- x64base Canvas sandbox (fake)", "course_code": "CNV101",
     "workflow_state": "available", "start_at": "2026-09-01T07:00:00Z", "end_at": "2026-12-20T08:00:00Z",
     "enrollment_term_id": 1, "term": TERM,
     "enrollments": [{"type": "student", "computed_current_score": 87.5, "computed_current_grade": "B+"}]},
    {"id": 102, "name": "CNV102 -- hidden totals (fake)", "course_code": "CNV102",
     "workflow_state": "available", "start_at": None, "end_at": None,
     "enrollment_term_id": 1, "term": TERM,
     "enrollments": [{"type": "student", "computed_current_score": None, "computed_current_grade": None}]},
]

ITEMS = {
    201: [
        {"id": 301, "position": 1, "title": "Welcome page", "type": "Page", "content_id": 0, "indent": 0,
         "html_url": "/courses/101/modules/items/301"},
        {"id": 302, "position": 2, "title": "Lab 1 -- Database literacy", "type": "Assignment", "content_id": 501,
         "indent": 1, "html_url": "/courses/101/modules/items/302"},
    ],
    202: [
        {"id": 303, "position": 1, "title": "Lab 2 -- <b>Joins</b>", "type": "Assignment", "content_id": 502,
         "indent": 0, "html_url": "/courses/101/modules/items/303"},
    ],
}
MODULES = [
    {"id": 201, "position": 1, "name": "Week 1", "state": "completed", "unlock_at": None, "items_count": 2,
     "published": True},
    {"id": 202, "position": 2, "name": "Week 2", "state": "unlocked", "unlock_at": "2026-09-08T07:00:00Z",
     "items_count": 1, "published": True},
]

ASSIGNMENTS = [
    {"id": 501, "course_id": 101, "name": "Lab 1 -- Database literacy", "due_at": "2026-12-20T07:59:00Z",
     "lock_at": None, "unlock_at": None, "points_possible": 100.0, "submission_types": ["online_upload"],
     "grading_type": "points", "published": True, "html_url": "/courses/101/assignments/501"},
    {"id": 502, "course_id": 101, "name": "Lab 2 -- <b>Joins</b> &amp; keys", "due_at": None,
     "lock_at": None, "unlock_at": None, "points_possible": 50.0,
     "submission_types": ["online_text_entry", "online_url"], "grading_type": "points", "published": True,
     "html_url": "/courses/101/assignments/502"},
]
# Twelve extra assignments in course 103, so per_page=5 gives three pages.
MANY = [dict(ASSIGNMENTS[0], id=600 + i, course_id=103, name=f"Quiz {i} (fake)",
             html_url=f"/courses/103/assignments/{600 + i}") for i in range(1, 13)]

SUBMISSIONS = {
    501: {"assignment_id": 501, "user_id": 4001, "workflow_state": "graded", "submitted_at": "2026-12-01T18:30:00Z",
          "attempt": 1, "score": 87.5, "grade": "87.5", "late": False, "missing": False, "excused": False,
          "graded_at": "2026-12-03T17:00:00Z"},
    502: {"assignment_id": 502, "user_id": 4001, "workflow_state": "unsubmitted", "submitted_at": None,
          "attempt": None, "score": None, "grade": None, "late": False, "missing": False, "excused": None,
          "graded_at": None},
}

ENROLLMENTS = [
    {"course_id": 101, "type": "StudentEnrollment", "grades": {"current_score": 87.5, "final_score": 58.33,
                                                              "current_grade": "B+", "final_grade": "F"}},
    {"course_id": 102, "type": "StudentEnrollment", "grades": {"current_score": None, "final_score": None,
                                                              "current_grade": None, "final_grade": None}},
]

EVENTS = [
    {"id": "assignment_501", "title": "Lab 1 -- Database literacy", "context_code": "course_101",
     "type": "assignment", "start_at": "2026-12-20T07:59:00Z", "end_at": "2026-12-20T07:59:00Z",
     "all_day": False, "html_url": "/courses/101/assignments/501"},
    {"id": 9001, "title": "Office hours (fake)", "context_code": "course_101", "type": "event",
     "start_at": "2026-12-15T22:00:00Z", "end_at": "2026-12-15T23:00:00Z", "all_day": False,
     "html_url": "/calendar?event_id=9001"},
]


class State:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.requests: list[dict] = []
        self.hits: dict[str, int] = {}
        self.codes: dict[str, dict] = {}      # code -> client, redirect, challenge
        self.access: dict[str, dict] = {}     # access token -> client, expires
        self.refresh: dict[str, str] = {}     # refresh token -> client

    def hit(self, key: str) -> int:
        with self.lock:
            self.hits[key] = self.hits.get(key, 0) + 1
            return self.hits[key]


def make_handler(state: State, token: str):
    class Handler(BaseHTTPRequestHandler):
        server_version = "x64base-canvas-fixture/1"

        def log_message(self, fmt: str, *args) -> None:  # quiet
            return

        # -- helpers ---------------------------------------------------------
        def _send(self, status: int, body, headers: dict | None = None) -> None:
            data = json.dumps(body).encode("utf-8")
            self.send_response(status)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.send_header("X-Request-Cost", "0.5")
            self.send_header("X-Rate-Limit-Remaining", "699.5")
            for k, v in (headers or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(data)

        def _error(self, status: int, message: str, headers: dict | None = None) -> None:
            self._send(status, {"errors": [{"message": message}]}, headers)

        def _base(self) -> str:
            host = self.headers.get("Host") or f"127.0.0.1:{self.server.server_address[1]}"
            return f"http://{host}"

        def _page(self, path: str, query: dict, items: list, next_override: str | None = None) -> None:
            try:
                per_page = max(1, min(100, int(query.get("per_page", ["10"])[0])))
                page = max(1, int(query.get("page", ["1"])[0]))
            except ValueError:
                self._error(400, "bad per_page or page")
                return
            last = max(1, (len(items) + per_page - 1) // per_page)
            chunk = items[(page - 1) * per_page: page * per_page]
            keep = {k: v for k, v in query.items() if k not in ("page", "per_page")}

            def url(n: int) -> str:
                q = [(k, x) for k, vs in keep.items() for x in vs] + [("page", str(n)), ("per_page", str(per_page))]
                return f"{self._base()}{path}?{urlencode(q)}"

            links = [f'<{url(page)}>; rel="current"']
            if next_override:
                links.append(f'<{next_override}>; rel="next"')
            elif page < last:
                links.append(f'<{url(page + 1)}>; rel="next"')
            if page > 1:
                links.append(f'<{url(page - 1)}>; rel="prev"')
            links.append(f'<{url(1)}>; rel="first"')
            links.append(f'<{url(last)}>; rel="last"')
            self._send(200, chunk, {"Link": ",".join(links)})

        # -- GET ---------------------------------------------------------------
        def do_GET(self) -> None:  # noqa: N802 (http.server API)
            parts = urlsplit(self.path)
            path, query = parts.path, parse_qs(parts.query, keep_blank_values=True)
            auth = self.headers.get("Authorization", "")

            if path == "/__fixture/requests":
                with state.lock:
                    self._send(200, list(state.requests))
                return

            kind = self._bearer_kind(auth)
            with state.lock:
                state.requests.append({"method": "GET", "path": path, "query_keys": sorted(query.keys()),
                                       "authorization": bool(auth), "bearer": kind})

            if path == "/login/oauth2/auth":
                return self._oauth_auth(query)

            if "access_token" in query:
                self._error(400, "fixture refuses access_token in the URL; send Authorization: Bearer")
                return
            if kind not in ("fixture", "oauth"):
                self._error(401, "Invalid access token.", {"WWW-Authenticate": 'Bearer realm="canvas-lms"'})
                return

            seg = [s for s in path.split("/") if s]
            if seg[:2] != ["api", "v1"]:
                self._error(404, "The specified resource does not exist.")
                return
            seg = seg[2:]

            if seg == ["users", "self"]:
                return self._send(200, USER)
            if seg == ["users", "self", "profile"]:
                return self._send(200, PROFILE)
            if seg == ["users", "self", "enrollments"]:
                return self._page(path, query, ENROLLMENTS)
            if seg == ["courses"]:
                return self._page(path, query, COURSES)
            if seg == ["calendar_events"]:
                codes = query.get("context_codes[]", [])
                kind = query.get("type", ["event"])[0]
                rows = [e for e in EVENTS if e["type"] == kind and (not codes or e["context_code"] in codes)]
                return self._page(path, query, rows)
            if len(seg) >= 2 and seg[0] == "courses" and seg[1].isdigit():
                cid = int(seg[1])
                rest = seg[2:]
                if rest == ["assignments"]:
                    if cid == 666:
                        return self._page(path, query, ASSIGNMENTS[:1],
                                          next_override="http://other.invalid/api/v1/courses/666/assignments?page=2")
                    if cid == 302:
                        self.send_response(302)
                        self.send_header("Location", "http://other.invalid/api/v1/courses/302/assignments")
                        self.send_header("Content-Length", "0")
                        self.end_headers()
                        return
                    if cid == 429 and state.hit("429") <= 2:
                        return self._error(429, "Rate Limit Exceeded", {"Retry-After": "1"})
                    if cid == 403 and state.hit("403") <= 1:
                        return self._error(403, "Rate Limit Exceeded")
                    if cid == 103:
                        return self._page(path, query, MANY)
                    if cid in (101, 429, 403):
                        return self._page(path, query, ASSIGNMENTS)
                    return self._page(path, query, [])
                if rest == ["modules"] and cid == 101:
                    want_items = "items" in query.get("include[]", [])
                    mods = [dict(m, items=ITEMS[m["id"]]) if want_items else m for m in MODULES]
                    return self._page(path, query, mods)
                if len(rest) == 3 and rest[0] == "modules" and rest[2] == "items" and rest[1].isdigit():
                    return self._page(path, query, ITEMS.get(int(rest[1]), []))
                if len(rest) == 4 and rest[0] == "assignments" and rest[2:] == ["submissions", "self"]:
                    sub = SUBMISSIONS.get(int(rest[1])) if rest[1].isdigit() else None
                    if sub is None:
                        return self._error(404, "The specified resource does not exist.")
                    return self._send(200, sub)
                if rest == ["students", "submissions"]:
                    rows = [dict(s, assignment={"id": a["id"], "name": a["name"],
                                                "points_possible": a["points_possible"]})
                            for a in ASSIGNMENTS if a["course_id"] == cid
                            for s in [SUBMISSIONS[a["id"]]]]
                    return self._page(path, query, rows)
                if cid not in (101, 102, 103):
                    return self._error(404, "The specified resource does not exist.")
            self._error(404, "The specified resource does not exist.")

        # -- OAuth2 (C4) -------------------------------------------------------
        def _bearer_kind(self, auth: str) -> str:
            if not auth.startswith("Bearer "):
                return "none"
            value = auth[len("Bearer "):]
            if value == token:
                return "fixture"
            with state.lock:
                t = state.access.get(value)
            if t is None:
                return "unknown"
            return "oauth" if t["expires"] > time.time() else "expired"

        def _oauth_fail(self, status: int, error: str, description: str) -> None:
            self._send(status, {"error": error, "error_description": description})

        def _oauth_auth(self, query: dict) -> None:
            q = {k: v[0] for k, v in query.items()}
            client = FIXTURE_CLIENTS.get(q.get("client_id", ""))
            if client is None:
                return self._oauth_fail(400, "invalid_client", "unknown client_id")
            redirect = q.get("redirect_uri", "")
            r = urlsplit(redirect)
            if r.scheme != "http" or r.hostname not in ("127.0.0.1", "localhost"):
                return self._oauth_fail(400, "invalid_request", "redirect_uri does not match client settings")
            back = {"state": q["state"]} if "state" in q else {}

            def go(params: dict) -> None:
                sep = "&" if r.query else "?"
                self.send_response(302)
                self.send_header("Location", redirect + sep + urlencode({**params, **back}))
                self.send_header("Content-Length", "0")
                self.end_headers()

            if q.get("response_type") != "code":
                return go({"error": "unsupported_response_type"})
            challenge = q.get("code_challenge")
            if challenge and q.get("code_challenge_method") != "S256":
                return go({"error": "invalid_request", "error_description": "only S256"})
            if client["secret"] is None and not challenge:
                return go({"error": "invalid_request", "error_description": "a public client must use PKCE"})
            if q.get("x_fixture") == "deny":
                return go({"error": "access_denied", "error_description": "the user denied the request"})
            code = secrets.token_urlsafe(24)
            with state.lock:
                state.codes[code] = {"client": q["client_id"], "redirect": redirect, "challenge": challenge}
            return go({"code": code})

        def _issue(self, client_id: str, rotate_refresh: str | None = None) -> dict:
            client = FIXTURE_CLIENTS[client_id]
            access = "fixture-oauth-" + secrets.token_urlsafe(24)
            with state.lock:
                state.access[access] = {"client": client_id, "expires": time.time() + client["ttl"]}
                if rotate_refresh is None:
                    rt = "fixture-refresh-" + secrets.token_urlsafe(24)
                    state.refresh[rt] = client_id
                else:
                    rt = rotate_refresh
            out = {"access_token": access, "token_type": "Bearer", "expires_in": client["ttl"],
                   "user": {"id": USER["id"], "name": USER["name"], "global_id": "10000000004001"}}
            if rt:
                out["refresh_token"] = rt
            return out

        def _secret_ok(self, client: dict, form: dict) -> bool:
            sent = form.get("client_secret")
            if client["secret"] is None:
                return sent is None
            return sent is not None and hmac.compare_digest(sent, client["secret"])

        def _form(self) -> dict:
            n = int(self.headers.get("Content-Length") or 0)
            raw = self.rfile.read(n).decode("utf-8") if n else ""
            return {k: v[0] for k, v in parse_qs(raw, keep_blank_values=True).items()}

        def do_POST(self) -> None:  # noqa: N802
            parts = urlsplit(self.path)
            if parts.path != "/login/oauth2/token":
                return self._error(405, "fixture server is read-only (GET only)")
            form = self._form()
            with state.lock:
                state.requests.append({"method": "POST", "path": parts.path, "form_keys": sorted(form.keys()),
                                       "grant_type": form.get("grant_type", "")})
            if "access_token" in parse_qs(parts.query):
                return self._oauth_fail(400, "invalid_request", "no tokens in the URL")
            client_id = form.get("client_id", "")
            client = FIXTURE_CLIENTS.get(client_id)
            if client is None:
                return self._oauth_fail(401, "invalid_client", "unknown client_id")
            grant = form.get("grant_type")
            if grant == "authorization_code":
                with state.lock:
                    c = state.codes.pop(form.get("code", ""), None)
                if c is None or c["client"] != client_id:
                    return self._oauth_fail(400, "invalid_grant", "authorization_code not found")
                if form.get("redirect_uri") != c["redirect"]:
                    return self._oauth_fail(400, "invalid_grant", "redirect_uri does not match")
                if c["challenge"]:
                    verifier = form.get("code_verifier", "")
                    calc = base64.urlsafe_b64encode(hashlib.sha256(verifier.encode()).digest()).rstrip(b"=").decode()
                    if not hmac.compare_digest(calc, c["challenge"]):
                        return self._oauth_fail(400, "invalid_grant", "code_verifier does not match")
                elif client["secret"] is None:
                    return self._oauth_fail(400, "invalid_grant", "a public client must use PKCE")
                if not self._secret_ok(client, form):
                    return self._oauth_fail(401, "invalid_client", "invalid client secret")
                return self._send(200, self._issue(client_id))
            if grant == "refresh_token":
                rt = form.get("refresh_token", "")
                with state.lock:
                    owner = state.refresh.get(rt)
                if owner != client_id:
                    return self._oauth_fail(400, "invalid_grant", "refresh_token not found")
                if not self._secret_ok(client, form):
                    return self._oauth_fail(401, "invalid_client", "invalid client secret")
                if client["secret"] is None:
                    # Canvas rotates a public client's refresh token on every use.
                    with state.lock:
                        del state.refresh[rt]
                    return self._send(200, self._issue(client_id))
                return self._send(200, self._issue(client_id, rotate_refresh=""))
            return self._oauth_fail(400, "unsupported_grant_type", "grant_type not supported")

        def do_DELETE(self) -> None:  # noqa: N802
            parts = urlsplit(self.path)
            auth = self.headers.get("Authorization", "")
            kind = self._bearer_kind(auth)
            with state.lock:
                state.requests.append({"method": "DELETE", "path": parts.path, "authorization": bool(auth),
                                       "bearer": kind})
            if parts.path != "/login/oauth2/token":
                return self._error(405, "fixture server is read-only (GET only)")
            value = auth[len("Bearer "):] if auth.startswith("Bearer ") else ""
            with state.lock:
                t = state.access.pop(value, None)
                if t is not None:
                    for rt, owner in list(state.refresh.items()):
                        if owner == t["client"]:
                            del state.refresh[rt]
            if t is None:
                return self._error(401, "Invalid access token.")
            return self._send(200, {})

        do_PUT = do_PATCH = do_POST

    return Handler


def serve(port: int = 8790, token: str = FIXTURE_TOKEN) -> ThreadingHTTPServer:
    """Start on 127.0.0.1:<port> (0 = any free port) in a daemon thread."""
    state = State()
    httpd = ThreadingHTTPServer(("127.0.0.1", port), make_handler(state, token))
    httpd.fixture_state = state  # type: ignore[attr-defined]
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    return httpd


def state_dir() -> Path:
    """Where CANVAS looks for its token files (same order as lms_core state_dir)."""
    if os.environ.get("X64BASE_CANVAS_STATE"):
        return Path(os.environ["X64BASE_CANVAS_STATE"])
    if os.environ.get("LOCALAPPDATA"):
        return Path(os.environ["LOCALAPPDATA"]) / "x64base" / "canvas"
    return Path.home() / ".local" / "share" / "x64base" / "canvas"


def site_slug(url: str) -> str:
    """The engine's slug for a site URL (lms_core make_site): host, then -port if not default."""
    u = urlsplit(url.rstrip("/"))
    slug = "".join(c if c.isalnum() else "-" for c in (u.hostname or "").lower())
    default = 443 if u.scheme == "https" else 80
    port = u.port or default
    return slug if port == default else f"{slug}-{port}"


def write_token(site: str, days: int = 60) -> Path:
    """Write the FAKE fixture token where CANVAS reads it, mode 0600, plus <slug>.expires.

    The value is a published fake that only this server accepts, so this is
    safe in a spec or CI; it is never a real Canvas token. CANVAS accepts a
    plain token file only for a loopback site.
    """
    d = state_dir()
    d.mkdir(parents=True, exist_ok=True)
    slug = site_slug(site)
    tok = d / f"{slug}.token"
    fd = os.open(tok, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w", encoding="ascii") as f:
        f.write(FIXTURE_TOKEN + "\n")
    (d / f"{slug}.expires").write_text((date.today() + timedelta(days=days)).isoformat() + "\n",
                                      encoding="ascii")
    return tok


def write_client(site: str, kind: str) -> Path:
    """Write <slug>.client (and <slug>.secret for the confidential key) where
    CANVAS reads them, as CANVAS CLIENT SET would, without a console.

    The ids and the secret are published fakes only this server accepts."""
    d = state_dir()
    d.mkdir(parents=True, exist_ok=True)
    slug = site_slug(site)
    cid = CLIENT_BY_KIND[kind]
    (d / f"{slug}.client").write_text(json.dumps({"client_id": cid, "port": 0}) + "\n", encoding="ascii")
    sec = d / f"{slug}.secret"
    if FIXTURE_CLIENTS[cid]["secret"]:
        fd = os.open(sec, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w", encoding="ascii") as f:
            f.write(FIXTURE_CLIENTS[cid]["secret"] + "\n")
    elif sec.exists():
        sec.unlink()
    return d / f"{slug}.client"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--port", type=int, default=8790)
    ap.add_argument("--print-token", action="store_true",
                    help="print the fixture token (fake; only this server accepts it) and exit")
    ap.add_argument("--write-token", metavar="SITE", nargs="?", const="",
                    help="write the fake token (and a 60-day .expires) where CANVAS reads it for SITE "
                         "(default http://127.0.0.1:<port>), then exit; used by spec CANVASRO")
    ap.add_argument("--write-client", metavar="SITE", nargs="?", const="",
                    help="write a fake OAuth2 client (see --client) where CANVAS reads it for SITE, then exit")
    ap.add_argument("--client", choices=sorted(CLIENT_BY_KIND), default="public",
                    help="which fake developer key --write-client stores (default public)")
    args = ap.parse_args()
    if args.write_client is not None:
        site = args.write_client or f"http://127.0.0.1:{args.port}"
        print(f"canvas fixture: fake {args.client} OAuth2 client for {site} written to {write_client(site, args.client)}")
        return 0
    if args.print_token:
        print(FIXTURE_TOKEN)
        return 0
    if args.write_token is not None:
        site = args.write_token or f"http://127.0.0.1:{args.port}"
        print(f"canvas fixture: fake token for {site} written to {write_token(site)}")
        return 0
    httpd = serve(args.port)
    print(f"canvas fixture server on http://127.0.0.1:{httpd.server_address[1]} (fake data; Ctrl+C stops)")
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        pass
    httpd.shutdown()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
