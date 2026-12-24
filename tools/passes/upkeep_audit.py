#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the daily upkeep checks PASS.PRQUEUE (the merge queue), PASS.DEVQUEUE (the dev queue, AIF-208) and PASS.WORKTREE (uncommitted edits in the main checkout)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/upkeep_audit.py prqueue|devqueue|worktree [--root PATH] [--no-record] [--offline]
# invoked_by: tools/passes/run_passes.py (PASS.PRQUEUE, PASS.DEVQUEUE, PASS.WORKTREE)
"""upkeep_audit.py -- PASS.PRQUEUE and PASS.WORKTREE: keep the PR queue and the checkout tidy.

WHY (owner, 2026-12-16)
    "we are instituting a pr queue, we need to also maintain it so this doesn't
    happen". What happened: four PRs sat in conflict for days (18, 19, 21, 134),
    one was superseded and never closed (23), and Sync-Development stopped on
    uncommitted edits in D:\\code\\ccode that nobody remembered -- one of them a
    local change to tools/staging/prepush_gate.py, the file every commit hook runs
    (OI-057). Each was found by accident. These two checks find them on purpose.

PASS.PRQUEUE (daily)
    Reads the open PRs with tools/git/pr_queue.py (the same code as .\\PR-Queue.ps1),
    records the run to the x64 ledger SYSQRUN / SYSQITEM / SYSQDONE, QUEUE = "pr" (so the ledger
    gets a daily snapshot even on days nobody opens the queue), then raises:
      conflict or red checks for conflict_review days  -> REVIEW
      ... for conflict_fail days                       -> FAIL (e-mailed by the runner)
      open longer than open_review days                -> REVIEW
      a draft older than draft_review days             -> REVIEW
      merged out of order (SYSQDONE AT_MERGE = no for a dependency; IN_ORDER = no
        and last seen WAIT on rows that were never judged)
        in the last order_days days                    -> REVIEW
    How long a PR has been in conflict comes from the ledger: the run of
    consecutive snapshots that show it, so a conflict fixed and re-made restarts.

PASS.DEVQUEUE (daily; AIF-208, ruling DQ-h)
    Reads coordination/DEV_QUEUE.csv and coordination/OPEN_ITEMS.md with
    tools/git/dev_queue.py (the same code as .\\Dev-Queue.ps1), reads the PR links
    ("Item: DQ-n"), records the run to SYSQRUN / SYSQITEM / SYSQDONE, then raises:
      DEV_QUEUE.csv fails its lint                     -> FAIL
      a dependency cycle, or a dependency that does
        not exist (DQ-n not in the file, #N not found) -> FAIL
      a dependency dropped, or a PR closed unmerged    -> REVIEW
      DOING with no open PR for doing_review days      -> REVIEW
      ... for doing_fail days                          -> FAIL
      a DQ item waiting on an owner ruling for
        ruling_review days                             -> REVIEW
    Ages come from the ledger: the unbroken run of daily snapshots that show the
    item in that condition (first run: from today). Open items (OI-n) waiting on a
    ruling are left to PASS.OPENITEMS, which owns their NEXT LOOK dates.

PASS.WORKTREE (daily, run in the main checkout, D:\\code\\ccode on Grimwood)
    Lists TRACKED files with uncommitted edits (untracked scratch is not its
    business), names each one's owner with tools/coordination/worktree_owners.py,
    and raises:
      the file is byte for byte what origin/development has (line endings aside)
                                                       -> REVIEW "safe to clear"
      a file the git hooks run (HOOK_FILES), edited    -> FAIL at once (OI-057)
      edited and untouched for stale_review days       -> REVIEW
      ... for stale_fail days                          -> FAIL
    It compares with origin/development as last fetched (Sync-Development fetches);
    it never fetches, restores or stashes anything. Report only.

THRESHOLDS
    Live in passes.csv, as name=N words in the pass's ENTRY column, so changing one
    is a one-line PR to the catalog. DEFAULTS below apply when a word is missing.

    python tools/passes/upkeep_audit.py prqueue --no-record     the findings, no ledger write
    python tools/passes/upkeep_audit.py devqueue --no-record --offline
    python tools/passes/upkeep_audit.py worktree --root D:\\code\\ccode
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import datetime as dt
import importlib.util
import re
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
CATALOG_CSV = HERE / "passes.csv"

DEFAULTS = {
    "PASS.PRQUEUE": {"conflict_review": 1, "conflict_fail": 3, "open_review": 3,
                     "draft_review": 7, "order_days": 7},
    "PASS.DEVQUEUE": {"doing_review": 7, "doing_fail": 14, "ruling_review": 3},
    "PASS.WORKTREE": {"stale_review": 7, "stale_fail": 14},
}

# Files the managed git hooks run (repository_role_guard.py --install-hooks writes
# hooks that call these). A local edit here changes what every commit is checked by.
HOOK_FILES = (
    "tools/staging/prepush_gate.py",
    "tools/staging/repository_role_guard.py",
    "tools/coordination/aif_collision_gate.py",
    "tools/staging/refresh-tier0.ps1",
)

WORD = re.compile(r"\b([a-z_]+)=(\d+(?:\.\d+)?)\b")
KEY_MAX = 100          # SYSPASSFIND.FIND_KEY is C(100); the runner refuses a longer one


def fkey(key: str) -> str:
    """A finding key that fits FIND_KEY: long ones keep their head and get a stable hash tail."""
    if len(key) <= KEY_MAX:
        return key
    return key[:KEY_MAX - 13] + "~" + hashlib.sha1(key.encode("utf-8")).hexdigest()[:12]


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, mod)
    spec.loader.exec_module(mod)
    return mod


def limits(pass_id: str, catalog_csv: Path = CATALOG_CSV) -> dict:
    """DEFAULTS for the pass, overridden by name=N words in its passes.csv ENTRY."""
    out = dict(DEFAULTS[pass_id])
    if catalog_csv.is_file():
        with catalog_csv.open(encoding="utf-8", newline="") as fh:
            for row in csv.DictReader(fh):
                if row.get("PASS_ID") == pass_id:
                    for k, v in WORD.findall(row.get("ENTRY", "")):
                        if k in out:
                            out[k] = float(v)
    return out


def worst(sevs) -> str:
    rank = {"OK": 0, "REVIEW": 1, "FAIL": 2}
    w = "OK"
    for s in sevs:
        if rank.get(s, 0) > rank[w]:
            w = s
    return w


def _days(a: dt.datetime, b: dt.datetime) -> float:
    return (b - a).total_seconds() / 86400.0


# --------------------------------------------------------------------------
# PASS.PRQUEUE
# --------------------------------------------------------------------------
def run_time(run_id: str) -> dt.datetime | None:
    """prq./dvq.YYYYMMDDTHHMMSS (local time, as pr_queue / dev_queue build_rows write it)
    -> naive datetime."""
    m = re.match(r"(?:prq|dvq)\.(\d{8}T\d{6})$", run_id or "")
    return dt.datetime.strptime(m.group(1), "%Y%m%dT%H%M%S") if m else None


def queue_rows(root: Path, ledger, csv_name: str, queue: str) -> list[dict]:
    """One queue's rows of a SYSQ log CSV, read leniently (an older header, before
    columns were added, reads too; missing columns come back blank). Reads only."""
    p = root / ledger.log_rel / csv_name
    if not p.is_file():
        return []
    with p.open(encoding="ascii", newline="") as fh:
        return [dict(r) for r in csv.DictReader(fh) if r.get("QUEUE") == queue]


def streak_start(prq_rows: list[dict], pr: str, has_problem, col: str = "ITEM") -> dt.datetime | None:
    """Earliest snapshot of the unbroken run, ending at the newest snapshot, in which
    row `pr` (matched on column `col`) shows the problem. None when the newest
    snapshot does not show it."""
    runs = sorted({r["RUN_ID"] for r in prq_rows})
    by_run = {}
    for r in prq_rows:
        if r[col] == pr:
            by_run[r["RUN_ID"]] = r
    start = None
    for rid in reversed(runs):
        row = by_run.get(rid)
        if row is None or not has_problem(row):
            break
        start = run_time(rid) or start
    return start


def _conflict(row: dict) -> bool:
    return "merge conflict" in row.get("WHY", "")


def _red(row: dict) -> bool:
    return row.get("CHECKS", "") == "red"


def prqueue_findings(placed, prq_rows: list[dict], done_rows: list[dict], now: dt.datetime,
                     lim: dict) -> list[dict]:
    """placed: pr_queue.order_queue output. prq_rows: SYSQITEM log rows of the PR queue
    (QUEUE = "pr", ITEM "#N") INCLUDING this run.
    done_rows: the PR queue's SYSQDONE log rows. now: naive local time."""
    finds = []
    for p in placed:
        key = f"PASS.PRQUEUE:#{p.number}"
        label = f"#{p.number} {p.title[:80]}"
        for what, test, live in (("merge conflict", _conflict, p.mergeable_state == "dirty"),
                                 ("red checks", _red, p.checks == "red")):
            if not live:
                continue
            since = streak_start(prq_rows, f"#{p.number}", test) or now
            age = _days(since, now)
            if age >= lim["conflict_fail"]:
                sev = "FAIL"
            elif age >= lim["conflict_review"]:
                sev = "REVIEW"
            else:
                continue
            tag = "conflict" if what == "merge conflict" else "red"
            finds.append({"key": f"{key}:{tag}", "severity": sev,
                          "text": f"{label}: {what} for {age:.1f} day(s); fix the branch or close the PR"})
        try:
            created = dt.datetime.fromisoformat(p.created.replace("Z", "+00:00")).astimezone().replace(tzinfo=None)
        except ValueError:
            created = None
        if created is not None:
            age = _days(created, now)
            if p.draft and age >= lim["draft_review"]:
                finds.append({"key": f"{key}:draft", "severity": "REVIEW",
                              "text": f"{label}: draft for {age:.0f} day(s); finish it or close it"})
            elif not p.draft and age >= lim["open_review"]:
                finds.append({"key": f"{key}:open", "severity": "REVIEW",
                              "text": f"{label}: open {age:.0f} day(s), state {p.state}; "
                                      + "; ".join(p.why)[:160]})
    cutoff = (now - dt.timedelta(days=lim["order_days"])).strftime("%Y%m%d")
    for d in done_rows:
        # Only a PR last seen WAITING (something ahead of it, or one it depends on, was
        # still open) jumped the queue. One last seen BLOCKED by its own conflict or red
        # checks was fixed and then merged, which is the queue working (first Grimwood
        # run, 2026-12-16: PRs 18/19/21/134 were flagged for exactly that).
        # A merge judged from GitHub's dates (AT_MERGE, 2026-12-24) outranks what the last
        # run saw: a batch member is always last seen WAITING and is merged properly.
        if d.get("AT_MERGE") and d.get("DONE_DATE", "") >= cutoff:
            why = d.get("AT_WHY", "")
            if d["AT_MERGE"] == "no" and ("depends on" in why or "the branch of" in why):
                finds.append({"key": f"PASS.PRQUEUE:{d['ITEM']}:out-of-order", "severity": "REVIEW",
                              "text": f"{d['ITEM']} {d.get('TITLE', '')[:80]}: merged {d.get('DONE_DATE')} "
                                      f"out of order: {why}"})
            continue
        if d.get("IN_ORDER") == "no" and d.get("LAST_STATE") == "WAIT" and d.get("DONE_DATE", "") >= cutoff:
            finds.append({"key": f"PASS.PRQUEUE:{d['ITEM']}:out-of-order", "severity": "REVIEW",
                          "text": f"{d['ITEM']} {d.get('TITLE', '')[:80]}: merged {d.get('DONE_DATE')} while "
                                  f"the queue had it {d.get('LAST_STATE')} at position {d.get('LAST_POS')}; "
                                  f"re-run checks on whatever it jumped"})
    return finds


