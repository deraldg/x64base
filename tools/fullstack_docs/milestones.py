#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the milestones gate of a full-stack documentation run -- every pull
#       request merged since the last run is titrated (milestone / notable /
#       routine) and a milestone or notable one must reach News, and a milestone
#       a home card, before the run can pass
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
# entry: python tools/fullstack_docs/milestones.py --help
# invoked_by: run_fullstack_docs.py (stage "milestones"), manual
"""milestones.py -- nothing that merged since the last push may miss the site.

WHY (owner, 2026-12-17, run 3). Run 3 passed every stage and the home page still
showed none of the week's work: the x64base_sqld client/server, the Cascade app,
the ODBC client, the dev and PR queues, DESCRIBE. Home cards and News are kept by
hand and no stage looked at them. A detector already existed --
draft_news_milestones.py --check, the /news matrix row's stale trigger -- and it
said BEHIND, but it was advisory, nothing in the run read it, and it watches
release tags and intake-queue status changes, not merged pull requests, so it
could not have named most of what was missing. Owner: "there has got to be an
existing artifact we can check in the build process that flags news and titrates
it and adds it to a list of items to be processed".

WHAT IT READS (existing artifacts only; it keeps no list of its own):
  1. Merged pull requests since --base: the PR queue's merged-PR ledger (SYSQDONE,
     QUEUE=pr, from its log CSV in the main clone's data folder), and git's
     merge commits for every PR the ledger never saw (the PR queue began
     2026-12-16 and records only when it runs). Each PR says which it came from.
  2. Its work item: the PR body's "Item: DQ-n" line (gh), a "DQ-n" in its merge
     message, or a DEV_QUEUE.csv NOTE naming "PR #n".
  3. coordination/DEV_QUEUE.csv: the item's KIND and its SITE_IMPACT column --
     the owner's override, which lives with the work item (milestone, notable,
     routine; blank = unclassified, titrated by rule).
  4. The PR's changed files: a new src/cli/cmd_*.cpp command, a new anchor row in
     docs/manuals/anchors/manual_generation_anchor_map_v1.csv, or a new AIF claim
     makes it a milestone by rule.
  5. The News ledger SYSACCOMP / SYSACCANCH, read THROUGH THE ENGINE with SQLSEL
     when an engine is staged (accomplishments.read_tables), else its import CSVs.
  6. The home-card selection docs/manuals/anchors/home_cards_v1.csv and the
     anchor map rows it names (a card covers a PR that touched one of its
     anchor row's evidence paths).
  7. With --site-root: the site's derived artifacts accomplishments-v1.json and
     home-cards-v1.json, and the matrix rows for / and /news.

TITRATION, per work item (or per PR when it names none):
  milestone  SITE_IMPACT=milestone, or by rule (new command, anchor row or lane
             claim). Needs an approved News entry AND a home card.
             An unlinked PR that is a milestone by rule needs News; a card is
             listed as a candidate, not required, since only the owner can put
             an item on the home page.
  notable    SITE_IMPACT=notable, or a "feature" item. Needs a News entry.
  routine    everything else. Nothing.

OUTPUT (in --out): milestones.tsv (every unit, its class, why, and what covers
it), drafts.json (draft_news_milestones.py's review format, "approve": false,
anchors pre-filled from the merge commits, for every uncovered unit), and
pending_matrix.tsv (the website matrix rows whose page does not yet carry an
approved entry or card: / for cards, news for entries). Approve a draft with
`draft_news_milestones.py --approve <drafts.json> --site-root <site>`; drafts
never reach the ledger, so nothing unreviewed is published.

GATE: exit 1 while any milestone or notable unit is uncovered, or any matrix row
is pending; 0 when every one is covered; 2 on error. To waive an item, set its
SITE_IMPACT to routine in DEV_QUEUE.csv (the reason in its NOTE); a PR with no
item gets a DEV_QUEUE row first.
"""
from __future__ import annotations

import argparse
import csv
import importlib.util
import json
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
DEV_QUEUE_REL = Path("coordination") / "DEV_QUEUE.csv"
ANCHOR_MAP_REL = Path("docs") / "manuals" / "anchors" / "manual_generation_anchor_map_v1.csv"
HOME_CARDS_REL = Path("docs") / "manuals" / "anchors" / "home_cards_v1.csv"
MATRIX_REL = Path("tools") / "fullstack_docs" / "website_section_matrix_v1.csv"
QUEUE_LOG_REL = Path("dottalkpp") / "data" / "metadata" / "reports" / "SYSQDONE_LOG_v1.csv"
TOPICS_REL = Path("tools") / "fullstack_docs" / "milestone_topics_v1.csv"
# A hand-kept page is one the matrix tags update_by=manual and keeps current
# (dynamic content, maintained or maintained_current); dated posts under news/
# are a record of their day, not a page to bring up to date.
PAGE_CLASSES = {"maintained", "maintained_current"}
DEFAULT_REPO = "deraldg/x64base"

