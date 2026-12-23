#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: joining the ready pull requests into one batch pull request, so the owner merges once and the builds run once
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/pr_batch.py
# invoked_by: .\PR-Batch.ps1 (clone root)
"""
Join the ready pull requests into one (owner "Start with batches", 2026-12-22 PT,
after merging 96 pull requests by hand in a day).

  python tools/git/pr_batch.py                    show what a batch would hold; changes nothing
  python tools/git/pr_batch.py --join             also join them in a scratch worktree, then remove it
  python tools/git/pr_batch.py --open             join them, push the branch and open the pull request
  python tools/git/pr_batch.py --open --replace 780 --without 772
                                                  the batch 780 failed because of 772: open a new batch
                                                  without it, then close 780
  python tools/git/pr_batch.py --base site        the same for the x64base.com branch

It needs no AI: every choice is a rule below, and what the rules cannot settle
is left out with a sentence that says why. It never merges into development or
the site branch; that is the owner's click.

What goes in
  Open pull requests from this repository (never a fork) into the base branch,
  in the order of pr_queue.py, that are not drafts, do not say "Safe to merge:
  not yet", and have no failed or running checks. One that needs another goes in
  only behind it. At most --max-code (6) that change more than documents; any
  number of documents (tools/ci/changed_lane.py decides which is which).

How clashes are settled
  Each pull request is merged with its own merge commit, so its hashes survive
  and GitHub marks it merged when the batch is. DEV_QUEUE.csv is joined by row
  (queue_rows.py), and so are the rows of the ADDED_ROWS tables. Any other clash leaves the pull request out: its author merges
  the base branch in, and it rides the next batch.

Members are drafts while their batch is open
  GitHub offers no merge button on a draft, so only the batch shows one (the
  owner had merged members one by one while their batch was building). Merging
  the batch marks a draft merged like any other. A member that a replaced or
  closed batch leaves behind goes back to ready at the next --open, and so does
  one that was pushed to after its batch was opened; its author's
  own drafts are never touched, because a draft does not get into a batch.

Queue rows of a pull request merged by hand
  Only a batch reads the queue rows a pull request asks for in its body, so a
  batch into development also writes those of pull requests merged on their own
  in the last ALONE_DAYS days, site ones included. The ROWS_LINE of each batch
  names them, so each is read once. One that edited DEV_QUEUE.csv itself is
  left as it is.

Exit code: 0, or 2 when GitHub or git could not do its part (nothing is pushed).
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import json
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from zoneinfo import ZoneInfo

_HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(_HERE))
import pr_queue as pq  # noqa: E402
import queue_rows as qr  # noqa: E402

ROOT = _HERE.parents[1]
QUEUE_CSV = qr.dq.CSV_REL.as_posix()
OPEN_ITEMS = qr.dq.OPEN_ITEMS_REL.as_posix()
ADDED_ROWS = ("labtalk/ai_portal/PORTAL_SEARCH_MAP_V1.md",
              "docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md")
ROWS_LINE = "Queue rows from:"
ALONE_DAYS = 7
RULE_FROM = "2026-12-23T09:14:53Z"   # PR 778 merged; no older pull request was written for this rule
NOT_YET = re.compile(r"(?im)^\W*safe to merge:\W*not yet\b[: ]*(.*)$")


@dataclass
class Batch:
    taken: list[pq.Pr] = field(default_factory=list)
    left: list[tuple[pq.Pr, str]] = field(default_factory=list)
    rows: list[str] = field(default_factory=list)
    rows_from: list[int] = field(default_factory=list)
    head: str = ""


def git(root: Path, *args: str, ok: tuple[int, ...] = (0,)) -> str:
    out = subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True,
                         encoding="utf-8", errors="replace")
    if out.returncode not in ok:
        raise RuntimeError(f"git {' '.join(args[:3])} failed: {(out.stderr or out.stdout).strip()}")
    return out.stdout


def is_code(p: pq.Pr, root: Path = ROOT) -> bool:
    """More than documents? Without the list of documents, everything is code."""
    path = root / "tools" / "ci" / "changed_lane.py"
    if not path.is_file():
        return True
    spec = importlib.util.spec_from_file_location("changed_lane", path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return not (p.files and all(mod.is_paper(f) for f in p.files))


# ------------------------------------------------------------------ the choice

def choose(placed: list[pq.Pr], base: str, without: set[int], max_code: int,
           code=is_code) -> Batch:
    """placed: every open pull request, in pr_queue order."""
    b = Batch()
    open_now = {p.number: p for p in placed}
    taken: set[int] = set()
    n_code = 0
    for p in placed:
        if pq.batch_members(p.body) or (p.base != base and not _stacked_on(p, base, open_now)):
            continue
        why = ""
        said = NOT_YET.search(p.body)
        ahead = [d for d in p.depends if d in open_now and d not in taken]
        gone = [w for w in p.why if w.startswith("depends on #")]
        if p.number in without:
            why = "left out on request"
        elif p.fork:
            why = "it comes from a fork, so it is merged by hand"
        elif p.draft:
            why = "it is a draft"
        elif said:
            why = "its author says not yet" + (f": {said.group(1).strip()}" if said.group(1).strip() else "")
        elif p.checks == "red":
            why = "a check failed"
        elif p.checks == "running":
            why = "its checks are still running"
        elif gone:
            why = "it " + gone[0]
        elif ahead:
            why = "it needs " + ", ".join(f"#{d}" for d in ahead) + ", which is not in this batch"
        elif code(p):
            if n_code >= max_code:
                why = f"this batch already has {max_code} code changes; it is next"
            else:
                n_code += 1
        if why:
            b.left.append((p, why))
        else:
            b.taken.append(p)
            taken.add(p.number)
    return b


def _stacked_on(p: pq.Pr, base: str, open_now: dict[int, pq.Pr]) -> bool:
    """Is p built on another open pull request's branch that ends at base?"""
    heads = {q.head: q for q in open_now.values()}
    seen: set[str] = set()
    ref = p.base
    while ref in heads and ref not in seen:
        seen.add(ref)
        ref = heads[ref].base
    return ref == base and bool(seen)


