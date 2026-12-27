#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: helper
# owns: the dev queue: orders the work items in coordination/DEV_QUEUE.csv (plus the open-items register) and records every run in the x64 tables SYSQRUN, SYSQITEM and SYSQDONE
# project: project.coordination
# lane: AIF-208
# owner: member.derald
# status: candidate
# entry: python tools/git/dev_queue.py
# invoked_by: .\Dev-Queue.ps1 (clone root), by the maintainer and the agents before picking work
"""
What to work on next, in order (AIF-208, was OI-095; owner ask 2026-12-16 PT:
"we should also use the methodolgy for other queues too like a features
queue, dev queue etc", "all in x64base"). The same method as the PR queue
(tools/git/pr_queue.py); the shared code is tools/git/queue_core.py.
Rulings DQ-a..DQ-h: docs/maintenance/COORDINATION_DEV_QUEUE_V1.md.

Where the items come from
  1. coordination/DEV_QUEUE.csv -- the truth (DQ-a), edited only by pull
     request. One row per step that ends in a PR (DQ-b), id DQ-0001.
  2. coordination/OPEN_ITEMS.md -- read in place (DQ-c): every OI row is an
     item of kind open_item, priority P3; a NEXT LOOK date that has not come
     yet means WAIT, `where = decision` means BLOCKED (needs a ruling).

How the order is decided (DQ-f)
  1. Dependencies: DEPENDS names DQ-n (a queue item), #N (a pull request,
     read from GitHub unless --offline), AIF-n (every queue item of that
     lane done) or OI-n (that open item closed, i.e. its row deleted).
  2. Then priority P1, P2, P3; then the oldest RAISED date; then the id.

States
  READY    nothing ahead of it, no ruling needed: pick it up
  DOING    someone has it (STATUS doing)
  WAIT     a dependency is still open, or an open item's next look is ahead
  BLOCKED  needs an owner ruling (NEEDS_RULING), a dependency was dropped,
           is unknown, or a dependency cycle
  PARKED   STATUS parked: kept, not worked on

  python tools/git/dev_queue.py                    the queue (open items that only wait are counted, not listed)
  python tools/git/dev_queue.py --all              list those too
  python tools/git/dev_queue.py --next             the one item to pick up now
  python tools/git/dev_queue.py --next --agent codex
                                                   only small items with no deadline (owner rule
                                                   2026-12-07/13: Codex gets only small, unhurried work)
  python tools/git/dev_queue.py lint               check DEV_QUEUE.csv (ids, values, dependencies)

PR links (DQ-g): a PR body line "Item: DQ-0012" (New-LanePR.ps1 -Item DQ-0012)
makes the item DOING while the PR is open, and takes it out of the queue as
done once the PR merges (with a NOTE to set STATUS done in the CSV). Read from
GitHub with gh; --offline skips it.
  python tools/git/dev_queue.py rebuild|check|history   the x64 ledger, as in pr_queue.py

Exit code: 0 when the queue was read, 1 when lint finds a problem, 2 when the
CSV cannot be read. Stdlib only; gh is needed only for #N dependencies.
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import importlib.util
import json
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

_HERE = Path(__file__).resolve().parent


def _load(name: str, path: Path):
    if name in sys.modules:
        return sys.modules[name]
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


qc = _load("queue_core", _HERE / "queue_core.py")

QUEUE = "dev"
DEFAULT_REPO = "deraldg/x64base"
DEFAULT_ROOT = _HERE.parents[1]
CSV_REL = Path("coordination") / "DEV_QUEUE.csv"
OPEN_ITEMS_REL = Path("coordination") / "OPEN_ITEMS.md"

COLS = ["ITEM", "TITLE", "KIND", "LANE", "PRIORITY", "SIZE", "DEADLINE", "STATUS", "OWNER",
        "DEPENDS", "NEEDS_RULING", "RAISED", "SOURCE", "NOTE", "SITE_IMPACT"]
# SITE_IMPACT (2026-12-17, full-stack run 3): what the work means for the website, set by
# the owner or the item's author -- milestone (News + a home card), notable (News),
# routine (nothing). Blank = unclassified: the milestones gate of a full-stack run
# (tools/fullstack_docs/milestones.py) titrates it by rule. It is the last column so a
# row written before it existed (no trailing field) still reads as blank.
SITE_IMPACTS = {"", "milestone", "notable", "routine"}
KINDS = {"feature", "fix", "perf", "chore", "doc", "test", "check"}
PRIORITIES = {"P1": 1, "P2": 2, "P3": 3}
SIZES = {"S", "M", "L"}
STATUSES = {"open", "doing", "parked", "done", "dropped"}
GONE = {"done", "dropped"}

ITEM_ID = re.compile(r"^DQ-\d{4}$")
DEP_TOKEN = re.compile(r"^(DQ-\d{4}|#\d+|AIF-\d{3}|OI-\d{3})$")
DATE = re.compile(r"^\d{4}-\d{2}-\d{2}$")

# An OPEN_ITEMS row; the same pattern as tools/coordination/check_open_items.py.
OI_ROW = re.compile(r"^\|\s*(OI-\d+)\s*\|\s*(\d{4}-\d{2}-\d{2})\s*\|\s*(\d{4}-\d{2}-\d{2})\s*\|"
                    r"\s*([a-z]+)\s*\|\s*(.+?)\s*\|\s*$")


@dataclass
class Item:
    item: str
    title: str
    kind: str = "feature"
    lane: str = ""
    priority: str = "P2"
    size: str = "M"
    deadline: str = ""
    status: str = "open"
    owner: str = ""
    depends: list[str] = field(default_factory=list)
    needs_ruling: str = ""
    raised: str = ""
    source: str = ""
    note: str = ""
    site_impact: str = ""       # milestone / notable / routine; blank = unclassified
    extra_fields: int = 0       # fields past the last column: an unquoted comma (lint)
    next_look: str = ""         # open items only
    where: str = ""             # open items only
    pr: int = 0                 # an open PR that names it (Item: line)
    # filled in by order_queue
    state: str = ""
    why: list[str] = field(default_factory=list)
    position: int = 0

    @property
    def is_open_item(self) -> bool:
        return self.kind == "open_item"


# ---------------------------------------------------------------- the sources

def read_items(path: Path) -> list[Item]:
    rows = qc.read_csv(path, COLS)
    out = []
    for r in rows:
        out.append(Item(
            item=r["ITEM"].strip(), title=r["TITLE"].strip(), kind=r["KIND"].strip(),
            lane=r["LANE"].strip(), priority=r["PRIORITY"].strip(), size=r["SIZE"].strip(),
            deadline=r["DEADLINE"].strip(), status=r["STATUS"].strip(), owner=r["OWNER"].strip(),
            depends=r["DEPENDS"].split(), needs_ruling=r["NEEDS_RULING"].strip(),
            raised=r["RAISED"].strip(), source=r["SOURCE"].strip(), note=r["NOTE"].strip(),
            site_impact=(r.get("SITE_IMPACT") or "").strip(),
            extra_fields=len(r.get(None) or [])))
    return out


def _plain(md: str, width: int = 110) -> str:
    s = re.sub(r"\*\*|`", "", md)
    s = re.split(r"(?<=[.!?])\s", s, maxsplit=1)[0]
    return s if len(s) <= width else s[: width - 3].rstrip() + "..."


def read_open_items(path: Path) -> list[Item]:
    if not path.is_file():
        return []
    out = []
    for line in path.read_text(encoding="utf-8").splitlines():
        m = OI_ROW.match(line)
        if m:
            oid, raised, nxt, where, text = m.groups()
            out.append(Item(item=oid, title=_plain(text), kind="open_item", lane=oid,
                            priority="P3", size="", status="open", raised=raised,
                            source="coordination/OPEN_ITEMS.md", next_look=nxt, where=where))
    return out


def lint(items: list[Item], open_ids: set[str]) -> list[str]:
    """Problems in DEV_QUEUE.csv: each one a line naming the item."""
    errs = []
    seen: set[str] = set()
    ids = {i.item for i in items}
    for i in items:
        tag = i.item or "(blank id)"
        if not ITEM_ID.match(i.item):
            errs.append(f"{tag}: ITEM must look like DQ-0001")
        if i.item in seen:
            errs.append(f"{tag}: duplicate ITEM")
        seen.add(i.item)
        if not i.title:
            errs.append(f"{tag}: TITLE is blank")
        for col, val, ok in (("KIND", i.kind, KINDS), ("PRIORITY", i.priority, PRIORITIES),
                             ("SIZE", i.size, SIZES), ("STATUS", i.status, STATUSES)):
            if val not in ok:
                errs.append(f"{tag}: {col} '{val}' is not one of {'/'.join(sorted(ok))}")
        if i.extra_fields:
            errs.append(f"{tag}: {i.extra_fields} field(s) past the last column -- quote a TITLE, "
                        "SOURCE or NOTE that holds a comma (the reader drops the rest)")
        if i.site_impact not in SITE_IMPACTS:
            errs.append(f"{tag}: SITE_IMPACT '{i.site_impact}' is not milestone/notable/routine or blank")
        if not DATE.match(i.raised):
            errs.append(f"{tag}: RAISED must be YYYY-MM-DD")
        if i.deadline and not DATE.match(i.deadline):
            errs.append(f"{tag}: DEADLINE must be blank or YYYY-MM-DD")
        if i.lane and not re.match(r"^(AIF-\d{3}|OI-\d{3})$", i.lane):
            errs.append(f"{tag}: LANE '{i.lane}' must be AIF-nnn, OI-nnn or blank")
        for d in i.depends:
            if not DEP_TOKEN.match(d):
                errs.append(f"{tag}: DEPENDS token '{d}' is not DQ-nnnn, #N, AIF-nnn or OI-nnn")
            elif d == i.item:
                errs.append(f"{tag}: depends on itself")
            elif d.startswith("DQ-") and d not in ids:
                errs.append(f"{tag}: depends on {d}, which is not in the queue")
        if i.status == "doing" and not i.owner:
            errs.append(f"{tag}: STATUS doing needs an OWNER")
        if i.status not in GONE:
            for f in ("TITLE", "SOURCE", "NOTE", "NEEDS_RULING"):
                v = getattr(i, f.lower())
                if "|" in v:
                    errs.append(f"{tag}: {f} contains '|' (the SQLSEL column separator)")
    return errs


# --------------------------------------------------------- PR links (Q2, DQ-g)
# A PR body line "Item: DQ-0012" (New-LanePR.ps1 -Item) ties the PR to the item:
# an open PR makes the item DOING; a merged PR takes it out of the queue as done.
# DEV_QUEUE.csv stays the truth: the run prints a reminder to set STATUS done.

ITEM_LINE = re.compile(r"(?im)^\s*[-*]?\s*items?\s*:\s*((?:DQ-\d{4}[\s,;]*(?:and\s+)?)+)")
DQ_REF = re.compile(r"DQ-\d{4}")


def declared_items(body: str) -> list[str]:
    """DQ ids named on "Item:" lines of a PR body, in order, no repeats."""
    out: list[str] = []
    for m in ITEM_LINE.finditer(body or ""):
        for d in DQ_REF.findall(m.group(1)):
            if d not in out:
                out.append(d)
    return out


def _gh_list(path: str) -> list:
    proc = subprocess.run(["gh", "api", "-X", "GET", path], capture_output=True, text=True,
                          encoding="utf-8", errors="replace")
    if proc.returncode != 0:
        raise RuntimeError(f"gh api {path}: {proc.stderr.strip() or proc.stdout.strip()}")
    return json.loads(proc.stdout or "[]") or []


def load_pr_links(repo: str) -> dict[str, list[tuple[int, str, str]]]:
    """item -> [(PR number, open / merged / closed, head branch)] from the open PRs
    and the 100 most recently updated closed ones."""
    links: dict[str, list[tuple[int, str, str]]] = {}
    raws = _gh_list(f"repos/{repo}/pulls?state=open&per_page=100")
    raws += _gh_list(f"repos/{repo}/pulls?state=closed&sort=updated&direction=desc&per_page=100")
    for raw in raws:
        st = "open" if raw.get("state") == "open" else ("merged" if raw.get("merged_at") else "closed")
        for d in declared_items(raw.get("body") or ""):
            links.setdefault(d, []).append((raw["number"], st, raw.get("head", {}).get("ref", "")))
    return links


def apply_links(items: list[Item], links: dict) -> list[str]:
    """Fold the PR links into the items; returns reminder lines for the CSV."""
    notes = []
    for i in items:
        if i.status in GONE:
            continue
        got = links.get(i.item, [])
        merged = [n for n, st, _ in got if st == "merged"]
        opened = [(n, h) for n, st, h in got if st == "open"]
        if merged and not opened:
            i.status = "done"
            i.note = (i.note + "; " if i.note else "") + f"PR #{merged[0]} merged"
            notes.append(f"{i.item}: PR #{merged[0]} merged; set STATUS done in {CSV_REL.as_posix()}")
        elif opened:
            n, head = opened[0]
            if i.status != "parked":
                i.status = "doing"
                if not i.owner:
                    i.owner = head.split("/", 1)[0] if "/" in head else "?"
                i.pr = n
    return notes


# ---------------------------------------------------------------- the order

def _pr_state(repo: str, n: int, cache: dict) -> str:
    """merged / closed / open / missing / unchecked (no gh, or offline)."""
    if n in cache:
        return cache[n]
    st = "unchecked"
    if shutil.which("gh"):
        proc = subprocess.run(["gh", "api", "-X", "GET", f"repos/{repo}/pulls/{n}"], capture_output=True,
                              text=True, encoding="utf-8", errors="replace")
        if proc.returncode == 0:
            info = json.loads(proc.stdout or "{}")
            st = "merged" if info.get("merged_at") else ("open" if info.get("state") == "open" else "closed")
        elif "Not Found" in (proc.stderr + proc.stdout):
            st = "missing"
    cache[n] = st
    return st


def order_queue(items: list[Item], open_items: list[Item], today: dt.date,
                pr_state=None) -> tuple[list[Item], list[Item]]:
    """Give every live item its state, reasons and position.

    Returns (placed, gone): placed = the queue in order; gone = DEV_QUEUE rows
    whose STATUS is done or dropped (they satisfy, or break, dependencies).
    pr_state(n) -> merged / closed / open / missing / unchecked.
    """
    pr_state = pr_state or (lambda n: "unchecked")
    gone = [i for i in items if i.status in GONE]
    live = [i for i in items if i.status not in GONE] + list(open_items)
    by_id = {i.item: i for i in live}
    gone_by_id = {i.item: i for i in gone}
    lane_live: dict[str, list[str]] = {}
    for i in live:
        if i.lane.startswith("AIF-"):
            lane_live.setdefault(i.lane, []).append(i.item)
    open_oi = {i.item for i in open_items}

    def queue_deps(i: Item) -> list[str]:
        out = []
        for d in i.depends:
            if d in by_id:
                out.append(d)
            elif d.startswith("AIF-"):
                out += [x for x in lane_live.get(d, []) if x != i.item]
        return out

    for i in live:
        i.state, i.why = "", []
    rank = lambda k: (PRIORITIES.get(by_id[k].priority, 3), by_id[k].raised, k)
    ordered, cyclic = qc.topo_order(by_id, lambda k: queue_deps(by_id[k]), rank)
    for k in cyclic:
        by_id[k].state = "BLOCKED"
        by_id[k].why.append("dependency cycle: " + ", ".join(d for d in queue_deps(by_id[k]) if d in cyclic))
    seq = [by_id[k] for k in ordered]
    placed = [i for i in seq if i.status != "parked"] + [by_id[k] for k in cyclic] + \
             [i for i in seq if i.status == "parked"]

    for pos, i in enumerate(placed, 1):
        i.position = pos
        blocked: list[str] = []
        waiting: list[str] = []
        if i.state == "BLOCKED":
            blocked.append("cycle")
        if i.needs_ruling:
            blocked.append("needs owner ruling: " + i.needs_ruling)
        if i.is_open_item and i.where == "decision":
            blocked.append("needs owner ruling (where = decision)")
        for d in i.depends:
            if d in by_id:
                waiting.append(f"{d} ({by_id[d].status if not by_id[d].is_open_item else 'open item'})")
            elif d in gone_by_id:
                if gone_by_id[d].status == "dropped":
                    blocked.append(f"depends on {d}, dropped")
            elif d.startswith("#"):
                st = pr_state(int(d[1:]))
                if st == "open":
                    waiting.append(f"PR {d} (open)")
                elif st == "closed":
                    blocked.append(f"depends on PR {d}, closed without merging")
                elif st == "missing":
                    blocked.append(f"depends on PR {d}, not found")
                elif st == "unchecked":
                    waiting.append(f"PR {d} (not checked: no gh or --offline)")
            elif d.startswith("AIF-"):
                ahead = [x for x in lane_live.get(d, []) if x != i.item]
                if ahead:
                    waiting.append(f"{d} ({', '.join(ahead)})")
            elif d.startswith("OI-"):
                if d in open_oi:
                    waiting.append(f"{d} (open item)")
            elif d.startswith("DQ-"):
                blocked.append(f"depends on {d}, not in the queue")
        if i.is_open_item and i.next_look and i.next_look > today.isoformat():
            waiting.append(f"next look {i.next_look}")

        if i.status == "parked":
            i.state = "PARKED"
            i.why = ([i.note] if i.note else []) + ["parked"]
        elif blocked:
            i.state = "BLOCKED"
            i.why = [b for b in blocked if b != "cycle"] + i.why
        elif waiting:
            i.state = "WAIT"
            i.why = ["waits for " + "; ".join(waiting)] + i.why
        elif i.status == "doing":
            i.state = "DOING"
            i.why = [f"{i.owner} has it" + (f" (PR #{i.pr} open)" if i.pr else "")] + i.why
        else:
            i.state = "READY"
            if i.deadline:
                i.why.append(f"deadline {i.deadline}")
            if not i.why:
                i.why.append("nothing ahead of it")
    return placed, gone


# SYSLANE.STATUS codes (include/portal/tracking_schema.hpp)
LANE_PROPOSED, LANE_ACTIVE, LANE_PARTIAL, LANE_LANDED, LANE_CLOSED, LANE_RETIRED = range(6)


def lane_status(live: list[str], gone: list[str], authored: int) -> int:
    """A lane's SYSLANE.STATUS worked out from its items (owner ruling R155, 213.1).

    live: the STATE of each live item (order_queue); gone: the STATUS of the rest.
    authored: the status read from the lane's intake row. It stands for a lane with no
    items, and for "closed" and "retired" once no item is live: items have no such word.

      any item BLOCKED                      -> partial
      every item done                       -> landed (or closed / retired as authored)
      only PARKED items left                -> partial if something was done, else proposed
      work left, something done or DOING    -> active
      work left, nothing started            -> proposed
    """
    done = "done" in gone
    if not live:
        if not done or authored in (LANE_CLOSED, LANE_RETIRED):
            return authored
        return LANE_LANDED
    if "BLOCKED" in live:
        return LANE_PARTIAL
    if all(s == "PARKED" for s in live):
        return LANE_PARTIAL if done else LANE_PROPOSED
    return LANE_ACTIVE if done or "DOING" in live else LANE_PROPOSED


def lane_statuses(items: list[Item], open_items: list[Item], today: dt.date,
                  authored: dict[str, int]) -> dict[str, int]:
    """LKEY -> status for every lane in `authored`. Offline: a dependency on a PR counts
    as waiting, never as blocked, so the answer is the same on every machine."""
    placed, gone = order_queue(items, open_items, today)
    live_by: dict[str, list[str]] = {}
    gone_by: dict[str, list[str]] = {}
    for i in placed:
        if not i.is_open_item:
            live_by.setdefault(i.lane, []).append(i.state)
    for i in gone:
        gone_by.setdefault(i.lane, []).append(i.status)
    return {k: lane_status(live_by.get(k, []), gone_by.get(k, []), v) for k, v in authored.items()}


def agent_ok(i: Item, agent: str | None) -> bool:
    if not agent:
        return True
    agent = agent.lower()
    if i.owner and i.owner.lower() != agent:
        return False
    if agent == "codex":
        return not i.is_open_item and i.size == "S" and not i.deadline
    return True


def next_item(placed: list[Item], agent: str | None = None) -> Item | None:
    for i in placed:
        if i.state == "READY" and agent_ok(i, agent):
            return i
    return None


# ------------------------------------------------------------------ the ledger
# Each recorded run appends to three log CSVs in dottalkpp/data/metadata/reports/
# (gitignored, machine-local) and rebuilds SYSQRUN, SYSQITEM and SYSQDONE from them
# with scripts/metadata/SYSQ_SEED_v1.dts. The QUEUE column keeps queues apart
# (DQ-e): the dev queue is "dev", the PR queue "pr" (since Q4).

RUN_CSV, ITEM_CSV, DONE_CSV = qc.SYSQ_RUN_CSV, qc.SYSQ_ITEM_CSV, qc.SYSQ_DONE_CSV
RUN_COLS, ITEM_COLS, DONE_COLS = qc.SYSQ_RUN_COLS, qc.SYSQ_ITEM_COLS, qc.SYSQ_DONE_COLS
TABLES = qc.SYSQ.tables
WIDTH = qc.SYSQ.width
LEDGER = qc.SYSQ          # shared with the PR queue (QUEUE = "pr"), one lock


def in_order(last_state: str) -> str:
    """Was the item READY or DOING the last time the queue saw it? yes / no / ? (never seen)."""
    return {"READY": "yes", "DOING": "yes", "WAIT": "no", "BLOCKED": "no", "PARKED": "no"}.get(last_state, "?")


def build_rows(placed: list[Item], gone: list[Item], stamp: dt.datetime, last_run: list[dict],
               known_done: set[str]) -> tuple[dict, list[dict], list[dict]]:
    """Rows for one run. last_run: the SYSQITEM rows of the previous dev-queue run.
    known_done: items already in SYSQDONE. An item seen last run and not live now
    has left the queue: done / dropped from DEV_QUEUE.csv, closed (an open item
    whose row was deleted), or removed (a DQ row deleted outright)."""
    c = LEDGER.clean
    run_id = c("RUN_ID", "dvq." + stamp.strftime("%Y%m%dT%H%M%S"))
    ymd = stamp.strftime("%Y%m%d")
    rows = []
    for i in placed:
        rows.append({k: c(k, v) for k, v in {
            "RUN_ID": run_id, "QUEUE": QUEUE, "POS": i.position, "ITEM": i.item, "KIND": i.kind,
            "LANE": i.lane, "PRIORITY": i.priority, "SIZE": i.size, "STATE": i.state, "OWNER": i.owner,
            "DEPENDS": " ".join(i.depends), "RAISED": i.raised.replace("-", ""),
            "WHY": "; ".join(i.why), "TITLE": i.title,
            "REF": f"#{i.pr}" if i.pr else ""}.items()})
    live = {i.item for i in placed}
    gone_by_id = {i.item: i for i in gone}
    new_done = []
    for r in sorted(last_run, key=lambda r: r["ITEM"]):
        key = r["ITEM"]
        if key in live or key in known_done:
            continue
        g = gone_by_id.get(key)
        outcome = g.status if g else ("closed" if key.startswith("OI-") else "removed")
        new_done.append({k: c(k, v) for k, v in {
            "QUEUE": QUEUE, "ITEM": key, "OUTCOME": outcome, "DONE_DATE": ymd,
            "LAST_POS": r.get("POS", ""), "LAST_STATE": r.get("STATE", ""),
            "IN_ORDER": in_order(r.get("STATE", "")) if outcome in ("done", "closed") else "",
            "RUN_ID": run_id, "TITLE": (g.title if g else r.get("TITLE", "")),
            "OWNER": (g.owner if g else r.get("OWNER", "")), "REF": r.get("REF", ""),
            "DONE_TS": stamp.isoformat(timespec="seconds")}.items()})
    nxt = next_item(placed)
    run = {k: c(k, v) for k, v in {
        "RUN_ID": run_id, "QUEUE": QUEUE, "RUN_DATE": ymd, "RUN_TS": stamp.isoformat(timespec="seconds"),
        "OPEN_N": len(placed), "READY_N": sum(i.state == "READY" for i in placed),
        "NEXT_ITEM": nxt.item if nxt else "", "DONE_N": len(new_done), "REPO": ""}.items()}
    return run, rows, new_done


def record(root: Path, placed: list[Item], gone: list[Item], stamp: dt.datetime) -> tuple[dict, list[dict]]:
    """Append one run to the log CSVs. The first run records no departures (no baseline)."""
    LEDGER.ensure_csvs(root)
    with LEDGER.lock(root):
        runs = [r for r in LEDGER.read(root, RUN_CSV) if r["QUEUE"] == QUEUE]
        items_old = LEDGER.read(root, ITEM_CSV)
        done_old = LEDGER.read(root, DONE_CSV)
        last_run = []
        if runs:
            last_id = runs[-1]["RUN_ID"]
            # one row per item: an older log may hold two runs that shared an id
            last_run = list({r["ITEM"]: r for r in items_old
                             if r["RUN_ID"] == last_id and r["QUEUE"] == QUEUE}.values())
        # Two runs in the same second would share a RUN_ID; move the stamp on.
        _, stamp = qc.run_stamp("dvq", stamp, {r["RUN_ID"] for r in runs})
        run, rows, new_done = build_rows(placed, gone, stamp, last_run,
                                         {r["ITEM"] for r in done_old if r["QUEUE"] == QUEUE})
        LEDGER.append(root, ITEM_CSV, rows)
        LEDGER.append(root, DONE_CSV, new_done)
        LEDGER.append(root, RUN_CSV, [run])
    return run, new_done


# -------------------------------------------------------------------- output

HEAD = ["#", "Item", "Pri", "State", "Why", "Title"]


def as_rows(placed: list[Item]) -> list[list[str]]:
    return [[str(i.position), i.item, i.priority, i.state, "; ".join(i.why), i.title] for i in placed]


def shown(placed: list[Item], show_all: bool) -> list[Item]:
    if show_all:
        return placed
    return [i for i in placed if not (i.is_open_item and i.state == "WAIT")]


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="The dev queue: what to work on next, in order.")
    ap.add_argument("mode", nargs="?", default="show", choices=["show", "lint", "rebuild", "check", "history"])
    ap.add_argument("--root", default=str(DEFAULT_ROOT), help="clone root (default: this clone)")
    ap.add_argument("--repo", default=DEFAULT_REPO, help="for #N dependencies")
    ap.add_argument("--exe", default=None, help=f"engine, relative to --root (default {qc.DEFAULT_EXE})")
    ap.add_argument("--next", action="store_true", help="print only the item to pick up now")
    ap.add_argument("--agent", default=None, help="only items this agent may take (codex: small, no deadline)")
    ap.add_argument("--all", action="store_true", help="also list open items that only wait for their next look")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--markdown", action="store_true")
    ap.add_argument("--offline", action="store_true", help="do not ask GitHub about #N dependencies")
    ap.add_argument("--no-record", action="store_true", help="do not write the run to the x64 tables")
    ap.add_argument("--today", default=None, help=argparse.SUPPRESS)
    a = ap.parse_args(argv)
    root = Path(a.root)
    exe = qc.resolve_exe(root, a.exe)

    if a.mode == "rebuild":
        rc, msg = LEDGER.rebuild(root, exe)
        print(msg)
        return rc
    if a.mode == "check":
        rc, errs = LEDGER.check(root, exe)
        print("check: tables match the CSVs" if rc == 0 else "\n".join(errs))
        return rc
    if a.mode == "history":
        if not exe.exists():
            print(f"STOP: no engine at {exe}", file=sys.stderr)
            return 2
        text = LEDGER.run_engine(root, exe, "\n".join([
            "SET TALK OFF", "SETPATH DBF metadata/reports", "WORKSPACE CLOSE", "SELECT 0", "USE SYSQDONE",
            "SQLSEL SELECT QUEUE, ITEM, OUTCOME, DONE_DATE, LAST_POS, LAST_STATE, IN_ORDER, TITLE FROM SYSQDONE",
            "WORKSPACE CLOSE", "QUIT", ""]), "history")
        print(text.strip())
        return 0

    try:
        items = read_items(root / CSV_REL)
    except (OSError, ValueError, csv.Error) as e:
        print(f"STOP: cannot read {CSV_REL.as_posix()}: {e}", file=sys.stderr)
        return 2
    open_items = read_open_items(root / OPEN_ITEMS_REL)
    errs = lint(items, {i.item for i in open_items})
    if a.mode == "lint":
        if errs:
            print("\n".join(errs))
            return 1
        print(f"lint: {CSV_REL.as_posix()} OK ({len(items)} items)")
        return 0

    today = dt.date.fromisoformat(a.today) if a.today else dt.date.today()
    reminders: list[str] = []
    if not a.offline and shutil.which("gh"):
        try:
            reminders = apply_links(items, load_pr_links(a.repo))
        except (RuntimeError, ValueError) as e:
            reminders = [f"PR links not read ({e}); items keep their CSV status"]
    cache: dict = {}
    pr_state = (lambda n: "unchecked") if a.offline else (lambda n: _pr_state(a.repo, n, cache))
    placed, gone = order_queue(items, open_items, today, pr_state)

    ledger = ""
    if not a.no_record:
        try:
            run, new_done = record(root, placed, gone, dt.datetime.now().astimezone())
            rc, msg = LEDGER.rebuild(root, exe)
            ledger = (f"Recorded {run['RUN_ID']} ({len(new_done)} item(s) left the queue since the last run). "
                      + msg + ("" if rc == 0 else "  [tables NOT current]"))
        except (OSError, ValueError, RuntimeError, TimeoutError, subprocess.SubprocessError) as e:
            ledger = f"Ledger not written: {e}"

    if a.json:
        print(json.dumps([{"position": i.position, "item": i.item, "kind": i.kind, "lane": i.lane,
                           "priority": i.priority, "size": i.size, "deadline": i.deadline,
                           "state": i.state, "owner": i.owner, "pr": i.pr or None, "depends": i.depends, "why": i.why,
                           "title": i.title} for i in placed], indent=2))
        return 0
    if errs:
        print(f"WARNING: {CSV_REL.as_posix()} has {len(errs)} problem(s); run: python tools/git/dev_queue.py lint")
    for r in reminders:
        print(f"NOTE: {r}")
    if a.next:
        i = next_item(placed, a.agent)
        who = f" for {a.agent}" if a.agent else ""
        if i is None:
            print(f"Nothing is READY{who}.")
        else:
            print(f"Pick up next{who}: {i.item}  {i.title}")
            print(f"  lane {i.lane or '-'}, {i.priority}, size {i.size or '-'}; why: {'; '.join(i.why)}")
            if i.note:
                print(f"  note: {i.note}")
    else:
        rows = shown(placed, a.all)
        print(qc.render_markdown(HEAD, as_rows(rows)) if a.markdown else qc.render_text(HEAD, as_rows(rows)))
        hidden = len(placed) - len(rows)
        if hidden:
            print(f"({hidden} open item(s) wait for their next-look date; --all lists them)")
        i = next_item(placed, a.agent)
        print()
        print(f"Pick up next: {i.item}" if i else "Nothing is READY.")
    if ledger:
        print(ledger)
    return 1 if errs and a.mode == "lint" else 0


if __name__ == "__main__":
    sys.exit(main())