CLASSES = ("milestone", "notable", "routine")
SITE_IMPACTS = {"", *CLASSES}
MERGE_RE = re.compile(r"^Merge pull request #(\d+) from (\S+)")
DQ_RE = re.compile(r"\bDQ-\d{4}\b")
# A merge title names its item only at the start ("DQ-0043: ...") or as the last
# parenthesis ("... (DQ-0062)"); a mention elsewhere ("backfill DQ-0038, DQ-0044") is not a link.
TITLE_ITEM = re.compile(r"^(DQ-\d{4})\b|\((DQ-\d{4})\)\s*$")
GONE = {"done", "dropped"}
ITEM_LINE = re.compile(r"(?im)^\s*[-*]?\s*items?\s*:\s*((?:DQ-\d{4}[\s,;]*(?:and\s+)?)+)")
NOTE_PR = re.compile(r"\bPRs?\s*#?(\d{1,5})\b")
CMD_FILE = re.compile(r"^src/cli/cmd_[a-z0-9_]+\.cpp$")
CLAIM_FILE = re.compile(r"^coordination/aif/AIF-\d{3}\.claim$")


@dataclass
class PR:
    number: int
    sha: str
    date: str
    title: str
    branch: str = ""
    source: str = "git"              # "ledger" (SYSQDONE) or "git" (merge log only)
    items: list[str] = field(default_factory=list)
    added: list[str] = field(default_factory=list)
    changed: list[str] = field(default_factory=list)
    new_anchor_rows: list[str] = field(default_factory=list)
    commits: set[str] = field(default_factory=set)


@dataclass
class Unit:
    key: str                         # DQ-n, or #n for a PR with no item
    title: str
    prs: list[PR]
    klass: str = "routine"
    why: str = ""
    override: str = ""
    status: str = ""                 # the DQ item's STATUS; "" for a PR with no item
    news: list[str] = field(default_factory=list)
    cards: list[str] = field(default_factory=list)
    card_candidates: list[str] = field(default_factory=list)
    topics: list[str] = field(default_factory=list)

    @property
    def last_merge(self) -> str:
        return max(p.date for p in self.prs)

    @property
    def linked(self) -> bool:
        return self.key.startswith("DQ-")

    @property
    def needs_card(self) -> bool:
        return self.klass == "milestone" and (self.linked or bool(self.override))

    @property
    def due(self) -> bool:
        """An item still open or doing is listed, not required: it is due when done."""
        return not self.linked or self.status in GONE

    @property
    def covered(self) -> bool:
        if self.klass == "routine" or not self.due:
            return True
        if not self.news:
            return False
        return bool(self.cards) or not self.needs_card


# ---------------------------------------------------------------- inputs

def git(root: Path, *args: str) -> str:
    p = subprocess.run(["git", "-C", str(root), *args], capture_output=True, text=True,
                       encoding="utf-8", errors="replace")
    if p.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)}: {p.stderr.strip()}")
    return p.stdout


def main_clone(root: Path) -> Path:
    """The clone whose data folder holds the machine-local queue ledgers: a
    worktree's own data folder has no gitignored logs."""
    common = Path(git(root, "rev-parse", "--path-format=absolute", "--git-common-dir").strip())
    return common.parent


def merged_prs(root: Path, base: str, head: str = "HEAD") -> list[PR]:
    # Every parent, not --first-parent: on a lane branch that merged development,
    # development's own PR merges sit behind the second parent, and --first-parent
    # missed them (measured 2026-12-17: 217 of 221 on the PR 405 branch). A PR
    # number is kept once, at its first (newest) merge commit.
    out = git(root, "log", "--merges", f"{base}..{head}",
              "--format=%H%x1f%cs%x1f%s%x1f%b%x1e")
    prs, seen = [], set()
    for rec in out.split("\x1e"):
        parts = rec.strip("\n").split("\x1f")
        if len(parts) < 4:
            continue
        sha, date, subj, body = parts
        m = MERGE_RE.match(subj)
        if not m or int(m.group(1)) in seen:
            continue
        seen.add(int(m.group(1)))
        title = next((ln.strip() for ln in body.splitlines() if ln.strip()), subj)
        prs.append(PR(number=int(m.group(1)), sha=sha.strip(), date=date, title=title,
                      branch=m.group(2)))
    return sorted(prs, key=lambda p: p.number)


