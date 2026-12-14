"""End-to-end LTI 1.3 Deep Linking proof against the local Moodle sandbox (AIF-194 L2).

Needs: the sandbox up and seeded (labtalk/lti/sandbox/moodle_sandbox.sh up, seed),
and the packages in src/labtalk/lti/requirements.txt. Runs the tool in-process on
127.0.0.1:5001 with a throwaway state folder, registers it (content selection
on), then drives the browser flow a teacher follows in the add-activity form:

  teacher -> Moodle /mod/lti/contentitem.php ("Select content") -> tool /lti/login
  -> Moodle /mod/lti/auth.php -> LtiDeepLinkingRequest to tool /lti/launch
  -> picker -> tool /lti/deeplink -> signed LtiDeepLinkingResponse auto-posted
  to Moodle /mod/lti/contentitem_return.php -> Moodle verifies it and returns
  the activity configuration -> saved (lti-add-activity, the form's Save step)
  -> student opens the new activity -> tool shows the chosen LabTalk item.

Checks (each prints PASS/FAIL, exit 1 on any FAIL):
  L2-1 teacher gets the picker, listing every lab and student lesson in the registries
  L2-2 the choice returns an auto-post form to Moodle's deep_link_return_url
  L2-3 Moodle accepts the signed response and its config carries labtalk_item=<id>
  L2-4 a response with a tampered signature is refused by Moodle
  L2-5 the picker token is single use (a second submit is refused)
  L2-6 a student opening the deep-linked activity sees that item's page
  L2-7 a student cannot reach the picker (Moodle refuses, or the tool returns 403)

Usage: python labtalk/lti/tests/e2e_moodle_deep_link.py [--moodle http://localhost:8000]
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
from e2e_moodle_launch import TOOL, forms, login_as  # noqa: E402
from labtalk.lti import catalog  # noqa: E402
from labtalk.lti.app import create_app  # noqa: E402
from labtalk.lti.cli import parse_ltireg, register_command  # noqa: E402
from labtalk.lti.state import ToolState  # noqa: E402

SANDBOX = REPO / "labtalk/lti/sandbox/moodle_sandbox.sh"
PICK = "lesson.student.records_fields_tables"
RESULTS: list[tuple[str, bool, str]] = []


def check(name: str, ok: bool, detail: str = "") -> None:
    RESULTS.append((name, ok, detail))
    print(f"{'PASS' if ok else 'FAIL'}  {name}  {detail}")


def text(html: str) -> str:
    html = re.sub(r"(?s)<(style|script)\b.*?</\1>", " ", html)
    return re.sub(r"\s+", " ", re.sub("<[^>]+>", " ", html)).strip()


def follow_to_tool(s: requests.Session, url: str) -> requests.Response:
    """Platform page -> tool login -> Moodle auth -> signed id_token POST to the tool."""
    page = s.get(url)
    f = [f for f in forms(page.text) if f["action"].startswith(TOOL)]
    if not f:
        return page
    r = s.post(f[0]["action"], data=f[0]["fields"], allow_redirects=True)
    f2 = [f for f in forms(r.text) if f["action"].startswith(TOOL)]
    if not f2 or "id_token" not in f2[0]["fields"]:
        return r
    return s.post(f2[0]["action"], data=f2[0]["fields"])


def returndata(page: str) -> dict | None:
    """The configuration contentitem_return.php hands to mod_lti/contentitem_return init."""
    m = re.search(r'contentitem_return"\s*,\s*"init"\s*,\s*\[(.*?)\]\s*\)', page, re.S)
    if not m:
        m = re.search(r"mod_lti/contentitem_return.*?init\((\{.*?\})\)", page, re.S)
    if not m:
        return None
    try:
        return json.loads(m.group(1))
    except ValueError:
        return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--moodle", default="http://localhost:8000")
    ap.add_argument("--admin-pass-file", default=str(Path.home() / ".x64base/moodle-sandbox/admin.pass"))
    a = ap.parse_args()
    password = Path(a.admin_pass_file).read_text().strip()

    home = Path(tempfile.mkdtemp(prefix="x64lti_l2_"))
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
        want = {it.id for it in catalog.load_catalog()}
        shown = set(re.findall(r'name="item" value="([^"]+)"', r.text))
        check("L2-1 teacher gets the picker", r.status_code == 200 and 'id="picker"' in r.text and shown == want,
              f"HTTP {r.status_code}; {len(shown)} items shown, {len(want)} in registries")
        pf = [f for f in forms(r.text) if f["action"] == TOOL + "/lti/deeplink"]
        if not pf:
            print(text(r.text)[:600])
            raise SystemExit("no picker form")
        pick_fields = dict(pf[0]["fields"], item=PICK)

        r2 = t.post(TOOL + "/lti/deeplink", data=pick_fields)
        rf = [f for f in forms(r2.text) if "contentitem_return.php" in f["action"]]
        check("L2-2 choice returns an auto-post form to Moodle",
              r2.status_code == 200 and bool(rf) and "JWT" in (rf[0]["fields"] if rf else {}),
              f"HTTP {r2.status_code}; action {rf[0]['action'][:70] if rf else '(none)'}")
        jwt_val = rf[0]["fields"]["JWT"]
        action = rf[0]["action"].replace("&amp;", "&")

        head, payload, sig = jwt_val.split(".")
        bad = t.post(action, data={"JWT": f"{head}.{payload}.{sig[:-4]}AAAA"})
        bad_rd = returndata(bad.text)
        check("L2-4 tampered response refused by Moodle", not (bad_rd and (bad_rd.get("toolurl") or bad_rd.get("typeid"))),
              text(bad.text)[:140])

        ok = t.post(action, data={"JWT": jwt_val})
        rd = returndata(ok.text) or {}
        custom = rd.get("instructorcustomparameters", "")
        check("L2-3 Moodle accepts the signed response",
              ok.status_code == 200 and str(rd.get("typeid")) == str(typeid) and f"{catalog.CUSTOM_KEY}={PICK}" in custom,
              f"name {rd.get('name')!r}; typeid {rd.get('typeid')} (tool type {typeid}); custom {custom!r}")

        r5 = t.post(TOOL + "/lti/deeplink", data=pick_fields)
        check("L2-5 picker token is single use", r5.status_code >= 400, f"HTTP {r5.status_code}: {r5.text.strip()[:90]}")

        rd_file = home / "returndata.json"
        rd_file.write_text(json.dumps(rd))
        add = subprocess.run(["bash", str(SANDBOX), "lti-add-activity", str(rd_file)], capture_output=True, text=True)
        m = re.search(r"^LTIACT (.*)$", add.stdout, re.M)
        if not m:
            print(add.stdout, add.stderr)
            raise SystemExit("could not save the deep-linked activity")
        act = json.loads(m.group(1))
        print(f"saved deep-linked activity cmid {act['cmid']}")

        s = login_as(a.moodle, password, course, users["lti_student1"])
        r6 = follow_to_tool(s, act["launch_page"])
        item = catalog.find(PICK)
        check("L2-6 student sees the chosen item",
              r6.status_code == 200 and 'id="title"' in r6.text and item.title in r6.text and PICK in r6.text,
              f"HTTP {r6.status_code}; " + text(r6.text)[:160])

        s2 = login_as(a.moodle, password, course, users["lti_student2"])
        r7 = follow_to_tool(s2, select_url)
        check("L2-7 student cannot reach the picker", 'id="picker"' not in r7.text,
              f"HTTP {r7.status_code}; " + text(r7.text)[:120])
    finally:
        srv.shutdown()

    failed = [n for n, ok, _ in RESULTS if not ok]
    print(f"VERDICT: {'PASS' if not failed else 'FAIL'} ({len(RESULTS) - len(failed)}/{len(RESULTS)})")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
