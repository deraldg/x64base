#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: a stand-in for the few Google addresses GOOGLE uses (AIF-223)
# project: project.x64base.runtime
# lane: google_command
# owner: member.derald
# status: candidate
"""A small server on 127.0.0.1 that answers like Google, for tests.

It checks what Google checks: the client, the redirect address, PKCE, that a
code works once, that a token carries the calendar permission, that an event id
uses only a-v and 0-9, and that an id stays taken after its event is removed.
It holds everything in memory. Nothing here talks to Google.
"""
from __future__ import annotations

import base64
import hashlib
import json
import re
import secrets
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlencode, urlsplit

CLIENT_ID = "1234567890-fakefakefake.apps.googleusercontent.com"
CLIENT_SECRET = "FAKE-SECRET-not-real"
EMAIL = "sample.person@example.com"
CAL_SCOPE = "https://www.googleapis.com/auth/calendar.app.created"


class State:
    def __init__(self) -> None:
        self.lock = threading.Lock()
        self.codes: dict[str, dict] = {}
        self.refresh: dict[str, str] = {}     # refresh token -> scope
        self.access: dict[str, str] = {}      # access token -> scope
        self.calendars: dict[str, dict] = {}  # id -> {summary, events}
        self.log: list[tuple[str, str, int]] = []
        self.expires_in = 3600
        self.untick_calendar = False          # the person leaves the box empty
        self.busy = 0                         # answer "slow down" this many times
        self.page = 2                         # events on one page, small on purpose


