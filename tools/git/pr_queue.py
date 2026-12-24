#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the local PR merge-order queue: reads the open pull requests from GitHub and prints the order to merge them in (shared queue method in tools/git/queue_core.py, AIF-208)
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/pr_queue.py
# invoked_by: .\PR-Queue.ps1 (clone root), by the maintainer before merging
"""
Print the open pull requests of deraldg/x64base in the order to merge them
(owner ask 2026-12-16: "a queue would insure I merge them in the correct
order", when Claude threads, Codex, Copilot and Grok each open PRs).

GitHub stays the single source of truth: this keeps no queue file, so it
cannot drift. It only reads (gh api GET); it never merges, edits or comments.

How the order is decided
  1. Stacked PRs: a PR whose base branch is another open PR's head branch
     waits for that PR. Found from GitHub alone, so it works even when the
     author forgot to say so.
  2. Declared dependencies: a line "Depends-on: #291" (or "Depends on #291,
     #292") in the PR body. New-LanePR.ps1 -DependsOn writes it. The older
     house phrase "merge PR 296 first" in a title or body counts too.
  3. Shared files: two open PRs that change the same path are flagged; the
     later one should be re-checked after the earlier one merges.
  4. Otherwise oldest first.
  5. Batches: a PR named in an open batch PR (pr_batch.py) waits; merging the
     batch merges it.
  6. One line for the site branch (SERIAL_BASES, owner "yea" 2026-12-22): of the
     PRs into it, only the first is offered, and only once it contains the
     branch's newest commit. The others wait. GitHub's own merge queue would do
     this, but it is for organization repositories only. A PR that is blocked,
     or waits for a PR elsewhere, does not hold up the line.
     --site-hold "<who>" (PR-Queue.ps1 passes it while the site conch is taken)
     makes the whole line wait: a publish is running.

States
  READY    nothing open ahead of it, not a draft, no conflict, checks not red
  WAIT     an open PR it depends on must merge first, or checks still running
  BLOCKED  draft, merge conflict, red checks, a dependency that was closed
           without merging, or a dependency cycle

  python tools/git/pr_queue.py                 the whole queue
  python tools/git/pr_queue.py --next          only the one PR to merge now
  python tools/git/pr_queue.py --json          machine-readable
  python tools/git/pr_queue.py --markdown      a Markdown table (for a post)
  python tools/git/pr_queue.py judge           fill in how earlier merges stood

Exit code: 0 when the queue was read, 2 when GitHub could not be read.
Needs gh (signed in), the same as New-LanePR.ps1.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import importlib.util
import json
import os
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

_HERE = Path(__file__).resolve().parent


def _load_core():
    """tools/git/queue_core.py: the shared queue method (AIF-208). Loaded by path,
    because this script is itself loaded by path (tests, tools/passes)."""
    name = "queue_core"
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, _HERE / "queue_core.py")
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


qc = _load_core()

DEFAULT_REPO = "deraldg/x64base"

# The x64base.com source branch, as SITE_BRANCH in the site's
# scripts/publish-github-pages.mjs. PRs into a branch listed here merge one at a time.
SITE_BRANCH = "claude/project-thread-s6mew5"
SERIAL_BASES = {SITE_BRANCH}

# Separators stay on one line: "[\s,;and]*" let a match run over the newline and eat
# the "D" of the next "Depends-on:" line (the class holds a, n, d and the pattern is
# case-blind), so a second Depends-on line was silently ignored (PR 375, 2026-12-17).
DEPENDS = re.compile(r"(?im)^[ \t]*[-*]?[ \t]*depends[ \t-]*on[ \t]*:?[ \t]*((?:#\d+(?:[ \t]*[,;][ \t]*|[ \t]+and[ \t]+|[ \t]*)?)+)")
PR_REF = re.compile(r"#(\d+)")
# The house habit before Depends-on existed: "(merge PR 296 first)" in a title or body.
MERGE_FIRST = re.compile(r"(?i)\bmerge\s+(?:PR\s*#?|#)(\d+)\s+first\b")

RED_CONCLUSIONS = {"failure", "cancelled", "timed_out", "action_required", "startup_failure"}
RED_STATUSES = {"failure", "error"}

AGENT_PREFIX = {
    "claude": "Claude",
    "codex": "Codex",
    "copilot": "Copilot",
    "grok": "Grok",
    "gemini": "Gemini",
    "endian": "Endian",
}


@dataclass
class Pr:
    number: int
    title: str
    head: str
    base: str
    created: str
    draft: bool = False
    body: str = ""
    files: list[str] = field(default_factory=list)
    mergeable_state: str = ""   # clean, dirty, blocked, unstable, behind, unknown, ""
    checks: str = ""            # green, red, running, none
    url: str = ""
    sha: str = ""               # the head commit the checks above belong to
    fork: bool = False          # from someone else's copy of the repository
    behind: int = 0             # commits its base has that it lacks (read for SERIAL_BASES only)
    # filled in by order_queue
    depends: list[int] = field(default_factory=list)
    shared: list[int] = field(default_factory=list)
    state: str = ""
    why: list[str] = field(default_factory=list)
    position: int = 0

    @property
    def agent(self) -> str:
        prefix = self.head.split("/", 1)[0].lower() if "/" in self.head else ""
        return AGENT_PREFIX.get(prefix, prefix.capitalize() if prefix else "-")

    @property
    def lane(self) -> str:
        return self.head.split("/", 1)[1] if "/" in self.head else self.head


# The line pr_batch.py writes into a batch pull request (owner "Start with batches",
# 2026-12-22 PT): merging the batch merges the ones named, so they are not offered.
BATCH_LINE = "Batch of:"


def batch_members(body: str) -> list[int]:
    m = re.search(rf"(?m)^{BATCH_LINE}(.*)$", body or "")
    return [int(n) for n in PR_REF.findall(m.group(1))] if m else []


def declared_depends(body: str) -> list[int]:
    """Numbers named on "Depends-on:" lines in a PR body, in order, no repeats."""
    out: list[int] = []
    for m in DEPENDS.finditer(body or ""):
        for n in PR_REF.findall(m.group(1)):
            if int(n) not in out:
                out.append(int(n))
    for n in MERGE_FIRST.findall(body or ""):
        if int(n) not in out:
            out.append(int(n))
    return out


def order_queue(prs: list[Pr], closed_state: dict[int, str] | None = None,
                site_hold: str = "") -> list[Pr]:
    """Give every PR its dependencies, state, reasons and merge position.

    closed_state maps a dependency number that is NOT open to "merged" or
    "closed" (closed without merging). Unknown numbers count as "missing".
    site_hold names who holds the site conch, or "" when it is free.
    """
    closed_state = closed_state or {}
    by_num = {p.number: p for p in prs}
    by_head = {p.head: p for p in prs}

    for p in prs:
        p.depends, p.why, p.state = [], [], ""
        stacked = by_head.get(p.base)
        if stacked is not None and stacked.number != p.number:
            p.depends.append(stacked.number)
            p.why.append(f"built on #{stacked.number}'s branch")
        for n in declared_depends(p.title + "\n" + p.body):
            if n == p.number or n in p.depends:
                continue
            p.depends.append(n)
            if n in by_num:
                p.why.append(f"declares Depends-on #{n}")

    # Topological order, oldest first among the ones that are free (queue_core).
    sort_key = lambda n: (by_num[n].created, n)
    ordered, cyclic = qc.topo_order(by_num, lambda n: by_num[n].depends, sort_key)
    placed: list[Pr] = [by_num[n] for n in ordered]
    for n in cyclic:
        q = by_num[n]
        q.state = "BLOCKED"
        q.why.append("dependency cycle: " + ", ".join(f"#{d}" for d in q.depends if d in cyclic))
        placed.append(q)

    in_batch = {n: p.number for p in prs for n in batch_members(p.body)}

    # States, in queue order, so "WAIT" can see what is ahead.
    seen_files: dict[str, int] = {}
    first_in_line: dict[str, int] = {}
    for i, p in enumerate(placed, 1):
        p.position = i
        blocked: list[str] = []
        waiting: list[str] = []
        if p.state == "BLOCKED":
            blocked.append("cycle")
        for d in p.depends:
            if d in by_num:
                waiting.append(f"#{d}")
            else:
                st = closed_state.get(d, "missing")
                if st == "closed":
                    blocked.append(f"depends on #{d}, closed without merging")
                elif st == "missing":
                    blocked.append(f"depends on #{d}, not found")
        if p.draft and p.number not in in_batch:   # a batch makes its members drafts
            blocked.append("draft")
        if p.mergeable_state == "dirty":
            blocked.append("merge conflict")
        if p.checks == "red":
            blocked.append("checks red")
        if p.base not in ("development",) and p.base not in by_head:
            p.why.append(f"targets {p.base}")

        shared = sorted({seen_files[f] for f in p.files if f in seen_files})
        p.shared = shared
        if shared:
            p.why.append("shares files with " + ", ".join(f"#{n}" for n in shared)
                         + "; re-check after that merges")
        for f in p.files:
            seen_files.setdefault(f, p.number)

        if blocked:
            p.state = "BLOCKED"
            p.why = [b for b in blocked if b != "cycle"] + p.why
        elif p.number in in_batch:
            p.state = "WAIT"
            p.why.insert(0, f"merges with batch #{in_batch[p.number]}: merge that one instead")
        elif waiting:
            p.state = "WAIT"
            p.why.insert(0, "merge " + ", ".join(waiting) + " first")
        elif p.base == SITE_BRANCH and site_hold:
            p.state = "WAIT"
            p.why.insert(0, f"hold site merges: {site_hold}")
        elif p.base in SERIAL_BASES and p.base in first_in_line:
            p.state = "WAIT"
            p.why.insert(0, f"behind #{first_in_line[p.base]} in the line for {p.base}")
        elif p.base in SERIAL_BASES and p.behind:
            first_in_line[p.base] = p.number
            p.state = "WAIT"
            p.why.insert(0, f"first in line, but {p.behind} commit(s) behind {p.base}: its author "
                            "merges that branch in (or Update branch on GitHub), then it is offered")
        elif p.checks == "running":
            p.state = "WAIT"
            p.why.insert(0, "checks still running")
            first_in_line.setdefault(p.base, p.number)
        else:
            p.state = "READY"
            first_in_line.setdefault(p.base, p.number)
            if p.mergeable_state in ("", "unknown"):
                p.why.append("GitHub has not computed mergeability yet")
            if not p.why:
                p.why.append("nothing ahead of it")
    return placed


def next_pr(placed: list[Pr]) -> Pr | None:
    for p in placed:
        if p.state == "READY":
            return p
    return None


# --------------------------------------------------------------- GitHub reads

def gh_get(path: str):
    proc = subprocess.run(["gh", "api", "-X", "GET", path], capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise RuntimeError(f"gh api {path}: {proc.stderr.strip() or proc.stdout.strip()}")
    return json.loads(proc.stdout or "null")


def gh_pages(path: str) -> list:
    """Page with per_page=100&page=N (gh --paginate can stop after one page)."""
    out: list = []
    sep = "&" if "?" in path else "?"
    page = 1
    while True:
        chunk = gh_get(f"{path}{sep}per_page=100&page={page}")
        if isinstance(chunk, dict):  # check-runs wraps its list
            items = chunk.get("check_runs", [])
        else:
            items = chunk or []
        out.extend(items)
        if len(items) < 100:
            return out
        page += 1


def checks_state(repo: str, sha: str) -> str:
    runs = gh_pages(f"repos/{repo}/commits/{sha}/check-runs")
    status = gh_get(f"repos/{repo}/commits/{sha}/status") or {}
    statuses = status.get("statuses", [])
    if not runs and not statuses:
        return "none"
    if any((r.get("conclusion") or "") in RED_CONCLUSIONS for r in runs) or \
       any(s.get("state") in RED_STATUSES for s in statuses):
        return "red"
    if any(r.get("status") != "completed" for r in runs) or \
       any(s.get("state") == "pending" for s in statuses):
        return "running"
    return "green"


def commits_behind(repo: str, base: str, sha: str) -> int:
    """How many commits of the base branch the PR's head does not contain."""
    # per_page=1: only the count is used, not the commits
    return int(gh_get(f"repos/{repo}/compare/{base}...{sha}?per_page=1")["behind_by"])


