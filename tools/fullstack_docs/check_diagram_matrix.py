#!/usr/bin/env python3
"""check_diagram_matrix.py -- every promoted diagram has a free-tool source.

WHY THIS EXISTS
    Owner rule, 2026-12-09: "we develop where possible with the tools we are
    going to teach with -- everything we use is open source and free for
    students and developers". A diagram whose only form is a PNG or a JPG
    cannot be opened, studied or changed by a student with free tools, so it
    does not meet that rule however good it looks.

    The attachment matrix (docs/manuals/assets/diagrams/
    diagram_attachment_matrix_v1.csv) is the one index of diagrams: the manual
    assembler binds its promoted rows (assemble_manual.py, gen_diagrams) and
    its website columns say where the public site shows each one. Measured
    2026-12-09 before this check existed: 6 of its 12 rows named site files
    that had been moved to the legacy archive or removed, one promoted row had
    only storyboard PNG slides as its source, and nothing had noticed.

WHAT IT CHECKS (per row)
    columns     exactly FIELDS, in order                                 [malformed]
    ids         unique, non-empty                                        [malformed]
    status      review_status in REVIEW_STATES                           [malformed]
    kind        a promoted row's source_kind is a free-tool kind:
                  mermaid       .mmd, rendered by the free Mermaid CLI
                  hand-svg      .svg written as text; the file is its own source
                  svg-template  .svg rendered from templates/<name>.svg.in
                  drawio        .drawio (draw.io is Apache-2.0)
                `raster` is allowed only on a retired row, so the history stays
                readable without letting an image-only diagram be promoted.
    source      every source_asset_path exists, has the kind's extension, and
                an .svg is text with no embedded raster (<image> / data:image):
                a PNG wrapped in SVG is still a PNG.
    mermaid     a .mmd is bare Mermaid, not wrapped in a ``` markdown fence
                (the Mermaid CLI renders a fence only from a .md file).
    site        with --site: every site_asset_path exists in the site tree, a
                row with website_targets names a site asset, and each target
                page actually references one of the row's site assets. A
                target that does not show the diagram is the drift this check
                was written for.

USAGE
    python tools/fullstack_docs/check_diagram_matrix.py
    python tools/fullstack_docs/check_diagram_matrix.py --site D:\\dev\\x64base-site

    Without --site the website columns are not checked; the line says so.

EXIT
    0 PASS, 1 findings, 2 malformed matrix. The verdict line starts with
    "diagram matrix:" so docpush_preflight.py can read it.
"""
from __future__ import annotations

import argparse
import csv
import glob
import os
import sys
from pathlib import Path

MATRIX_REL = Path("docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv")
FIELDS = ["diagram_id", "owner_lane", "source_asset_path", "source_kind",
          "manual_targets", "website_targets", "site_asset_path",
          "proof_level", "review_status", "notes"]
REVIEW_STATES = {"promoted", "candidate", "retired"}
FREE_KINDS = {
    "mermaid": (".mmd",),
    "hand-svg": (".svg",),
    "svg-template": (".svg",),
    "drawio": (".drawio",),
}
RETIRED_ONLY_KINDS = {"raster": (".png", ".jpg", ".jpeg", ".gif", ".webp")}


def split_list(value: str) -> list[str]:
    return [p.strip() for p in (value or "").split(";") if p.strip()]


def svg_problem(path: Path) -> str | None:
    try:
        text = path.read_text(encoding="utf-8")
    except UnicodeDecodeError:
        return "is not UTF-8 text"
    if "<svg" not in text:
        return "has no <svg> element"
    low = text.lower()
    if "<image" in low or "data:image" in low:
        return "embeds a raster image, so it is not an editable source"
    return None


def page_for_route(site: Path, route: str) -> Path | None:
    route = route.strip().strip("/")
    for cand in (site / "content" / (route + ".mdx"),
                 site / "content" / (route + ".md"),
                 site / "content" / route / "index.mdx",
                 site / "app" / route / "page.tsx"):
        if cand.exists():
            return cand
    return None


