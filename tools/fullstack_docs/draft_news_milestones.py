#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: keeping the site's News working log current -- drafts candidate milestones
#       from release tags, intake-queue status changes and board hand-offs; appends
#       only owner-approved, anchored entries to the accomplishments ledger;
#       reports when News has fallen behind
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
# entry: python tools/fullstack_docs/draft_news_milestones.py --help
# invoked_by: manual, full-stack documentation run
"""draft_news_milestones.py -- keep /news current without publishing raw commits.

WHY (owner, 2026-12-10). /news is assembled from two hand-kept feeds in the site
tree: the working log (content/news/milestones.json) and the announcement posts
(content/news/announcements/*.mdx). Nothing watched them. Between 2026-09-25 and
2026-12-07 the working log took no entry while 500-odd commits and ten release
tags went by, and the matrix could not say so because it never saw the page.

WHAT IT DOES. Three modes, none of which publishes anything:

  draft    (default) Read the evidence newer than the newest ledger entry
           and write a review file of CANDIDATE milestones, every one with
           "approve": false, to tmp/news_drafts/ (gitignored). Evidence:
             - release tags (git for-each-ref), grouped so the -lmdb / -nolmdb
               flavors of one release are one candidate;
             - intake-queue rows (docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md)
               whose Status cell changed in a commit since then, read from git
               history so each change carries the date it was committed; a
               change to a "landed" status is a candidate, any other is context;
             - board.worklog HANDOFF threads opened since then, through
               tools/bbs/handoff_status.py (the engine reads the BBS store);
               context only. --no-board skips the engine run.
           Draft titles and summaries are mechanical. They are a starting point
           for the owner or an AI to rewrite in the house voice, not copy.

  approve  --approve FILE: append every candidate marked "approve": true to the
           accomplishments ledger (the SYSACCOMP / SYSACCANCH import CSVs, see
           accomplishments.py), then reseed the tables, check every anchor and
           re-export the JSON the site derives from. Nothing is committed.
           Enforces: date/title/summary required, at least one anchor (the
           evidence the draft found, which the reviewer may edit), href must be
           a page the site has, and no internal lane numbers (AIF-/OI-/R-nnn) or
           source paths in the text -- those belong in the anchors, not the page.
           Changed 2026-12-10 (owner rulings): approve used to write the site's
           milestones.json and drop the evidence; the anchors are now kept.

  check    --check: list the release tags and landed intake changes newer than
           the newest ledger entry. Exit 3 if there are any (advisory, like
           handoff_status.py), 0 if News is current, 2 on error.

The site's matrix row for /news names this tool as its generator and this check
as its stale trigger (website_content_manifest.yaml app_routes).
"""
from __future__ import annotations

import argparse
import datetime as dt
import importlib.util
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
QUEUE = "docs/ai-friendly/AI_INTERACTION_INTAKE_QUEUE_V1.md"
DRAFT_DIR = ROOT / "tmp" / "news_drafts"

# A status that says the work landed. Anything else (CLAIMED, SCOPING, PLAN ONLY,
# PROPOSAL ...) is context: worth a line in the draft, not a milestone of its own.
LANDED = re.compile(
    r"runtime-proven|complete|completed|released|shipped|landed|committed|accepted|"
    r"green|\bpass\b|\bdone\b|closed|built and tested|installed",
    re.IGNORECASE,
)
NOT_LANDED = re.compile(r"nothing is built|not built|not started|plan only|not implemented",
                        re.IGNORECASE)
FLAVOR_SUFFIX = re.compile(r"-(?:no)?lmdb$")
INTERNAL_ID = re.compile(r"\b(?:AIF|OI|DEV|MDO|PIP)-\d+\b|\bR\d{3}\b")
SOURCE_PATH = re.compile(r"\b[\w.-]+/[\w./-]+\.(?:cpp|hpp|h|py|ps1|mjs|ts|tsx|yaml|yml|json|md|dts)\b")


