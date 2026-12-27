#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the coordination check PASS.HANDOFFS (hand-offs on board.worklog nobody answered) and the age of proposed passes nobody built
# project: project.x64base.runtime
# lane: AIF-213
# owner: member.derald
# status: candidate
# entry: python tools/passes/handoffs_audit.py handoffs|proposed [--root PATH] [--exe PATH]
# invoked_by: tools/passes/run_passes.py (PASS.HANDOFFS, PASS.WATCH)
"""handoffs_audit.py -- PASS.HANDOFFS: asks nobody answered, and checks nobody built.

WHY (owner ruling R155, item 213.5, 2026-12-26 PT)
    The BBS has no unread mark, so a hand-off nobody answered is seen only by someone
    who goes looking. tools/bbs/handoff_status.py can list them, and nothing ran it.
    PASS.HANDOFFS itself sat in the catalog as "proposed" while hand-offs aged past
    two weeks: the catalog of checks was the one register with no check on it.

PASS.HANDOFFS (daily)
    Reads the BBS store through the engine with handoff_status.py (its rules for who
    was asked, what counts as an answer, relayed and closed threads are not repeated
    here), then raises, one finding per thread:
      unanswered for unacked_review days               -> REVIEW
      ... for unacked_fail days                        -> FAIL
      addressed to a member that does not exist        -> REVIEW at once
      a broadcast ("-> all") is never FAIL: no one member owes the answer
    An answer, a relayed answer or closing the thread clears it. Report only: it
    never posts, replies or closes.

PROPOSED PASSES (daily, reported under PASS.WATCH, which watches the pass system)
    A passes.csv row with STATUS proposed and ENTRY "(new)" is a check somebody
    planned and nobody built. After proposed_review days -> REVIEW. The date is not
    typed anywhere: it is the commit in which the row last became proposed. A shallow
    clone sees younger rows than there are, never older ones.

THRESHOLDS are name=N words in each pass's ENTRY in passes.csv, as in upkeep_audit.py.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import io
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE.parent / "bbs"))
import handoff_status as hs  # noqa: E402
import upkeep_audit as ua  # noqa: E402

HANDOFFS, WATCH = "PASS.HANDOFFS", "PASS.WATCH"
DEFAULTS = {HANDOFFS: {"unacked_review": 3, "unacked_fail": 7}, WATCH: {"proposed_review": 30}}
BOARD = "board.worklog"
CATALOG_REL = "tools/passes/passes.csv"
UNBUILT = "(new)"


def limits(pass_id: str, catalog: list[dict]) -> dict:
    out = dict(DEFAULTS[pass_id])
    for row in catalog:
        if row.get("PASS_ID") == pass_id:
            out.update({k: float(v) for k, v in ua.WORD.findall(row.get("ENTRY", "")) if k in out})
    return out


def read_rows(root: Path) -> list[dict]:
    with (root / CATALOG_REL).open(encoding="utf-8", newline="") as fh:
        return list(csv.DictReader(fh))


# --------------------------------------------------------------------------
# PASS.HANDOFFS
# --------------------------------------------------------------------------
def handoff_findings(rows: list[dict], lim: dict) -> list[dict]:
    """rows: handoff_status.build output."""
    finds = []
    for r in rows:
        if r["STATE"] in hs.RESOLVED:
            continue
        days = float(r["AGE_H"]) / 24.0
        everyone, unknown = r["TO"] == hs.ANY, r["STATE"] == "UNKNOWN-RECIPIENT"
        if days >= lim["unacked_fail"] and not everyone:
            sev = "FAIL"
        elif days >= lim["unacked_review"] or unknown:
            sev = "REVIEW"
        else:
            continue
        to = "everyone" if everyone else r["TO"] or "nobody named"
        finds.append({"key": f"{HANDOFFS}:{r['THREAD']}", "severity": sev,
                      "text": f"thread {r['THREAD']}, {int(days)} day(s) with no answer from {to}"
                              + (" (no such member)" if unknown else "")
                              + f": {r['SUBJECT'][:90]}; asked by {r['FROM']}"})
    return finds


def check_handoffs(root: Path, now: dt.datetime, exe: Path, text: str | None = None,
                   catalog: list[dict] | None = None) -> tuple[str, float, str, list[dict]]:
    """The PASS.HANDOFFS entry point for run_passes.py. text: a saved engine log (tests)."""
    out = root / "dottalkpp" / "data" / "tmp" / "coordination"
    got = hs.parse(hs.run_engine(root, exe, out) if text is None else text)
    if not all(got[k] for k in ("boards", "threads", "posts", "members")):
        # An unreadable store must not look like "nothing is waiting".
        raise ValueError(f"could not read the BBS store through the engine; see {out / 'handoff_status_engine.log'}")
    lim = limits(HANDOFFS, read_rows(root) if catalog is None else catalog)
    rows = hs.build(got, 24.0, BOARD, now.timestamp())
    finds = handoff_findings(rows, lim)
    waiting = [r for r in rows if r["STATE"] not in hs.RESOLVED]
    oldest = max((float(r["AGE_H"]) / 24.0 for r in waiting), default=0.0)
    summary = (f"{len(rows)} hand-off(s) on {BOARD}, {len(waiting)} unanswered"
               + (f", oldest {int(oldest)} day(s)" if waiting else "") + f", {len(finds)} finding(s)")
    return ua.worst(f["severity"] for f in finds), float(len(waiting)), summary, finds


# --------------------------------------------------------------------------
# proposed passes
# --------------------------------------------------------------------------
def proposed_since(log: str) -> dict[str, dt.date]:
    """`git log --reverse --format=%x1e%cs -p` of passes.csv -> the date each pass last
    became proposed. A pass that is active now, or gone, is left out."""
    since: dict[str, dt.date] = {}
    for commit in log.split("\x1e")[1:]:
        lines = commit.splitlines()
        day = dt.date.fromisoformat(lines[0].strip())
        gone, now = set(), {}
        for ln in lines[1:]:
            if not re.match(r"[+-]PASS\.", ln):
                continue
            row = next(csv.reader(io.StringIO(ln[1:])))
            if ln[0] == "-":
                gone.add(row[0])
            else:
                now[row[0]] = row[-1].strip()
        for pid in gone - set(now):
            since.pop(pid, None)
        for pid, status in now.items():
            if status == "proposed":
                since.setdefault(pid, day)
            else:
                since.pop(pid, None)
    return since


def stale_proposed(catalog: list[dict], since: dict[str, dt.date], today: dt.date, limit: float) -> list[dict]:
    finds = []
    for p in catalog:
        if p["STATUS"] != "proposed" or p["ENTRY"].strip() != UNBUILT or p["PASS_ID"] not in since:
            continue
        age = (today - since[p["PASS_ID"]]).days
        if age >= limit:
            finds.append({"key": f"{WATCH}:proposed:{p['PASS_ID']}", "severity": "REVIEW",
                          "text": f"{p['PASS_ID']} ({p['TITLE'][:80]}): proposed {age} days ago and never built; "
                                  f"build it, or set STATUS retired"})
    return finds


def check_proposed(root: Path, catalog: list[dict], today: dt.date) -> list[dict]:
    r = subprocess.run(["git", "--no-optional-locks", "-C", str(root), "log", "--reverse",
                        "--format=%x1e%cs", "-p", "--no-color", "--no-ext-diff", "--", CATALOG_REL],
                       capture_output=True, timeout=120)
    if r.returncode != 0:
        raise OSError("git log of passes.csv failed: " + r.stderr.decode("utf-8", "replace").strip()[:200])
    return stale_proposed(catalog, proposed_since(r.stdout.decode("utf-8", "replace")), today,
                          limits(WATCH, catalog)["proposed_review"])


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("which", choices=["handoffs", "proposed"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe", help="relative to --root, or absolute")
    ap.add_argument("--from-log", type=Path, help="read a saved handoff_status_engine.log instead of the engine")
    a = ap.parse_args(argv)
    root, now = a.root.resolve(), dt.datetime.now(dt.timezone.utc)
    try:
        if a.which == "handoffs":
            text = a.from_log.read_text(encoding="utf-8") if a.from_log else None
            verdict, _, summary, finds = check_handoffs(root, now, root / a.exe, text)
        else:
            finds = check_proposed(root, read_rows(root), now.astimezone().date())
            verdict, summary = ua.worst(f["severity"] for f in finds), f"{len(finds)} proposed pass(es) overdue"
    except (OSError, ValueError, subprocess.SubprocessError) as e:
        print(f"handoffs-audit: ERROR -- {e}")
        return 2
    print(f"{a.which}: {verdict} -- {summary}")
    for f in finds:
        print(f"    [{f['severity']}] {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[verdict]


if __name__ == "__main__":
    sys.exit(main())
