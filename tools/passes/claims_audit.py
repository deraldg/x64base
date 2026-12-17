#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the coordination check PASS.CLAIMS (AIF claims with no intake row, lane branches with no live PR, idle worktrees)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/claims_audit.py [--root PATH] [--offline]
# invoked_by: tools/passes/run_passes.py (PASS.CLAIMS)
"""claims_audit.py -- PASS.CLAIMS: claimed work that nobody is carrying.

WHY (AIF-193 catalog, phase P4)
    Three kinds of work-in-flight outlive the session that started them and
    nothing lists them: an AIF number claimed with no intake row (the lane has no
    page to look up), a branch on GitHub with no live PR (commits nobody will
    merge), and a linked worktree left behind on the machine. Each is found today
    only by accident. This check lists them weekly. Report only: it never
    deletes a branch, removes a worktree or writes a row.

PRIOR ART REUSED, NOT COPIED
    tools/coordination/session_coordinator.py  claimed_aifs(), working_tree_aifs()
                                               (the claim ledger and intake row ids)
    tools/git/pr_queue.py                      gh_get(), gh_pages(), DEFAULT_REPO
    tools/passes/upkeep_audit.py               fkey() for FIND_KEY, the name=N limits

PASS.CLAIMS (weekly), all REVIEW (concept section 9)
    an AIF claim file older than claim_review days with no
      intake row                                        -> one finding per AIF
    GitHub branches (not development/main/gh-pages), grouped, one finding a group:
      merged    no commits that development lacks (main, for a branch cut from
                main's unrelated history): safe to delete
      unrelated shares no history with either
      after     its PR merged, then more commits were pushed: unlanded work
      closed    its only PRs were closed unmerged
      nopr      never had a PR
      (after, closed and nopr only once the newest commit is branch_review+ days old)
    linked worktrees of this checkout, grouped:
      prunable  the directory is gone (git worktree prune)
      landed    its HEAD is already in development as last fetched: safe to remove
      idle      newest commit worktree_review+ days old, not landed
    A branch with an open PR is the PR queue's business (PASS.PRQUEUE), not this one.
    GitHub unreachable or --offline: the branch part is one "not measured" finding.
    Metric: the number of claims, branches and worktrees flagged.
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import re
import subprocess
import sys
from pathlib import Path
from urllib.parse import quote

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]

PASS_ID = "PASS.CLAIMS"
KEEP = {"development", "main", "gh-pages"}
MAX_LIST = 12
GROUPS = {
    "merged": "branch(es) already merged into development (or main): safe to delete on GitHub",
    "unrelated": "branch(es) sharing no history with development or main: check, then delete",
    "after": "branch(es) with commits pushed AFTER their PR merged, idle {d}+ days: unlanded work; open a PR or delete",
    "closed": "branch(es) whose PRs were all closed unmerged, idle {d}+ days: delete, or reopen as a PR",
    "nopr": "branch(es) with no PR, idle {d}+ days: open a PR or delete",
    "prunable": "worktree(s) whose directory is gone: git worktree prune",
    "landed": "worktree(s) whose HEAD is already in development: safe to remove (git worktree remove)",
    "idle": "worktree(s) idle {d}+ days with work not in development: land by PR or remove",
}


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules.setdefault(name, mod)
    spec.loader.exec_module(mod)
    return mod


def upkeep(root: Path):
    return _load("upkeep_audit", root / "tools" / "passes" / "upkeep_audit.py")


DEFAULTS = {"claim_review": 3, "branch_review": 3, "worktree_review": 14}


def limits(root: Path) -> dict:
    """DEFAULTS, overridden by name=N words in the pass's passes.csv ENTRY (upkeep_audit.WORD)."""
    import csv
    out = dict(DEFAULTS)
    cat = root / "tools" / "passes" / "passes.csv"
    if cat.is_file():
        with cat.open(encoding="utf-8", newline="") as fh:
            for row in csv.DictReader(fh):
                if row.get("PASS_ID") == PASS_ID:
                    for k, v in upkeep(root).WORD.findall(row.get("ENTRY", "")):
                        if k in out:
                            out[k] = float(v)
    return out


def capped(names: list[str]) -> str:
    s = ", ".join(names[:MAX_LIST])
    return s + (f", ... and {len(names) - MAX_LIST} more" if len(names) > MAX_LIST else "")


