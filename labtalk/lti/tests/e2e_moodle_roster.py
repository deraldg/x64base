"""End-to-end NRPS roster ("Class progress") proof against the local Moodle sandbox (AIF-194 L4).

Needs: the sandbox up and seeded (labtalk/lti/sandbox/moodle_sandbox.sh up, seed)
and the packages in src/labtalk/lti/requirements.txt. Runs the tool in-process on
127.0.0.1:5001 with a throwaway state folder, then:

  teacher deep-links a graded LabTalk item -> student1 presses "I finished this"
  -> teacher opens the item -> "Class progress" -> the tool fetches the course
  roster live over NRPS and joins it with each learner's completion state.

Checks (each prints PASS/FAIL, exit 1 on any FAIL):
  L4-1 the teacher's launch carries the NRPS claim and shows the progress button
  L4-2 the page lists every course member (lti_teacher, lti_owner, 2 students) by opaque id and role
  L4-3 student1 shows finished (in gradebook), student2 not yet; summary 1 of 2
  L4-4 no names, usernames or email anywhere on the page
  L4-5 the roster is not stored: student2's id (never launched) is in no state file
  L4-6 a student's launch has no progress button, and a student's completion
       ticket cannot open the progress page
  L4-7 the progress ticket is single use
  L4-8 developer access in Moodle: the site admin's own launch shows the button
       and opens the page
  L4-9 developer access on the tool's machine: `cli.py progress` prints the
       same 1 of 2, opaque ids only
  L4-10 the owner's own teacher account lti_owner signs in with its password
        (sandbox owner.pass) and opens Class progress from its own launch

Usage: python labtalk/lti/tests/e2e_moodle_roster.py [--moodle http://localhost:8000]
"""

from __future__ import annotations

import argparse
import json
import re
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

import requests
from werkzeug.serving import make_server

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "src"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from e2e_moodle_deep_link import follow_to_tool, returndata, text  # noqa: E402
from e2e_moodle_launch import TOOL, admin_session, forms, login_as  # noqa: E402
from labtalk.lti.app import create_app  # noqa: E402
from labtalk.lti.cli import parse_ltireg, register_command  # noqa: E402
from labtalk.lti.state import ToolState  # noqa: E402

SANDBOX = REPO / "labtalk/lti/sandbox/moodle_sandbox.sh"
CLI = REPO / "src/labtalk/lti/cli.py"
PICK = "lesson.student.records_fields_tables"
PII = ("Tess", "Teacher", "Owner", "Sam", "Sasha", "lti_teacher", "lti_owner", "lti_student", "@example.com")
RESULTS: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    RESULTS.append((name, ok, detail))
    print(f"{'PASS' if ok else 'FAIL'}  {name}  {detail}")


