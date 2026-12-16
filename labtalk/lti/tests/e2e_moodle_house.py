"""End-to-end proof of the LTI -> house person map against the local Moodle sandbox (AIF-200 S5).

Needs: the sandbox up and seeded (labtalk/lti/sandbox/moodle_sandbox.sh up, seed), the house
college loaded (house_bundle.py moodle; moodle_sandbox.sh house-seed) and the packages in
src/labtalk/lti/requirements.txt. Runs the tool in-process on 127.0.0.1:5001 with a throwaway
state folder, then:

  a house teacher deep-links a graded LabTalk item into their own house course ->
  a house student opens it -> the teacher opens it and the Class progress page ->
  LTI101's lti_student1 opens the LTI101 hello activity.

Checks (each prints PASS/FAIL, exit 1 on any FAIL):
  S5-1 the student's page shows their house person and the course's house class
  S5-2 the teacher's page shows their house person (teacher)
  S5-3 Class progress shows the house person of every course member
  S5-4 an LTI101 user (no house idnumber) is "not a house person", and nothing is mapped for them
  S5-5 cli people lists the 2 launch users and the 1 house class
  S5-6 no names, usernames or e-mails of the house users in any state file or on any page
  S5-7 cli people --forget deletes the map

Usage: python labtalk/lti/tests/e2e_moodle_house.py [--moodle http://localhost:8000] [--course MCC-W26HIST150-03]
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

from werkzeug.serving import make_server

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "src"))
sys.path.insert(0, str(Path(__file__).resolve().parent))
from e2e_moodle_deep_link import follow_to_tool, returndata  # noqa: E402
from e2e_moodle_launch import TOOL, forms, login_as  # noqa: E402
from labtalk.lti.app import create_app  # noqa: E402
from labtalk.lti.cli import parse_ltireg, register_command  # noqa: E402
from labtalk.lti.house import HouseMap  # noqa: E402
from labtalk.lti.state import ToolState  # noqa: E402

SANDBOX = REPO / "labtalk/lti/sandbox/moodle_sandbox.sh"
CLI = REPO / "src/labtalk/lti/cli.py"
FEED = REPO / "labtalk/house_schema/feed"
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


def feed_people() -> dict[str, dict[str, str]]:
    """house key -> the feed row (to look for names and e-mails that must never leak)."""
    out = {}
    for table, role, col in (("STUDENTS", "student", "SID"), ("TEACHERS", "teacher", "TID")):
        lines = (FEED / f"{table}.psv").read_text(encoding="utf-8").splitlines()
        head = lines[0].split("|")
        for ln in lines[1:]:
            row = dict(zip(head, ln.split("|")))
            out[f"house.mcc.{role}.{row[col]}"] = row
    return out


def cell(page: str, cid: str) -> str:
    m = re.search(rf'<td id="{cid}">(.*?)</td>', page)
    return m.group(1) if m else ""


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--moodle", default="http://localhost:8000")
    ap.add_argument("--admin-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/admin.pass"))
    ap.add_argument("--course", default="MCC-W26HIST150-03", help="a house course with a teacher and students")
    a = ap.parse_args()
    password = Path(a.admin_pass_file).read_text().strip()

    hc = json.loads(re.search(r"^HOUSECOURSE (.*)$", sandbox("house-course", a.course), re.M).group(1))
    teacher, student = hc["teachers"][0], hc["students"][0]
    print(f"house course {a.course} (id {hc['course_id']}, {hc['idnumber']}): teacher {teacher['idnumber']}, "
          f"{len(hc['students'])} students")

    home = Path(tempfile.mkdtemp(prefix="x64lti_s5_"))
    st = ToolState(home)
    st.ensure_keys()
    out = subprocess.run(register_command(TOOL, st.public_key_path), capture_output=True, text=True)
    if out.returncode:
        print(out.stdout, out.stderr)
        return 1
    reg = parse_ltireg(out.stdout)
    users = json.loads(re.search(r"^LTIUSERS (.*)$", out.stdout, re.M).group(1))
    st.save_platform(reg)
    typeid = reg["deployment_id"]
    select_url = f"{a.moodle}/mod/lti/contentitem.php?id={typeid}&course={hc['course_id']}&title=&text="

    pages: list[str] = []
    srv = make_server("127.0.0.1", 5001, create_app(st, TOOL))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    try:
        t = login_as(a.moodle, password, hc["course_id"], teacher["id"])
        r = follow_to_tool(t, select_url)
        pf = [f for f in forms(r.text) if f["action"] == TOOL + "/lti/deeplink"]
        if not pf:
            print(r.text[:800])
            raise SystemExit("the house teacher got no content picker")
        r2 = t.post(TOOL + "/lti/deeplink", data=dict(pf[0]["fields"], item=PICK))
        rf = [f for f in forms(r2.text) if "contentitem_return.php" in f["action"]]
        ok = t.post(rf[0]["action"].replace("&amp;", "&"), data={"JWT": rf[0]["fields"]["JWT"]})
        rd_file = home / "returndata.json"
        rd_file.write_text(json.dumps(returndata(ok.text) or {}))
        act = json.loads(re.search(r"^LTIACT (.*)$", sandbox("lti-add-activity", str(rd_file), a.course),
                                   re.M).group(1))
        print(f"deep-linked activity cmid {act['cmid']} in {a.course}")

        s = login_as(a.moodle, password, hc["course_id"], student["id"])
        sp = follow_to_tool(s, act["launch_page"]).text
        pages.append(sp)
        check("S5-1 student page shows house person and house class",
              cell(sp, "house-person") == student["idnumber"] and cell(sp, "house-class") == hc["idnumber"],
              f"{cell(sp, 'house-person')} / {cell(sp, 'house-class')}")

        tp = follow_to_tool(t, act["launch_page"]).text
        pages.append(tp)
        check("S5-2 teacher page shows the teacher's house person",
              cell(tp, "house-person") == teacher["idnumber"], cell(tp, "house-person"))

        pg = [f for f in forms(tp) if f["action"] == TOOL + "/lti/progress"]
        prog = t.post(TOOL + "/lti/progress", data=pg[0]["fields"]).text if pg else ""
        pages.append(prog)
        shown = set(re.findall(r'<td class="house">([^<]+)</td>', prog))
        want = {teacher["idnumber"]} | {x["idnumber"] for x in hc["students"]}
        check("S5-3 Class progress shows every member's house person", want <= shown,
              f"{len(shown & want)} of {len(want)} house people shown; progress button {bool(pg)}")

        lti1 = login_as(a.moodle, password, reg["course_id"], users["lti_student1"])
        lp = follow_to_tool(lti1, reg["launch_page"]).text
        pages.append(lp)
        last = json.loads((home / ToolState.LAUNCHES).read_text().splitlines()[-1])
        hm = HouseMap(home)
        check("S5-4 LTI101 user is not a house person and is not mapped",
              cell(lp, "house-person") == "(not a house person)" and hm.person_for(last["iss"], last["sub"]) is None,
              f"{cell(lp, 'house-person')}; sub {last['sub']} mapped {hm.person_for(last['iss'], last['sub'])}")

        cli = subprocess.run([sys.executable, str(CLI), "--home", str(home), "people"], capture_output=True, text=True)
        print(cli.stdout.rstrip())
        check("S5-5 cli people lists 2 launch users and 1 house class",
              cli.returncode == 0 and "house people 2, house classes 1" in cli.stdout
              and student["idnumber"] in cli.stdout and teacher["idnumber"] in cli.stdout, f"exit {cli.returncode}")

        people = feed_people()
        words = set()
        for x in [teacher, *hc["students"]]:
            row = people[x["idnumber"]]
            words |= {x["username"], row["EMAIL"], f"{row['FNAME']} {row['LNAME']}"}
        leaks = []
        for f in home.rglob("*"):
            if f.is_file() and f.name != "returndata.json":
                body = f.read_text(errors="ignore")
                leaks += [f"{f.name}:{w}" for w in words if w in body]
        leaks += [f"page:{w}" for w in words for p in pages if w in p]
        check("S5-6 no house names, usernames or e-mails in state files or pages", not leaks,
              f"found {leaks[:5]}" if leaks else f"{len(words)} values checked")

        cli2 = subprocess.run([sys.executable, str(CLI), "--home", str(home), "people", "--forget"],
                              capture_output=True, text=True)
        print(cli2.stdout.rstrip())
        check("S5-7 people --forget deletes the map", hm.people() == {} and hm.classes() == {}, cli2.stdout.strip())
    finally:
        srv.shutdown()

    failed = [n for n, ok, _ in RESULTS if not ok]
    print(f"VERDICT: {'PASS' if not failed else 'FAIL'} ({len(RESULTS) - len(failed)}/{len(RESULTS)})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
