#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the local PR merge-order queue: reads the open pull requests from GitHub and prints the order to merge them in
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

States
  READY    nothing open ahead of it, not a draft, no conflict, checks not red
  WAIT     an open PR it depends on must merge first, or checks still running
  BLOCKED  draft, merge conflict, red checks, a dependency that was closed
           without merging, or a dependency cycle

  python tools/git/pr_queue.py                 the whole queue
  python tools/git/pr_queue.py --next          only the one PR to merge now
  python tools/git/pr_queue.py --json          machine-readable
  python tools/git/pr_queue.py --markdown      a Markdown table (for a post)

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
from dataclasses import dataclass, field
from pathlib import Path

DEFAULT_REPO = "deraldg/x64base"

DEPENDS = re.compile(r"(?im)^\s*[-*]?\s*depends[\s-]*on\s*:?\s*((?:#\d+[\s,;and]*)+)")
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


def order_queue(prs: list[Pr], closed_state: dict[int, str] | None = None) -> list[Pr]:
    """Give every PR its dependencies, state, reasons and merge position.

    closed_state maps a dependency number that is NOT open to "merged" or
    "closed" (closed without merging). Unknown numbers count as "missing".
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

    # Topological order, oldest first among the ones that are free.
    remaining = {p.number for p in prs}
    placed: list[Pr] = []
    while remaining:
        free = [by_num[n] for n in remaining
                if not any(d in remaining for d in by_num[n].depends)]
        if not free:
            for n in sorted(remaining, key=lambda n: (by_num[n].created, n)):
                q = by_num[n]
                q.state = "BLOCKED"
                q.why.append("dependency cycle: " + ", ".join(f"#{d}" for d in q.depends if d in remaining))
                placed.append(q)
            break
        nxt = min(free, key=lambda q: (q.created, q.number))
        placed.append(nxt)
        remaining.discard(nxt.number)

    # States, in queue order, so "WAIT" can see what is ahead.
    seen_files: dict[str, int] = {}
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
        if p.draft:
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
        elif waiting:
            p.state = "WAIT"
            p.why.insert(0, "merge " + ", ".join(waiting) + " first")
        elif p.checks == "running":
            p.state = "WAIT"
            p.why.insert(0, "checks still running")
        else:
            p.state = "READY"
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
# Each recorded run appends to three log CSVs in dottalkpp/data/metadata/reports/
# (gitignored, machine-local) and rebuilds the x64 tables SYSPRQRUN, SYSPRQ and
# SYSPRQDONE from them with scripts/metadata/SYSPRQ_SEED_v1.dts. Same pattern
# and helpers as tools/reports/contract_change_log.py (SYSCONTRACTCHG).

HERE = Path(__file__).resolve().parent
DEFAULT_ROOT = HERE.parents[1]
DATA_REL = Path("dottalkpp") / "data"
LOG_REL = DATA_REL / "metadata" / "reports"
SEED_REL = DATA_REL / "scripts" / "metadata" / "SYSPRQ_SEED_v1.dts"
WORK_REL = DATA_REL / "tmp" / "pr_queue"
DEFAULT_EXE = "dottalkpp/bin/dottalkpp.exe"
LOCK = ".pr_queue.lock"

RUN_CSV = "SYSPRQRUN_LOG_v1.csv"
PRQ_CSV = "SYSPRQ_LOG_v1.csv"
DONE_CSV = "SYSPRQDONE_LOG_v1.csv"
RUN_COLS = ["RUN_ID", "RUN_DATE", "RUN_TS", "REPO", "OPEN_N", "READY_N", "NEXT_PR", "DONE_N"]
PRQ_COLS = ["RUN_ID", "POS", "PR", "AGENT", "HEAD", "BASE", "STATE", "CHECKS", "DEPENDS",
            "SHARED", "CREATED", "WHY", "TITLE"]
DONE_COLS = ["PR", "OUTCOME", "DONE_DATE", "DONE_TS", "MERGE_SHA", "AGENT", "HEAD", "LAST_POS",
             "LAST_STATE", "IN_ORDER", "RUN_ID", "TITLE"]
TABLES = (("SYSPRQRUN", RUN_CSV, RUN_COLS), ("SYSPRQ", PRQ_CSV, PRQ_COLS),
          ("SYSPRQDONE", DONE_CSV, DONE_COLS))
# The widths in the seed script; IMPORT truncates a wider value without a warning.
WIDTH = {"RUN_ID": 24, "RUN_TS": 25, "REPO": 40, "AGENT": 10, "HEAD": 80, "BASE": 80,
         "STATE": 8, "CHECKS": 8, "DEPENDS": 40, "SHARED": 40, "WHY": 200, "TITLE": 120,
         "OUTCOME": 8, "DONE_TS": 25, "MERGE_SHA": 12, "LAST_STATE": 8, "IN_ORDER": 3}
NUMERIC = {"OPEN_N", "READY_N", "NEXT_PR", "DONE_N", "POS", "PR", "LAST_POS"}
DATES = {"RUN_DATE", "CREATED", "DONE_DATE"}


def _ccl():
    """tools/reports/contract_change_log.py: read_csv, _append, ymd, resolve_exe."""
    spec = importlib.util.spec_from_file_location(
        "contract_change_log", HERE.parent / "reports" / "contract_change_log.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def clean(col: str, value) -> str:
    """ASCII, one line, no '|' (the SQLSEL column separator), cut to the width."""
    s = "" if value is None else str(value)
    s = s.encode("ascii", "replace").decode("ascii")
    s = re.sub(r"\s+", " ", s).replace("|", "/").strip()
    w = WIDTH.get(col)
    return s[:w].rstrip() if w else s


class _Lock:
    def __init__(self, root: Path, wait: float = 120.0):
        self.path = root / LOG_REL / LOCK
        self.wait = wait

    def __enter__(self):
        deadline = time.monotonic() + self.wait
        while True:
            try:
                fd = os.open(self.path, os.O_CREAT | os.O_EXCL | os.O_WRONLY)
                os.write(fd, str(os.getpid()).encode("ascii"))
                os.close(fd)
                return self
            except FileExistsError:
                if time.monotonic() > deadline:
                    raise TimeoutError(f"{self.path} held for {self.wait:.0f}s; remove it if no run is active")
                time.sleep(0.5)

    def __exit__(self, *exc):
        try:
            self.path.unlink()
        except OSError:
            pass


def ensure_csvs(root: Path) -> None:
    d = root / LOG_REL
    d.mkdir(parents=True, exist_ok=True)
    for _, name, cols in TABLES:
        p = d / name
        if not p.exists():
            with p.open("w", encoding="ascii", newline="") as fh:
                csv.writer(fh, lineterminator="\n").writerow(cols)


def in_order(last_state: str) -> str:
    """Was the PR READY the last time the queue saw it? yes / no / ? (never seen)."""
    return {"READY": "yes", "WAIT": "no", "BLOCKED": "no"}.get(last_state, "?")


def build_rows(placed: list[Pr], done: list[dict], repo: str, stamp: dt.datetime,
               last_seen: dict[str, dict], known_done: set[str]) -> tuple[dict, list[dict], list[dict]]:
    """Rows for one run. done: closed PRs since the last run, each a dict with
    number, merged_at, closed_at, merge_commit_sha, head, title. last_seen: the
    newest SYSPRQ row per PR number. known_done: PR numbers already in SYSPRQDONE."""
    run_id = clean("RUN_ID", "prq." + stamp.strftime("%Y%m%dT%H%M%S"))
    ymd = stamp.strftime("%Y%m%d")
    prq = []
    for p in placed:
        prq.append({c: clean(c, v) for c, v in {
            "RUN_ID": run_id, "POS": p.position, "PR": p.number, "AGENT": p.agent,
            "HEAD": p.head, "BASE": p.base, "STATE": p.state, "CHECKS": p.checks,
            "DEPENDS": " ".join(f"#{d}" for d in p.depends),
            "SHARED": " ".join(f"#{d}" for d in p.shared),
            "CREATED": (p.created or stamp.isoformat())[:10].replace("-", ""),
            "WHY": "; ".join(p.why), "TITLE": p.title}.items()})
    new_done = []
    for d in sorted(done, key=lambda x: x["number"]):
        key = str(d["number"])
        if key in known_done:
            continue
        seen = last_seen.get(key, {})
        merged = bool(d.get("merged_at"))
        when = d.get("merged_at") or d.get("closed_at") or stamp.isoformat()
        head = d.get("head", "")
        new_done.append({c: clean(c, v) for c, v in {
            "PR": d["number"], "OUTCOME": "merged" if merged else "closed",
            "DONE_DATE": when[:10].replace("-", ""), "DONE_TS": when,
            "MERGE_SHA": (d.get("merge_commit_sha") or "")[:12] if merged else "",
            "AGENT": Pr(0, "", head, "", "").agent, "HEAD": head,
            "LAST_POS": seen.get("POS", ""), "LAST_STATE": seen.get("STATE", ""),
            "IN_ORDER": in_order(seen.get("STATE", "")) if merged else "",
            "RUN_ID": run_id, "TITLE": d.get("title", "")}.items()})
    nxt = next_pr(placed)
    run = {c: clean(c, v) for c, v in {
        "RUN_ID": run_id, "RUN_DATE": ymd, "RUN_TS": stamp.isoformat(timespec="seconds"),
        "REPO": repo, "OPEN_N": len(placed), "READY_N": sum(p.state == "READY" for p in placed),
        "NEXT_PR": nxt.number if nxt else 0, "DONE_N": len(new_done)}.items()}
    return run, prq, new_done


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
                        "head": raw["head"]["ref"], "title": raw.get("title", "")})
        if len(chunk) < 100:
            return out
        page += 1


def record(root: Path, repo: str, placed: list[Pr], stamp: dt.datetime,
           fetch_done=load_done_since) -> tuple[dict, list[dict]]:
    """Append one run to the log CSVs. The first run records no departures (no baseline)."""
    ccl = _ccl()
    ensure_csvs(root)
    d = root / LOG_REL
    with _Lock(root):
        runs = ccl.read_csv(d / RUN_CSV, RUN_COLS)
        prq_old = ccl.read_csv(d / PRQ_CSV, PRQ_COLS)
        done_old = ccl.read_csv(d / DONE_CSV, DONE_COLS)
        last_seen: dict[str, dict] = {}
        for r in prq_old:
            last_seen[r["PR"]] = r
        open_now = {str(p.number) for p in placed}
        done = []
        if runs:
            since = runs[-1]["RUN_TS"]
            done = [x for x in fetch_done(repo, since) if str(x["number"]) not in open_now]
        run, prq, new_done = build_rows(placed, done, repo, stamp, last_seen,
                                        {r["PR"] for r in done_old})
        ccl._append(d / PRQ_CSV, PRQ_COLS, prq)
        ccl._append(d / DONE_CSV, DONE_COLS, new_done)
        ccl._append(d / RUN_CSV, RUN_COLS, [run])
    return run, new_done


def run_engine(root: Path, exe: Path, script_text: str, name: str) -> str:
    work = root / WORK_REL
    work.mkdir(parents=True, exist_ok=True)
    script = work / f"{name}.dts"
    script.write_text(script_text, encoding="ascii", newline="\r\n")
    r = subprocess.run([str(exe), "--script", str(script.resolve())], cwd=root / DATA_REL,
                       capture_output=True, timeout=600)
    text = (r.stdout + r.stderr).decode("utf-8", "replace")
    (work / f"{name}.log").write_text(text, encoding="utf-8")
    return text


def resolve_exe(root: Path, exe: str | None) -> Path:
    p = Path(exe or DEFAULT_EXE)
    return p if p.is_absolute() else root / p


def rebuild(root: Path, exe: Path) -> tuple[int, str]:
    if not exe.exists():
        return 2, f"rebuild: no engine at {exe}; the CSVs are current, the tables are not"
    ccl = _ccl()
    ensure_csvs(root)
    with _Lock(root):
        text = run_engine(root, exe, f"DOTSCRIPT {(root / SEED_REL).resolve().as_posix()}\nQUIT\n", "rebuild")
        want = [len(ccl.read_csv(root / LOG_REL / name, cols)) for _, name, cols in TABLES]
    got = [int(n) for n in re.findall(r"Imported (\d+) records from metadata/reports/SYSPRQ", text)]
    log = (WORK_REL / "rebuild.log").as_posix()
    if len(got) != 3:
        # an empty CSV may import nothing and say so differently
        if want == [0, 0, 0] or (len(got) < 3 and 0 in want):
            got_full = []
            it = iter(got)
            for w in want:
                got_full.append(0 if w == 0 else next(it, -1))
            if got_full == want:
                return 0, "rebuild: " + ", ".join(f"{t} {n} rows" for (t, _, _), n in zip(TABLES, want))
        return 2, f"rebuild: expected three IMPORT lines, saw {len(got)} (log: {log})"
    if got != want:
        return 2, f"rebuild: imported {got}, the CSVs hold {want} (log: {log})"
    return 0, "rebuild: " + ", ".join(f"{t} {n} rows" for (t, _, _), n in zip(TABLES, got))


def dts_read() -> str:
    out = ["SET TALK OFF", "SETPATH DBF metadata/reports"]
    for table, _, cols in TABLES:
        out += ["WORKSPACE CLOSE", "SELECT 0", f"USE {table}",
                f"SQLSEL SELECT {', '.join(cols)} FROM {table}"]
    out += ["WORKSPACE CLOSE", "QUIT", ""]
    return "\n".join(out)


def _norm(rows: list[dict], cols: list[str]) -> list[tuple]:
    out = []
    for r in rows:
        n = []
        for c in cols:
            v = (r.get(c) or "").strip()
            if c in DATES:
                v = v.replace("-", "").replace("/", "")
            if c in NUMERIC and v:
                v = str(int(float(v)))
            n.append(v)
        out.append(tuple(n))
    return sorted(out)


def check(root: Path, exe: Path, from_log: Path | None = None) -> tuple[int, list[str]]:
    """The tables, read back through SQLSEL, equal the CSVs."""
    ccl = _ccl()
    spec = importlib.util.spec_from_file_location(
        "accomplishments", HERE.parent / "fullstack_docs" / "accomplishments.py")
    acc = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(acc)
    try:
        text = from_log.read_text(encoding="utf-8") if from_log else run_engine(root, exe, dts_read(), "read")
    except (OSError, subprocess.SubprocessError) as exc:
        return 2, [f"tables unreadable: {exc}"]
    errs = []
    for table, name, cols in TABLES:
        want = ccl.read_csv(root / LOG_REL / name, cols)
        try:
            got = acc.parse_select(text, cols)
        except ValueError as exc:
            if not want:
                continue
            return 2, [f"{table} unreadable: {exc}"]
        if _norm(got, cols) != _norm(want, cols):
            errs.append(f"{table} ({len(got)} rows) differs from {name} ({len(want)} rows); run rebuild")
    return (1 if errs else 0), errs


# ------------------------------------------------------------------- output

def as_rows(placed: list[Pr]) -> list[list[str]]:
    return [[str(p.position), f"#{p.number}", p.agent, p.state, "; ".join(p.why), p.title]
            for p in placed]


HEAD = ["#", "PR", "Author", "State", "Why", "Title"]


def render_text(placed: list[Pr], width: int = 60) -> str:
    rows = [[c if len(c) <= width else c[: width - 3] + "..." for c in r] for r in as_rows(placed)]
    widths = [max(len(HEAD[i]), *(len(r[i]) for r in rows)) if rows else len(HEAD[i])
              for i in range(len(HEAD))]
    line = lambda r: "  ".join(c.ljust(widths[i]) for i, c in enumerate(r)).rstrip()
    out = [line(HEAD), line(["-" * w for w in widths])]
    out += [line(r) for r in rows]
    return "\n".join(out)


def render_markdown(placed: list[Pr]) -> str:
    esc = lambda s: s.replace("|", "\\|")
    out = ["| " + " | ".join(HEAD) + " |", "|" + "---|" * len(HEAD)]
    for p, r in zip(placed, as_rows(placed)):
        r[1] = f"[#{p.number}]({p.url})" if p.url else r[1]
        out.append("| " + " | ".join(esc(c) for c in r) + " |")
    return "\n".join(out)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Open pull requests in the order to merge them.")
    ap.add_argument("mode", nargs="?", default="show", choices=["show", "rebuild", "check", "history"],
                    help="show (default): print the queue and record the run; rebuild: tables from "
                         "the CSVs; check: tables == CSVs; history: merged/closed PRs, read through SQLSEL")
    ap.add_argument("--repo", default=DEFAULT_REPO)
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="clone root (default: this clone)")
    ap.add_argument("--exe", default=None, help=f"engine, relative to --root (default {DEFAULT_EXE})")
    ap.add_argument("--next", action="store_true", help="print only the PR to merge now")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", action="store_true")
    ap.add_argument("--no-record", action="store_true", help="do not write the run to the x64 tables")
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
            "SET TALK OFF", "SETPATH DBF metadata/reports", "WORKSPACE CLOSE", "SELECT 0", "USE SYSPRQDONE",
            "SQLSEL SELECT PR, OUTCOME, DONE_DATE, LAST_POS, LAST_STATE, IN_ORDER, TITLE FROM SYSPRQDONE",
            "WORKSPACE CLOSE", "QUIT", ""]), "history")
        print(text.strip())
        return 0

    if not shutil.which("gh"):
        print("STOP: gh not found. Install GitHub CLI and run gh auth login.", file=sys.stderr)
        return 2
    try:
        prs, closed = load(a.repo)
    except RuntimeError as e:
        print(f"STOP: could not read GitHub: {e}", file=sys.stderr)
        return 2
    placed = order_queue(prs, closed)

    ledger = ""
    if not a.no_record:
        try:
            run, new_done = record(root, a.repo, placed, dt.datetime.now().astimezone())
            rc, msg = rebuild(root, exe)
            ledger = (f"Recorded {run['RUN_ID']} ({len(new_done)} PR(s) left the queue since the last run). "
                      + msg + ("" if rc == 0 else "  [tables NOT current]"))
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
            print("After merging: .\\Sync-Development.ps1, then .\\PR-Queue.ps1 -Next again.")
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