def read_queue_ledger(path: Path) -> dict[int, dict]:
    """SYSQDONE rows for merged PRs, from the ledger's log CSV (the tables are
    rebuilt from it by pr_queue.py)."""
    if not path.is_file():
        return {}
    with path.open(encoding="ascii", errors="replace", newline="") as fh:
        rows = list(csv.DictReader(fh))
    out = {}
    for r in rows:
        if r.get("QUEUE") == "pr" and r.get("OUTCOME") == "merged":
            m = re.fullmatch(r"#(\d+)", (r.get("ITEM") or "").strip())
            if m:
                out[int(m.group(1))] = r
    return out


def fill_files(root: Path, pr: PR) -> None:
    out = git(root, "diff", "--name-status", "--no-renames", f"{pr.sha}^1", pr.sha)
    for line in out.splitlines():
        st, _, path = line.partition("\t")
        if not path:
            continue
        pr.changed.append(path)
        if st.startswith("A"):
            pr.added.append(path)
    if ANCHOR_MAP_REL.as_posix() in pr.changed:
        diff = git(root, "diff", "--unified=0", f"{pr.sha}^1", pr.sha, "--", ANCHOR_MAP_REL.as_posix())
        old = git(root, "show", f"{pr.sha}^1:{ANCHOR_MAP_REL.as_posix()}")
        known = {ln.split(",", 1)[0] for ln in old.splitlines()}
        for ln in diff.splitlines():
            if ln.startswith("+ANCHOR-"):
                aid = ln[1:].split(",", 1)[0]
                if aid not in known:
                    pr.new_anchor_rows.append(aid)
    pr.commits = set(git(root, "rev-list", f"{pr.sha}^1..{pr.sha}").split())


def pr_bodies(repo: str, since: str) -> dict[int, str]:
    if not shutil.which("gh"):
        return {}
    p = subprocess.run(["gh", "pr", "list", "--repo", repo, "--state", "merged", "--limit", "1000",
                        "--search", f"merged:>={since}", "--json", "number,body"],
                       capture_output=True, text=True, encoding="utf-8", errors="replace")
    if p.returncode != 0:
        raise RuntimeError(f"gh pr list: {p.stderr.strip()}")
    return {int(r["number"]): r.get("body") or "" for r in json.loads(p.stdout or "[]")}


def declared_items(text: str) -> list[str]:
    out: list[str] = []
    for m in ITEM_LINE.finditer(text or ""):
        for d in DQ_RE.findall(m.group(1)):
            if d not in out:
                out.append(d)
    return out


def read_dev_queue(root: Path) -> dict[str, dict]:
    with (root / DEV_QUEUE_REL).open(encoding="ascii", newline="") as fh:
        return {r["ITEM"].strip(): r for r in csv.DictReader(fh)}


def note_links(queue: dict[str, dict]) -> dict[int, list[str]]:
    """PR number -> DQ items whose NOTE names it ("PR #391 merged", "PRs 392 ...")."""
    out: dict[int, list[str]] = {}
    for dq, r in queue.items():
        for n in NOTE_PR.findall(r.get("NOTE") or ""):
            out.setdefault(int(n), []).append(dq)
    return out


