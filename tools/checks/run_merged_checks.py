#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: checks
# layer: tool
# owns: running the Windows check script a merged PR carries, and reporting its verdict without the owner
# project: project.ai_systems.integration
# lane: AIF-183
# owner: member.derald
# status: candidate
# entry: python tools/checks/run_merged_checks.py [run|list|baseline|status] [--dry-run]
# invoked_by: scheduled task "x64base Merge Checks" (tools/checks/register_merge_checks.ps1), manual
"""run_merged_checks.py -- after the owner merges a PR, run the check it carries.

WHY (owner 2026-12-19 PT, "get me out of the job of Grandmaster of copy/paste";
ruling RL-e). Until now a thread wrote D:\\code\\ccode\\tmp\\Check-<X>-Windows.ps1,
the owner merged the PR, ran the script by hand and pasted its summary back
into the thread. Now the check script is COMMITTED IN THE PR, under
tools/checks/pr/, so the owner's merge is its review and its approval, and
this runner does the rest:

  1. `git fetch origin development` (refs only; the working tree is not touched).
  2. Every merge commit on origin/development not seen before ("Merge pull
     request #N ...") is examined; a merge that ADDED or CHANGED a file
     tools/checks/pr/Check-*-Windows.ps1 carries a check.
  3. The script is taken from that merge commit with `git show` into
     %LOCALAPPDATA%\\x64base\\checks\\scripts\\ and run there with
     `pwsh -NoProfile -File`, exactly as the owner used to run it. House check
     scripts sync the tree themselves (Sync-Development, under the conch) and
     stop with "PR N is not merged yet" when they run early.
  4. The output goes to dottalkpp\\data\\tmp\\checks\\<script>_<stamp>.log; the
     summary block ("==== ... summary ====" to the end) decides the verdict:
     any FAIL -> FAIL, PASS lines and no FAIL -> OK, no summary -> FAIL when the
     script exited non-zero, REVIEW otherwise.
  5. One row in the x64 table SYSPASSRUN (PASS_ID PASS.MERGECHECK, through the
     AIF-193 Store: dogfood, no new table), one line in
     dottalkpp\\data\\tmp\\checks\\latest.json for threads that read files, and
     one post on board.worklog (CHECK PR <n> <verdict>) through
     report_notify.post_bbs as the service member.

SAFETY.
  - Only scripts that are in a MERGED commit of origin/development run: code
    the owner reviewed and merged. Nothing from an open PR, a branch or a
    comment ever runs.
  - Of one script only the newest merged copy runs; an older one still waiting is
    marked seen. A check that gives no answer in 3 hours is stopped with every
    program it started, and reported as FAIL.
  - One check at a time (a lock file); a run already in progress is never
    started twice. Checks queue in merge order.
  - %LOCALAPPDATA%\\x64base\\checks\\PAUSE (any content) stops every run until
    it is deleted -- the owner's off switch while he works on the machine.
  - First run: `baseline` marks every existing merge as seen, so installing
    this never replays old checks.
  - State (seen merges) lives in %LOCALAPPDATA%\\x64base\\checks\\state.json
    and advances only after a check finished and was recorded.

Exit: 0 ok (or nothing to do), 2 runner failed, 3 a REVIEW, 4 a FAIL.
"""
from __future__ import annotations

import argparse
import datetime as dt
import json
import os
import re
import signal
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CHECK_DIR = "tools/checks/pr"
CHECK_RE = re.compile(r"^tools/checks/pr/Check-[A-Za-z0-9_.-]+-Windows\.ps1$")
MERGE_RE = re.compile(r"^Merge pull request #(\d+) from (\S+)")
PASS_ID = "PASS.MERGECHECK"
POSTER = "member.svc.passes"
BOARD = "board.worklog"
TIMEOUT_S = 3 * 3600


def state_dir() -> Path:
    base = os.environ.get("X64BASE_CHECKS_STATE") or os.path.join(
        os.environ.get("LOCALAPPDATA") or os.path.expanduser("~/.local/share"), "x64base", "checks")
    return Path(base)


