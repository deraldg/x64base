#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: bbs
# layer: tool
# owns: open/ACKed status of agent hand-offs on board.worklog, read from the live BBS store through SQLSEL
# project: project.x64base.runtime
# lane: AIF-050
# owner: member.derald
# status: candidate
# entry: python tools/bbs/handoff_status.py --help
# invoked_by: manual, scheduled
"""
Hand-off status (AIF-050 coordination; AGENTS.md "Agent-to-agent hand-offs go on the BBS").

THE GAP IT CLOSES. A hand-off is a board.worklog thread whose subject is
`HANDOFF <lane> -> <member>`, and the recipient ACKs by replying in it. The
BBS has no unread or mention mechanism and CLI `BBS READ` does not print who
wrote a post, so an ignored hand-off was visible only to someone who went
looking. AGENTS.md asks for a plain-script check; this is it.

DOGFOOD. The BBS store is itself x64 tables (data/metadata/bbs SYSTHREAD,
SYSPOST; data/metadata/identity SYSMEMBER). This script reads them THROUGH THE
ENGINE with SQLSEL -- it never parses the table bytes itself -- and does the
small amount of logic SQLSEL cannot (it has no LIKE yet, measured 2026-12-08).

READ-ONLY. It writes one temporary .dts and its reports under
dottalkpp/data/tmp/coordination (gitignored); it never posts, replies or logs in.
It reads SYSMEMBER ID and MKEY only, never credentials.

RULES.
  hand-off  a thread on the worklog board whose SUBJECT starts with "HANDOFF "
            and contains "->"; the text after "->" is the recipient.
  ACKed     some reply (KIND 1) in that thread was written by a member whose
            key matches the recipient by prefix (member.ai.codex matches
            member.ai.codex.local; member.ai.claude matches member.ai.claude.cowork).
            Any reply by the recipient counts; the house wording is "ACK".
  closed    not ACKed, but the thread is closed (SYSTHREAD STATE 2, e.g. a duplicate
            closed by its opener). Resolved; never overdue.
  open      not ACKed and not closed. Overdue when open longer than --hours (default 24).
  unknown-recipient  the addressed key matches no member (a typo or retired key).

EXIT 0 nothing overdue, 3 something overdue or unknown-recipient (advisory,
like check_open_items.py), 2 the engine run failed or could not be parsed.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import subprocess
import sys
import time
from pathlib import Path

DTS = """SET TALK OFF
SETPATH DBF metadata/bbs
WORKSPACE CLOSE
SELECT 0
USE SYSBOARD
SQLSEL SELECT ID, BKEY FROM SYSBOARD
WORKSPACE CLOSE
SELECT 0
USE SYSTHREAD
SQLSEL SELECT ID, BOARDID, OPENEDBY, OPENAT, STATE, SUBJECT FROM SYSTHREAD
WORKSPACE CLOSE
SELECT 0
USE SYSPOST
SQLSEL SELECT ID, THREADID, AUTHORID, KIND, POSTAT FROM SYSPOST
WORKSPACE CLOSE
SELECT 0
SETPATH DBF metadata/identity
USE SYSMEMBER
SQLSEL SELECT ID, MKEY FROM SYSMEMBER
WORKSPACE CLOSE
QUIT
"""

HEADERS = {
    "ID | BKEY": ("boards", 2),
    "ID | BOARDID | OPENEDBY | OPENAT | STATE | SUBJECT": ("threads", 6),
    "ID | THREADID | AUTHORID | KIND | POSTAT": ("posts", 5),
    "ID | MKEY": ("members", 2),
}


def run_engine(root: Path, exe: Path, out_dir: Path) -> str:
    out_dir.mkdir(parents=True, exist_ok=True)
    script = out_dir / "handoff_status_read.dts"
    script.write_text(DTS, encoding="ascii", newline="\r\n")
    data = root / "dottalkpp" / "data"
    r = subprocess.run([str(exe), "--script", str(script.resolve())], cwd=data,
                       capture_output=True, timeout=300)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    (out_dir / "handoff_status_engine.log").write_text(text, encoding="utf-8")
    return text


def parse(text: str) -> dict[str, list[list[str]]]:
    got: dict[str, list[list[str]]] = {v[0]: [] for v in HEADERS.values()}
    cur = None
    for raw in text.splitlines():
        line = raw.strip()
        if line.startswith(". "):
            line = line[2:].strip()
        if line in HEADERS:
            cur = HEADERS[line]; continue
        if cur is None:
            continue
        if line.endswith("row(s) selected.") or not line or line.startswith("SQLSEL") or line.startswith("."):
            cur = None if line.endswith("row(s) selected.") else cur
            continue
        name, ncol = cur
        parts = [p.strip() for p in line.split(" | ", ncol - 1)]
        if len(parts) == ncol:
            got[name].append(parts)
    return got


def matches(member: str, addressed: str) -> bool:
    return member == addressed or member.startswith(addressed + ".") or addressed.startswith(member + ".")


def build(got, hours: float, board_key: str, now: float):
    members = {r[0]: r[1] for r in got["members"]}
    boards = {r[0]: r[1] for r in got["boards"]}
    posts_by_thread: dict[str, list] = {}
    for pid, tid, aid, kind, at in got["posts"]:
        posts_by_thread.setdefault(tid, []).append((pid, members.get(aid, f"id{aid}"), kind, at))
    rows = []
    for tid, bid, opener, opened_at, tstate, subject in got["threads"]:
        if boards.get(bid, "") != board_key:
            continue
        if not subject.upper().startswith("HANDOFF ") or "->" not in subject:
            continue
        lane = subject[8:subject.index("->")].strip()
        to = subject.split("->", 1)[1].strip().split()[0] if subject.split("->", 1)[1].strip() else ""
        known = any(matches(m, to) for m in members.values())
        posts = sorted(posts_by_thread.get(tid, []), key=lambda p: int(p[3] or 0))
        root = next((p for p in posts if p[2] == "0"), posts[0] if posts else None)
        acks = [p for p in posts if p[2] == "1" and matches(p[1], to)]
        try:
            age_h = (now - int(opened_at)) / 3600.0
        except ValueError:
            age_h = -1
        state = "ACKED" if acks else ("CLOSED" if tstate == "2" else
                                      "UNKNOWN-RECIPIENT" if not known else
                                       ("OVERDUE" if age_h > hours else "OPEN"))
        rows.append({
            "THREAD": tid, "ROOTPOST": root[0] if root else "", "LANE": lane, "TO": to,
            "FROM": members.get(opener, f"id{opener}"),
            "OPENED_UTC": dt.datetime.fromtimestamp(int(opened_at), dt.timezone.utc).strftime("%Y-%m-%d %H:%M") if opened_at.isdigit() else "",
            "AGE_H": f"{age_h:.0f}", "STATE": state,
            "ACKPOST": acks[0][0] if acks else "", "REPLIES": str(sum(1 for p in posts if p[2] == "1")),
            "SUBJECT": subject,
        })
    return rows


COLS = ["THREAD", "ROOTPOST", "LANE", "TO", "FROM", "OPENED_UTC", "AGE_H", "STATE", "ACKPOST", "REPLIES", "SUBJECT"]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0],
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=".")
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe")
    ap.add_argument("--board", default="board.worklog")
    ap.add_argument("--member", help="only hand-offs addressed to this member (prefix match)")
    ap.add_argument("--hours", type=float, default=24.0)
    ap.add_argument("--all", action="store_true", help="also list ACKed hand-offs")
    ap.add_argument("--out", default="dottalkpp/data/tmp/coordination")
    ap.add_argument("--from-log", help="parse a saved engine log instead of running the engine (tests)")
    a = ap.parse_args(argv)
    root = Path(a.root).resolve()
    out = root / a.out
    text = Path(a.from_log).read_text(encoding="utf-8") if a.from_log else run_engine(root, root / a.exe, out)
    got = parse(text)
    if not got["threads"] or not got["members"] or not got["boards"]:
        print("handoff-status: could not read SYSBOARD/SYSTHREAD/SYSMEMBER through the engine; "
              f"see {out / 'handoff_status_engine.log'}")
        return 2
    rows = build(got, a.hours, a.board, time.time())
    if a.member:
        rows = [r for r in rows if matches(a.member, r["TO"])]
    out.mkdir(parents=True, exist_ok=True)
    with (out / "handoff_status_latest.csv").open("w", encoding="ascii", errors="replace", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=COLS, lineterminator="\r\n"); w.writeheader(); w.writerows(rows)
    shown = rows if a.all else [r for r in rows if r["STATE"] not in ("ACKED", "CLOSED")]
    print(f"handoff-status: {len(rows)} hand-off(s) on {a.board}"
          + (f" to {a.member}" if a.member else "") + f"; {sum(r['STATE']=='ACKED' for r in rows)} ACKed, {sum(r['STATE']=='CLOSED' for r in rows)} closed")
    for r in shown:
        print(f"  {r['STATE']:17} thread {r['THREAD']:>4} post {r['ROOTPOST']:>4}  {r['AGE_H']:>5}h  "
              f"{r['FROM']} -> {r['TO']}  {r['SUBJECT'][:70]}")
    bad = [r for r in rows if r["STATE"] in ("OVERDUE", "UNKNOWN-RECIPIENT")]
    return 3 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