def check_prqueue(root: Path, now: dt.datetime | None = None, record: bool = True,
                  loader=None) -> tuple[str, float, str, list[dict]]:
    """The PASS.PRQUEUE entry point for run_passes.py."""
    pq = _load("pr_queue", root / "tools" / "git" / "pr_queue.py")
    lim = limits("PASS.PRQUEUE", root / "tools" / "passes" / "passes.csv")
    stamp = (now or dt.datetime.now(dt.timezone.utc)).astimezone()
    prs, closed = (loader or pq.load)(pq.DEFAULT_REPO)
    placed = pq.order_queue(prs, closed)
    notes = []
    if record:
        try:
            run, _ = pq.record(root, pq.DEFAULT_REPO, placed, stamp)
            rc, msg = pq.rebuild(root, pq.resolve_exe(root, None))
            notes.append(f"recorded {run['RUN_ID']}" + ("" if rc == 0 else " (x64 tables NOT rebuilt)"))
        except (OSError, ValueError, RuntimeError, TimeoutError, subprocess.SubprocessError) as e:
            notes.append(f"ledger not written: {e}")
    prq_rows = queue_rows(root, pq.LEDGER, pq.ITEM_CSV, pq.QUEUE)
    done_rows = queue_rows(root, pq.LEDGER, pq.DONE_CSV, pq.QUEUE)
    if not record:      # this run is not in the log; add it in memory for the streak arithmetic
        _, cur, _ = pq.build_rows(placed, [], pq.DEFAULT_REPO, stamp, {}, set())
        prq_rows = [r for r in prq_rows if r["RUN_ID"] != cur[0]["RUN_ID"]] + cur if cur else prq_rows
    finds = prqueue_findings(placed, prq_rows, done_rows, stamp.replace(tzinfo=None), lim)
    ready = sum(p.state == "READY" for p in placed)
    summary = f"{len(placed)} open PR(s), {ready} READY, {len(finds)} finding(s)"
    if notes:
        summary += "; " + "; ".join(notes)
    return worst(f["severity"] for f in finds), float(len(finds)), summary, finds