def handler(st: State):
    class H(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a) -> None:
            pass

        def send(self, code: int, body: dict | None = None, headers: dict | None = None) -> None:
            st.log.append((self.command, urlsplit(self.path).path, code))
            data = b"" if body is None else json.dumps(body).encode()
            self.send_response(code)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(data)))
            for k, v in (headers or {}).items():
                self.send_header(k, v)
            self.end_headers()
            self.wfile.write(data)

        def api_error(self, code: int, reason: str, message: str) -> None:
            self.send(code, {"error": {"code": code, "message": message, "errors": [{"reason": reason}]}})

        def body(self) -> bytes:
            return self.rfile.read(int(self.headers.get("Content-Length") or 0))

        def scope(self) -> str | None:
            return st.access.get((self.headers.get("Authorization") or "").removeprefix("Bearer "))

        # --- sign-in ---------------------------------------------------------
        def auth(self, q: dict) -> None:
            want = q.get("scope", "").split()
            back = q.get("redirect_uri", "")
            if (q.get("client_id") != CLIENT_ID or q.get("response_type") != "code"
                    or not re.fullmatch(r"http://127\.0\.0\.1:\d+", back)
                    or q.get("code_challenge_method") != "S256" or len(q.get("code_challenge", "")) != 43):
                self.send(400, {"error": "invalid_request"})
                return
            if q.get("x_fake") == "deny":
                out = {"error": "access_denied", "state": q["state"]}
            else:
                if st.untick_calendar:
                    want = [w for w in want if w != CAL_SCOPE]
                code = secrets.token_urlsafe(16)
                st.codes[code] = {"scope": " ".join(want), "challenge": q["code_challenge"], "redirect": back}
                out = {"code": code, "state": q["state"], "scope": " ".join(want)}
            self.send(302, None, {"Location": back + "/?" + urlencode(out)})

        def token(self, f: dict) -> None:
            if f.get("client_id") != CLIENT_ID or f.get("client_secret") != CLIENT_SECRET:
                self.send(401, {"error": "invalid_client", "error_description": "The OAuth client was not found."})
                return
            if f.get("grant_type") == "authorization_code":
                c = st.codes.pop(f.get("code", ""), None)
                dig = hashlib.sha256(f.get("code_verifier", "").encode()).digest()
                if (c is None or c["redirect"] != f.get("redirect_uri")
                        or base64.urlsafe_b64encode(dig).rstrip(b"=").decode() != c["challenge"]):
                    self.send(400, {"error": "invalid_grant", "error_description": "Bad Request"})
                    return
                scope, rt = c["scope"], "fake-refresh-" + secrets.token_urlsafe(8)
                st.refresh[rt] = scope
            else:
                scope, rt = st.refresh.get(f.get("refresh_token", "")), None
                if scope is None:
                    self.send(400, {"error": "invalid_grant", "error_description": "Token has been expired or revoked."})
                    return
            at = "fake-access-" + secrets.token_urlsafe(8)
            st.access[at] = scope
            out = {"access_token": at, "expires_in": st.expires_in, "scope": scope, "token_type": "Bearer"}
            if rt:
                out["refresh_token"] = rt
            self.send(200, out)

        # --- calendar --------------------------------------------------------
        def calendar(self, path: str, q: dict, raw: bytes) -> None:
            scope = self.scope()
            if scope is None:
                self.api_error(401, "authError", "Invalid Credentials")
                return
            if CAL_SCOPE not in scope.split():
                self.api_error(403, "insufficientPermissions", "Insufficient Permission")
                return
            if st.busy > 0:
                st.busy -= 1
                self.api_error(403, "rateLimitExceeded", "Rate Limit Exceeded")
                return
            obj = json.loads(raw) if raw else {}
            if path == "/calendars" and self.command == "POST":
                cid = "fake" + secrets.token_hex(4) + "@group.calendar.google.com"
                st.calendars[cid] = {"summary": obj["summary"], "events": {}}
                self.send(200, {"id": cid, "summary": obj["summary"]})
                return
            m = re.fullmatch(r"/calendars/([^/]+)/events(?:/([^/]+))?", path)
            cal = st.calendars.get(unquote(m.group(1))) if m else None
            if cal is None:
                self.api_error(404, "notFound", "Not Found")
                return
            ev, eid = cal["events"], m.group(2)
            if self.command == "GET":
                rows = [e for e in ev.values() if e["status"] != "cancelled"]
                if "privateExtendedProperty" in q:
                    k, v = q["privateExtendedProperty"].split("=")
                    rows = [e for e in rows if e.get("extendedProperties", {}).get("private", {}).get(k) == v]
                key = lambda e: e["start"].get("dateTime") or e["start"]["date"]
                if "timeMin" in q:
                    rows = [e for e in rows if q["timeMin"][:10] <= key(e)[:10] <= q["timeMax"][:10]]
                rows.sort(key=key)
                at = int(q.get("pageToken", 0))
                out = {"items": rows[at:at + st.page]}
                if at + st.page < len(rows):
                    out["nextPageToken"] = str(at + st.page)
                self.send(200, out)
                return
            if self.command == "DELETE":
                if eid not in ev or ev[eid]["status"] == "cancelled":
                    self.api_error(410, "deleted", "Resource has been deleted")
                    return
                ev[eid]["status"] = "cancelled"
                self.send(204)
                return
            if "start" not in obj or "end" not in obj:
                self.api_error(400, "required", "Missing start or end")
                return
            if self.command == "POST":
                eid = obj.get("id") or secrets.token_hex(13)
                if not re.fullmatch(r"[a-v0-9]{5,1024}", eid):
                    self.api_error(400, "invalid", "Invalid resource id value.")
                    return
                if eid in ev:
                    self.api_error(409, "duplicate", "The requested identifier already exists.")
                    return
            elif eid not in ev:
                self.api_error(404, "notFound", "Not Found")
                return
            obj.update(id=eid, status=obj.get("status", "confirmed"))
            ev[eid] = obj
            self.send(200, obj)

        def route(self) -> None:
            raw = self.body()
            u = urlsplit(self.path)
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            with st.lock:
                if u.path == "/o/oauth2/v2/auth":
                    self.auth(q)
                elif u.path == "/token":
                    self.token({k: v[0] for k, v in parse_qs(raw.decode()).items()})
                elif u.path == "/revoke":
                    t = parse_qs(raw.decode()).get("token", [""])[0]
                    known = st.refresh.pop(t, None)
                    self.send(200 if known is not None else 400, {} if known is not None else {"error": "invalid_token"})
                elif u.path == "/v1/userinfo":
                    if self.scope() is None:
                        self.send(401, {"error": "invalid_request"})
                    else:
                        self.send(200, {"sub": "100000000000000000001", "email": EMAIL, "email_verified": True})
                elif u.path.startswith("/calendar/v3"):
                    self.calendar(u.path[len("/calendar/v3"):], q, raw)
                else:
                    self.send(404, {"error": "not_found"})

        do_GET = do_POST = do_PUT = do_DELETE = route

    return H


def serve() -> tuple[ThreadingHTTPServer, State, str]:
    st = State()
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), handler(st))
    httpd.daemon_threads = True
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    return httpd, st, f"http://127.0.0.1:{httpd.server_address[1]}"