def load(repo: str) -> tuple[list[Pr], dict[int, str]]:
    prs: list[Pr] = []
    for raw in gh_pages(f"repos/{repo}/pulls?state=open"):
        n = raw["number"]
        detail = gh_get(f"repos/{repo}/pulls/{n}")
        files = [f["filename"] for f in gh_pages(f"repos/{repo}/pulls/{n}/files")]
        prs.append(Pr(
            number=n,
            title=raw.get("title", ""),
            head=raw["head"]["ref"],
            base=raw["base"]["ref"],
            created=raw.get("created_at", ""),
            draft=bool(raw.get("draft")),
            body=raw.get("body") or "",
            files=files,
            mergeable_state=(detail.get("mergeable_state") or ""),
            checks=checks_state(repo, raw["head"]["sha"]),
            url=raw.get("html_url", ""),
            sha=raw["head"]["sha"],
            fork=((raw["head"].get("repo") or {}).get("full_name") or "") != repo,
            behind=commits_behind(repo, raw["base"]["ref"], raw["head"]["sha"])
            if raw["base"]["ref"] in SERIAL_BASES else 0,
        ))
    # GitHub computes mergeability lazily: the first GET starts it, so ask once more.
    if any(p.mergeable_state in ("", "unknown") for p in prs):
        time.sleep(2)
        for p in prs:
            if p.mergeable_state in ("", "unknown"):
                p.mergeable_state = gh_get(f"repos/{repo}/pulls/{p.number}").get("mergeable_state") or ""
    open_nums = {p.number for p in prs}
    closed: dict[int, str] = {}
    for p in prs:
        for d in declared_depends(p.title + "\n" + p.body):
            if d in open_nums or d in closed:
                continue
            try:
                info = gh_get(f"repos/{repo}/pulls/{d}")
                closed[d] = "merged" if info.get("merged_at") else "closed"
            except RuntimeError:
                closed[d] = "missing"
    return prs, closed


