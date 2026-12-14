"""Command line for the x64base LabTalk LTI 1.3 tool (AIF-194 L1-L4, AIF-200 S5).

  python src/labtalk/lti/cli.py keys
  python src/labtalk/lti/cli.py register-moodle [--base http://localhost:5001]
  python src/labtalk/lti/cli.py serve [--host 127.0.0.1] [--port 5001]
  python src/labtalk/lti/cli.py status
  python src/labtalk/lti/cli.py deliver [--max-attempts 5]
  python src/labtalk/lti/cli.py progress [--item <registry id>]
  python src/labtalk/lti/cli.py people [--forget]

register-moodle runs labtalk/lti/sandbox/moodle_sandbox.sh lti-register in
the local Moodle sandbox (through WSL on Windows) and stores the platform's
issuer, client id, deployment id and endpoints in the tool's state folder.
deliver runs one pass over the score outbox (slice L3): queued scores go to
the platform over AGS; each accepted one gets a receipt in outbox/sent/.
progress is the developer's view of an item's "Class progress" (slice L4):
it reuses the roster and grade-column URLs of the newest teacher or admin
launch of that item, fetches the roster live and prints opaque ids, roles and
completion state. Nothing is stored. Access = access to the state folder.
people lists the house map (AIF-200 S5): which platform user (opaque sub) is
which LabTalk house person, and which course is which house class, learned
from the LIS sourcedIds of launches; --forget deletes both map files.
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

if __package__:
    from .state import ToolState
else:  # direct execution: python src/labtalk/lti/cli.py
    sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
    from labtalk.lti.state import ToolState

REPO = Path(__file__).resolve().parents[3]
SANDBOX = "labtalk/lti/sandbox/moodle_sandbox.sh"


def _wsl_path(p: Path) -> str:
    out = subprocess.run(["wsl.exe", "-e", "wslpath", "-a", str(p)],
                         capture_output=True, text=True, check=True)
    return out.stdout.strip()


def register_command(base: str, pub: Path) -> list[str]:
    if os.name == "nt":
        repo, key = _wsl_path(REPO), _wsl_path(pub)
        return ["wsl.exe", "-e", "bash", "-lc",
                f"cd '{repo}' && bash {SANDBOX} lti-register '{base}' '{key}'"]
    return ["bash", str(REPO / SANDBOX), "lti-register", base, str(pub)]


def parse_ltireg(text: str) -> dict:
    for line in text.splitlines():
        if line.startswith("LTIREG "):
            return json.loads(line[len("LTIREG "):])
    raise SystemExit("register step printed no LTIREG line; see its output above")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="lti", description=__doc__.splitlines()[0])
    ap.add_argument("--home", help="state folder (default: X64BASE_LTI_HOME or the per-user folder)")
    sub = ap.add_subparsers(dest="cmd", required=True)
    sub.add_parser("keys", help="create the tool key pair if missing; print kid and public key path")
    r = sub.add_parser("register-moodle", help="register this tool in the local Moodle sandbox")
    r.add_argument("--base", default="http://localhost:5001")
    s = sub.add_parser("serve", help="run the tool (localhost only)")
    s.add_argument("--host", default="127.0.0.1")
    s.add_argument("--port", type=int, default=5001)
    s.add_argument("--base", default=None, help="public base URL (default http://localhost:PORT)")
    sub.add_parser("status", help="state folder, kid, registered platforms, launch count, score outbox")
    d = sub.add_parser("deliver", help="send queued scores to the platform (one pass)")
    d.add_argument("--max-attempts", type=int, default=5)
    g = sub.add_parser("progress", help="class progress for an item (roster live over NRPS; opaque ids only)")
    g.add_argument("--item", help="LabTalk registry id (default: the newest staff launch's item)")
    p = sub.add_parser("people", help="the house map: platform user -> house person, course -> house class")
    p.add_argument("--forget", action="store_true", help="delete the house map files")
    a = ap.parse_args(argv)
    st = ToolState(Path(a.home) if a.home else None)

    if a.cmd == "keys":
        st.ensure_keys()
        print(f"lti: state  {st.home}")
        print(f"lti: kid    {st.kid()}")
        print(f"lti: public {st.public_key_path}")
        return 0
    if a.cmd == "register-moodle":
        st.ensure_keys()
        cmd = register_command(a.base, st.public_key_path)
        proc = subprocess.run(cmd, capture_output=True, text=True)
        sys.stdout.write("\n".join(l for l in proc.stdout.splitlines() if not l.startswith(("LTIREG ", "LTIUSERS "))) + "\n")
        sys.stderr.write(proc.stderr)
        if proc.returncode:
            return proc.returncode
        reg = parse_ltireg(proc.stdout)
        st.save_platform(reg)
        print(f"lti: registered issuer {reg['issuer']} client {reg['client_id']} "
              f"deployment {reg['deployment_id']}")
        print(f"lti: student launch page {reg['launch_page']}")
        return 0
    if a.cmd == "serve":
        from labtalk.lti.app import create_app
        base = a.base or f"http://localhost:{a.port}"
        if a.host not in ("127.0.0.1", "localhost", "::1"):
            print("lti: refusing a non-loopback bind in L1 (ruling L-l: public HTTPS is a later decision)")
            return 2
        create_app(st, base).run(host=a.host, port=a.port)
        return 0
    if a.cmd == "status":
        print(f"lti: state  {st.home}")
        print(f"lti: kid    {st.kid() if (st.home / ToolState.PRIVATE).exists() else '(no keys yet: run keys)'}")
        for iss, r in st.platforms().items():
            print(f"lti: platform {iss} client {r['client_id']} deployment {r['deployment_id']}")
        lf = st.home / ToolState.LAUNCHES
        n = sum(1 for _ in lf.open()) if lf.exists() else 0
        print(f"lti: launches recorded {n}")
        from labtalk.lms.pipe import FileOutbox
        c = FileOutbox(st.outbox_dir).counts()
        print(f"lti: scores pending {c['pending']} sent {c['sent']} failed {c['failed']}")
        return 0
    if a.cmd == "deliver":
        from labtalk.lms.pipe import FileOutbox
        from labtalk.lti.ags import LtiAgsTransport
        outbox = FileOutbox(st.outbox_dir)
        rows = outbox.deliver(LtiAgsTransport(st), max_attempts=a.max_attempts)
        for row in rows:
            st.record_score({"event": row["outcome"], "message_id": row["message_id"],
                             "attempts": row["attempts"], "reason": row.get("reason", ""), "via": "cli"})
            print(f"lti: {row['outcome']:6} {row['message_id']} attempt {row['attempts']}"
                  + (f" -- {row['reason']}" if row.get("reason") else ""))
        c = outbox.counts()
        print(f"lti: delivered {sum(r['outcome'] == 'sent' for r in rows)} of {len(rows)} tried; "
              f"now pending {c['pending']} sent {c['sent']} failed {c['failed']}")
        return 1 if any(r["outcome"] != "sent" for r in rows) else 0
    if a.cmd == "progress":
        from labtalk.lms.pipe import FileOutbox
        from labtalk.lti import nrps
        row = nrps.last_staff_launch(st, a.item)
        if row is None:
            print("lti: no teacher or admin launch of a graded item with the roster on record"
                  + (f" for {a.item}" if a.item else "") + "; open the activity once as teacher or admin")
            return 2
        try:
            members = nrps.fetch_members(st, row["iss"], row["client_id"], row["nrps"])
        except nrps.RosterUnavailable as err:
            print(f"lti: the LMS did not return the roster: {err}")
            return 1
        joined, learners, finished = nrps.join_progress(
            members, FileOutbox(st.outbox_dir), row["iss"], row["ags"]["lineitem"], row["labtalk_item"])
        st.record_launch({"message_type": "RosterView", "via": "cli", "iss": row["iss"],
                          "labtalk_item": row["labtalk_item"], "members": len(members),
                          "learners": learners, "finished": finished})
        print(f"lti: {row['labtalk_item']} in {row.get('context_title') or row.get('context_id')}: "
              f"{finished} of {learners} learners finished")
        print(f"{'LMS id':>10}  {'house person':30} {'roles':24} {'status':8} this item")
        for m in joined:
            state = (m["state"] or "not yet") if m["learner"] else "-"
            print(f"{m['user_id']:>10}  {(m.get('house_person') or '-'):30} "
                  f"{', '.join(m['roles'])[:24]:24} {m['status']:8} {state}")
        return 0
    if a.cmd == "people":
        from labtalk.lti.house import HouseMap
        hm = HouseMap(st.home)
        if a.forget:
            print(f"lti: forgot {hm.forget()} house map row(s)")
            return 0
        people, classes = hm.people(), hm.classes()
        print(f"lti: house people {len(people)}, house classes {len(classes)} (state {st.home})")
        for k, r in sorted(people.items()):
            iss, sub_id = k.rsplit(" ", 1)
            print(f"  person {r['person']:32} sub {sub_id:>8}  {r.get('role') or '':7} launches {r['launches']}  {iss}")
        for k, r in sorted(classes.items()):
            iss, ctx = k.rsplit(" ", 1)
            print(f"  class  {r['class']:40} context {ctx:>6}  launches {r['launches']}  {iss}")
        return 0
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