def _load(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    sys.modules[name] = mod
    spec.loader.exec_module(mod)
    return mod


def read_ledger(root: Path, exe: Path | None) -> tuple[list[dict], list[dict], str]:
    """News ledger entries and anchors: through the engine when one is staged."""
    acc = _load("accomplishments", HERE / "accomplishments.py")
    if exe and exe.exists():
        try:
            e, a = acc.read_tables(root, exe)
            return e, a, "engine (SQLSEL on SYSACCOMP/SYSACCANCH)"
        except Exception as err:  # noqa: BLE001 -- fall back, and say so
            src = f"import CSVs (engine read failed: {err})"
    else:
        src = "import CSVs (no engine staged)"
    d = root / acc.SCRIPTS_REL
    return acc.read_csv(d / acc.ACC_CSV, acc.ACC_COLS), acc.read_csv(d / acc.ANCH_CSV, acc.ANCH_COLS), src


def read_cards(root: Path) -> list[dict]:
    """Home cards: the selection rows joined with their anchor map rows."""
    p = root / HOME_CARDS_REL
    if not p.is_file():
        return []
    with p.open(encoding="ascii", newline="") as fh:
        sel = list(csv.DictReader(fh))
    with (root / ANCHOR_MAP_REL).open(encoding="utf-8", newline="") as fh:
        amap = {r["anchor_id"]: r for r in csv.DictReader(fh)}
    cards = []
    for s in sel:
        row = amap.get(s["anchor_id"])
        paths = [x.strip() for x in (row or {}).get("evidence_paths", "").split(";") if x.strip()]
        cards.append({"anchor_id": s["anchor_id"], "paths": paths})
    return cards


# ---------------------------------------------------------------- the work

def titrate(units: list[Unit], queue: dict[str, dict]) -> None:
    for u in units:
        rule = []
        for pr in u.prs:
            rule += [f"new command {Path(f).stem[4:].upper()}" for f in pr.added if CMD_FILE.match(f)]
            rule += [f"new anchor row {a}" for a in pr.new_anchor_rows]
            rule += [f"new lane claim {Path(f).stem}" for f in pr.added if CLAIM_FILE.match(f)]
        row = queue.get(u.key) or {}
        u.status = (row.get("STATUS") or "").strip()
        u.override = (row.get("SITE_IMPACT") or "").strip()
        if u.override:
            u.klass, u.why = u.override, f"SITE_IMPACT={u.override} on {u.key}"
        elif rule:
            u.klass, u.why = "milestone", "; ".join(dict.fromkeys(rule))
        elif row.get("KIND", "").strip() == "feature":
            u.klass, u.why = "notable", f"{u.key} is a feature item"
        else:
            u.klass, u.why = "routine", (f"{u.key} kind {row.get('KIND', '?')}" if row else "no rule matched")


def cover(units: list[Unit], entries: list[dict], anchors: list[dict], cards: list[dict]) -> None:
    by_entry: dict[str, list[str]] = {}
    for a in anchors:
        if a.get("AKIND") == "commit" and (a.get("REPO") or "ccode") == "ccode":
            by_entry.setdefault(a["ACC_ID"], []).append(a["REF"].strip().lower())
    for u in units:
        shas = {c.lower() for pr in u.prs for c in pr.commits | {pr.sha}}
        for eid, refs in by_entry.items():
            if any(any(s.startswith(r) for s in shas) for r in refs if len(r) >= 7):
                u.news.append(eid)
        touched = {f for pr in u.prs for f in pr.changed}
        for c in cards:
            hit = any(f == p or (p.endswith("/") and f.startswith(p)) for f in touched for p in c["paths"])
            if hit:
                u.cards.append(c["anchor_id"])
        if u.klass == "milestone" and not u.cards:
            u.card_candidates = sorted({a for pr in u.prs for a in pr.new_anchor_rows})


def build_units(prs: list[PR]) -> list[Unit]:
    units: dict[str, Unit] = {}
    for pr in prs:
        keys = pr.items or [f"#{pr.number}"]
        for k in keys:
            u = units.setdefault(k, Unit(key=k, title=pr.title, prs=[]))
            u.prs.append(pr)
    return list(units.values())


def pending_rows(root: Path, site: Path | None, units: list[Unit]) -> list[dict]:
    """Matrix rows for / and news whose page does not yet show what is due."""
    if not site:
        return []
    due_news = sorted({e for u in units if u.klass != "routine" for e in u.news})
    due_cards = sorted({c for u in units if u.needs_card for c in u.cards})

    def ids(rel: str, key: str) -> set[str]:
        p = site / "public" / "artifacts" / rel
        if not p.is_file():
            return set()
        doc = json.loads(p.read_text(encoding="utf-8"))
        return {str(x.get(key)) for x in doc.get("items", doc.get("cards", []))}

    shown_news, shown_cards = ids("accomplishments-v1.json", "id"), ids("home-cards-v1.json", "anchor_id")
    with (root / MATRIX_REL).open(encoding="utf-8", newline="") as fh:
        rows = {r["route"]: r for r in csv.DictReader(fh) if r.get("level") == "0"}
    out = []
    miss_n = [e for e in due_news if e not in shown_news]
    miss_c = [c for c in due_cards if c not in shown_cards]
    uncovered = [u.key for u in units if not u.covered]
    if (miss_n or any(u.klass != "routine" and u.due and not u.news for u in units)) and "news" in rows:
        out.append({"route": "news", "url": rows["news"]["url"],
                    "pending": "; ".join(miss_n) or "entries not yet approved for " +
                    ", ".join(k for k in uncovered if k)})
    if (miss_c or any(u.needs_card and not u.cards for u in units)) and "/" in rows:
        out.append({"route": "/", "url": rows["/"]["url"],
                    "pending": "; ".join(miss_c) or "cards not yet chosen for " +
                    ", ".join(u.key for u in units if u.needs_card and not u.cards)})
    return out


def _term_re(terms: list[str]) -> re.Pattern | None:
    terms = [t.strip().lower() for t in terms if t.strip()]
    if not terms:
        return None
    return re.compile(r"(?<![a-z0-9])(?:" + "|".join(re.escape(t) for t in terms) + r")(?![a-z0-9])")


def read_topics(root: Path) -> list[dict]:
    p = root / TOPICS_REL
    if not p.is_file():
        return []
    with p.open(encoding="ascii", newline="") as fh:
        return [{"topic": r["topic"], "unit": _term_re(r["unit_terms"].split(";")),
                 "page": _term_re(r["page_terms"].split(";"))} for r in csv.DictReader(fh)]


def pending_pages(root: Path, units: list[Unit], topics: list[dict]) -> list[dict]:
    """Hand-kept pages whose topic a due milestone or notable unit touched since the
    page was last reconciled (the matrix's last_reconciled_date, read from the
    page's own "checked against ... `sha` (date)" stamp)."""
    live = [u for u in units if u.klass != "routine" and u.due]
    for u in live:
        text = " ".join([u.title, *(p.title for p in u.prs)]).lower()
        u.topics = [t["topic"] for t in topics if t["unit"] and t["unit"].search(text)]
    with (root / MATRIX_REL).open(encoding="utf-8", newline="") as fh:
        rows = list(csv.DictReader(fh))
    pages: dict[str, dict] = {}
    for r in rows:
        pages.setdefault(r["route"], {"heads": [], "top": None})
        pages[r["route"]]["heads"].append(r.get("heading", ""))
        if r.get("level") == "0":
            pages[r["route"]]["top"] = r
    out = []
    for route, pg in sorted(pages.items()):
        top = pg["top"]
        if (not top or top.get("update_by") != "manual" or top.get("content_kind") != "dynamic"
                or top.get("legacy_class") not in PAGE_CLASSES or route.startswith("news")):
            continue
        text = " ".join(pg["heads"]).lower()          # headings only: a route names a section, not a topic
        hit = [t["topic"] for t in topics if t["page"] and t["page"].search(text)]
        if not hit:
            continue
        since = top.get("last_reconciled_date", "")
        due = [u for u in live if set(u.topics) & set(hit) and u.last_merge > since]
        if due:
            out.append({"route": route, "url": top.get("url", ""), "reconciled": since or "never",
                        "topics": sorted(set(hit) & {t for u in due for t in u.topics}),
                        "units": [u.key for u in due]})
    return out

def drafts(units: list[Unit]) -> list[dict]:
    out = []
    for u in units:
        if u.covered:
            continue
        last = max(u.prs, key=lambda p: p.date)
        out.append({
            "approve": False, "date": last.date,
            "title": f"DRAFT -- {u.title}",
            "summary": "DRAFT -- rewrite before approving (say what was demonstrated; no lane "
                       "numbers or paths). PRs: " + ", ".join(f"#{p.number} {p.title}" for p in u.prs),
            "tag": "engine", "state": "runtime_observed", "unit": u.key, "class": u.klass,
            "why": u.why, "card_candidates": u.card_candidates,
            "anchors": [{"akind": "commit", "repo": "ccode", "ref": p.sha[:9], "shown": True,
                         "note": f"merge of PR #{p.number}"} for p in u.prs],
        })
    return out


def run(root: Path, base: str, *, site: Path | None, out: Path, repo: str, offline: bool,
        exe: Path | None, queue_log: Path | None) -> int:
    prs = merged_prs(root, base)
    ledger_path = queue_log or (main_clone(root) / QUEUE_LOG_REL)
    ledger = read_queue_ledger(ledger_path)
    queue = read_dev_queue(root)
    bodies = {} if offline or not prs else pr_bodies(repo, min(p.date for p in prs))
    by_note = note_links(queue)
    for pr in prs:
        if pr.number in ledger:
            pr.source = "ledger"
        found = declared_items(bodies.get(pr.number, ""))
        found += [g for m in TITLE_ITEM.finditer(pr.title) for g in m.groups() if g]
        found += by_note.get(pr.number, [])
        pr.items = [d for d in dict.fromkeys(found) if d in queue]
        fill_files(root, pr)
    units = build_units(prs)
    titrate(units, queue)
    entries, anchors, ledger_src = read_ledger(root, exe)
    cover(units, entries, anchors, read_cards(root))
    pend = pending_rows(root, site, units)
    pages = pending_pages(root, units, read_topics(root))

    out.mkdir(parents=True, exist_ok=True)
    with (out / "milestones.tsv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, delimiter="\t", lineterminator="\n")
        w.writerow(["unit", "class", "status", "covered", "why", "prs", "news", "cards", "card_candidates", "title"])
        for u in sorted(units, key=lambda u: (CLASSES.index(u.klass), u.key)):
            w.writerow([u.key, u.klass, u.status or "-", ("yes" if u.covered else "NO") if u.due else "later", u.why,
                        " ".join(f"#{p.number}({p.source})" for p in u.prs), " ".join(u.news),
                        " ".join(u.cards), " ".join(u.card_candidates), u.title])
    (out / "drafts.json").write_text(json.dumps({"candidates": drafts(units)}, indent=2) + "\n", encoding="utf-8")
    with (out / "pending_matrix.tsv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, delimiter="\t", lineterminator="\n")
        w.writerow(["route", "url", "pending"])
        for r in pend:
            w.writerow([r["route"], r["url"], r["pending"]])
    with (out / "pending_pages.tsv").open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, delimiter="\t", lineterminator="\n")
        w.writerow(["route", "reconciled", "topics", "units", "url"])
        for r in pages:
            w.writerow([r["route"], r["reconciled"], " ".join(r["topics"]), " ".join(r["units"]), r["url"]])

    from_ledger = sum(p.source == "ledger" for p in prs)
    count = {k: sum(u.klass == k for u in units) for k in CLASSES}
    bad = [u for u in units if not u.covered]
    print(f"milestones: {len(prs)} PR(s) merged since {base[:9]}: {from_ledger} in the PR queue "
          f"ledger (SYSQDONE), {len(prs) - from_ledger} from git's merge log only")
    print(f"  ledger read: {ledger_src}; PR links: {'commit messages + queue notes' if offline else 'gh PR bodies + commit messages + queue notes'}")
    print(f"  units: {len(units)} -- milestone {count['milestone']}, notable {count['notable']}, "
          f"routine {count['routine']}")
    for u in bad:
        need = "News" + (" + home card" if u.needs_card and not u.cards else "") if not u.news else "home card"
        print(f"  UNCOVERED {u.klass:9s} {u.key:7s} needs {need}: {u.title[:70]}  [{u.why[:60]}]")
    for r in pend:
        print(f"  PENDING matrix row {r['route']}: {r['pending'][:110]}")
    for r in pages:
        print(f"  PENDING page {r['route']} (reconciled {r['reconciled']}): {' '.join(r['topics'])} "
              f"<- {' '.join(r['units'])[:80]}")
    if bad or pend or pages:
        print(f"milestones: FAIL -- {len(bad)} unit(s) uncovered, {len(pend)} matrix row(s) pending, "
              f"{len(pages)} hand-kept page(s) to review. "
              f"Drafts: {out / 'drafts.json'}")
        return 1
    print("milestones: PASS -- every milestone and notable unit reached the site")
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=Path, default=ROOT)
    ap.add_argument("--base", required=True, help="engine commit of the last full-stack push")
    ap.add_argument("--site-root", type=Path, help="site worktree: checks the derived artifacts")
    ap.add_argument("--out", type=Path, help="report folder (default <root>/tmp/milestones)")
    ap.add_argument("--repo", default=DEFAULT_REPO)
    ap.add_argument("--offline", action="store_true", help="no gh: links from commit messages and queue notes")
    ap.add_argument("--exe", default="dottalkpp/bin/dottalkpp.exe", help="engine for the ledger read")
    ap.add_argument("--queue-log", type=Path, help="SYSQDONE_LOG_v1.csv (default: the main clone's)")
    a = ap.parse_args(argv)
    root = a.root.resolve()
    exe = Path(a.exe) if Path(a.exe).is_absolute() else root / a.exe
    try:
        return run(root, a.base, site=a.site_root.resolve() if a.site_root else None,
                   out=(a.out or root / "tmp" / "milestones"), repo=a.repo, offline=a.offline,
                   exe=exe, queue_log=a.queue_log)
    except (OSError, RuntimeError, ValueError, KeyError) as e:
        print(f"milestones: ERROR -- {e}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
