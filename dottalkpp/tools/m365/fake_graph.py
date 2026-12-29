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
                 all-day event, a cancelled one, one past midnight UTC),
                 the Inbox (S3: read, unread, no sender name, attachment),
                 and OneDrive folders (S3: root in two pages; "School Work";
                 "Locked" answers 403; "Evil" returns a next link to another
                 host, which the engine must refuse).
                 POST /v1.0/me/sendMail (S4): checks the JSON shape, answers 202
                 with an empty body, and appends what it got to the file named by
                 FAKE_M365_SENT_LOG (if set); a recipient blocked@example.com gets
                 403 ErrorSendAsDenied.
                 It refuses any request whose Authorization is not
                 "Bearer fake-token" with 401, and answers 403 for
                 /v1.0/me/forbidden.
  acquire ...    Stands in for m365_token.py: prints "<expires> fake-token".
                 With FAKE_M365_DENY_SCOPES=Mail.Read (comma list) it exits 3
                 (consent needed) for a request naming one of those scopes.
  status|login|logout
                 Exit 0 without network; login says which sign-in it was asked for.

Use:
  python fake_graph.py serve 8765 &
  set DOTTALK_M365_GRAPH_BASE=http://127.0.0.1:8765/v1.0
  set DOTTALK_M365_HELPER=<path to this file>
  then M365 ME / M365 LIST CAL inside DotTalk++.