# ------------------------------------------------------------------ the ledger
# Each recorded run appends to the house queue ledger's log CSVs in
# dottalkpp/data/metadata/reports/ (gitignored, machine-local) with QUEUE = "pr",
# and rebuilds the x64 tables SYSQRUN, SYSQITEM and SYSQDONE from them with
# scripts/metadata/SYSQ_SEED_v1.dts (tools/git/queue_core.py SYSQ, shared with
# the dev queue; AIF-208 step Q4, owner go 2026-12-16 PT). A PR is the item
# "#326"; its head branch is REF, its author the OWNER, its created date RAISED.
# Until Q4 the PR queue had its own tables SYSPRQRUN / SYSPRQ / SYSPRQDONE; the
# first run after Q4 copies their logs in (migrate_legacy) and renames them
# *.migrated, so no history is lost.

HERE = _HERE
DEFAULT_ROOT = HERE.parents[1]
DATA_REL = qc.DATA_REL
LOG_REL = qc.REPORTS_REL
DEFAULT_EXE = qc.DEFAULT_EXE
QUEUE = "pr"
LEDGER = qc.SYSQ
SEED_REL = LEDGER.seed_rel
RUN_CSV, ITEM_CSV, DONE_CSV = qc.SYSQ_RUN_CSV, qc.SYSQ_ITEM_CSV, qc.SYSQ_DONE_CSV
RUN_COLS, ITEM_COLS, DONE_COLS = qc.SYSQ_RUN_COLS, qc.SYSQ_ITEM_COLS, qc.SYSQ_DONE_COLS
TABLES = LEDGER.tables
WIDTH = LEDGER.width