def _parse_utc(s: str) -> dt.datetime | None:
    try:
        return dt.datetime.fromisoformat(s.strip().replace("Z", "+00:00"))
    except ValueError:
        return None


# ---------------------------------------------------------------- claims
def claim_findings(root: Path, now: dt.datetime, lim: dict) -> list[dict]:
    coord = root / "tools" / "coordination"
    if str(coord) not in sys.path:
        sys.path.insert(0, str(coord))          # session_coordinator imports idcite beside it
    sc = _load("session_coordinator", coord / "session_coordinator.py")
    rowed = sc.working_tree_aifs(root)
    finds = []
    for n in sorted(sc.claimed_aifs(root) - rowed, key=int):
        f = root / sc.AIF_DIR / f"AIF-{int(n):03d}.claim"
        fields = dict(re.findall(r"^(\w+):\s*(.*)$", f.read_text(encoding="utf-8", errors="replace"), re.M)) \
            if f.is_file() else {}
        when = _parse_utc(fields.get("claimed_utc", ""))
        age = (now - when).total_seconds() / 86400 if when else None
        if age is not None and age < lim["claim_review"]:
            continue
        who = fields.get("member", "?")
        lane = fields.get("lane", "")
        finds.append({"key": f"{PASS_ID}:claim:AIF-{int(n):03d}", "severity": "REVIEW",
                      "text": f"AIF-{int(n):03d} claimed by {who}"
                              + (f" {age:.0f} days ago" if age is not None else "")
                              + (f" ({lane[:60]})" if lane else "")
                              + " has no intake row in AI_INTERACTION_INTAKE_QUEUE_V1.md: add the row or release the claim"})
    return finds


# ---------------------------------------------------------------- branches
def classify_branches(branches: list[dict], prs: list[dict], now: dt.datetime, lim: dict) -> dict[str, list[str]]:
    """branches: [{name, ahead_by, last (datetime|None)}]; prs: GitHub pull objects
    (state, merged_at, head.ref). -> group -> ['name (N days)']."""
    by_head: dict[str, list[dict]] = {}
    for p in prs:
        by_head.setdefault((p.get("head") or {}).get("ref", ""), []).append(p)
    out: dict[str, list[str]] = {}
    for b in sorted(branches, key=lambda b: b["name"]):
        name = b["name"]
        if name in KEEP:
            continue
        mine = by_head.get(name, [])
        if any(p.get("state") == "open" for p in mine):
            continue
        age = (now - b["last"]).total_seconds() / 86400 if b.get("last") else None
        label = name + (f" ({age:.0f}d)" if age is not None else "")
        if b["ahead_by"] < 0:
            grp = "unrelated"
        elif b["ahead_by"] == 0:
            grp = "merged"
        elif age is not None and age < lim["branch_review"]:
            continue                    # still moving: a session may open its PR yet
        elif any(p.get("merged_at") for p in mine):
            grp = "after"
        elif mine:
            grp = "closed"
        else:
            grp = "nopr"
        out.setdefault(grp, []).append(label)
    return out


def load_branches(repo: str, pq) -> tuple[list[dict], list[dict]]:
    names = [b["name"] for b in pq.gh_pages(f"repos/{repo}/branches")]
    branches = []
    for n in names:
        if n in KEEP:
            continue
        # development and main are unrelated histories (orphan main); a branch cut
        # from main has no common ancestor with development, so compare it with main.
        c = None
        for base in ("development", "main"):
            try:
                c = pq.gh_get(f"repos/{repo}/compare/{base}...{quote(n, safe='')}")
                break
            except RuntimeError as e:
                if "No common ancestor" not in str(e):
                    raise
        if c is None:
            branches.append({"name": n, "ahead_by": -1, "last": None})
            continue
        commits = c.get("commits") or []
        last = _parse_utc(commits[-1]["commit"]["committer"]["date"]) if commits else None
        branches.append({"name": n, "ahead_by": int(c.get("ahead_by", 0)), "last": last})
    prs = pq.gh_pages(f"repos/{repo}/pulls?state=all")
    return branches, prs