# --------------------------------------------------------------------------
# PASS.DEVQUEUE (AIF-208, ruling DQ-h)
# --------------------------------------------------------------------------
DEP_FAIL = ("dependency cycle", "not in the queue", "not found")
DEP_REVIEW = (", dropped", "closed without merging")


def _doing_no_pr(row: dict) -> bool:
    return row.get("STATE") == "DOING" and "PR #" not in row.get("WHY", "")


def _ruling(row: dict) -> bool:
    return row.get("STATE") == "BLOCKED" and "needs owner ruling" in row.get("WHY", "")


def devqueue_findings(placed, lint_errs: list[str], item_rows: list[dict], now: dt.datetime,
                      lim: dict) -> list[dict]:
    """placed: dev_queue.order_queue output (after PR links). lint_errs: dev_queue.lint.
    item_rows: SYSQITEM log rows INCLUDING this run. now: naive local time."""
    finds = []
    for n, e in enumerate(lint_errs, 1):
        finds.append({"key": fkey(f"PASS.DEVQUEUE:lint:{e.split(':')[0]}:{n}"), "severity": "FAIL",
                      "text": f"DEV_QUEUE.csv: {e}"})
    for i in placed:
        key = f"PASS.DEVQUEUE:{i.item}"
        label = f"{i.item} {i.title[:80]}"
        why = "; ".join(i.why)
        if i.state == "BLOCKED":
            if any(t in why for t in DEP_FAIL):
                finds.append({"key": f"{key}:dep", "severity": "FAIL",
                              "text": f"{label}: {why[:160]}; fix DEPENDS in DEV_QUEUE.csv"})
            elif any(t in why for t in DEP_REVIEW):
                finds.append({"key": f"{key}:dep", "severity": "REVIEW",
                              "text": f"{label}: {why[:160]}; re-plan the item or drop the dependency"})
        if i.is_open_item:
            continue
        if i.state == "DOING" and not i.pr:
            since = streak_start(item_rows, i.item, _doing_no_pr, col="ITEM") or now
            age = _days(since, now)
            sev = "FAIL" if age >= lim["doing_fail"] else "REVIEW" if age >= lim["doing_review"] else ""
            if sev:
                finds.append({"key": f"{key}:doing", "severity": sev,
                              "text": f"{label}: DOING for {age:.0f} day(s) with no open PR "
                                      f"(owner {i.owner or '-'}); open the PR or set STATUS back to open"})
        if i.state == "BLOCKED" and i.needs_ruling:
            since = streak_start(item_rows, i.item, _ruling, col="ITEM") or now
            age = _days(since, now)
            if age >= lim["ruling_review"]:
                finds.append({"key": f"{key}:ruling", "severity": "REVIEW",
                              "text": f"{label}: waiting {age:.0f} day(s) on an owner ruling: "
                                      f"{i.needs_ruling[:100]}"})
    return finds