def sandbox(*args: str) -> str:
    out = subprocess.run(["bash", str(SANDBOX), *args], capture_output=True, text=True)
    if out.returncode:
        print(out.stdout, out.stderr)
        raise SystemExit(f"sandbox {args[0]} failed")
    return out.stdout


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--moodle", default="http://localhost:8000")
    ap.add_argument("--admin-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/admin.pass"))
    ap.add_argument("--owner-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/owner.pass"))
    a = ap.parse_args()
    password = Path(a.admin_pass_file).read_text().strip()

    home = Path(tempfile.mkdtemp(prefix="x64lti_l4_"))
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
    typeid, course = reg["deployment_id"], reg["course_id"]
    select_url = f"{a.moodle}/mod/lti/contentitem.php?id={typeid}&course={course}&title=&text="
    print(f"registered: issuer {reg['issuer']} client {reg['client_id']} type/deployment {typeid}")

    srv = make_server("127.0.0.1", 5001, create_app(st, TOOL))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        t = login_as(a.moodle, password, course, users["lti_teacher"])
        r = follow_to_tool(t, select_url)
        pf = [f for f in forms(r.text) if f["action"] == TOOL + "/lti/deeplink"]
        r2 = t.post(TOOL + "/lti/deeplink", data=dict(pf[0]["fields"], item=PICK))
        rf = [f for f in forms(r2.text) if "contentitem_return.php" in f["action"]]
        ok = t.post(rf[0]["action"].replace("&amp;", "&"), data={"JWT": rf[0]["fields"]["JWT"]})
        rd_file = home / "returndata.json"
        rd_file.write_text(json.dumps(returndata(ok.text) or {}))
        act = json.loads(re.search(r"^LTIACT (.*)$", sandbox("lti-add-activity", str(rd_file)), re.M).group(1))
        print(f"saved deep-linked activity cmid {act['cmid']} graded {act.get('graded')}")

        s1 = login_as(a.moodle, password, course, users["lti_student1"])
        r3 = follow_to_tool(s1, act["launch_page"])
        cf = [f for f in forms(r3.text) if f["action"] == TOOL + "/lti/complete"]
        student_has_progress = 'id="progress"' in r3.text
        done = s1.post(TOOL + "/lti/complete", data=cf[0]["fields"])
        print(f"student1 pressed I finished this: {re.search(r'data-state=.([a-z]+)', done.text).group(1)}")

        r4 = follow_to_tool(t, act["launch_page"])
        last = json.loads((home / ToolState.LAUNCHES).read_text().splitlines()[-1])
        pg = [f for f in forms(r4.text) if f["action"] == TOOL + "/lti/progress"]
        check("L4-1 teacher launch has the NRPS claim and the progress button",
              bool(pg) and bool(last.get("nrps")), f"memberships url {last.get('nrps')}")
        ticket = pg[0]["fields"]
        page = t.post(TOOL + "/lti/progress", data=ticket)
        members = re.findall(r'<tr class="member" data-user="([^"]+)" data-state="([a-z]+)">', page.text)
        rows = {u: s for u, s in members}
        want_ids = {str(v) for v in users.values()}
        check("L4-2 every course member listed by opaque id and role",
              page.status_code == 200 and set(rows) == want_ids and "Instructor" in page.text and "Learner" in page.text,
              f"HTTP {page.status_code}; ids {sorted(rows)}; want {sorted(want_ids)}")
        summary = re.search(r'<p id="summary">(.*?)</p>', page.text)
        check("L4-3 student1 finished (in gradebook), student2 not yet",
              rows.get(str(users["lti_student1"])) == "sent" and rows.get(str(users["lti_student2"])) == "none"
              and bool(summary) and summary.group(1).startswith("1 of 2"),
              summary.group(1) if summary else text(page.text)[:120])
        leaks = [w for w in PII if w in page.text]
        check("L4-4 no names, usernames or email on the page", not leaks, f"found {leaks}" if leaks else "none found")

        sid2 = str(users["lti_student2"])
        stored = []
        for f in home.rglob("*"):
            if f.is_file() and f.name != "returndata.json":
                body = f.read_text(errors="ignore")
                if re.search(rf'"(sub|user_id|userId)":\s*"{re.escape(sid2)}"', body):
                    stored.append(f.name)
        check("L4-5 roster not stored (student2's id in no state file)", not stored,
              f"files {stored}" if stored else f"{sum(1 for f in home.rglob('*') if f.is_file())} state files checked")

        s2 = login_as(a.moodle, password, course, users["lti_student2"])
        r6 = follow_to_tool(s2, act["launch_page"])
        cf2 = [f for f in forms(r6.text) if f["action"] == TOOL + "/lti/complete"]
        cross = s2.post(TOOL + "/lti/progress", data=cf2[0]["fields"]) if cf2 else None
        check("L4-6 students get no progress button; a completion ticket cannot open it",
              not student_has_progress and 'id="progress"' not in r6.text and cross is not None and cross.status_code == 400,
              f"cross-kind ticket -> HTTP {cross.status_code if cross is not None else '-'}")

        again = t.post(TOOL + "/lti/progress", data=ticket)
        check("L4-7 progress ticket is single use", again.status_code == 400,
              f"HTTP {again.status_code}: {again.text.strip()[:70]}")

        adm = admin_session(a.moodle, password)
        r8 = follow_to_tool(adm, act["launch_page"])
        last = json.loads((home / ToolState.LAUNCHES).read_text().splitlines()[-1])
        pa = [f for f in forms(r8.text) if f["action"] == TOOL + "/lti/progress"]
        pa_page = adm.post(TOOL + "/lti/progress", data=pa[0]["fields"]) if pa else None
        check("L4-8 site admin's own launch shows and opens Class progress",
              pa_page is not None and pa_page.status_code == 200 and 'id="roster"' in pa_page.text,
              f"admin roles {last.get('roles')}")

        cli = subprocess.run([sys.executable, str(CLI), "--home", str(home), "progress", "--item", PICK],
                             capture_output=True, text=True)
        print(cli.stdout.rstrip())
        check("L4-9 cli progress prints 1 of 2, opaque ids only",
              cli.returncode == 0 and "1 of 2 learners finished" in cli.stdout
              and not [w for w in PII if w in cli.stdout],
              f"exit {cli.returncode}")

        own = requests.Session()
        tok = re.search(r'name="logintoken" value="([^"]+)"', own.get(f"{a.moodle}/login/index.php").text).group(1)
        signed = own.post(f"{a.moodle}/login/index.php", data={
            "username": "lti_owner", "password": Path(a.owner_pass_file).read_text().strip(), "logintoken": tok})
        r10 = follow_to_tool(own, act["launch_page"]) if "sesskey" in signed.text else None
        po = [f for f in forms(r10.text) if f["action"] == TOOL + "/lti/progress"] if r10 is not None else []
        po_page = own.post(TOOL + "/lti/progress", data=po[0]["fields"]) if po else None
        check("L4-10 owner's teacher account signs in and opens Class progress",
              po_page is not None and po_page.status_code == 200 and 'id="roster"' in po_page.text,
              f"signed in {'sesskey' in signed.text}; button {bool(po)}")
    finally:
        srv.shutdown()

    failed = [n for n, ok, _ in RESULTS if not ok]
    print(f"VERDICT: {'PASS' if not failed else 'FAIL'} ({len(RESULTS) - len(failed)}/{len(RESULTS)})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