def check(root: Path, site: Path | None) -> tuple[int, list[str], int]:
    path = root / MATRIX_REL
    if not path.exists():
        return 2, ["%s not found" % MATRIX_REL], 0
    with path.open(newline="", encoding="utf-8") as f:
        rdr = csv.DictReader(f)
        if rdr.fieldnames != FIELDS:
            return 2, ["columns are %s, expected %s" % (rdr.fieldnames, FIELDS)], 0
        rows = list(rdr)

    malformed: list[str] = []
    findings: list[str] = []
    seen: set[str] = set()
    for n, r in enumerate(rows, start=2):
        did = (r["diagram_id"] or "").strip()
        tag = "%s (line %d)" % (did or "<no id>", n)
        if not did:
            malformed.append("%s: empty diagram_id" % tag)
        elif did in seen:
            malformed.append("%s: duplicate diagram_id" % tag)
        seen.add(did)
        status = (r["review_status"] or "").strip()
        if status not in REVIEW_STATES:
            malformed.append("%s: review_status %r not in %s"
                             % (tag, status, sorted(REVIEW_STATES)))
            continue
        kind = (r["source_kind"] or "").strip()
        if kind in FREE_KINDS:
            exts = FREE_KINDS[kind]
        elif kind in RETIRED_ONLY_KINDS and status == "retired":
            exts = RETIRED_ONLY_KINDS[kind]
        else:
            allowed = sorted(FREE_KINDS) + (["raster (retired rows only)"])
            findings.append("%s: source_kind %r is not a free-tool kind; use one of %s"
                            % (tag, kind, ", ".join(allowed)))
            continue

        sources = split_list(r["source_asset_path"])
        if not sources:
            findings.append("%s: no source_asset_path" % tag)
        expanded: list[str] = []
        for s in sources:
            if "*" in s or "?" in s:
                hits = sorted(Path(h).relative_to(root).as_posix()
                              for h in glob.glob(str(root / s)))
                if not hits:
                    findings.append("%s: source pattern %s matches no file" % (tag, s))
                expanded.extend(hits)
            else:
                expanded.append(s)
        for s in expanded:
            sp = root / s
            if not sp.exists():
                findings.append("%s: source %s does not exist" % (tag, s))
                continue
            if not s.lower().endswith(exts):
                findings.append("%s: source %s does not match kind %s (%s)"
                                % (tag, s, kind, "/".join(exts)))
                continue
            if s.lower().endswith(".svg"):
                prob = svg_problem(sp)
                if prob:
                    findings.append("%s: %s %s" % (tag, s, prob))
            if kind == "svg-template":
                tpl = sp.parent / "templates" / (sp.name + ".in")
                if not tpl.exists():
                    findings.append("%s: svg-template source has no template at %s"
                                    % (tag, tpl.relative_to(root).as_posix()))
            if kind == "mermaid":
                first = sp.read_text(encoding="utf-8").lstrip().splitlines()[:1]
                if first and first[0].startswith("```"):
                    findings.append("%s: %s is wrapped in a markdown fence; a .mmd "
                                    "must be bare Mermaid" % (tag, s))

        if site is None:
            continue
        assets = split_list(r["site_asset_path"])
        targets = split_list(r["website_targets"])
        for a in assets:
            if not (site / a).exists():
                findings.append("%s: site asset %s does not exist in the site tree"
                                % (tag, a))
        if targets and not assets and status == "promoted":
            findings.append("%s: website_targets set but no site_asset_path" % tag)
        urls = ["/" + a[len("public/"):] if a.startswith("public/") else "/" + a
                for a in assets]
        for t in targets:
            page = page_for_route(site, t)
            if page is None:
                findings.append("%s: website target %s has no page in the site" % (tag, t))
                continue
            text = page.read_text(encoding="utf-8", errors="replace")
            if urls and not any(u in text for u in urls):
                findings.append("%s: website target %s does not show %s"
                                % (tag, t, " or ".join(urls)))

    if malformed:
        return 2, malformed + findings, len(rows)
    return (1 if findings else 0), findings, len(rows)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--engine", default=".", help="ccode root (default: cwd)")
    ap.add_argument("--site", default=None,
                    help="x64base-site root; enables the website-column checks")
    args = ap.parse_args(argv)
    root = Path(args.engine).resolve()
    site = Path(args.site).resolve() if args.site else None
    if site is not None and not site.exists():
        print("diagram matrix: UNRUN -- site root %s not found" % site)
        return 2
    rc, msgs, n = check(root, site)
    for m in msgs:
        print("  - " + m)
    scope = "site columns checked" if site else "site columns NOT checked (no --site)"
    verdict = {0: "PASS", 1: "FAIL", 2: "MALFORMED"}[rc]
    print("diagram matrix: %s -- %d rows, %d finding(s); %s"
          % (verdict, n, len(msgs), scope))
    return rc


if __name__ == "__main__":
    sys.exit(main())
