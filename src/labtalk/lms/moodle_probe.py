"""Read-only probe of a Moodle site through Moodle Web Services (REST).

The first live piece of the LabTalk LMS lane. It READS only: every call is
checked against READ_FUNCTIONS before anything goes on the wire. Writes
stay behind the outbox and ReservedTransport in pipe.py.

    python src/labtalk/lms/moodle_probe.py                       # sandbox defaults
    python src/labtalk/lms/moodle_probe.py --site http://localhost:8000 --json
    python src/labtalk/lms/moodle_probe.py --site https://moodle.example.edu --token-file PATH

Rules (MOODLE_COMMAND_SCOPING_V1, rulings M-b, M-i, section 12):
  * The token is read from a file outside the repo and is never printed,
    logged, put in a URL, or echoed in an error. It goes in the POST body.
  * http:// is accepted only for a loopback host (the local sandbox).
    Any other site must be https://.
  * Moodle reports errors as HTTP 200 with {"exception", "errorcode",
    "message"}; that shape is treated as a failure.
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass
from pathlib import Path
from typing import Any, Callable

DEFAULT_SITE = "http://localhost:8000"
LOOPBACK_HOSTS = frozenset({"127.0.0.1", "localhost", "::1"})
READ_FUNCTIONS = frozenset(
    {
        "core_webservice_get_site_info",
        "core_enrol_get_users_courses",
        "core_course_get_contents",
        "mod_assign_get_assignments",
        "gradereport_user_get_grade_items",
        "core_calendar_get_action_events_by_timesort",
    }
)
REDACT_KEYS = ("wstoken", "token", "access_token", "password", "privatetoken")


class MoodleError(RuntimeError):
    """Refusal or failure; the message never contains the token."""


def redact(text: str, token: str | None) -> str:
    if token:
        text = text.replace(token, "***")
    return text


def check_site(site: str) -> urllib.parse.SplitResult:
    parts = urllib.parse.urlsplit(site.rstrip("/"))
    host = (parts.hostname or "").lower()
    if parts.scheme == "https" and host:
        return parts
    if parts.scheme == "http" and host in LOOPBACK_HOSTS:
        return parts
    if parts.scheme == "http":
        raise MoodleError(f"refusing plain http for non-loopback host {host!r}; use https")
    raise MoodleError(f"site must be an http(s) URL, got {site!r}")


def site_slug(site: str) -> str:
    parts = check_site(site)
    host = (parts.hostname or "").lower()
    port = parts.port or (443 if parts.scheme == "https" else 80)
    return f"{host}-{port}"


def default_token_file(site: str) -> Path:
    name = site_slug(site) + ".token"
    local = os.environ.get("LOCALAPPDATA")
    if local:
        return Path(local) / "x64base" / "moodle" / name
    return Path.home() / ".local" / "share" / "x64base" / "moodle" / name


def read_token(path: Path) -> str:
    if not path.is_file():
        raise MoodleError(
            f"no token file at {path}. For the local sandbox run "
            "'bash labtalk/lti/sandbox/moodle_sandbox.sh ws-token' in WSL; for a "
            "school site, copy your token from Preferences > Security keys"
        )
    token = path.read_text(encoding="utf-8").strip()
    if not token or any(c.isspace() for c in token):
        raise MoodleError(f"token file {path} is empty or malformed")
    return token


def flatten(params: dict[str, Any], prefix: str = "") -> list[tuple[str, str]]:
    """Encode nested params the way Moodle REST expects: a[0]=x, o[ids][0]=5."""
    out: list[tuple[str, str]] = []
    for key, value in params.items():
        name = f"{prefix}[{key}]" if prefix else str(key)
        if isinstance(value, dict):
            out.extend(flatten(value, name))
        elif isinstance(value, (list, tuple)):
            out.extend(flatten({str(i): v for i, v in enumerate(value)}, name))
        elif isinstance(value, bool):
            out.append((name, "1" if value else "0"))
        else:
            out.append((name, str(value)))
    return out


Transport = Callable[[str, bytes, float], tuple[int, bytes]]


def urllib_transport(url: str, body: bytes, timeout: float) -> tuple[int, bytes]:
    request = urllib.request.Request(
        url,
        data=body,
        method="POST",
        headers={
            "Content-Type": "application/x-www-form-urlencoded",
            "Accept": "application/json",
            "User-Agent": "labtalk-moodle-probe",
        },
    )
    host = (urllib.parse.urlsplit(url).hostname or "").lower()
    handlers = [urllib.request.ProxyHandler({})] if host in LOOPBACK_HOSTS else []
    opener = urllib.request.build_opener(*handlers)
    try:
        with opener.open(request, timeout=timeout) as response:
            return int(response.status), response.read()
    except urllib.error.HTTPError as exc:
        return int(exc.code), exc.read()


@dataclass
class MoodleClient:
    site: str
    token: str
    transport: Transport | None = None  # None = urllib_transport, looked up at call time
    timeout: float = 15.0

    def __post_init__(self) -> None:
        check_site(self.site)
        self.site = self.site.rstrip("/")

    def call(self, function: str, **params: Any) -> Any:
        if function not in READ_FUNCTIONS:
            raise MoodleError(f"{function} is not on the read-only allow-list")
        fields = [
            ("wstoken", self.token),
            ("wsfunction", function),
            ("moodlewsrestformat", "json"),
            *flatten(params),
        ]
        body = urllib.parse.urlencode(fields).encode("ascii")
        url = f"{self.site}/webservice/rest/server.php"
        try:
            send = self.transport or urllib_transport
            status, raw = send(url, body, self.timeout)
        except OSError as exc:
            raise MoodleError(redact(f"{function}: cannot reach {self.site}: {exc}", self.token)) from None
        text = raw.decode("utf-8", errors="replace")
        if status != 200:
            raise MoodleError(redact(f"{function}: HTTP {status}: {text[:300]}", self.token))
        try:
            value = json.loads(text) if text.strip() else None
        except json.JSONDecodeError:
            raise MoodleError(
                redact(f"{function}: not JSON (web services off?): {text[:200]}", self.token)
            ) from None
        if isinstance(value, dict) and "exception" in value:
            code = value.get("errorcode", "")
            hint = ""
            if code in ("servicenotavailable", "webservicesnotenabled", "enablewsdescription"):
                hint = " -- this site has web services off; use the local sandbox"
            raise MoodleError(
                redact(f"{function}: {code}: {value.get('message', '')}{hint}", self.token)
            )
        return value


def probe(client: MoodleClient) -> dict[str, Any]:
    info = client.call("core_webservice_get_site_info")
    userid = int(info["userid"])
    courses = client.call("core_enrol_get_users_courses", userid=userid) or []
    course_ids = [int(c["id"]) for c in courses]

    assignments: list[dict[str, Any]] = []
    if course_ids:
        result = client.call("mod_assign_get_assignments", courseids=course_ids) or {}
        for course in result.get("courses", []):
            for a in course.get("assignments", []):
                assignments.append(
                    {"course": course.get("shortname"), "id": a.get("id"), "name": a.get("name"), "duedate": a.get("duedate")}
                )

    grades: list[dict[str, Any]] = []
    for cid in course_ids:
        result = client.call("gradereport_user_get_grade_items", courseid=cid, userid=userid) or {}
        for report in result.get("usergrades", []):
            for item in report.get("gradeitems", []):
                if item.get("itemtype") == "course":
                    continue
                grades.append(
                    {
                        "courseid": cid,
                        "item": item.get("itemname"),
                        "grade": item.get("gradeformatted"),
                        "max": item.get("grademax"),
                    }
                )

    return {
        "site": client.site,
        "sitename": info.get("sitename"),
        "release": info.get("release"),
        "user": info.get("username"),
        "userid": userid,
        "courses": [{"id": c.get("id"), "shortname": c.get("shortname"), "fullname": c.get("fullname")} for c in courses],
        "assignments": assignments,
        "grades": grades,
        "read_only": True,
    }


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Read-only Moodle Web Services probe (LabTalk LMS lane).")
    parser.add_argument("--site", default=os.environ.get("X64BASE_MOODLE_SITE", DEFAULT_SITE))
    parser.add_argument("--token-file", type=Path, default=None)
    parser.add_argument("--json", action="store_true", help="print the full JSON summary")
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    token = None
    try:
        path = args.token_file or (
            Path(os.environ["X64BASE_MOODLE_TOKEN_FILE"]) if os.environ.get("X64BASE_MOODLE_TOKEN_FILE") else default_token_file(args.site)
        )
        token = read_token(path)
        summary = probe(MoodleClient(site=args.site, token=token))
    except (MoodleError, KeyError, ValueError) as exc:
        print(f"moodle-probe: STOP: {redact(str(exc), token)}", file=sys.stderr)
        return 2
    if args.json:
        print(json.dumps(summary, indent=2))
    else:
        print(f"site: {summary['sitename']} ({summary['release']}) at {summary['site']}")
        print(f"user: {summary['user']} (id {summary['userid']})  read_only: true")
        print(f"courses: {len(summary['courses'])}  " + ", ".join(str(c['shortname']) for c in summary['courses']))
        print(f"assignments: {len(summary['assignments'])}")
        for a in summary["assignments"]:
            print(f"  {a['course']}: {a['name']}")
        print(f"grade items: {len(summary['grades'])}")
        for g in summary["grades"]:
            print(f"  course {g['courseid']}: {g['item']} = {g['grade']} / {g['max']}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