# ---------------------------------------------------------------- worktrees
def _git(root: Path, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run(["git", "--no-optional-locks", *args], cwd=root, capture_output=True,
                          text=True, encoding="utf-8", errors="replace")


def list_worktrees(root: Path) -> list[dict]:
    r = _git(root, "worktree", "list", "--porcelain")
    if r.returncode != 0:
        return []
    out, cur = [], {}
    for line in r.stdout.splitlines() + [""]:
        if not line:
            if cur:
                out.append(cur)
            cur = {}
            continue
        k, _, v = line.partition(" ")
        cur[k] = v or True
    return out[1:]          # the first entry is the main checkout itself


def classify_worktrees(wts: list[dict], root: Path, ref: str, now: dt.datetime, lim: dict,
                       landed=None, last=None) -> dict[str, list[str]]:
    landed = landed or (lambda sha: bool(ref) and _git(root, "merge-base", "--is-ancestor", sha, ref).returncode == 0)
    last = last or (lambda sha: _parse_utc(_git(root, "log", "-1", "--format=%cI", sha).stdout.strip() or "x"))
    out: dict[str, list[str]] = {}
    for w in wts:
        path = w.get("worktree", "?")
        branch = str(w.get("branch", "")).replace("refs/heads/", "") or "(detached)"
        label = f"{path} [{branch}]"
        if w.get("prunable") or not Path(path).exists():
            out.setdefault("prunable", []).append(label)
            continue
        sha = w.get("HEAD", "")
        if sha and landed(sha):
            out.setdefault("landed", []).append(label)
            continue
        when = last(sha) if sha else None
        if when and (now - when).total_seconds() / 86400 >= lim["worktree_review"]:
            out.setdefault("idle", []).append(label + f" ({(now - when).total_seconds() / 86400:.0f}d)")
    return out


# ---------------------------------------------------------------- the pass
def group_findings(groups: dict[str, list[str]], lim: dict, fkey) -> list[dict]:
    finds = []
    for g in GROUPS:
        items = groups.get(g)
        if not items:
            continue
        d = lim["worktree_review"] if g == "idle" else lim["branch_review"]
        finds.append({"key": fkey(f"{PASS_ID}:{g}"), "severity": "REVIEW",
                      "text": f"{len(items)} " + GROUPS[g].format(d=f"{d:.0f}") + ": " + capped(items)})
    return finds


def check_claims(root: Path, now: dt.datetime | None = None, offline: bool = False,
                 repo: str | None = None) -> tuple[str, float, str, list[dict]]:
    """The PASS.CLAIMS entry point for run_passes.py."""
    now = now or dt.datetime.now(dt.timezone.utc)
    lim = limits(root)
    ua = upkeep(root)
    pq = _load("pr_queue", root / "tools" / "git" / "pr_queue.py")
    repo = repo or pq.DEFAULT_REPO
    finds = claim_findings(root, now, lim)
    n = len(finds)
    groups: dict[str, list[str]] = {}
    gh_note = ""
    if offline:
        gh_note = "branches not measured (--offline)"
    else:
        try:
            branches, prs = load_branches(repo, pq)
            groups.update(classify_branches(branches, prs, now, lim))
        except (RuntimeError, OSError, ValueError, KeyError) as e:
            gh_note = f"branches not measured: {str(e)[:160]}"
    if gh_note:
        finds.append({"key": f"{PASS_ID}:branches-not-measured", "severity": "REVIEW", "text": gh_note})
    groups.update(classify_worktrees(list_worktrees(root), root, ua.dev_ref(root), now, lim))
    finds += group_findings(groups, lim, ua.fkey)
    n += sum(len(v) for v in groups.values())
    summary = (f"{len([f for f in finds if ':claim:' in f['key']])} claim(s) with no row; "
               + ", ".join(f"{g} {len(groups[g])}" for g in GROUPS if groups.get(g))
               + ("" if groups else "no stray branches or worktrees")
               + (f"; {gh_note}" if gh_note else ""))
    return ("REVIEW" if finds else "OK"), float(n), summary, finds


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--offline", action="store_true", help="skip GitHub (claims and worktrees only)")
    a = ap.parse_args(argv)
    sev, metric, summary, finds = check_claims(a.root.resolve(), offline=a.offline)
    print(f"{sev}  {summary}")
    for f in finds:
        print(f"  {f['severity']:6} {f['text']}")
    return {"OK": 0, "REVIEW": 3, "FAIL": 4}[sev]


if __name__ == "__main__":
    raise SystemExit(main())