# The retired SYSPRQ* logs (before Q4), read once by migrate_legacy.
LEGACY_RUN = ("SYSPRQRUN_LOG_v1.csv",
              ["RUN_ID", "RUN_DATE", "RUN_TS", "REPO", "OPEN_N", "READY_N", "NEXT_PR", "DONE_N"])
LEGACY_PRQ = ("SYSPRQ_LOG_v1.csv",
              ["RUN_ID", "POS", "PR", "AGENT", "HEAD", "BASE", "STATE", "CHECKS", "DEPENDS",
               "SHARED", "CREATED", "WHY", "TITLE"])
LEGACY_DONE = ("SYSPRQDONE_LOG_v1.csv",
               ["PR", "OUTCOME", "DONE_DATE", "DONE_TS", "MERGE_SHA", "AGENT", "HEAD", "LAST_POS",
                "LAST_STATE", "IN_ORDER", "RUN_ID", "TITLE"])
AIF = re.compile(r"\bAIF-\d{3}\b", re.I)


def clean(col: str, value) -> str:
    """ASCII, one line, no '|' (the SQLSEL column separator), cut to the width."""
    return LEDGER.clean(col, value)


def lane_of(*texts: str) -> str:
    """The AIF lane a PR names in its branch or title (claude/aif-208-..., "AIF-208 Q4: ..."), or ""."""
    for t in texts:
        m = AIF.search((t or "").replace("aif-", "AIF-"))
        if m:
            return m.group(0).upper()
    return ""


def ensure_csvs(root: Path) -> None:
    LEDGER.ensure_csvs(root)


def in_order(last_state: str) -> str:
    """Was the PR READY the last time the queue saw it? yes / no / ? (never seen)."""
    return {"READY": "yes", "WAIT": "no", "BLOCKED": "no"}.get(last_state, "?")


# ------------------------------------------------------- judging every merge
# IN_ORDER needs a recorded run that saw the PR open. Merges come faster than runs:
# on 2026-12-24 only 29 of 570 merged PRs had one (proof.queue.pr_history_coverage).
# GitHub keeps the dates, so a run also judges each merge as of the moment it
# happened (owner yes 2026-12-24): AT_MERGE yes / no / ?, and AT_WHY. The two
# columns stay apart: one is what the queue saw, the other is worked out later.
#
# Limits: the PR text is read as it is now, so a Depends-on line edited after the
# merge changes the answer. Merge conflicts need no check (GitHub refuses those).
# The site line and the site conch are not judged. Only check runs count: this
# repository has no commit statuses.

def _when(ts: str | None) -> dt.datetime | None:
    return dt.datetime.fromisoformat(ts.replace("Z", "+00:00")) if ts else None


def checks_at(runs: list[dict], merged_at: str) -> str:
    """The checks as they stood at merged_at: green, red, running or none.
    runs: every check run of the head commit, earlier attempts included."""
    end = _when(merged_at)
    best: dict[tuple, dict] = {}
    names = set()
    for r in runs:
        key = ((r.get("check_suite") or {}).get("id"), r.get("name"))
        names.add(key)
        start = _when(r.get("started_at"))
        if start is None or start > end:
            continue
        if key not in best or start > _when(best[key]["started_at"]):
            best[key] = r
    if not names:
        return "none"
    finished = [r for r in best.values() if r.get("completed_at") and _when(r["completed_at"]) <= end]
    if any((r.get("conclusion") or "") in RED_CONCLUSIONS for r in finished):
        return "red"
    return "green" if len(finished) == len(names) else "running"


def judge_merge(d: dict, deps: dict[int, dict | None], checks: str,
                stacked_on: int = 0, batch: int = 0) -> tuple[str, str]:
    """(AT_MERGE, AT_WHY) for one merged PR. deps: number -> {"merged_at": ...,
    "merge_commit_sha": ...}, or None when GitHub has no such pull request. checks: checks_at() of the PR,
    or of its batch. stacked_on: the PR whose branch it was merged into."""
    end = _when(d["merged_at"])
    wrong, unsure = [], []
    if stacked_on:
        wrong.append(f"merged into the branch of #{stacked_on}, which was still open")
    for n, dep in deps.items():
        if dep is None:
            unsure.append(f"depends on #{n}, not found")
        elif not dep.get("merged_at"):
            wrong.append(f"depends on #{n}, not merged")
        elif d.get("merge_commit_sha") and dep.get("merge_commit_sha") == d["merge_commit_sha"]:
            continue    # one merge brought both in; GitHub marks the second a moment later
        elif _when(dep["merged_at"]) > end:
            wrong.append(f"before #{n}, which it depends on")
    who = f"batch #{batch} " if batch else ""
    if checks == "red":
        wrong.append(f"{who}checks red")
    elif checks == "running":
        wrong.append(f"{who}checks not finished")
    elif checks not in ("green", "none"):
        unsure.append(f"{who}checks not read")
    if wrong:
        return "no", "; ".join(wrong)
    if unsure:
        return "?", "; ".join(unsure)
    note = [f"in batch #{batch}"] if batch else []
    if deps:
        note.append("with or after " + ", ".join(f"#{n}" for n in deps))
    note.append("checks green" if checks == "green" else "no checks ran")
    return "yes", "; ".join(note)