# --------------------------------------------------------------------------
# Ledger
# --------------------------------------------------------------------------
def _ledger():
    spec = importlib.util.spec_from_file_location("accomplishments", HERE / "accomplishments.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def newest_date(engine: Path) -> str:
    return _ledger().newest_date(engine)


def slug(title: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")[:40].rstrip("-")


def site_routes(site: Path) -> set[str]:
    """Every href a milestone may point at: content pages and static app pages."""
    routes = {"/"}
    content = site / "content"
    for p in content.rglob("*.mdx"):
        routes.add("/" + p.relative_to(content).as_posix()[:-4])
    app = site / "app"
    for p in app.rglob("page.tsx") if app.is_dir() else []:
        parts = p.parent.relative_to(app).parts
        if any(s.startswith("[") for s in parts):
            continue
        routes.add("/" + "/".join(s for s in parts if not s.startswith("(")))
    return {r.rstrip("/") or "/" for r in routes}


# --------------------------------------------------------------------------
# Evidence
# --------------------------------------------------------------------------
def _git(engine: Path, *args: str) -> str:
    return subprocess.run(["git", "--no-optional-locks", "-C", str(engine), *args],
                          capture_output=True, text=True, encoding="utf-8", check=True).stdout


def tag_evidence(engine: Path, since: str) -> list[dict]:
    """Release tags created after `since`, one group per release (flavors merged)."""
    out = _git(engine, "for-each-ref", "refs/tags", "--sort=creatordate",
               "--format=%(creatordate:short)%09%(refname:short)%09%(contents:subject)")
    groups: dict[str, dict] = {}
    for line in out.splitlines():
        parts = line.split("\t")
        if len(parts) < 2:
            continue
        date, name = parts[0], parts[1]
        subject = parts[2] if len(parts) > 2 else ""
        if date <= since:
            continue
        key = FLAVOR_SUFFIX.sub("", name)
        g = groups.setdefault(key, {"kind": "tag", "key": key, "date": date, "tags": [], "subjects": []})
        g["date"] = max(g["date"], date)
        g["tags"].append(name)
        if subject and subject not in g["subjects"] and subject != name:
            g["subjects"].append(subject)
    return sorted(groups.values(), key=lambda g: (g["date"], g["key"]))


def _queue_rows(text: str) -> dict[str, list[str]]:
    rows: dict[str, list[str]] = {}
    for line in text.splitlines():
        if line.startswith("| AIF-"):
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if len(cells) >= 6:
                rows[cells[0]] = cells
    return rows


def intake_evidence(engine: Path, since: str) -> list[dict]:
    """Intake rows whose Status cell changed in a commit dated after `since`.

    Read from git history rather than the file, because the Status cell carries
    no date of its own: the commit that changed it does.
    """
    log = _git(engine, "log", f"--since={since} 23:59:59", "--reverse",
               "--format=%H %ad", "--date=short", "--", QUEUE)
    commits = [ln.split() for ln in log.splitlines() if ln.strip()]
    if not commits:
        return []
    first = commits[0][0]
    try:
        prev = _queue_rows(_git(engine, "show", f"{first}^:{QUEUE}"))
    except subprocess.CalledProcessError:
        prev = {}
    latest: dict[str, dict] = {}
    for sha, date in commits:
        cur = _queue_rows(_git(engine, "show", f"{sha}:{QUEUE}"))
        for aif, cells in cur.items():
            old = prev.get(aif)
            if old is not None and old[5] == cells[5]:
                continue
            e = latest.setdefault(aif, {"kind": "intake", "key": aif, "first_status": old[5] if old else "(new row)"})
            e.update({"date": date, "commit": sha[:9], "status": cells[5],
                      "source": cells[1], "route": cells[3]})
        prev = cur
    out = []
    for e in latest.values():
        status = e["status"]
        e["landed"] = bool(LANDED.search(status)) and not NOT_LANDED.search(status)
        out.append(e)
    return sorted(out, key=lambda e: (e["date"], e["key"]))


def board_evidence(engine: Path, since: str) -> tuple[list[dict], str]:
    """board.worklog HANDOFF threads opened after `since` (context only)."""
    spec = importlib.util.spec_from_file_location("handoff_status", engine / "tools" / "bbs" / "handoff_status.py")
    if spec is None or spec.loader is None:
        return [], "tools/bbs/handoff_status.py not found"
    hs = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(hs)
    exe = engine / "dottalkpp" / "bin" / "dottalkpp.exe"
    if not exe.exists():
        exe = engine / "dottalkpp" / "bin" / "dottalkpp"
    if not exe.exists():
        return [], f"no staged engine binary under {engine / 'dottalkpp' / 'bin'}"
    try:
        text = hs.run_engine(engine, exe, engine / "dottalkpp" / "data" / "tmp" / "coordination")
        rows = hs.build(hs.parse(text), 24.0, "board.worklog", dt.datetime.now().timestamp())
    except Exception as exc:  # the board is context; its absence must not stop a draft
        return [], f"engine read failed: {exc}"
    picked = [{"kind": "handoff", "key": r["LANE"], "date": r["OPENED_UTC"][:10],
               "subject": r["SUBJECT"], "state": r["STATE"], "to": r["TO"]}
              for r in rows if r["OPENED_UTC"][:10] > since]
    return sorted(picked, key=lambda e: e["date"]), ""


# --------------------------------------------------------------------------
# Draft
# --------------------------------------------------------------------------
def _clip(s: str, n: int = 220) -> str:
    s = re.sub(r"[*`]", "", s).strip()
    return s if len(s) <= n else s[: n - 3].rstrip() + "..."


def candidates(tags: list[dict], intake: list[dict]) -> list[dict]:
    out = []
    for g in tags:
        what = "; ".join(g["subjects"]) or "release tag"
        out.append({
            "approve": False, "date": g["date"],
            "title": f"DRAFT -- release {g['key']}",
            "summary": f"DRAFT -- rewrite before approving. Tagged: {', '.join(g['tags'])}. {_clip(what)}",
            "href": "/downloads", "tag": "release", "state": "runtime_observed",
            "anchors": [{"akind": "tag", "repo": "ccode", "ref": t, "shown": True} for t in g["tags"]],
            "evidence": {"tags": g["tags"], "subjects": g["subjects"]},
        })
    for e in intake:
        if not e["landed"]:
            continue
        out.append({
            "approve": False, "date": e["date"],
            "title": f"DRAFT -- {_clip(e['source'], 90)}",
            "summary": f"DRAFT -- rewrite before approving (no lane numbers on the page). "
                       f"Status now: {_clip(e['status'])}",
            "tag": "engine", "state": "source_defined",
            "anchors": [{"akind": "commit", "repo": "ccode", "ref": e["commit"][:9], "shown": True,
                         "note": "the commit that changed the status; replace it with the commit that did the work"}],
            "evidence": {"intake_row": e["key"], "commit": e["commit"],
                         "status_before": _clip(e["first_status"]), "status_now": _clip(e["status"], 400),
                         "route": _clip(e["route"], 300)},
        })
    return sorted(out, key=lambda c: c["date"])


def render_md(since: str, cands: list[dict], intake: list[dict], board: list[dict], board_note: str) -> str:
    lines = [
        f"# News draft -- evidence after {since}",
        "",
        "Candidates are in the JSON beside this file, every one `\"approve\": false`.",
        "Rewrite the title and summary in the house voice (say what was demonstrated;",
        "no lane numbers or source paths), check each `anchors` entry (a commit, tag or",
        "regression spec a reader can verify; at least one), set `\"approve\": true` on",
        "the ones to keep, then run `draft_news_milestones.py --approve <json> --site-root <site>`.",
        "",
        f"## Candidates ({len(cands)})",
        "",
    ]
    for c in cands:
        lines.append(f"- {c['date']} [{c.get('tag', '')}] {c['title']}")
    ctx = [e for e in intake if not e["landed"]]
    lines += ["", f"## Context: other intake status changes ({len(ctx)})", ""]
    for e in ctx:
        lines.append(f"- {e['date']} {e['key']}: {_clip(e['first_status'], 80)} -> {_clip(e['status'], 120)}")
    lines += ["", f"## Context: board.worklog hand-offs ({len(board)})", ""]
    if board_note:
        lines.append(f"- not read: {board_note}")
    for b in board:
        lines.append(f"- {b['date']} {b['state']} {_clip(b['subject'], 140)}")
    return "\n".join(lines) + "\n"


# --------------------------------------------------------------------------
# Approve
# --------------------------------------------------------------------------
def validate_entry(c: dict, routes: set[str], states: set[str] | None = None) -> list[str]:
    where = f"{c.get('date', '?')} {str(c.get('title', '?'))[:50]}"
    problems = []
    for key in ("date", "title", "summary"):
        if not isinstance(c.get(key), str) or not c[key].strip():
            problems.append(f"{where}: missing {key}")
    if isinstance(c.get("date"), str) and not re.fullmatch(r"\d{4}-\d{2}-\d{2}", c["date"]):
        problems.append(f"{where}: date must be YYYY-MM-DD")
    text = f"{c.get('title', '')} {c.get('summary', '')}"
    if "DRAFT" in text:
        problems.append(f"{where}: still carries DRAFT text; rewrite it first")
    for m in INTERNAL_ID.findall(text):
        problems.append(f"{where}: internal id {m} in the text")
    for m in SOURCE_PATH.findall(text):
        problems.append(f"{where}: source path {m} in the text")
    href = c.get("href")
    if href is not None:
        if not isinstance(href, str) or (href.rstrip("/") or "/") not in routes:
            problems.append(f"{where}: href {href!r} is not a page on this site")
    L = _ledger()
    kind = c.get("tag", "")
    if kind not in L.KINDS:
        problems.append(f"{where}: tag {kind!r} is not a ledger kind {sorted(L.KINDS)}")
    if states is not None and c.get("state") not in states:
        problems.append(f"{where}: state {c.get('state')!r} is not a proofs.yaml proof state")
    anchors = c.get("anchors")
    if not isinstance(anchors, list) or not anchors:
        problems.append(f"{where}: no anchors; every entry needs a commit, tag or spec a reader can check")
    else:
        for a in anchors:
            if not isinstance(a, dict) or a.get("akind") not in L.AKINDS or not a.get("ref"):
                problems.append(f"{where}: anchor {a!r} needs akind in {sorted(L.AKINDS)} and a ref")
            elif a["akind"] in ("commit", "tag") and a.get("repo") not in L.REPOS:
                problems.append(f"{where}: anchor {a['ref']} needs repo in {sorted(L.REPOS)}")
    return problems


def to_rows(c: dict) -> tuple[dict, list[dict]]:
    acc_id = f"acc.{c['date'].replace('-', '')}.{slug(c['title'])}"
    entry = {"ACC_ID": acc_id, "ACC_DATE": c["date"].replace("-", ""), "KIND": c["tag"],
             "STATE": c["state"], "TITLE": c["title"], "HREF": c.get("href") or "",
             "WRITEUP": c.get("writeup") or "", "NOTE": c.get("note") or "", "VIEWS": "log",
             "SUMMARY": c["summary"]}
    anchors = [{"ACC_ID": acc_id, "AKIND": a["akind"],
                "REPO": a.get("repo", "") if a["akind"] in ("commit", "tag") else "",
                "REF": a["ref"], "SHOWN": "T" if a.get("shown", True) else "F",
                "NOTE": a.get("note", "")} for a in c["anchors"]]
    return entry, anchors


def approve(engine: Path, site: Path, draft: Path, dry_run: bool,
            exe: Path | None = None, reseed: bool = True) -> int:
    cands = json.loads(draft.read_text(encoding="utf-8")).get("candidates", [])
    chosen = [c for c in cands if c.get("approve") is True]
    if not chosen:
        print("draft_news_milestones: nothing marked \"approve\": true; ledger unchanged")
        return 0
    L = _ledger()
    states, _ = L.proof_vocab(engine)
    routes = site_routes(site)
    problems = [p for c in chosen for p in validate_entry(c, routes, states)]
    if problems:
        print("draft_news_milestones: refusing to append --")
        for p in problems:
            print(f"  - {p}")
        return 2
    rows = [to_rows(c) for c in chosen]
    ledger = L.read_csv(engine / L.SCRIPTS_REL / L.ACC_CSV, L.ACC_COLS)
    have_ids = {r["ACC_ID"] for r in ledger}
    have_dt = {(r["ACC_DATE"], r["TITLE"]) for r in ledger}
    dupes = [e for e, _ in rows if e["ACC_ID"] in have_ids or (e["ACC_DATE"], e["TITLE"]) in have_dt]
    if dupes:
        print("draft_news_milestones: refusing to append --")
        for e in dupes:
            print(f"  - {e['ACC_ID']}: already in the ledger")
        return 2
    n = len(rows)
    if dry_run:
        print(f"draft_news_milestones: would append {n} entr{'y' if n == 1 else 'ies'} to the ledger")
        return 0
    L.append(engine, [e for e, _ in rows], [a for _, aa in rows for a in aa])
    print(f"draft_news_milestones: appended {n} to {L.SCRIPTS_REL / L.ACC_CSV} (working tree only)")
    if not reseed:
        return 0
    for mode in ("seed", "check", "export"):
        argv = [mode, "--root", str(engine), "--site-root", str(site)] if mode == "check" \
            else [mode, "--root", str(engine)]
        if exe is not None:
            argv += ["--exe", str(exe)]
        rc = L.main(argv)
        if rc != 0:
            print(f"draft_news_milestones: accomplishments.py {mode} exited {rc}; the CSVs are appended, fix and rerun")
            return rc
    print("  next: in the site, npm run derive:accomplishments (copies the export)")
    return 0


# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", type=Path, help="site checkout (required with --approve)")
    ap.add_argument("--engine-root", type=Path, default=ROOT)
    ap.add_argument("--since", help="YYYY-MM-DD; default the newest ledger date")
    ap.add_argument("--out", type=Path, default=DRAFT_DIR)
    ap.add_argument("--no-board", action="store_true", help="skip the BBS read (no engine run)")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--approve", type=Path, metavar="DRAFT_JSON")
    ap.add_argument("--dry-run", action="store_true", help="with --approve: validate, write nothing")
    ap.add_argument("--no-reseed", action="store_true", help="with --approve: append the CSVs only")
    ap.add_argument("--exe", type=Path, help="engine for the reseed (default accomplishments.py's)")
    a = ap.parse_args(argv)

    engine = a.engine_root.resolve()
    try:
        if a.approve:
            if not a.site_root:
                ap.error("--approve needs --site-root (hrefs are checked against its pages)")
            return approve(engine, a.site_root.resolve(), a.approve, a.dry_run, a.exe, not a.no_reseed)
        since = a.since or newest_date(engine)
        tags = tag_evidence(engine, since)
        intake = intake_evidence(engine, since)
        if a.check:
            landed = [e for e in intake if e["landed"]]
            if not tags and not landed:
                print(f"news-freshness: CURRENT -- nothing tagged or landed after {since}")
                return 0
            print(f"news-freshness: BEHIND -- newest ledger entry is {since}; since then "
                  f"{len(tags)} release(s) and {len(landed)} landed intake change(s):")
            for g in tags:
                print(f"  - {g['date']} release {g['key']} ({', '.join(g['tags'])})")
            for e in landed:
                print(f"  - {e['date']} {e['key']}: {_clip(e['status'], 100)}")
            print("  draft candidates: python tools/fullstack_docs/draft_news_milestones.py")
            return 3
        board, note = ([], "skipped (--no-board)") if a.no_board else board_evidence(engine, since)
        cands = candidates(tags, intake)
        a.out.mkdir(parents=True, exist_ok=True)
        stamp = dt.date.today().isoformat()
        jpath = a.out / f"news_draft_{stamp}.json"
        mpath = a.out / f"news_draft_{stamp}.md"
        jpath.write_text(json.dumps({"since": since, "candidates": cands,
                                     "context": {"intake": [e for e in intake if not e["landed"]],
                                                 "board": board, "board_note": note}},
                                    indent=2, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
        mpath.write_text(render_md(since, cands, intake, board, note), encoding="utf-8", newline="\n")
        print(f"draft_news_milestones: {len(cands)} candidate(s) after {since} -> {jpath}")
        print(f"  review: {mpath}")
        return 0
    except (subprocess.CalledProcessError, OSError, ValueError) as exc:
        print(f"draft_news_milestones: ERROR -- {exc}")
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
