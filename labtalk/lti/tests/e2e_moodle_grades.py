"""End-to-end AGS score passback proof against the local Moodle sandbox (AIF-194 L3).

Needs: the sandbox up and seeded (labtalk/lti/sandbox/moodle_sandbox.sh up, seed),
docker on PATH (one check pauses the Moodle container), and the packages in
src/labtalk/lti/requirements.txt. Runs the tool in-process on 127.0.0.1:5001
with a throwaway state folder, then:

  teacher deep-links a LabTalk item (the link asks for a 1-point grade column)
  -> saved activity -> student opens it -> "I finished this" -> score queued in
  the LMS outbox -> delivered over AGS (client-credentials token, POST scores)
  -> Moodle's own gradebook API is read back through the sandbox harness.

Checks (each prints PASS/FAIL, exit 1 on any FAIL):
  L3-1 the deep-link response gives the activity a grade column of 1 point
  L3-2 the teacher's launch shows the grading note and no completion button
  L3-3 the student's launch carries the AGS score scope and shows the button
  L3-4 pressing it reports "sent", with a receipt in outbox/sent
  L3-5 Moodle's gradebook holds 1 of 1 for that student, none for the other
  L3-6 the button's ticket is single use (a replayed press is refused)
  L3-7 idempotent: reopening shows "sent" and a delivery pass resends nothing
  L3-8 with Moodle unreachable the score stays queued (retry), not lost
  L3-9 once Moodle is back, `cli deliver` sends it and the gradebook shows it

Usage: python labtalk/lti/tests/e2e_moodle_grades.py [--moodle http://localhost:8000]
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from werkzeug.serving import make_server

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "src"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from e2e_moodle_deep_link import follow_to_tool, returndata, text  # noqa: E402
from e2e_moodle_launch import TOOL, forms, login_as  # noqa: E402
from labtalk.lms.pipe import FileOutbox  # noqa: E402
from labtalk.lti import ags  # noqa: E402
from labtalk.lti.app import create_app  # noqa: E402
from labtalk.lti.cli import parse_ltireg, register_command  # noqa: E402
from labtalk.lti.state import ToolState  # noqa: E402

SANDBOX = REPO / "labtalk/lti/sandbox/moodle_sandbox.sh"
CLI = REPO / "src/labtalk/lti/cli.py"
PICK = "lesson.student.records_fields_tables"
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


def grades(cmid: int) -> dict:
    m = re.search(r"^LTIGRADES (.*)$", sandbox("lti-grades", str(cmid)), re.M)
    return json.loads(m.group(1)) if m else {}


def webserver() -> str:
    names = subprocess.run(["docker", "ps", "--format", "{{.Names}}"], capture_output=True, text=True).stdout
    return next(n for n in names.split() if "webserver" in n)


def state_of(page: str) -> str | None:
    m = re.search(r'data-state="([a-z]+)"', page)
    return m.group(1) if m else None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--moodle", default="http://localhost:8000")
    ap.add_argument("--admin-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/admin.pass"))
    a = ap.parse_args()
    password = Path(a.admin_pass_file).read_text().strip()
    os.environ["X64BASE_LTI_HTTP_TIMEOUT"] = "4"      # the paused-Moodle check must not wait 15 s

    home = Path(tempfile.mkdtemp(prefix="x64lti_l3_"))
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
    outbox = FileOutbox(st.outbox_dir)

    srv = make_server("127.0.0.1", 5001, create_app(st, TOOL))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    paused = None
    try:
        # -- teacher deep-links an item with a grade column ------------------
        t = login_as(a.moodle, password, course, users["lti_teacher"])
        r = follow_to_tool(t, select_url)
        pf = [f for f in forms(r.text) if f["action"] == TOOL + "/lti/deeplink"]
        if not pf:
            print(text(r.text)[:600])
            raise SystemExit("no picker form")
        r2 = t.post(TOOL + "/lti/deeplink", data=dict(pf[0]["fields"], item=PICK))
        rf = [f for f in forms(r2.text) if "contentitem_return.php" in f["action"]]
        ok = t.post(rf[0]["action"].replace("&amp;", "&"), data={"JWT": rf[0]["fields"]["JWT"]})
        rd = returndata(ok.text) or {}
        check("L3-1 deep link gives the activity a 1-point grade column",
              str(rd.get("instructorchoiceacceptgrades")) == "1" and float(rd.get("grade_modgrade_point") or 0) == 1.0,
              f"acceptgrades {rd.get('instructorchoiceacceptgrades')!r}; max {rd.get('grade_modgrade_point')!r}; "
              f"tag {rd.get('lineitemtag')!r}")
        rd_file = home / "returndata.json"
        rd_file.write_text(json.dumps(rd))
        act = json.loads(re.search(r"^LTIACT (.*)$", sandbox("lti-add-activity", str(rd_file)), re.M).group(1))
        print(f"saved deep-linked activity cmid {act['cmid']} graded {act.get('graded')} max {act.get('grade_max')}")

        r3 = follow_to_tool(t, act["launch_page"])
        check("L3-2 teacher sees the grading note, no button",
              'id="grading"' in r3.text and 'id="complete"' not in r3.text,
              text(r3.text)[text(r3.text).find("Learners"):][:90] if "Learners" in r3.text else text(r3.text)[:120])

        # -- student 1: press the button ---------------------------------------
        s1 = login_as(a.moodle, password, course, users["lti_student1"])
        r4 = follow_to_tool(s1, act["launch_page"])
        last = json.loads((home / ToolState.LAUNCHES).read_text().splitlines()[-1])
        cf = [f for f in forms(r4.text) if f["action"] == TOOL + "/lti/complete"]
        check("L3-3 student launch has the AGS score scope and the button",
              bool(cf) and ags.can_score(last.get("ags") or {}),
              f"lineitem {(last.get('ags') or {}).get('lineitem')}; scopes {len((last.get('ags') or {}).get('scope') or [])}")
        ticket = cf[0]["fields"]
        r5 = s1.post(TOOL + "/lti/complete", data=ticket)
        sent = outbox.counts()
        check("L3-4 press reports sent, receipt in outbox/sent",
              state_of(r5.text) == "sent" and sent == {"pending": 0, "sent": 1, "failed": 0},
              f"state {state_of(r5.text)}; outbox {sent}")
        g = grades(act["cmid"])
        check("L3-5 Moodle gradebook holds 1 of 1 for student1 only",
              g.get("max") == 1.0 and g["grades"].get("lti_student1") == 1.0 and g["grades"].get("lti_student2") is None,
              json.dumps(g))
        r6 = s1.post(TOOL + "/lti/complete", data=ticket)
        check("L3-6 replayed press refused", r6.status_code == 400, f"HTTP {r6.status_code}: {r6.text.strip()[:80]}")

        r7 = follow_to_tool(s1, act["launch_page"])
        rows = outbox.deliver(ags.LtiAgsTransport(st))
        check("L3-7 reopening shows sent; a delivery pass resends nothing",
              state_of(r7.text) == "sent" and 'id="complete"' not in r7.text and rows == [] and outbox.counts()["sent"] == 1,
              f"state {state_of(r7.text)}; pass tried {len(rows)}")

        # -- student 2: Moodle unreachable, then back ---------------------------
        s2 = login_as(a.moodle, password, course, users["lti_student2"])
        r8 = follow_to_tool(s2, act["launch_page"])
        cf2 = [f for f in forms(r8.text) if f["action"] == TOOL + "/lti/complete"]
        paused = webserver()
        subprocess.run(["docker", "pause", paused], check=True, capture_output=True)
        r9 = s2.post(TOOL + "/lti/complete", data=cf2[0]["fields"])
        subprocess.run(["docker", "unpause", paused], check=True, capture_output=True)
        paused = None
        c9 = outbox.counts()
        tries = outbox.attempts(FileOutbox(st.outbox_dir).pending_messages()[0].message_id) if c9["pending"] else {}
        check("L3-8 Moodle down: score stays queued for retry",
              state_of(r9.text) == "retry" and c9 == {"pending": 1, "sent": 1, "failed": 0},
              f"state {state_of(r9.text)}; outbox {c9}; last error {tries.get('last_error', '')[:70]!r}")
        d = subprocess.run([sys.executable, str(CLI), "--home", str(home), "deliver"], capture_output=True, text=True)
        print(d.stdout.strip())
        g2 = grades(act["cmid"])
        check("L3-9 cli deliver sends it once Moodle is back",
              d.returncode == 0 and outbox.counts() == {"pending": 0, "sent": 2, "failed": 0}
              and g2["grades"].get("lti_student2") == 1.0,
              json.dumps(g2))
    finally:
        if paused:
            subprocess.run(["docker", "unpause", paused], capture_output=True)
        srv.shutdown()

    audit = (home / ToolState.SCORES).read_text() if (home / ToolState.SCORES).exists() else ""
    leaked = any(k in audit for k in ("access_token", "Bearer "))
    check("audit has no token", bool(audit) and not leaked, f"{len(audit.splitlines())} audit lines")
    failed = [n for n, ok, _ in RESULTS if not ok]
    print(f"VERDICT: {'PASS' if not failed else 'FAIL'} ({len(RESULTS) - len(failed)}/{len(RESULTS)})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
