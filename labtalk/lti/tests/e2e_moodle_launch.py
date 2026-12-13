"""End-to-end LTI 1.3 launch proof against the local Moodle sandbox (AIF-194 L1).

Needs: the sandbox up and seeded (labtalk/lti/sandbox/moodle_sandbox.sh up, seed),
and the packages in src/labtalk/lti/requirements.txt. Runs the tool in-process on
127.0.0.1:5001 with a throwaway state folder, registers it in Moodle, then drives
the real browser flow with an HTTP client:

  admin signs in -> "Log in as" a sandbox user -> opens the LTI activity ->
  Moodle's auto-post form -> tool /lti/login -> Moodle /mod/lti/auth.php ->
  Moodle's auto-post form with the signed id_token -> tool /lti/launch.

Checks (each prints PASS/FAIL, exit 1 on any FAIL):
  L1-1 student launch shows "Hello, learner", course LTI101, role Learner
  L1-2 teacher launch shows "Hello, instructor"
  L1-3 replaying the same id_token + state is refused
  L1-4 an id_token with a tampered signature is refused
  L1-5 the launch record holds the opaque sub and no name/email claims
  L1-6 the tool's JWKS publishes exactly the registered public key (kid)

Usage: python labtalk/lti/tests/e2e_moodle_launch.py [--moodle http://localhost:8000]
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tempfile
import threading
from html.parser import HTMLParser
from pathlib import Path

import requests
from werkzeug.serving import make_server

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "src"))
from labtalk.lti.app import create_app  # noqa: E402
from labtalk.lti.cli import register_command, parse_ltireg  # noqa: E402
from labtalk.lti.state import ToolState  # noqa: E402

TOOL = "http://localhost:5001"
RESULTS: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    RESULTS.append((name, ok, detail))
    print(f"{'PASS' if ok else 'FAIL'}  {name}  {detail}")


class Forms(HTMLParser):
    def __init__(self) -> None:
        super().__init__()
        self.forms: list[dict] = []

    def handle_starttag(self, tag, attrs):
        a = dict(attrs)
        if tag == "form":
            self.forms.append({"action": a.get("action", ""), "method": (a.get("method") or "get").lower(), "fields": {}})
        elif tag == "input" and self.forms and a.get("name"):
            self.forms[-1]["fields"][a["name"]] = a.get("value", "")


def forms(html: str) -> list[dict]:
    p = Forms()
    p.feed(html)
    return p.forms


def admin_session(moodle: str, password: str) -> requests.Session:
    s = requests.Session()
    page = s.get(f"{moodle}/login/index.php").text
    token = re.search(r'name="logintoken" value="([^"]+)"', page).group(1)
    r = s.post(f"{moodle}/login/index.php", data={"username": "admin", "password": password, "logintoken": token})
    if "sesskey" not in r.text:
        raise SystemExit("admin sign-in to the sandbox failed")
    return s


def login_as(moodle: str, password: str, course_id: int, user_id: int) -> requests.Session:
    s = admin_session(moodle, password)
    sesskey = re.search(r'"sesskey":"([^"]+)"', s.get(f"{moodle}/my/").text).group(1)
    s.get(f"{moodle}/course/loginas.php", params={"id": course_id, "user": user_id, "sesskey": sesskey})
    return s


def launch(s: requests.Session, reg: dict) -> tuple[requests.Response, dict]:
    """Follow the browser flow; return the tool's launch response and the id_token form."""
    page = s.get(reg["launch_page"]).text
    f = [f for f in forms(page) if f["action"].startswith(TOOL)]
    if not f:
        raise SystemExit("Moodle launch page has no form to the tool login URL:\n" + page[:800])
    r = s.post(f[0]["action"], data=f[0]["fields"], allow_redirects=True)   # tool login -> Moodle auth.php
    f2 = [f for f in forms(r.text) if f["action"].startswith(TOOL)]
    if not f2 or "id_token" not in f2[0]["fields"]:
        raise SystemExit("Moodle auth step did not return an id_token form:\n" + r.text[:800])
    return s.post(f2[0]["action"], data=f2[0]["fields"]), f2[0]


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--moodle", default="http://localhost:8000")
    ap.add_argument("--admin-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/admin.pass"))
    a = ap.parse_args()
    password = Path(a.admin_pass_file).read_text().strip()

    home = Path(tempfile.mkdtemp(prefix="x64lti_l1_"))
    st = ToolState(home)
    st.ensure_keys()
    out = subprocess.run(register_command(TOOL, st.public_key_path), capture_output=True, text=True)
    print(out.stdout.split("LTIREG")[0].strip())
    if out.returncode:
        print(out.stderr)
        return 1
    reg = parse_ltireg(out.stdout)
    users = json.loads(re.search(r"^LTIUSERS (.*)$", out.stdout, re.M).group(1))
    st.save_platform(reg)
    print(f"registered: issuer {reg['issuer']} client {reg['client_id']} deployment {reg['deployment_id']} cmid {reg['cmid']}")

    srv = make_server("127.0.0.1", 5001, create_app(st, TOOL))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        s = login_as(a.moodle, password, reg["course_id"], users["lti_student1"])
        r, idform = launch(s, reg)
        body = r.text
        check("L1-1 student launch", r.status_code == 200 and "Hello, learner" in body
              and "LTI 101" in body and "Learner" in body,
              f"HTTP {r.status_code}; " + re.sub(r"\s+", " ", re.sub("<[^>]+>", " ", re.sub(r"(?s)<style.*?</style>", "", body))).strip()[:200])

        t = login_as(a.moodle, password, reg["course_id"], users["lti_teacher"])
        r2, _ = launch(t, reg)
        check("L1-2 teacher launch", r2.status_code == 200 and "Hello, instructor" in r2.text,
              f"HTTP {r2.status_code}")

        r3 = s.post(idform["action"], data=idform["fields"])
        check("L1-3 replay refused", r3.status_code >= 400, f"HTTP {r3.status_code}: {r3.text.strip()[:100]}")

        s2 = login_as(a.moodle, password, reg["course_id"], users["lti_student2"])
        page = s2.get(reg["launch_page"]).text
        f = [f for f in forms(page) if f["action"].startswith(TOOL)][0]
        rr = s2.post(f["action"], data=f["fields"])
        f2 = [f for f in forms(rr.text) if f["action"].startswith(TOOL)][0]
        tok = f2["fields"]["id_token"]
        head, payload, sig = tok.split(".")
        bad = dict(f2["fields"], id_token=f"{head}.{payload}.{sig[:-4]}AAAA")
        r4 = s2.post(f2["action"], data=bad)
        check("L1-4 tampered signature refused", r4.status_code >= 400, f"HTTP {r4.status_code}: {r4.text.strip()[:100]}")

        rows = [json.loads(l) for l in (home / ToolState.LAUNCHES).read_text().splitlines()]
        keys = set().union(*(r.keys() for r in rows))
        check("L1-5 launch record is privacy-safe",
              len(rows) == 2 and all(r["sub"] for r in rows) and not ({"name", "email", "given_name", "family_name"} & keys),
              f"{len(rows)} rows; fields {sorted(keys)}")

        jw = requests.get(f"{TOOL}/lti/jwks").json()
        check("L1-6 JWKS publishes the registered key", len(jw["keys"]) == 1 and jw["keys"][0]["kid"] == st.kid(),
              f"kid {jw['keys'][0]['kid'][:16]}...")
    finally:
        srv.shutdown()

    failed = [n for n, ok, _ in RESULTS if not ok]
    print(f"VERDICT: {'PASS' if not failed else 'FAIL'} ({len(RESULTS) - len(failed)}/{len(RESULTS)})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