def judge_all(repo: str, done: list[dict], get=None, pages=None, workers: int = 8) -> dict[int, tuple[str, str]]:
    """Judge every merged PR in `done` (rows of load_done_since). A PR that GitHub
    cannot be read for gets no answer, so its columns stay blank and `judge` can
    fill them later."""
    get, pages = get or gh_get, pages or gh_pages
    merged = {d["number"]: d for d in done if d.get("merged_at")}
    batch_of = {n: d["number"] for d in merged.values() for n in batch_members(d.get("body", ""))}
    known: dict[int, dict | None] = {d["number"]: d for d in done}

    def pull(n: int) -> dict | None:
        if n not in known:
            try:
                known[n] = get(f"repos/{repo}/pulls/{n}")
            except RuntimeError as e:
                if "404" not in str(e):
                    raise
                known[n] = None
        return known[n]

    def stacked_on(d: dict) -> int:
        base = d.get("base") or "development"
        if base in ("development", "main", SITE_BRANCH):
            return 0
        owner = repo.split("/", 1)[0]
        for p in get(f"repos/{repo}/pulls?state=all&head={owner}:{base}") or []:
            closed = p.get("closed_at")
            if p["number"] != d["number"] and p["created_at"] <= d["merged_at"] and \
                    (not closed or _when(closed) > _when(d["merged_at"])):
                return p["number"]
        return 0

    def one(d: dict):
        try:
            deps = {n: pull(n) for n in declared_depends(d.get("title", "") + "\n" + d.get("body", ""))
                    if n != d["number"]}
            batch = batch_of.get(d["number"], 0)
            sha = merged[batch]["sha"] if batch else d["sha"]
            runs = pages(f"repos/{repo}/commits/{sha}/check-runs?filter=all")
            return d["number"], judge_merge(d, deps, checks_at(runs, d["merged_at"]), stacked_on(d), batch)
        except (RuntimeError, KeyError, ValueError):
            return d["number"], None

    with ThreadPoolExecutor(max_workers=workers) as pool:
        return {n: v for n, v in pool.map(one, merged.values()) if v}


def item_row(run_id: str, p: Pr, stamp: dt.datetime) -> dict:
    return {c: clean(c, v) for c, v in {
        "RUN_ID": run_id, "QUEUE": QUEUE, "POS": p.position, "ITEM": f"#{p.number}",
        "KIND": "draft" if p.draft else "pr", "LANE": lane_of(p.head, p.title),
        "STATE": p.state, "OWNER": p.agent,
        "DEPENDS": " ".join(f"#{d}" for d in p.depends),
        "RAISED": (p.created or stamp.isoformat())[:10].replace("-", ""),
        "WHY": "; ".join(p.why), "TITLE": p.title, "REF": p.head, "BASE": p.base,
        "CHECKS": p.checks, "SHARED": " ".join(f"#{d}" for d in p.shared)}.items()}


def build_rows(placed: list[Pr], done: list[dict], repo: str, stamp: dt.datetime,
               last_seen: dict[str, dict], known_done: set[str],
               taken: set[str] | None = None,
               judged: dict[int, tuple[str, str]] | None = None) -> tuple[dict, list[dict], list[dict]]:
    """Rows for one run. done: closed PRs since the last run, each a dict with
    number, merged_at, closed_at, merge_commit_sha, head, title. last_seen: the
    newest SYSQITEM row per item ("#N"). known_done: items already in SYSQDONE.
    taken: RUN_IDs already used (two runs in one second move on a second, DQ-0034).
    judged: judge_all's answers, PR number -> (AT_MERGE, AT_WHY)."""
    run_id, stamp = qc.run_stamp("prq", stamp, taken or set())
    ymd = stamp.strftime("%Y%m%d")
    items = [item_row(run_id, p, stamp) for p in placed]
    new_done = []
    for d in sorted(done, key=lambda x: x["number"]):
        key = f"#{d['number']}"
        if key in known_done:
            continue
        seen = last_seen.get(key, {})
        merged = bool(d.get("merged_at"))
        when = d.get("merged_at") or d.get("closed_at") or stamp.isoformat()
        head = d.get("head", "")
        at_merge, at_why = (judged or {}).get(d["number"], ("", ""))
        new_done.append({c: clean(c, v) for c, v in {
            "QUEUE": QUEUE, "ITEM": key, "OUTCOME": "merged" if merged else "closed",
            "DONE_DATE": when[:10].replace("-", ""),
            "LAST_POS": seen.get("POS", ""), "LAST_STATE": seen.get("STATE", ""),
            "IN_ORDER": in_order(seen.get("STATE", "")) if merged else "",
            "RUN_ID": run_id, "TITLE": d.get("title", ""),
            "OWNER": Pr(0, "", head, "", "").agent, "REF": head, "DONE_TS": when,
            "SHA": (d.get("merge_commit_sha") or "")[:12] if merged else "",
            "AT_MERGE": at_merge, "AT_WHY": at_why}.items()})
    nxt = next_pr(placed)
    run = {c: clean(c, v) for c, v in {
        "RUN_ID": run_id, "QUEUE": QUEUE, "RUN_DATE": ymd, "RUN_TS": stamp.isoformat(timespec="seconds"),
        "OPEN_N": len(placed), "READY_N": sum(p.state == "READY" for p in placed),
        "NEXT_ITEM": f"#{nxt.number}" if nxt else "", "DONE_N": len(new_done), "REPO": repo}.items()}
    return run, items, new_done