# -------------------------------------------------------------------- the join

def merge_one(wt: Path, p: pq.Pr, owner: str) -> str:
    """Merge p into the batch; "" or the reason it was left out."""
    before = git(wt, "rev-parse", "HEAD").strip()
    # The subject GitHub itself writes: run_merged_checks.py and milestones.py read it.
    msg = f"Merge pull request #{p.number} from {owner}/{p.head}\n\n{p.title}"
    proc = subprocess.run(["git", "-C", str(wt), "merge", "-q", "--no-ff", "-m", msg, p.sha],
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    try:
        if proc.returncode != 0:
            clashes = git(wt, "diff", "--name-only", "--diff-filter=U").splitlines()
            if not clashes:
                raise RuntimeError(f"git merge of #{p.number} failed: {(proc.stderr or proc.stdout).strip()}")
            other = [f for f in clashes if f != QUEUE_CSV and f not in ADDED_ROWS]
            if other:
                raise qr.Clash("it clashes in " + ", ".join(other))
            for f in clashes:
                try:
                    stages = [git(wt, "show", f":{n}:{f}") for n in (1, 2, 3)]
                except RuntimeError:
                    raise qr.Clash(f"one side added or deleted {f}") from None
                try:
                    text = qr.join(*stages) if f == QUEUE_CSV else qr.join_added(*stages)
                except qr.Clash as e:
                    raise e if f == QUEUE_CSV else qr.Clash(f"it clashes in {f}: {e}") from None
                (wt / f).write_text(text, encoding="utf-8", newline="\n")
                git(wt, "add", "--", f)
            git(wt, "commit", "-q", "-m", msg)
        elif (wt / QUEUE_CSV).is_file():
            # A merge without a clash can still give one number to two items.
            qr.split((wt / QUEUE_CSV).read_text(encoding="utf-8"))
    except qr.Clash as e:
        git(wt, "reset", "--hard", "-q", before)
        return str(e)
    if git(wt, "rev-parse", "HEAD").strip() == before:
        return "all of it is already in the base branch"
    return ""


def join(root: Path, wt: Path, branch: str, base_ref: str, batch: Batch, owner: str, today: str,
         alone: list[tuple[int, str]] | None = None, read: set[int] = frozenset()) -> Batch:
    """Build the batch on a new branch in the new worktree wt.

    alone: number and body of the pull requests merged_alone() found.
    read: rows_read(), so that one riding a second batch does not get its rows twice.
    """
    git(root, "worktree", "add", "-q", "--no-track", "-b", branch, str(wt), base_ref)
    out = Batch(left=list(batch.left))
    dropped: set[int] = set()
    for p in batch.taken:
        behind = [d for d in p.depends if d in dropped]
        why = ("it needs " + ", ".join(f"#{d}" for d in behind) + ", which was left out") if behind \
            else merge_one(wt, p, owner)
        if why:
            dropped.add(p.number)
            out.left.append((p, why))
        else:
            out.taken.append(p)
    path = wt / QUEUE_CSV
    if path.is_file() and out.taken:
        text = path.read_text(encoding="utf-8")
        oi = wt / OPEN_ITEMS
        open_ids = {i.item for i in qr.dq.read_open_items(oi)}
        for n, body in alone or []:
            try:
                text, did = qr.apply_body(text, body, n, today, set(), open_ids)
                out.rows += [f"{d} (#{n}, merged on its own)" for d in did]
                out.rows_from.append(n)
            except (qr.Clash, qr.csv.Error) as e:
                out.rows.append(f"**#{n}, merged on its own: its queue rows were not written.** {e}")
        for p in out.taken:
            if p.number in read:
                if qr.BLOCK.search(p.body):
                    out.rows.append(f"#{p.number}: an earlier batch wrote its queue rows; not read again")
                continue
            try:
                text, did = qr.apply_body(text, p.body, p.number, today, edited(wt, base_ref, p), open_ids)
                out.rows += did
            except (qr.Clash, qr.csv.Error) as e:
                out.rows.append(f"**#{p.number}: its queue rows were not written.** {e}")
        if text != path.read_text(encoding="utf-8"):
            path.write_text(text, encoding="utf-8", newline="\n")
            git(wt, "add", "--", QUEUE_CSV)
            git(wt, "commit", "-q", "-m", "Batch: dev queue rows")
    out.head = git(wt, "rev-parse", "HEAD").strip()
    return out


def edited(wt: Path, base_ref: str, p: pq.Pr) -> set[str]:
    """The queue items p changed in the file itself."""
    if QUEUE_CSV not in p.files:
        return set()
    cut = git(wt, "merge-base", base_ref, p.sha).strip()
    was, now = (qr.split(git(wt, "show", f"{ref}:{QUEUE_CSV}"))[1] for ref in (cut, p.sha))
    return {i for i in was.keys() | now.keys() if was.get(i) != now.get(i)}


def rows_read(closed: list[dict]) -> set[int]:
    """The pull requests whose queue rows a merged batch has written."""
    read: set[int] = set()
    for c in closed:
        body = c.get("body") or ""
        if c.get("merged_at") and pq.batch_members(body) and c["base"]["ref"] == "development":
            read.update(pq.batch_members(body))
            for line in re.findall(rf"(?m)^{re.escape(ROWS_LINE)}(.*)$", body):
                read.update(int(n) for n in re.findall(r"#(\d+)", line))
    return read


def merged_alone(closed: list[dict], since: str) -> list[dict]:
    """Of the closed pull requests, those merged since then whose queue rows no batch has read, oldest first."""
    read = rows_read(closed)
    out = [c for c in closed
           if (c.get("merged_at") or "") >= since and c["number"] not in read
           and c["base"]["ref"] in ("development", pq.SITE_BRANCH) and not pq.batch_members(c.get("body") or "")
           and (qr.BLOCK.search(c.get("body") or "") or qr.dq.declared_items(c.get("body") or ""))]
    return sorted(out, key=lambda c: c["merged_at"])


def load_closed(repo: str, now: dt.datetime) -> tuple[list[dict], str]:
    """The pull requests closed in the last ALONE_DAYS days, and when that began."""
    since = (now - dt.timedelta(days=ALONE_DAYS)).astimezone(dt.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
    since = max(since, RULE_FROM)
    closed: list[dict] = []
    page = 1
    while True:
        chunk = pq.gh_get(f"repos/{repo}/pulls?state=closed&sort=updated&direction=desc&per_page=100&page={page}") or []
        closed += [c for c in chunk if c["updated_at"] >= since]
        if len(chunk) < 100 or chunk[-1]["updated_at"] < since:
            break
        page += 1
    return closed, since


def load_alone(repo: str, closed: list[dict], since: str) -> list[tuple[int, str]]:
    return [(c["number"], c["body"]) for c in merged_alone(closed, since)
            if QUEUE_CSV not in [f["filename"] for f in pq.gh_pages(f"repos/{repo}/pulls/{c['number']}/files")]]


def held_before(batches: list[str], still_open: list[str]) -> set[int]:
    """Members of the batches being replaced or closed (their bodies), unless another open batch has them.

    Merged batches count too: a member pushed to after its batch was opened is
    still open when the batch lands, and its new commits ride the next one.
    """
    return {n for b in batches for n in pq.batch_members(b)} - {n for b in still_open for n in pq.batch_members(b)}


def set_draft(repo: str, number: int, draft: bool) -> str:
    """Make a pull request a draft, or ready again; "" or what went wrong."""
    gh = ["gh", "pr", "ready", str(number), "--repo", repo] + (["--undo"] if draft else [])
    # A Claude cloud session has no GraphQL, which "gh pr ready" needs; it has these routes.
    cloud = ["gh", "api", "-X", "POST",
             f"repos/{repo}/pulls/{number}/ccr/" + ("convert_to_draft" if draft else "ready_for_review")]
    said = ""
    for cmd in (gh, cloud):
        proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
        if proc.returncode == 0:
            return ""
        said = said or (proc.stderr or proc.stdout).strip().split("\n")[0]
    return said


def mark_drafts(repo: str, taken: list[pq.Pr], freed: set[int], drafts: set[int]) -> None:
    """Members become drafts; those no batch holds any more become ready. A failure is only reported."""
    for n, draft in [(p.number, True) for p in taken if p.number not in drafts] + \
                    [(n, False) for n in sorted((freed & drafts) - {p.number for p in taken})]:
        why = set_draft(repo, n, draft)
        print(f"#{n} is {'a draft until the batch lands' if draft else 'ready again'}" if not why
              else f"WARNING: #{n} could not be made {'a draft' if draft else 'ready'}: {why}")


# ------------------------------------------------------------------- the words

def render(b: Batch, base: str) -> str:
    out = ["**Safe to merge:** yes, once the checks are green",
           "- Project: x64base",
           f"- Holds: {len(b.taken)} pull request(s) into `{base}`",
           "- Depends-on: nothing",
           "",
           pq.BATCH_LINE + " " + ", ".join(f"#{p.number}" for p in b.taken),
           *([ROWS_LINE + " " + ", ".join(f"#{n}" for n in b.rows_from)] if b.rows_from else []),
           "",
           "Merging this merges all of them. GitHub then marks each one merged.",
           "",
           "## In this batch"]
    out += [f"- #{p.number} {p.title}" for p in b.taken]
    if b.left:
        out += ["", "## Left out", *[f"- #{p.number} {p.title}: {why}" for p, why in b.left]]
    if b.rows:
        out += ["", "## Dev queue", *[f"- {r}" for r in b.rows]]
    out += ["", "## If a check fails",
            "Find the pull request that caused it, then from `D:\\code\\ccode`:",
            "",
            "    .\\PR-Batch.ps1 -Open -Replace <this number> -Without <its number>",
            "",
            "That opens a new batch without it and closes this one."]
    return "\n".join(out)


def gh_send(method: str, path: str, data: dict) -> dict:
    proc = subprocess.run(["gh", "api", "-X", method, path, "--input", "-"], input=json.dumps(data),
                          capture_output=True, text=True, encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise RuntimeError(f"gh api {method} {path}: {proc.stderr.strip() or proc.stdout.strip()}")
    return json.loads(proc.stdout or "null")


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Join the ready pull requests into one batch.")
    ap.add_argument("--open", action="store_true", help="join, push and open the batch pull request")
    ap.add_argument("--join", action="store_true", help="join in a scratch worktree, report, remove it")
    ap.add_argument("--base", default="development", help="development (default) or site")
    ap.add_argument("--without", nargs="*", default=[], metavar="N", help="leave these out")
    ap.add_argument("--replace", type=int, default=0, metavar="N", help="with --open: the batch this one replaces")
    ap.add_argument("--max-code", type=int, default=6, metavar="N")
    ap.add_argument("--repo", default=pq.DEFAULT_REPO)
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--note", default="", help="text put first in the pull request body")
    ap.add_argument("--branch", default="", help="branch name (default claude/batch-<date>-<time>)")
    ap.add_argument("--site-hold", default="", metavar="WHO", help="who holds the site conch")
    a = ap.parse_args(argv)
    base = pq.SITE_BRANCH if a.base == "site" else a.base
    without = {int(n.lstrip("#")) for arg in a.without for n in re.split(r"[,\s]+", arg) if n}
    root = Path(a.root)
    now = dt.datetime.now(ZoneInfo("America/Los_Angeles"))
    if a.replace and not a.open:
        ap.error("--replace goes with --open")
    if base == pq.SITE_BRANCH and a.site_hold:
        print(f"STOP: {a.site_hold}. A publish is probably running; try again when it is done.")
        return 2
    try:
        prs, closed = pq.load(a.repo)
        running = [p for p in prs if pq.batch_members(p.body) and p.base == base]
        others = [p for p in running if p.number != a.replace]
        if others:
            print(f"A batch is already open: #{others[0].number} {others[0].url}\n"
                  "Merge it first, or replace it with --open --replace "
                  f"{others[0].number}.")
            return 0
        if a.replace and not running:
            raise RuntimeError(f"#{a.replace} is not an open batch into {base}")
        rest = [p for p in prs if p not in running]
        gone, since = load_closed(a.repo, now)
        freed = held_before([p.body for p in running]
                            + [c["body"] or "" for c in gone],
                            [p.body for p in prs if p not in running])
        drafts = {p.number for p in rest if p.draft}
        for p in rest:
            p.draft = p.draft and p.number not in freed   # a batch made it a draft, not its author
        batch = choose(pq.order_queue(rest, closed), base, without, a.max_code)
        if batch.taken and (a.open or a.join):
            branch = a.branch or f"claude/batch-{now:%Y%m%d-%H%M}"
            refs = [f"+refs/pull/{p.number}/head" for p in batch.taken]
            git(root, "fetch", "-q", "origin", f"+refs/heads/{base}:refs/remotes/origin/{base}", *refs)
            scratch = Path(tempfile.mkdtemp(prefix="x64batch-"))
            wt = scratch / "wt"
            try:
                batch = join(root, wt, branch, f"origin/{base}", batch, a.repo.split("/")[0],
                             f"{now:%Y-%m-%d}",
                             load_alone(a.repo, gone, since) if base == "development" else [], rows_read(gone))
                if a.open and batch.taken:
                    git(wt, "push", "-q", "origin", f"HEAD:refs/heads/{branch}")
            finally:
                subprocess.run(["git", "-C", str(root), "worktree", "remove", "--force", str(wt)],
                               capture_output=True)
                subprocess.run(["git", "-C", str(root), "branch", "-D", branch], capture_output=True)
                shutil.rmtree(scratch, ignore_errors=True)
        body = render(batch, base)
        print(body if batch.taken else "Nothing is ready for a batch.\n" + "\n".join(
            f"- #{p.number} {p.title}: {why}" for p, why in batch.left))
        if not (a.open and batch.taken):
            return 0
        title = f"Batch {now:%B} {now.day}, {now:%H:%M} PT: {len(batch.taken)} pull requests"
        made = gh_send("POST", f"repos/{a.repo}/pulls",
                       {"title": title, "head": branch, "base": base,
                        "body": (a.note + "\n\n" if a.note else "") + body})
        print(f"\nMerge this one: #{made['number']} {made['html_url']}")
        if a.replace:
            gh_send("PATCH", f"repos/{a.repo}/pulls/{a.replace}", {"state": "closed"})
            print(f"Closed the batch it replaces: #{a.replace}")
        mark_drafts(a.repo, batch.taken, freed, drafts)
    except (RuntimeError, OSError) as e:
        print(f"STOP: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
