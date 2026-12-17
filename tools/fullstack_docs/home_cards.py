#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the website home page's "new in x64base" cards and their menu entries,
#       derived from the manual anchor map and the developer-manual chapters
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
# entry: python tools/fullstack_docs/home_cards.py export
# invoked_by: run_fullstack_docs.py (site stage, through the site's derive script), manual
"""home_cards.py -- the home page cards come from the manual, not from a hand edit.

WHY (owner, 2026-12-17, run 3): "I go to localhost:3000 main page and no card
about the client/server? and all of the rest of our improvements". The home
page's cards were typed into app/page.tsx and nothing tied them to the engine.

WHERE A CARD COMES FROM. docs/manuals/anchors/home_cards_v1.csv picks which
anchor rows have a card (the only hand-kept part: putting an item on the home
page is the owner's call, and the row says when it was made). Everything a card
SHOWS is derived:
  - the anchor row in manual_generation_anchor_map_v1.csv must exist (its layer
    label is the card's kicker, its state the card's maturity);
  - its chapter (chapter_file) must be registered in the manual assembly
    manifest, so the chapter is in the published manual;
  - the chapter's H1 (less its "DEV-nn " prefix) is the card's title, the
    `summary:` line of its yaml block is the card's text (one sentence, at most
    200 characters, plain ASCII);
  - the card links to that chapter's heading in the staged manual HTML, using
    the assembler's own heading_id(), so the link is the id the render emits.

  export   write labtalk/registries/home_cards_v1.json (the site's
           scripts/derive-home-cards-authority.mjs carries it across, and
           check_site_artifacts.py checks the copy against this tree)
  check    the same, compare only: exit 1 if a rule fails or the export drifted

The milestones gate (milestones.py) reads the selection to decide which merged
work already has a card.
"""
from __future__ import annotations

import argparse
import csv
import importlib.util
import json
import re
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SELECTION_REL = Path("docs") / "manuals" / "anchors" / "home_cards_v1.csv"
ANCHOR_MAP_REL = Path("docs") / "manuals" / "anchors" / "manual_generation_anchor_map_v1.csv"
MANIFEST_REL = Path("tools") / "manualgen" / "manual_assembly_manifest.yaml"
EXPORT_REL = Path("labtalk") / "registries" / "home_cards_v1.json"
MANUAL_HREF = "/downloads/current/developer-manual-latest.html"
SEL_COLS = ["anchor_id", "order", "menu_label", "chapter_file", "chosen"]
SUMMARY_MAX = 200
H1 = re.compile(r"^#\s+(.+?)\s*$")
SUMMARY = re.compile(r'^summary:\s*"?(.*?)"?\s*$')
PAGE_ID = re.compile(r"^page_id:\s*(\S+)\s*$")
DEV_PREFIX = re.compile(r"^DEV-\d+\s+")


def _heading_id():
    spec = importlib.util.spec_from_file_location(
        "assemble_manual", ROOT / "tools" / "manualgen" / "assemble_manual.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod.heading_id


def read_csv(path: Path) -> list[dict]:
    with path.open(encoding="utf-8", newline="") as fh:
        return list(csv.DictReader(fh))


def chapter_facts(path: Path) -> dict:
    lines = path.read_text(encoding="utf-8").splitlines()
    facts = {"h1": "", "summary": "", "page_id": ""}
    for ln in lines:
        if not facts["h1"] and (m := H1.match(ln)):
            facts["h1"] = m.group(1)
        elif not facts["summary"] and (m := SUMMARY.match(ln)):
            facts["summary"] = m.group(1)
        elif not facts["page_id"] and (m := PAGE_ID.match(ln)):
            facts["page_id"] = m.group(1)
        if all(facts.values()):
            break
    return facts


def build(root: Path) -> tuple[dict, list[str]]:
    problems: list[str] = []
    sel_path = root / SELECTION_REL
    with sel_path.open(encoding="ascii", newline="") as fh:
        r = csv.DictReader(fh)
        if r.fieldnames != SEL_COLS:
            return {}, [f"{SELECTION_REL}: header {r.fieldnames} != {SEL_COLS}"]
        sel = list(r)
    amap = {row["anchor_id"]: row for row in read_csv(root / ANCHOR_MAP_REL)}
    manifest = (root / MANIFEST_REL).read_text(encoding="utf-8")
    heading_id = _heading_id()
    cards, seen = [], set()
    for s in sel:
        aid, chap = s["anchor_id"].strip(), s["chapter_file"].strip()
        where = f"{SELECTION_REL.as_posix()} {aid}"
        if aid in seen:
            problems.append(f"{where}: listed twice")
        seen.add(aid)
        row = amap.get(aid)
        if not row:
            problems.append(f"{where}: no such row in {ANCHOR_MAP_REL.as_posix()}")
            continue
        cpath = root / chap
        if not cpath.is_file():
            problems.append(f"{where}: chapter {chap} does not exist")
            continue
        if f"source_file: {chap}" not in manifest:
            problems.append(f"{where}: chapter {chap} is not in {MANIFEST_REL.as_posix()} "
                            "(not in the published manual)")
        f = chapter_facts(cpath)
        if not f["h1"]:
            problems.append(f"{where}: {chap} has no H1")
        summ = f["summary"]
        if not summ:
            problems.append(f"{where}: {chap} has no `summary:` line in its yaml block")
        elif len(summ) > SUMMARY_MAX or not summ.isascii():
            problems.append(f"{where}: summary must be plain ASCII, at most {SUMMARY_MAX} characters")
        if not (s.get("menu_label") or "").strip():
            problems.append(f"{where}: menu_label is blank")
        try:
            order = int(s["order"])
        except ValueError:
            problems.append(f"{where}: order {s['order']!r} is not a number")
            order = 0
        cards.append({
            "anchor_id": aid, "order": order, "menu_label": s["menu_label"].strip(),
            "title": DEV_PREFIX.sub("", f["h1"]), "summary": summ, "chapter": f["page_id"],
            "heading": f["h1"], "href": f"{MANUAL_HREF}#{heading_id(f['h1'])}",
            "kicker": row.get("layer_label", ""), "state": row.get("state", ""),
            "chosen": s.get("chosen", "").strip(),
        })
    cards.sort(key=lambda c: (c["order"], c["anchor_id"]))
    doc = {
        "schema": "x64base.home_cards.v1",
        "note": "GENERATED by tools/fullstack_docs/home_cards.py from "
                f"{SELECTION_REL.as_posix()}, the anchor map and the chapters. Do not hand-edit.",
        "cards": cards,
    }
    return doc, problems


def render(doc: dict) -> str:
    return json.dumps(doc, indent=2, ensure_ascii=True) + "\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["export", "check"])
    ap.add_argument("--root", type=Path, default=ROOT)
    a = ap.parse_args(argv)
    root = a.root.resolve()
    doc, problems = build(root)
    for p in problems:
        print(f"home-cards: {p}")
    if problems:
        print(f"home-cards: FAIL -- {len(problems)} problem(s)")
        return 1
    out = root / EXPORT_REL
    want = render(doc)
    if a.mode == "check":
        have = out.read_text(encoding="utf-8") if out.exists() else ""
        if have != want:
            print(f"home-cards: DRIFT -- {EXPORT_REL.as_posix()} is not the export; run export")
            return 1
        print(f"home-cards: PASS -- {len(doc['cards'])} card(s), export current")
        return 0
    out.write_text(want, encoding="utf-8", newline="\n")
    print(f"home-cards: wrote {len(doc['cards'])} card(s) -> {EXPORT_REL.as_posix()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