def load_done_since(repo: str, since: str) -> list[dict]:
    """Closed PRs updated after `since` (ISO time), newest first, from GitHub."""
    out: list[dict] = []
    page = 1
    while True:
        chunk = gh_get(f"repos/{repo}/pulls?state=closed&sort=updated&direction=desc&per_page=100&page={page}") or []
        for raw in chunk:
            if since and dt.datetime.fromisoformat(raw["updated_at"].replace("Z", "+00:00")) < \
                    dt.datetime.fromisoformat(since):
                return out
            out.append({"number": raw["number"], "merged_at": raw.get("merged_at"),
                        "closed_at": raw.get("closed_at"), "merge_commit_sha": raw.get("merge_commit_sha"),
                        "head": raw["head"]["ref"], "title": raw.get("title", ""),
                        "body": raw.get("body") or "", "base": raw["base"]["ref"],
                        "sha": raw["head"]["sha"]})
        if len(chunk) < 100:
            return out
        page += 1


def migrate_legacy(root: Path) -> str:
    """Copy the retired SYSPRQ* logs into the SYSQ logs (QUEUE = "pr") once, then
    rename them *.migrated. Call with the ledger lock held. Returns a note, or ""."""
    d = root / LOG_REL
    paths = [d / n for n, _ in (LEGACY_RUN, LEGACY_PRQ, LEGACY_DONE)]
    if not any(p.is_file() for p in paths):
        return ""
    # Copy only what the SYSQ logs do not hold yet (runs by RUN_ID, departures by
    # PR), so a run interrupted half-way, or run twice, adds nothing twice.
    have_runs = {r["RUN_ID"] for r in LEDGER.read(root, RUN_CSV)}
    have_done = {r["ITEM"] for r in LEDGER.read(root, DONE_CSV) if r["QUEUE"] == QUEUE}
    read = lambda p, cols: qc.read_csv(p, cols) if p.is_file() else []
    runs = [r for r in read(paths[0], LEGACY_RUN[1]) if r["RUN_ID"] not in have_runs]
    new_ids = {r["RUN_ID"] for r in runs}
    prq = [r for r in read(paths[1], LEGACY_PRQ[1]) if r["RUN_ID"] in new_ids]
    done = [r for r in read(paths[2], LEGACY_DONE[1]) if f"#{r['PR']}" not in have_done]
    if runs or prq or done:
        LEDGER.append(root, RUN_CSV, [{c: clean(c, v) for c, v in {
            "RUN_ID": r["RUN_ID"], "QUEUE": QUEUE, "RUN_DATE": r["RUN_DATE"], "RUN_TS": r["RUN_TS"],
            "OPEN_N": r["OPEN_N"], "READY_N": r["READY_N"],
            "NEXT_ITEM": f"#{r['NEXT_PR']}" if r["NEXT_PR"] not in ("", "0") else "",
            "DONE_N": r["DONE_N"], "REPO": r["REPO"]}.items()} for r in runs])
        LEDGER.append(root, ITEM_CSV, [{c: clean(c, v) for c, v in {
            "RUN_ID": r["RUN_ID"], "QUEUE": QUEUE, "POS": r["POS"], "ITEM": f"#{r['PR']}", "KIND": "pr",
            "LANE": lane_of(r["HEAD"], r["TITLE"]), "STATE": r["STATE"], "OWNER": r["AGENT"],
            "DEPENDS": r["DEPENDS"], "RAISED": r["CREATED"], "WHY": r["WHY"], "TITLE": r["TITLE"],
            "REF": r["HEAD"], "BASE": r["BASE"], "CHECKS": r["CHECKS"], "SHARED": r["SHARED"]}.items()}
            for r in prq])
        LEDGER.append(root, DONE_CSV, [{c: clean(c, v) for c, v in {
            "QUEUE": QUEUE, "ITEM": f"#{r['PR']}", "OUTCOME": r["OUTCOME"], "DONE_DATE": r["DONE_DATE"],
            "LAST_POS": r["LAST_POS"], "LAST_STATE": r["LAST_STATE"], "IN_ORDER": r["IN_ORDER"],
            "RUN_ID": r["RUN_ID"], "TITLE": r["TITLE"], "OWNER": r["AGENT"], "REF": r["HEAD"],
            "DONE_TS": r["DONE_TS"], "SHA": r["MERGE_SHA"]}.items()} for r in done])
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    for p in paths:
        if p.is_file():
            os.replace(p, p.with_name(f"{p.name}.migrated_{stamp}"))
    return f"migrated the SYSPRQ history: {len(runs)} run(s), {len(prq)} PR row(s), {len(done)} departure(s)"


