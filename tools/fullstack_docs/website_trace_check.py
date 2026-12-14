#!/usr/bin/env python3
"""Trace every website menu item and home-page card back to the manual (report mode).

Full-stack documentation run 2, site stage: "website cards and menu items should trace
back through manual generation" (owner, 2026-12-13). This lists every entry in the site's
config/nav.ts (primaryNav, moreNav, localOnlyNav) and every href on the home page
(app/page.tsx), and looks each route up in:

  1. the website section matrix  tools/fullstack_docs/website_section_matrix_v1.csv
     (column `route`), and
  2. the manual anchor map       docs/manuals/anchors/manual_generation_anchor_map_v1.csv
     (an `evidence_paths` entry x64base-site/content/<route>.mdx, or
     x64base-site/app/<route>/page.tsx for a page written as code).

A route found in either is TRACED; one found in neither is UNMATCHED. External links and
static artifacts under public/ (such as /AI/index.html) are listed apart, as EXTERNAL or
STATIC, since neither has a content page to trace. Report mode: the exit code is 0 unless
the inputs cannot be read (2). A later run may make UNMATCHED fail.

--route ROUTE (repeatable) adds a page that is not a menu item or home-page link, so a
new or changed content page can be checked the same way (source "route"). Added
2026-12-14 for /docs/labtalk/lms-connectors, which is reached from the LabTalk overview.

Reads only. Usage:
    python tools/fullstack_docs/website_trace_check.py --site-root <x64base-site> [--json OUT]
        [--route /docs/labtalk/lms-connectors ...]
"""

from __future__ import annotations

import argparse
import csv
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MATRIX = ROOT / "tools" / "fullstack_docs" / "website_section_matrix_v1.csv"
ANCHORS = ROOT / "docs" / "manuals" / "anchors" / "manual_generation_anchor_map_v1.csv"

NAV_LIST = re.compile(r"export const (\w+): NavItem\[\] = \[(.*?)\n\];", re.S)
NAV_ITEM = re.compile(r'\{\s*label:\s*"([^"]+)",\s*href:\s*"([^"]+)"')
# page.tsx: an object with title:/label: near href:, or a JSX href="..."
OBJ_HREF = re.compile(r'(?:title|label):\s*"([^"]+)"[^{}]*?href:\s*"([^"]+)"', re.S)
ANY_HREF = re.compile(r'href(?:=|:\s*)"([^"]+)"')


def norm(href: str) -> str:
    h = href.split("#", 1)[0].split("?", 1)[0]
    h = re.sub(r"/index\.html$", "", h)
    return h.strip("/")


def load_matrix() -> set[str]:
    with MATRIX.open(encoding="utf-8", newline="") as f:
        return {norm(r["route"]) for r in csv.DictReader(f)}


def load_anchors() -> dict[str, list[str]]:
    out: dict[str, list[str]] = {}
    with ANCHORS.open(encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            for p in (r.get("evidence_paths") or "").split(";"):
                # a content page, or (added 2026-12-14) a page written as code,
                # x64base-site/app/<route>/page.tsx, such as /schemas
                m = (re.match(r"\s*x64base-site/content/(.+?)\.mdx\s*$", p)
                     or re.match(r"\s*x64base-site/app/(.+?)/page\.tsx\s*$", p))
                if m:
                    route = norm(re.sub(r"/index$", "", m.group(1)))
                    out.setdefault(route, []).append(r["anchor_id"])
    return out


def entries(site: Path) -> list[dict]:
    rows: list[dict] = []
    nav = (site / "config" / "nav.ts").read_text(encoding="utf-8")
    for name, body in NAV_LIST.findall(nav):
        for label, href in NAV_ITEM.findall(body):
            rows.append({"source": f"nav.ts:{name}", "label": label, "href": href})
    page = (site / "app" / "page.tsx").read_text(encoding="utf-8")
    seen = set()
    for label, href in OBJ_HREF.findall(page):
        seen.add(href)
        rows.append({"source": "page.tsx:card", "label": label, "href": href})
    for href in ANY_HREF.findall(page):
        if href not in seen:
            seen.add(href)
            rows.append({"source": "page.tsx:link", "label": "", "href": href})
    return rows


def classify(row: dict, site: Path, matrix: set[str], anchors: dict[str, list[str]]) -> dict:
    href = row["href"]
    route = norm(href)
    if re.match(r"https?://", href):
        return {**row, "route": route, "status": "EXTERNAL", "trace": ""}
    if (site / "public" / href.lstrip("/")).is_file():
        return {**row, "route": route, "status": "STATIC", "trace": "public/" + href.lstrip("/")}
    hits = []
    if route in matrix:
        hits.append("section matrix")
    if route in anchors:
        hits.append("anchors " + ", ".join(anchors[route]))
    return {**row, "route": route, "status": "TRACED" if hits else "UNMATCHED",
            "trace": "; ".join(hits)}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--site-root", required=True, help="the x64base-site checkout")
    ap.add_argument("--json", default="", help="write the rows as JSON here")
    ap.add_argument("--route", action="append", default=[],
                    help="also trace this route (repeatable), e.g. a page reached only "
                         "from another page")
    a = ap.parse_args(argv)
    site = Path(a.site_root)
    try:
        matrix, anchors, rows = load_matrix(), load_anchors(), entries(site)
        rows += [{"source": "route", "label": "", "href": r} for r in a.route]
    except OSError as e:
        print(f"website-trace: could not read inputs: {e}", file=sys.stderr)
        return 2
    out = [classify(r, site, matrix, anchors) for r in rows]
    counts: dict[str, int] = {}
    for r in out:
        counts[r["status"]] = counts.get(r["status"], 0) + 1
    print("website-trace: REPORT -- %d entries; %s" % (
        len(out), ", ".join(f"{k} {v}" for k, v in sorted(counts.items()))))
    for r in out:
        if r["status"] == "UNMATCHED":
            print(f"  [UNMATCHED] {r['source']:18s} {r['label'] or '-':28s} {r['href']}")
        elif r["source"] == "route":
            print(f"  [{r['status']}] route {r['href']}: {r['trace']}")
    if a.json:
        Path(a.json).write_text(json.dumps({"counts": counts, "rows": out}, indent=2),
                                encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