def check_devqueue(root: Path, now: dt.datetime | None = None, record: bool = True,
                   offline: bool = False, links=None) -> tuple[str, float, str, list[dict]]:
    """The PASS.DEVQUEUE entry point for run_passes.py. links: a load_pr_links result
    (tests); None reads GitHub unless offline."""
    dq = _load("dev_queue", root / "tools" / "git" / "dev_queue.py")
    lim = limits("PASS.DEVQUEUE", root / "tools" / "passes" / "passes.csv")
    stamp = (now or dt.datetime.now(dt.timezone.utc)).astimezone()
    items = dq.read_items(root / dq.CSV_REL)
    open_items = dq.read_open_items(root / dq.OPEN_ITEMS_REL)
    errs = dq.lint(items, {i.item for i in open_items})
    notes = []
    if links is None and not offline:
        try:
            links = dq.load_pr_links(dq.DEFAULT_REPO)
        except (RuntimeError, ValueError, OSError) as e:
            notes.append(f"PR links not read: {e}")
    if links:
        dq.apply_links(items, links)
    cache: dict = {}
    pr_state = (lambda n: "unchecked") if offline else (lambda n: dq._pr_state(dq.DEFAULT_REPO, n, cache))
    placed, gone = dq.order_queue(items, open_items, stamp.date(), pr_state)
    if record:
        try:
            run, _ = dq.record(root, placed, gone, stamp)
            rc, msg = dq.LEDGER.rebuild(root, dq.qc.resolve_exe(root, None))
            notes.append(f"recorded {run['RUN_ID']}" + ("" if rc == 0 else " (x64 tables NOT rebuilt)"))
        except (OSError, ValueError, RuntimeError, TimeoutError, subprocess.SubprocessError) as e:
            notes.append(f"ledger not written: {e}")
    item_rows = queue_rows(root, dq.LEDGER, dq.ITEM_CSV, dq.QUEUE)
    if not record:      # this run is not in the log; add it in memory for the streak arithmetic
        _, cur, _ = dq.build_rows(placed, gone, stamp, [], set())
        rid = cur[0]["RUN_ID"] if cur else None
        item_rows = [r for r in item_rows if r["RUN_ID"] != rid] + cur
    finds = devqueue_findings(placed, errs, item_rows, stamp.replace(tzinfo=None), lim)
    ready = sum(i.state == "READY" for i in placed)
    nxt = dq.next_item(placed)
    summary = (f"{len(placed)} live item(s), {ready} READY, next {nxt.item if nxt else 'none'}, "
               f"{len(finds)} finding(s)")
    if notes:
        summary += "; " + "; ".join(notes)
    return worst(f["severity"] for f in finds), float(len(finds)), summary, finds