LAST_MIGRATION = ""     # what the last record() migrated from SYSPRQ*, for the caller to print


def record(root: Path, repo: str, placed: list[Pr], stamp: dt.datetime,
           fetch_done=load_done_since, judge=judge_all) -> tuple[dict, list[dict]]:
    """Append one run to the log CSVs. The first run records no departures (no baseline)."""
    ensure_csvs(root)
    global LAST_MIGRATION
    with LEDGER.lock(root):
        LAST_MIGRATION = migrate_legacy(root)
        all_runs = LEDGER.read(root, RUN_CSV)
        runs = [r for r in all_runs if r["QUEUE"] == QUEUE]
        # newest first by RUN_ID (prq.YYYYMMDDTHHMMSS sorts by time): migrated
        # rows may sit after newer ones in the file
        runs.sort(key=lambda r: r["RUN_ID"])
        last_seen: dict[str, dict] = {}
        for r in sorted((r for r in LEDGER.read(root, ITEM_CSV) if r["QUEUE"] == QUEUE),
                        key=lambda r: r["RUN_ID"]):
            last_seen[r["ITEM"]] = r
        known = {r["ITEM"] for r in LEDGER.read(root, DONE_CSV) if r["QUEUE"] == QUEUE}
        open_now = {p.number for p in placed}
        done = []
        if runs:
            since = runs[-1]["RUN_TS"]
            done = [x for x in fetch_done(repo, since) if x["number"] not in open_now]
        fresh = [x for x in done if f"#{x['number']}" not in known]
        judged = judge(repo, fresh) if fresh else {}
        run, items, new_done = build_rows(placed, done, repo, stamp, last_seen, known,
                                          {r["RUN_ID"] for r in all_runs}, judged)
        LEDGER.append(root, ITEM_CSV, items)
        LEDGER.append(root, DONE_CSV, new_done)
        LEDGER.append(root, RUN_CSV, [run])
    return run, new_done


def judge_history(root: Path, repo: str, fetch_done=load_done_since, judge=judge_all) -> str:
    """Fill AT_MERGE and AT_WHY on the merged PRs already in the log that have none.
    Nothing else in a row changes."""
    ensure_csvs(root)
    todo = {r["ITEM"] for r in LEDGER.read(root, DONE_CSV)
            if r["QUEUE"] == QUEUE and r["OUTCOME"] == "merged" and not r["AT_MERGE"]}
    if not todo:
        return "judge: every merged PR in the history is judged"
    # GitHub is read before the lock is taken: a long history takes a minute or two.
    answers = {f"#{n}": v for n, v in judge(repo, fetch_done(repo, "")).items() if f"#{n}" in todo}
    with LEDGER.lock(root):
        rows = LEDGER.read(root, DONE_CSV)
        filled = 0
        for r in rows:
            if r["QUEUE"] == QUEUE and not r["AT_MERGE"] and r["ITEM"] in answers:
                r["AT_MERGE"], r["AT_WHY"] = (clean(c, v) for c, v in
                                              zip(("AT_MERGE", "AT_WHY"), answers[r["ITEM"]]))
                filled += 1
        path = root / LOG_REL / DONE_CSV
        tmp = path.with_suffix(path.suffix + ".judge")
        with tmp.open("w", encoding="ascii", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=DONE_COLS, lineterminator="\n")
            w.writeheader()
            w.writerows(rows)
        os.replace(tmp, path)
    return f"judge: {filled} of {len(todo)} merged PR(s) filled in"


def merge_summary(root: Path) -> str:
    """How many merges were judged, so that a count is never read without its coverage."""
    rows = [r for r in LEDGER.read(root, DONE_CSV) if r["QUEUE"] == QUEUE and r["OUTCOME"] == "merged"]
    n = lambda v: sum(r["AT_MERGE"] == v for r in rows)
    return (f"Merged {len(rows)}: in order {n('yes')}, not {n('no')}, unclear {n('?')}, "
            f"not judged {n('')}. Seen open by a recorded run: {sum(r['IN_ORDER'] != '?' for r in rows)}.")


def run_engine(root: Path, exe: Path, script_text: str, name: str) -> str:
    return LEDGER.run_engine(root, exe, script_text, name)


def resolve_exe(root: Path, exe: str | None) -> Path:
    return qc.resolve_exe(root, exe)


def rebuild(root: Path, exe: Path, run_engine=None) -> tuple[int, str]:
    return LEDGER.rebuild(root, exe, run_engine=run_engine)


def check(root: Path, exe: Path, from_log: Path | None = None, run_engine=None) -> tuple[int, list[str]]:
    return LEDGER.check(root, exe, from_log, run_engine=run_engine)


# ------------------------------------------------------------------- output

def as_rows(placed: list[Pr]) -> list[list[str]]:
    return [[str(p.position), f"#{p.number}", p.agent, p.state, "; ".join(p.why), p.title]
            for p in placed]