def git(root: Path, *args: str, check: bool = True) -> str:
    r = subprocess.run(["git", "-C", str(root), "--no-pager", *args], capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if check and r.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {r.stderr.strip()[:300]}")
    return r.stdout


def load_state(sd: Path) -> dict:
    p = sd / "state.json"
    if p.is_file():
        return json.loads(p.read_text(encoding="utf-8"))
    return {"seen": [], "baseline": None}


def save_state(sd: Path, st: dict) -> None:
    sd.mkdir(parents=True, exist_ok=True)
    tmp = sd / "state.json.tmp"
    tmp.write_text(json.dumps(st, indent=1), encoding="utf-8")
    os.replace(tmp, sd / "state.json")


# ---------------------------------------------------------------- what to run
def merges(root: Path, ref: str = "origin/development", limit: int = 200) -> list[dict]:
    """Merge commits on the first-parent line of ref, oldest first."""
    out = git(root, "log", "--first-parent", "--merges", f"-n{limit}", "--format=%H%x09%s", ref)
    rows = []
    for line in out.splitlines():
        sha, _, subj = line.partition("\t")
        m = MERGE_RE.match(subj)
        rows.append({"sha": sha, "pr": int(m.group(1)) if m else None, "branch": m.group(2) if m else "",
                     "subject": subj})
    return list(reversed(rows))


def checks_in(root: Path, sha: str) -> list[str]:
    """Check scripts this merge added or changed (relative to its first parent)."""
    out = git(root, "diff", "--name-only", "--diff-filter=AM", f"{sha}^1", sha, "--", CHECK_DIR)
    return [p for p in out.splitlines() if CHECK_RE.match(p.strip())]


def pending(root: Path, st: dict) -> list[dict]:
    seen = set(st.get("seen", []))
    todo = []
    for m in merges(root):
        if m["sha"] in seen:
            continue
        found = checks_in(root, m["sha"])
        for path in found:
            if f"{m['sha']}:{path}" not in seen:
                todo.append({**m, "script": path})
        if not found:
            todo.append({**m, "script": None})   # nothing to run; marked seen
    # A check syncs the tree and tests what is there now, so of one script only the
    # newest merged copy is worth running: a fixed script replaces the broken one
    # waiting ahead of it (Check-WEBPAGE hung in the queue, 2026-12-26).
    newest = {t["script"]: t["sha"] for t in todo if t["script"]}
    return [{**t, "replaced": bool(t["script"]) and newest[t["script"]] != t["sha"]} for t in todo]


# ---------------------------------------------------------------- verdicts
SUMMARY_RE = re.compile(r"^=+ .*summary.* =+\s*$", re.IGNORECASE)


def summary_block(text: str) -> list[str]:
    lines = text.splitlines()
    for i in range(len(lines) - 1, -1, -1):
        if SUMMARY_RE.match(lines[i].strip()):
            return [l.rstrip() for l in lines[i + 1:] if l.strip()]
    return []


# A zero count is not a failure: "FAIL 0", "FAIL=0", "FAIL: 0", "0 FAIL" (the ODBC gate line
# "PASS 258, ... FAIL 0, SKIP 0" was graded FAIL on 2026-12-20, PR 606).
ZERO_FAIL_RE = re.compile(r"\bFAIL(?:ED|S|URES?)?\s*[:=]?\s*0+\b(?!\.\d)|\b0+\s+FAIL(?:ED|S|URES?)?\b")
FAIL_RE = re.compile(r"\bFAIL(ED)?\b")


def is_fail_line(line: str) -> bool:
    return bool(FAIL_RE.search(ZERO_FAIL_RE.sub(" ", line)))


def verdict_of(text: str, exit_code: int) -> tuple[str, list[str]]:
    block = summary_block(text)
    if not block:
        return ("FAIL" if exit_code != 0 else "REVIEW"), []
    words = " ".join(block)
    if any(is_fail_line(l) for l in block):
        return "FAIL", block
    if re.search(r"\bPASS(ED)?\b", words):
        return "OK", block
    return "REVIEW", block


def counts(block: list[str]) -> tuple[int, int]:
    p = sum(1 for l in block if re.search(r"\bPASS(ED)?\b", l))
    f = sum(1 for l in block if is_fail_line(l))
    return p, f


# ---------------------------------------------------------------- run one
def kill_tree(p: subprocess.Popen) -> None:
    """Stop the check and everything it started."""
    if os.name == "nt":
        subprocess.run(["taskkill", "/PID", str(p.pid), "/T", "/F"], capture_output=True)
    else:
        os.killpg(p.pid, signal.SIGKILL)
    p.wait(timeout=60)


def run_script(cmd: list[str], cwd: Path, out: Path, timeout: float) -> tuple[int, str]:
    """Run cmd with its output in a file and nothing on its standard input.

    Not subprocess.run(capture_output, timeout): on a timeout that ends only pwsh, then
    waits for the output pipe, which a program the check started can hold open for good.
    """
    with out.open("wb") as f:
        # test: the engine starts with fixed settings (include/cli/run_profile.hpp).
        p = subprocess.Popen(cmd, cwd=cwd, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT,
                             env={**os.environ, "DOTTALK_RUN_PROFILE": "test"},
                             start_new_session=os.name != "nt")
        try:
            code, late = p.wait(timeout=timeout), ""
        except subprocess.TimeoutExpired:
            kill_tree(p)
            code = 124
            late = f"\n==== Runner summary ====\nFAIL: stopped after {timeout:g} s without an answer\n"
    return code, out.read_bytes().decode("utf-8", "replace") + late


def run_one(root: Path, item: dict, sd: Path, runner=None) -> dict:
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    name = Path(item["script"]).stem
    scripts = sd / "scripts"
    scripts.mkdir(parents=True, exist_ok=True)
    local = scripts / f"{name}_{item['sha'][:9]}.ps1"
    local.write_bytes(subprocess.run(["git", "-C", str(root), "show", f"{item['sha']}:{item['script']}"],
                                     capture_output=True, check=True).stdout)
    logs = root / "dottalkpp" / "data" / "tmp" / "checks"
    logs.mkdir(parents=True, exist_ok=True)
    log = logs / f"{name}_{stamp}.log"
    t0 = time.time()
    if runner:
        code, text = runner(local)
    else:
        code, text = run_script(["pwsh", "-NoProfile", "-File", str(local)], root, log, TIMEOUT_S)
    log.write_text(text, encoding="utf-8")
    verdict, block = verdict_of(text, code)
    p, f = counts(block)
    return {"pr": item["pr"], "merge": item["sha"], "script": item["script"], "verdict": verdict,
            "exit": code, "pass_lines": p, "fail_lines": f, "summary": block[:40],
            "log": log.relative_to(root).as_posix(), "seconds": round(time.time() - t0),
            "at": dt.datetime.now().isoformat(timespec="seconds")}


def record(root: Path, res: dict, member: str, notify: bool, dry: bool) -> list[str]:
    notes = []
    logs = root / "dottalkpp" / "data" / "tmp" / "checks"
    latest = logs / "latest.json"
    hist = json.loads(latest.read_text(encoding="utf-8")) if latest.is_file() else []
    hist = ([res] + hist)[:50]
    if not dry:
        latest.write_text(json.dumps(hist, indent=1), encoding="utf-8")
    # SYSPASSRUN row through the AIF-193 Store (dogfood); best effort
    try:
        sys.path.insert(0, str(ROOT / "tools" / "passes"))
        import run_passes as rp
        exe = root / "dottalkpp" / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")
        verdict = {"OK": "OK", "REVIEW": "REVIEW", "FAIL": "FAIL"}[res["verdict"]]
        now = rp.utcnow()
        row = {"RUN_ID": f"{PASS_ID}-{rp.tstamp(now)}", "PASS_ID": PASS_ID,
               "STARTED": rp.tstamp(now - dt.timedelta(seconds=res["seconds"])), "ENDED": rp.tstamp(now),
               "HOST": rp.host_name(), "RUN_BY": "task:x64base Merge Checks", "VERDICT": verdict,
               "N_FIND": str(res["fail_lines"]), "METRIC": f"{res['seconds']:.2f}",
               "DETAIL": rp.ascii_only(f"PR {res['pr']} {Path(res['script']).name}")[:160],
               "COMMIT": res["merge"][:12],
               "SUMMARY": rp.ascii_only(" / ".join(res["summary"]) + f" / log {res['log']}")}
        if not dry:
            rp.Store(root, exe).append("SYSPASSRUN", rp.SYSPASSRUN, [row])
        notes.append("ledger: SYSPASSRUN row " + row["RUN_ID"])
    except Exception as e:  # never lose the verdict because the ledger failed
        notes.append(f"ledger: FAILED -- {type(e).__name__}: {e}")
    if notify:
        sys.path.insert(0, str(ROOT / "tools" / "reports"))
        import report_notify
        subj = f"CHECK PR {res['pr']} {res['verdict']}"
        body = (f"{Path(res['script']).name}: {res['pass_lines']} pass, {res['fail_lines']} fail, "
                f"exit {res['exit']}, {res['seconds']}s. Log {res['log']}")
        notes.append(report_notify.post_bbs(member, BOARD, subj, body, dry_run=dry))
    return notes


# ---------------------------------------------------------------- commands
class Busy(RuntimeError):
    pass


def take_lock(sd: Path):
    sd.mkdir(parents=True, exist_ok=True)
    p = sd / "run.lock"
    try:
        fd = os.open(p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    except FileExistsError:
        age = time.time() - p.stat().st_mtime
        if age < TIMEOUT_S + 600:
            raise Busy(f"another run holds {p} ({int(age)} s old)")
        p.unlink()          # stale: older than the longest allowed check
        fd = os.open(p, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
    os.write(fd, str(os.getpid()).encode())
    os.close(fd)
    return p


def cmd_run(root: Path, args, runner=None) -> int:
    sd = state_dir()
    if (sd / "PAUSE").exists():
        print(f"merge-checks: PAUSED ({sd / 'PAUSE'} exists); nothing run")
        return 0
    try:
        lock = take_lock(sd)
    except Busy as e:
        print(f"merge-checks: {e}; nothing run")
        return 0
    worst = 0
    try:
        if not args.no_fetch:
            git(root, "fetch", "-q", "origin", "development")
        st = load_state(sd)
        if st.get("baseline") is None:
            print("merge-checks: no baseline yet; run `baseline` once first (it marks existing merges as seen)")
            return 2
        for item in pending(root, st):
            if item["script"] is None:
                st["seen"].append(item["sha"])
                continue
            if item["replaced"]:
                print(f"merge-checks: PR {item['pr']} {item['script']}: a later merge carries a newer copy; not run")
                st["seen"].append(f"{item['sha']}:{item['script']}")
                continue
            print(f"merge-checks: PR {item['pr']} {item['script']} ...")
            if args.dry_run:
                print("  DRY RUN: would run it")
                continue
            res = run_one(root, item, sd, runner=runner)
            for n in record(root, res, args.member, not args.no_bbs, False):
                print("  " + n)
            print(f"  {res['verdict']} ({res['pass_lines']} pass, {res['fail_lines']} fail) log {res['log']}")
            worst = max(worst, {"OK": 0, "REVIEW": 3, "FAIL": 4}[res["verdict"]])
            st["seen"].append(f"{item['sha']}:{item['script']}")
            st["seen"] = st["seen"][-2000:]
            save_state(sd, st)
        if not args.dry_run:
            save_state(sd, st)
    finally:
        lock.unlink(missing_ok=True)
    return worst


def cmd_baseline(root: Path, args) -> int:
    sd = state_dir()
    if not args.no_fetch:
        git(root, "fetch", "-q", "origin", "development")
    st = load_state(sd)
    shas = [m["sha"] for m in merges(root)]
    st["seen"] = sorted(set(st.get("seen", [])) | set(shas))
    st["baseline"] = dt.datetime.now().isoformat(timespec="seconds")
    save_state(sd, st)
    print(f"merge-checks: baseline set, {len(shas)} existing merge(s) marked seen; later merges' checks will run")
    return 0


def cmd_list(root: Path, args) -> int:
    if not args.no_fetch:
        git(root, "fetch", "-q", "origin", "development")
    st = load_state(state_dir())
    todo = [t for t in pending(root, st) if t["script"] and not t["replaced"]]
    for t in todo:
        print(f"PR {t['pr']}  {t['sha'][:9]}  {t['script']}")
    print(f"merge-checks: {len(todo)} check(s) waiting" + ("" if st.get("baseline") else " (no baseline yet)"))
    return 0


def cmd_status(root: Path) -> int:
    latest = root / "dottalkpp" / "data" / "tmp" / "checks" / "latest.json"
    sd = state_dir()
    print(f"merge-checks: state {sd} ({'PAUSED' if (sd / 'PAUSE').exists() else 'active'})")
    for r in (json.loads(latest.read_text(encoding="utf-8")) if latest.is_file() else [])[:10]:
        print(f"  {r['at']}  PR {r['pr']}  {r['verdict']:<6}  {Path(r['script']).name}  {r['log']}")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("cmd", nargs="?", default="run", choices=["run", "list", "baseline", "status"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--member", default=POSTER, help="BBS member that posts the verdict")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--no-bbs", action="store_true")
    ap.add_argument("--no-fetch", action="store_true")
    args = ap.parse_args(argv)
    try:
        if args.cmd == "baseline":
            return cmd_baseline(args.root, args)
        if args.cmd == "list":
            return cmd_list(args.root, args)
        if args.cmd == "status":
            return cmd_status(args.root)
        return cmd_run(args.root, args)
    except Exception as e:
        print(f"merge-checks: FAILED -- {type(e).__name__}: {e}")
        return 2


if __name__ == "__main__":
    sys.exit(main())
