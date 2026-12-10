#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: keeping the site's News working log current -- drafts candidate milestones
#       from release tags, intake-queue status changes and board hand-offs; appends
#       only owner-approved entries; reports when News has fallen behind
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

  draft    (default) Read the evidence newer than the newest working-log entry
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
           site's milestones.json (the site WORKING TREE; nothing is committed).
           Enforces the feed's own rules: date/title/summary required, href must
           be a page the site has, and no internal lane numbers (AIF-/OI-/R-nnn)
           or source paths in the text -- the feed's $comment says those belong
           in the working record, not on the page.

  check    --check: list the release tags and landed intake changes newer than
           the newest working-log entry. Exit 3 if there are any (advisory, like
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
FEED_REL = Path("content") / "news" / "milestones.json"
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
# Feed
# --------------------------------------------------------------------------
def load_feed(site: Path) -> dict:
    return json.loads((site / FEED_REL).read_text(encoding="utf-8"))


def newest_date(feed: dict) -> str:
    dates = [i.get("date", "") for i in feed.get("items", []) if isinstance(i, dict)]
    dates = [d for d in dates if re.fullmatch(r"\d{4}-\d{2}-\d{2}", d or "")]
    if not dates:
        raise SystemExit("draft_news_milestones: the working log has no dated entry")
    return max(dates)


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
            "href": "/downloads", "tag": "release",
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
            "tag": "engine",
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
        "no lane numbers or source paths), set `\"approve\": true` on the ones to keep,",
        "then run `draft_news_milestones.py --approve <json> --site-root <site>`.",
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
def validate_entry(c: dict, routes: set[str]) -> list[str]:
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
    if "tag" in c and not isinstance(c["tag"], str):
        problems.append(f"{where}: tag must be a string")
    return problems


def approve(site: Path, draft: Path, dry_run: bool) -> int:
    cands = json.loads(draft.read_text(encoding="utf-8")).get("candidates", [])
    chosen = [c for c in cands if c.get("approve") is True]
    if not chosen:
        print("draft_news_milestones: nothing marked \"approve\": true; feed unchanged")
        return 0
    routes = site_routes(site)
    problems = [p for c in chosen for p in validate_entry(c, routes)]
    feed = load_feed(site)
    have = {(i.get("date"), i.get("title")) for i in feed["items"]}
    dupes = [c for c in chosen if (c["date"], c["title"]) in have]
    problems += [f"{c['date']} {c['title'][:50]}: already in the feed" for c in dupes]
    if problems:
        print("draft_news_milestones: refusing to append --")
        for p in problems:
            print(f"  - {p}")
        return 2
    keep = ("date", "title", "summary", "href", "tag")
    new = [{k: c[k] for k in keep if k in c and c[k] not in (None, "")} for c in chosen]
    feed["items"] = sorted(feed["items"] + new, key=lambda i: i["date"], reverse=True)
    rendered = json.dumps(feed, indent=2, ensure_ascii=False) + "\n"
    if dry_run:
        print(f"draft_news_milestones: would append {len(new)} entr{'y' if len(new) == 1 else 'ies'} "
              f"to {site / FEED_REL}")
        return 0
    (site / FEED_REL).write_text(rendered, encoding="utf-8", newline="\n")
    print(f"draft_news_milestones: appended {len(new)} to {site / FEED_REL} (working tree only)")
    return 0


# --------------------------------------------------------------------------
def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", required=True, type=Path)
    ap.add_argument("--engine-root", type=Path, default=ROOT)
    ap.add_argument("--since", help="YYYY-MM-DD; default the newest working-log date")
    ap.add_argument("--out", type=Path, default=DRAFT_DIR)
    ap.add_argument("--no-board", action="store_true", help="skip the BBS read (no engine run)")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--approve", type=Path, metavar="DRAFT_JSON")
    ap.add_argument("--dry-run", action="store_true", help="with --approve: validate, write nothing")
    a = ap.parse_args(argv)

    site, engine = a.site_root.resolve(), a.engine_root.resolve()
    try:
        if a.approve:
            return approve(site, a.approve, a.dry_run)
        since = a.since or newest_date(load_feed(site))
        tags = tag_evidence(engine, since)
        intake = intake_evidence(engine, since)
        if a.check:
            landed = [e for e in intake if e["landed"]]
            if not tags and not landed:
                print(f"news-freshness: CURRENT -- nothing tagged or landed after {since}")
                return 0
            print(f"news-freshness: BEHIND -- newest working-log entry is {since}; since then "
                  f"{len(tags)} release(s) and {len(landed)} landed intake change(s):")
            for g in tags:
                print(f"  - {g['date']} release {g['key']} ({', '.join(g['tags'])})")
            for e in landed:
                print(f"  - {e['date']} {e['key']}: {_clip(e['status'], 100)}")
            print("  draft candidates: python tools/fullstack_docs/draft_news_milestones.py --site-root <site>")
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
