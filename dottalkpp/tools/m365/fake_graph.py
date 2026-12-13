#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: loopback fake of Microsoft Graph and of m365_token.py for M365 tests
# project: project.x64base.runtime
# lane: m365_command
# owner: member.derald
# status: experimental
"""Offline harness for the M365 command (AIF-199). No Microsoft account, no network.

Two roles in one file:

  serve <port>   A loopback HTTP server that answers like Graph for
                 GET /v1.0/me and GET /v1.0/me/calendarView (two pages, an
                 all-day event, a cancelled one, one past midnight UTC).
                 It refuses any request whose Authorization is not
                 "Bearer fake-token" with 401, and answers 403 for
                 /v1.0/me/forbidden.
  acquire ...    Stands in for m365_token.py: prints "<expires> fake-token".
  status|login|logout
                 Exit 0 without network.

Use:
  python fake_graph.py serve 8765 &
  set DOTTALK_M365_GRAPH_BASE=http://127.0.0.1:8765/v1.0
  set DOTTALK_M365_HELPER=<path to this file>
  then M365 ME / M365 LIST CAL inside DotTalk++.
"""

import json
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlparse

TOKEN = "fake-token"


def events_page_1(base):
    return {
        "value": [
            {"subject": "Office hours", "isAllDay": False, "isCancelled": False, "showAs": "busy",
             "start": {"dateTime": "2026-12-14T17:00:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-14T18:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": "Room 101"}},
            {"subject": "Semester break", "isAllDay": True, "isCancelled": False, "showAs": "free",
             "start": {"dateTime": "2026-12-15T00:00:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-16T00:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": ""}},
        ],
        "@odata.nextLink": base + "/me/calendarView?page=2",
    }


def events_page_2():
    return {
        "value": [
            {"subject": "Late review\nsecond line", "isAllDay": False, "isCancelled": True, "showAs": "tentative",
             "start": {"dateTime": "2026-12-16T23:30:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-17T01:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": "Online"}},
        ]
    }


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):  # keep the console quiet
        pass

    def send_json(self, code, obj):
        body = json.dumps(obj).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.headers.get("Authorization") != "Bearer " + TOKEN:
            return self.send_json(401, {"error": {"code": "InvalidAuthenticationToken", "message": "fake: bad token"}})
        u = urlparse(self.path)
        base = f"http://{self.headers.get('Host')}/v1.0"
        if u.path == "/v1.0/me":
            return self.send_json(200, {"displayName": "Test Student", "userPrincipalName": "student@example.edu",
                                        "mail": "student@example.edu"})
        if u.path == "/v1.0/me/calendarView":
            q = parse_qs(u.query)
            if q.get("page") == ["2"]:
                return self.send_json(200, events_page_2())
            if "startDateTime" not in q or "endDateTime" not in q:
                return self.send_json(400, {"error": {"code": "ErrorInvalidParameter", "message": "fake: window missing"}})
            return self.send_json(200, events_page_1(base))
        if u.path == "/v1.0/me/forbidden":
            return self.send_json(403, {"error": {"code": "ErrorAccessDenied", "message": "fake: access is denied"}})
        return self.send_json(404, {"error": {"code": "NotFound", "message": "fake: no such path"}})


def main(argv):
    if not argv:
        print(__doc__)
        return 1
    cmd = argv[0]
    if cmd == "serve":
        port = int(argv[1]) if len(argv) > 1 else 8765
        HTTPServer(("127.0.0.1", port), Handler).serve_forever()
        return 0
    if cmd == "acquire":
        print(f"{int(time.time()) + 3600} {TOKEN}")
        return 0
    if cmd in ("status", "login", "logout"):
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