HEAD = ["#", "PR", "Author", "State", "Why", "Title"]


def render_text(placed: list[Pr], width: int = 60) -> str:
    return qc.render_text(HEAD, as_rows(placed), width)


def render_markdown(placed: list[Pr]) -> str:
    rows = as_rows(placed)
    for p, r in zip(placed, rows):
        r[1] = f"[#{p.number}]({p.url})" if p.url else r[1]
    return qc.render_markdown(HEAD, rows)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Open pull requests in the order to merge them.")
    ap.add_argument("mode", nargs="?", default="show", choices=["show", "rebuild", "check", "history", "judge"],
                    help="show (default): print the queue and record the run; rebuild: tables from "
                         "the CSVs; check: tables == CSVs; history: merged/closed PRs, read through SQLSEL; "
                         "judge: fill in how each earlier merge stood")
    ap.add_argument("--repo", default=DEFAULT_REPO)
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="clone root (default: this clone)")
    ap.add_argument("--exe", default=None, help=f"engine, relative to --root (default {DEFAULT_EXE})")
    ap.add_argument("--next", action="store_true", help="print only the PR to merge now")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", action="store_true")
    ap.add_argument("--no-record", action="store_true", help="do not write the run to the x64 tables")
    ap.add_argument("--site-hold", default="", metavar="WHO",
                    help="who holds the site conch: PRs into the site branch wait")
    a = ap.parse_args(argv)
    root = Path(a.root)
    exe = resolve_exe(root, a.exe)

    if a.mode == "rebuild":
        rc, msg = rebuild(root, exe)
        print(msg)
        return rc
    if a.mode == "check":
        rc, errs = check(root, exe)
        print("check: tables match the CSVs" if rc == 0 else "\n".join(errs))
        return rc
    if a.mode == "history":
        if not exe.exists():
            print(f"STOP: no engine at {exe}", file=sys.stderr)
            return 2
        text = run_engine(root, exe, "\n".join([
            "SET TALK OFF", "SETPATH DBF metadata/reports", "WORKSPACE CLOSE", "SELECT 0", "USE SYSQDONE",
            "SQLSEL SELECT ITEM, OUTCOME, DONE_DATE, LAST_POS, LAST_STATE, IN_ORDER, AT_MERGE, AT_WHY, TITLE "
            "FROM SYSQDONE"
            f" WHERE QUEUE = '{QUEUE}'",
            "WORKSPACE CLOSE", "QUIT", ""]), "history")
        print(text.strip())
        print(merge_summary(root))
        return 0

    if not shutil.which("gh"):
        print("STOP: gh not found. Install GitHub CLI and run gh auth login.", file=sys.stderr)
        return 2
    if a.mode == "judge":
        try:
            print(judge_history(root, a.repo))
        except (OSError, ValueError, RuntimeError, TimeoutError) as e:
            print(f"STOP: history not judged: {e}", file=sys.stderr)
            return 2
        rc, msg = rebuild(root, exe)
        print(msg)
        print(merge_summary(root))
        return rc
    try:
        prs, closed = load(a.repo)
    except RuntimeError as e:
        print(f"STOP: could not read GitHub: {e}", file=sys.stderr)
        return 2
    placed = order_queue(prs, closed, a.site_hold)

    ledger = ""
    if not a.no_record:
        try:
            run, new_done = record(root, a.repo, placed, dt.datetime.now().astimezone())
            rc, msg = rebuild(root, exe)
            ledger = (f"Recorded {run['RUN_ID']} ({len(new_done)} PR(s) left the queue since the last run). "
                      + msg + ("" if rc == 0 else "  [tables NOT current]"))
            if LAST_MIGRATION:
                ledger = f"Ledger moved to SYSQ*: {LAST_MIGRATION}.\n" + ledger
        except (OSError, ValueError, RuntimeError, TimeoutError, subprocess.SubprocessError) as e:
            ledger = f"Ledger not written: {e}"

    if a.json:
        print(json.dumps([{"position": p.position, "number": p.number, "agent": p.agent,
                           "head": p.head, "base": p.base, "state": p.state, "checks": p.checks,
                           "depends": p.depends, "shared": p.shared, "why": p.why,
                           "title": p.title, "url": p.url} for p in placed], indent=2))
        return 0
    if a.next:
        p = next_pr(placed)
        if p is None:
            print("Nothing is READY to merge." if placed else "No open pull requests.")
        else:
            print(f"Merge next: #{p.number}  {p.title}")
            print(f"  {p.url}")
            print(f"  why: {'; '.join(p.why)}")
            sync = "" if p.base == SITE_BRANCH else ".\\Sync-Development.ps1, then "
            print(f"After merging: {sync}.\\PR-Queue.ps1 -Next again.")
    elif not placed:
        print(f"No open pull requests on {a.repo}.")
    else:
        print(render_markdown(placed) if a.markdown else render_text(placed))
        p = next_pr(placed)
        print()
        print(f"Merge next: #{p.number}" if p else "Nothing is READY to merge.")
    if ledger:
        print(ledger)
    return 0


if __name__ == "__main__":
    sys.exit(main())