# --------------------------------------------------------------------------
# PASS.WORKTREE
# --------------------------------------------------------------------------
def _git_bytes(root: Path, *args: str) -> bytes | None:
    r = subprocess.run(["git", "--no-optional-locks", "-c", "core.quotepath=off", *args],
                       cwd=root, capture_output=True)
    return r.stdout if r.returncode == 0 else None


def _norm(b: bytes) -> bytes:
    return b.replace(b"\r\n", b"\n")


def dev_ref(root: Path) -> str:
    for ref in ("origin/development", "development"):
        if _git_bytes(root, "rev-parse", "--verify", "-q", ref) is not None:
            return ref
    return ""


def same_as(root: Path, ref: str, path: str) -> bool:
    if not ref:
        return False
    theirs = _git_bytes(root, "show", f"{ref}:{path}")
    f = root / path
    if theirs is None or not f.is_file():
        return False
    return _norm(f.read_bytes()) == _norm(theirs)


def worktree_findings(rows: list[dict], root: Path, ref: str, now: dt.datetime, lim: dict,
                      mtime=None, same=None) -> list[dict]:
    """rows: worktree_owners build_rows output (PATH, STATUS, OWNER, LANE ...).

    Safe-to-clear and hook-file findings are one per path (each is one action).
    Stale edits are ONE finding per owner and lane, with a count, the oldest age and
    a few paths: the first Grimwood run found 224 stale files, and 224 findings is a
    list nobody reads (2026-12-16). worktree_owners.py --report lists every path."""
    mtime = mtime or (lambda p: dt.datetime.fromtimestamp((root / p).stat().st_mtime)
                      if (root / p).exists() else None)
    same = same or (lambda p: same_as(root, ref, p))
    finds = []
    groups: dict[tuple[str, str], list[tuple[float, str]]] = {}
    for r in rows:
        path, st = r["PATH"], r["STATUS"]
        owner = r.get("OWNER") or "UNKNOWN"
        lane = r.get("LANE") or ""
        who = owner + (f" ({lane})" if lane else "")
        if st != "D" and same(path):
            finds.append({"key": fkey(f"PASS.WORKTREE:clear:{path}"), "severity": "REVIEW",
                          "text": f"{path}: identical to {ref}; safe to clear (git restore), owner {who}"})
            continue
        if path in HOOK_FILES:
            finds.append({"key": fkey(f"PASS.WORKTREE:hook:{path}"), "severity": "FAIL",
                          "text": f"{path}: local edit to a file the git hooks run (OI-057); every commit here "
                                  f"is checked by it. Land it by PR or restore it. Owner {who}"})
            continue
        when = mtime(path)
        if when is None:
            continue
        age = _days(when, now)
        if age >= lim["stale_review"]:
            groups.setdefault((owner, lane), []).append((age, path))
    for (owner, lane), items in sorted(groups.items()):
        items.sort(reverse=True)
        oldest = items[0][0]
        sev = "FAIL" if oldest >= lim["stale_fail"] else "REVIEW"
        n_fail = sum(1 for a, _ in items if a >= lim["stale_fail"])
        who = owner + (f" ({lane})" if lane else "")
        sample = ", ".join(p for _, p in items[:3]) + (", ..." if len(items) > 3 else "")
        finds.append({"key": fkey(f"PASS.WORKTREE:stale:{owner}:{lane}"), "severity": sev,
                      "text": f"{who}: {len(items)} file(s) uncommitted {lim['stale_review']:.0f}+ days"
                              + (f" ({n_fail} past {lim['stale_fail']:.0f})" if n_fail else "")
                              + f", oldest {oldest:.0f} days: {sample}. Land them by PR or set them aside; "
                              f"full list: worktree_owners.py --report"})
    return finds