"""

import json
import os
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlparse

TOKEN = "fake-token"


def events_page_1(base):
    return {
        "value": [
            {"id": "AAMk-evt-1", "subject": "Office hours", "isAllDay": False, "isCancelled": False, "showAs": "busy",
             "start": {"dateTime": "2026-12-14T17:00:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-14T18:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": "Room 101"}},
            {"id": "AAMk-evt-2", "subject": "Semester break", "isAllDay": True, "isCancelled": False, "showAs": "free",
             "start": {"dateTime": "2026-12-15T00:00:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-16T00:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": ""}},
        ],
        "@odata.nextLink": base + "/me/calendarView?page=2",
    }


def events_page_2():
    return {
        "value": [
            {"id": "AAMk-evt-3", "subject": "Late review\nsecond line", "isAllDay": False, "isCancelled": True, "showAs": "tentative",
             "start": {"dateTime": "2026-12-16T23:30:00.0000000", "timeZone": "UTC"},
             "end": {"dateTime": "2026-12-17T01:00:00.0000000", "timeZone": "UTC"},
             "location": {"displayName": "Online"}},
        ]
    }


def inbox():
    return {"value": [
        {"id": "AAMk-msg-1", "receivedDateTime": "2026-12-13T16:05:00Z", "isRead": False, "hasAttachments": True,
         "subject": "Lab 7 feedback", "from": {"emailAddress": {"name": "Prof. Example", "address": "prof@example.edu"}}},
        {"id": "AAMk-msg-2", "receivedDateTime": "2026-12-12T22:40:00Z", "isRead": True, "hasAttachments": False,
         "subject": "", "from": {"emailAddress": {"name": "", "address": "noreply@example.org"}}},
        {"id": "AAMk-msg-3", "receivedDateTime": "2026-12-11T09:00:00Z", "isRead": True, "hasAttachments": False,
         "subject": "Line one\nline two", "from": {"emailAddress": {"name": "A Very Long Sender Name That Goes On", "address": "x@example.com"}}},
    ]}


def drive_root_1(base):
    return {"value": [
        {"id": "F001", "name": "notes.txt", "size": 812, "lastModifiedDateTime": "2026-12-10T18:00:00Z", "file": {}},
        {"id": "F002", "name": "Documents", "size": 0, "lastModifiedDateTime": "2026-12-01T12:00:00Z", "folder": {"childCount": 4}},
    ], "@odata.nextLink": base + "/me/drive/root/children?page=2"}


def drive_root_2():
    return {"value": [
        {"id": "F003", "name": "big video.mp4", "size": 734003200, "lastModifiedDateTime": "2026-11-20T03:15:00Z", "file": {}},
        {"id": "F004", "name": "Archive", "size": 0, "lastModifiedDateTime": "2026-10-05T08:00:00Z", "folder": {"childCount": 0}},
    ]}


def drive_school():
    return {"value": [
        {"id": "F005", "name": "Essay draft.docx", "size": 23552, "lastModifiedDateTime": "2026-12-12T05:30:00Z", "file": {}},
    ]}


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
        if u.path == "/v1.0/me/mailFolders/inbox/messages":
            q = parse_qs(u.query)
            top = int((q.get("$top") or ["10"])[0])
            if "body" in (q.get("$select") or [""])[0] or "bodyPreview" in (q.get("$select") or [""])[0]:
                return self.send_json(400, {"error": {"code": "fake", "message": "fake: bodies must not be requested"}})
            page = inbox()
            page["value"] = page["value"][:top]
            return self.send_json(200, page)
        if u.path == "/v1.0/me/drive/root/children":
            if parse_qs(u.query).get("page") == ["2"]:
                return self.send_json(200, drive_root_2())
            return self.send_json(200, drive_root_1(base))
        if u.path == "/v1.0/me/drive/root:/Documents/School%20Work:/children":
            return self.send_json(200, drive_school())
        if u.path == "/v1.0/me/drive/root:/Locked:/children":
            return self.send_json(403, {"error": {"code": "accessDenied", "message": "fake: access denied"}})
        if u.path == "/v1.0/me/drive/root:/Evil:/children":
            return self.send_json(200, {"value": [], "@odata.nextLink": "https://evil.example.com/v1.0/steal"})
        if u.path.startswith("/v1.0/me/drive/root:/"):
            return self.send_json(404, {"error": {"code": "itemNotFound", "message": "fake: item not found"}})
        if u.path == "/v1.0/me/forbidden":
            return self.send_json(403, {"error": {"code": "ErrorAccessDenied", "message": "fake: access is denied"}})
        return self.send_json(404, {"error": {"code": "NotFound", "message": "fake: no such path"}})


def check_send(obj):
    """Return an error string, or '' when the sendMail body has the shape Graph wants."""
    if not isinstance(obj, dict) or set(obj) - {"message", "saveToSentItems"}:
        return "top level must be {message, saveToSentItems}"
    m = obj.get("message")
    if not isinstance(m, dict) or not isinstance(m.get("subject"), str):
        return "message.subject missing"
    b = m.get("body")
    if not isinstance(b, dict) or b.get("contentType") != "Text" or not isinstance(b.get("content"), str):
        return "message.body must be Text"
    to = m.get("toRecipients")
    if not isinstance(to, list) or len(to) != 1:
        return "exactly one recipient expected"
    if set(m) - {"subject", "body", "toRecipients"}:
        return "unexpected message fields"
    return ""


def do_POST(self):
    if self.headers.get("Authorization") != "Bearer " + TOKEN:
        return self.send_json(401, {"error": {"code": "InvalidAuthenticationToken", "message": "fake: bad token"}})
    if urlparse(self.path).path != "/v1.0/me/sendMail":
        return self.send_json(404, {"error": {"code": "NotFound", "message": "fake: no such path"}})
    if self.headers.get("Content-Type", "").split(";")[0].strip() != "application/json":
        return self.send_json(415, {"error": {"code": "fake", "message": "fake: JSON expected"}})
    raw = self.rfile.read(int(self.headers.get("Content-Length") or 0))
    try:
        obj = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, ValueError):
        return self.send_json(400, {"error": {"code": "ErrorInvalidRequest", "message": "fake: body is not JSON"}})
    err = check_send(obj)
    if err:
        return self.send_json(400, {"error": {"code": "ErrorInvalidRequest", "message": "fake: " + err}})
    addr = obj["message"]["toRecipients"][0].get("emailAddress", {}).get("address", "")
    if addr == "blocked@example.com":
        return self.send_json(403, {"error": {"code": "ErrorSendAsDenied", "message": "fake: not allowed to send"}})
    log = os.environ.get("FAKE_M365_SENT_LOG")
    if log:
        with open(log, "a", encoding="utf-8") as f:
            f.write(json.dumps(obj, ensure_ascii=False, sort_keys=True) + "\n")
    self.send_response(202)
    self.send_header("Content-Length", "0")
    self.end_headers()


Handler.do_POST = do_POST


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
        deny = [d for d in os.environ.get("FAKE_M365_DENY_SCOPES", "").split(",") if d]
        scopes = argv[argv.index("--scopes") + 1] if "--scopes" in argv else ""
        if any(d in scopes.split() for d in deny):
            print("m365_token: sign-in needed for this permission", file=sys.stderr)
            return 3
        print(f"{int(time.time()) + 3600} {TOKEN}")
        return 0
    if cmd == "login":
        how = "a typed code" if "--device-code" in argv else "the browser"
        print(f"fake: sign-in with {how}, for {argv[argv.index('--scopes') + 1]}", file=sys.stderr)
        return 0
    if cmd in ("status", "logout"):
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