def worktree_rows(root: Path) -> list[dict]:
    wo = _load("worktree_owners", root / "tools" / "coordination" / "worktree_owners.py")
    args = SimpleNamespace(untracked=False, rules="coordination/worktree_owner_rules.csv", session_days=2.0)
    try:
        rows, _, _ = wo.build_rows(root, args, staged=False)
    except SystemExit as e:            # worktree_owners exits on a git failure
        raise RuntimeError(str(e)) from None
    return rows


def check_worktree(root: Path, now: dt.datetime | None = None) -> tuple[str, float, str, list[dict]]:
    """The PASS.WORKTREE entry point for run_passes.py."""
    lim = limits("PASS.WORKTREE", root / "tools" / "passes" / "passes.csv")
    rows = worktree_rows(root)
    ref = dev_ref(root)
    local_now = (now or dt.datetime.now(dt.timezone.utc)).astimezone().replace(tzinfo=None)
    finds = worktree_findings(rows, root, ref, local_now, lim)
    clear = sum(":clear:" in f["key"] for f in finds)
    hooks = sum(":hook:" in f["key"] for f in finds)
    stale = len(finds) - clear - hooks
    summary = (f"{len(rows)} tracked file(s) edited in {root}, compared with {ref or 'no development ref'}; "
               f"{clear} safe to clear, {hooks} hook file(s), {stale} owner group(s) with stale edits")
    return worst(f["severity"] for f in finds), float(len(finds)), summary, finds


# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("which", choices=["prqueue", "devqueue", "worktree"])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--no-record", action="store_true", help="prqueue/devqueue: do not write the ledger")
    ap.add_argument("--offline", action="store_true", help="devqueue: do not read GitHub")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    try:
        if a.which == "prqueue":
            verdict, _, summary, finds = check_prqueue(root, record=not a.no_record)
        elif a.which == "devqueue":
            verdict, _, summary, finds = check_devqueue(root, record=not a.no_record, offline=a.offline)
        else:
            verdict, _, summary, finds = check_worktree(root)
    except (OSError, RuntimeError, ValueError) as e:
        print(f"upkeep-audit: ERROR -- {e}")
        return 2
    print(f"{a.which}: {verdict} -- {summary}")
    for f in finds:
        print(f"    [{f['severity']}] {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[verdict]


if __name__ == "__main__":
    sys.exit(main())
