#!/usr/bin/env python3
"""check_diagram_matrix.py -- every diagram has a free-tool source, and the
manual and the website show the same diagrams.

WHY THIS EXISTS
    Owner rule, 2026-12-09: "we develop where possible with the tools we are
    going to teach with -- everything we use is open source and free for
    students and developers". A diagram whose only form is a PNG or a JPG
    cannot be opened, studied or changed by a student with free tools, so it
    does not meet that rule however good it looks.

    Owner direction, same day: diagrams on the website "should be CO-ANCHORED
    to the manual. Static or Dynamic they belong in both places." Before that
    pass no manual chapter showed a single image, while the site showed 32.

    The attachment matrix (docs/manuals/assets/diagrams/
    diagram_attachment_matrix_v1.csv) is the one index of diagrams. The manual
    assembler places each promoted row's figure in the chapters named by
    manual_targets (assemble_manual.py); its website columns say where the
    public site shows it. Measured 2026-12-09 before this check existed: 6 of
    its 12 rows named site files that had been moved or removed, one promoted
    row had only storyboard PNG slides as its source, and nothing had noticed.

WHAT IT CHECKS (per row)
    columns     exactly FIELDS, in order                                 [malformed]
    ids         unique, non-empty; a title                               [malformed]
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
                a PNG wrapped in SVG is still a PNG. A RETIRED row may name a
                source that lives only in the site tree as `site:<path>`
                (DQ-0140: the one copy of a retired raster is the site's legacy
                archive); it is checked with --site and is a note without it.
    mermaid    a .mmd is bare Mermaid, not wrapped in a ``` markdown fence
                (the Mermaid CLI renders a fence only from a .md file).
    targets     a promoted row names at least one manual target, and every
                target is a part id of tools/manualgen/manual_assembly_manifest.yaml
                (DEV-14 means dev-14). "X references only" names a chapter that
                cites the diagram without showing it.
    render      a promoted mermaid row the manual shows has its render at
                MANUAL_RENDER_DIR/<site asset file name>, with the provenance
                sidecar the site wrote. The render must be the bytes the sidecar
                names, and the sidecar's source checksum must be the CURRENT
                ccode source: a render made from an older source fails.
    site        with --site: every site_asset_path exists in the site tree, a
                row with website_targets names a site asset, each target page
                actually references one of the row's site assets, and each site
                asset is a copy of this row's source (its manifest
                upstream_authority, or its image-sources.json upstream).
    coverage    with --site: every diagram an active site page shows has a
                matrix row. That is what keeps the manual and the site
                co-anchored: a new site diagram without a row fails here.
    orphans     every .mmd under MERMAID_SOURCE_DIRS is the source of some
                matrix row (any status). Measured 2026-12-09 before this check:
                16 Mermaid sources had no row, and 4 of them had byte-identical
                copies in a second folder, so the one index was not the one
                index. A new .mmd fails here until it is registered, even as a
                candidate.

USAGE
    python tools/fullstack_docs/check_diagram_matrix.py
    python tools/fullstack_docs/check_diagram_matrix.py --site D:\\dev\\x64base-site

    Without --site the website columns and coverage are not checked; the
    verdict line says so.

EXIT
    0 PASS, 1 findings, 2 malformed matrix. The verdict line starts with
    "diagram matrix:" so docpush_preflight.py can read it.
"""
from __future__ import annotations

import argparse
import csv
import fnmatch
import glob
import hashlib
import json
import os
import re
import subprocess
import sys
from pathlib import Path

MATRIX_REL = Path("docs/manuals/assets/diagrams/diagram_attachment_matrix_v1.csv")
MANIFEST_REL = Path("tools/manualgen/manual_assembly_manifest.yaml")
MANUAL_RENDER_DIR = Path("docs/manuals/assets/diagrams/rendered")
FIELDS = ["diagram_id", "title", "owner_lane", "source_asset_path", "source_kind",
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
# A row whose notes carry this token declares that its source files live only in
# the main clone (untracked). A missing source pattern is then a note, not a finding.
LOCAL_ONLY_SOURCE = "LOCAL-ONLY-SOURCE"
REFERENCES_ONLY = "references only"
SITE_SOURCE_PREFIX = "site:"   # retired rows only: source kept in the x64base-site tree
MERMAID_SOURCE_DIRS = ("labtalk/diagrams", "docs/manuals/assets/diagrams")
SITE_PAGE_DIRS = ("content", "app", "components")
SITE_PAGE_EXTS = (".md", ".mdx", ".tsx", ".ts", ".jsx", ".js")
IMAGE_REF = re.compile(r"/images/[A-Za-z0-9_./-]+\.svg")


def split_list(value: str) -> list[str]:
    return [p.strip() for p in (value or "").split(";") if p.strip()]


def read_rows(root: Path) -> list[dict]:
    with (root / MATRIX_REL).open(newline="", encoding="utf-8") as f:
        return list(csv.DictReader(f))


def manual_targets(row: dict) -> list[str]:
    """Manifest part ids where the manual SHOWS this diagram."""
    out = []
    for tok in split_list(row.get("manual_targets", "")):
        if tok.lower().endswith(REFERENCES_ONLY):
            continue
        out.append(target_part_id(tok))
    return out


def target_part_id(tok: str) -> str:
    tok = tok.strip()
    if tok.lower().endswith(REFERENCES_ONLY):
        tok = tok[: -len(REFERENCES_ONLY)].strip()
    return tok.lower() if re.fullmatch(r"DEV-\d+", tok, re.I) else tok


def manual_asset(row: dict) -> str | None:
    """Repo-relative path of the image the manual shows for this row.

    A hand-written or templated SVG is shown as itself (the first source). A
    Mermaid row is shown through the site's render, copied to
    MANUAL_RENDER_DIR under the site asset's file name.
    """
    kind = (row.get("source_kind") or "").strip()
    sources = split_list(row.get("source_asset_path", ""))
    if kind in ("hand-svg", "svg-template") and sources:
        return sources[0]
    if kind == "mermaid":
        assets = split_list(row.get("site_asset_path", ""))
        if assets:
            return (MANUAL_RENDER_DIR / Path(assets[0]).name).as_posix()
        if sources:  # manual-only Mermaid: render_manual_mermaid.py writes it
            return (MANUAL_RENDER_DIR / (Path(sources[0]).stem + ".svg")).as_posix()
    return None


def placement_problems(root: Path, row: dict) -> list[str]:
    """Why MDO must NOT place this row's figure; empty when it may.

    MDO figure rule 4 (M2 part contract, assembler:diagrams): a figure whose
    image is missing, or whose Mermaid render is older than its source, is
    refused rather than printed stale.
    """
    tag = (row.get("diagram_id") or "?").strip()
    asset = manual_asset(row)
    if not asset:
        return ["%s: no manual image for source_kind %r" % (tag, row.get("source_kind"))]
    if not (root / asset).exists():
        return ["%s: manual image %s does not exist" % (tag, asset)]
    if (row.get("source_kind") or "").strip() == "mermaid":
        return render_findings(root, tag, asset,
                               split_list(row.get("source_asset_path", "")))
    return []


def figures_by_target(root: Path) -> dict[str, list[dict]]:
    """target part id -> promoted rows the manual shows there, matrix order."""
    out: dict[str, list[dict]] = {}
    for r in read_rows(root):
        if (r.get("review_status") or "").strip() != "promoted":
            continue
        for t in manual_targets(r):
            out.setdefault(t, []).append(r)
    return out


def sha_variants(path: Path) -> set[str]:
    b = path.read_bytes()
    return {hashlib.sha256(b).hexdigest(),
            hashlib.sha256(b.replace(b"\r\n", b"\n")).hexdigest()}


def text_sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes().replace(b"\r\n", b"\n")).hexdigest()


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


def manifest_part_ids(root: Path) -> set[str]:
    text = (root / MANIFEST_REL).read_text(encoding="utf-8")
    return set(re.findall(r"^\s*-\s+id:\s*([A-Za-z0-9_.-]+)\s*$", text, re.M))


def page_for_route(site: Path, route: str) -> Path | None:
    route = route.strip().strip("/")
    for cand in (site / "content" / (route + ".mdx"),
                 site / "content" / (route + ".md"),
                 site / "content" / route / "index.mdx",
                 site / "app" / route / "page.tsx"):
        if cand.exists():
            return cand
    return None


def site_shown_diagrams(site: Path) -> dict[str, list[str]]:
    """public/images/... svg -> pages that reference it (legacy excluded)."""
    shown: dict[str, list[str]] = {}
    for d in SITE_PAGE_DIRS:
        base = site / d
        if not base.exists():
            continue
        for p in base.rglob("*"):
            if not p.is_file() or p.suffix not in SITE_PAGE_EXTS:
                continue
            text = p.read_text(encoding="utf-8", errors="replace")
            for ref in set(IMAGE_REF.findall(text)):
                if ref.startswith("/images/legacy/"):
                    continue
                shown.setdefault("public" + ref, []).append(
                    p.relative_to(site).as_posix())
    return shown


def site_upstreams(site: Path) -> dict[str, str]:
    """site asset -> ccode path it is copied or rendered from."""
    ups: dict[str, str] = {}
    man = site / "diagrams" / "manifest.json"
    if man.exists():
        for d in json.loads(man.read_text(encoding="utf-8")).get("diagrams", []):
            up = d.get("upstream_authority", "")
            if up.startswith("ccode:"):
                ups[d["output"].replace("\\", "/")] = up[len("ccode:"):]
    reg = site / "diagrams" / "image-sources.json"
    if reg.exists():
        for e in json.loads(reg.read_text(encoding="utf-8")).get("entries", []):
            up = e.get("upstream", "")
            if e.get("class") == "ccode-copy" and up.startswith("ccode:"):
                ups[e["path"]] = up[len("ccode:"):]
    return ups


SITE_LOCAL_ONLY_MODULE = Path("scripts/strip-local-only-output.mjs")
_LOCAL_ONLY_RE = re.compile(r"export\s+const\s+LOCAL_ONLY_DIRS\s*=\s*\[([^\]]*)\]")


def site_local_only_dirs(site: Path) -> list[str]:
    """The site's OWN list of local-only top-level sections (run 4).

    Read from scripts/strip-local-only-output.mjs, the module the site's build,
    publish and public-content scripts all import, so there is one list and
    not two. content/portal/ and app/portal/[...slug] are gitignored there, so
    a site WORKTREE has no /portal/overview while the maintainer's checkout
    does; a missing local-only page is a note, not a finding. [] when the
    module is absent: nothing is treated as local-only on a guess.
    """
    mod = site / SITE_LOCAL_ONLY_MODULE
    if not mod.exists():
        return []
    m = _LOCAL_ONLY_RE.search(mod.read_text(encoding="utf-8", errors="replace"))
    return re.findall(r"[\"']([^\"']+)[\"']", m.group(1)) if m else []


def is_local_only_route(route: str, local_only: list[str]) -> bool:
    first = route.strip().strip("/").split("/", 1)[0]
    return bool(first) and first in local_only


def gitignored(root: Path, rel: str) -> bool:
    """True when git would ignore rel in root (wildcards probed as a literal name)."""
    probe = rel.replace("*", "x").replace("?", "x")
    try:
        p = subprocess.run(["git", "-C", str(root), "check-ignore", "-q", "--no-index", probe],
                           capture_output=True)
    except OSError:
        return False
    return p.returncode == 0


def check(root: Path, site: Path | None,
          notes: list[str] | None = None) -> tuple[int, list[str], int]:
    """Return (rc, findings, rows). `notes`, when given, collects UNRUN-local items:
    inputs this tree cannot have (a gitignored source, a local-only site page).
    They are not findings, and the caller prints them so they are not lost."""
    notes = notes if notes is not None else []
    local_only = site_local_only_dirs(site) if site else []
    path = root / MATRIX_REL
    if not path.exists():
        return 2, ["%s not found" % MATRIX_REL], 0
    with path.open(newline="", encoding="utf-8") as f:
        rdr = csv.DictReader(f)
        if rdr.fieldnames != FIELDS:
            return 2, ["columns are %s, expected %s" % (rdr.fieldnames, FIELDS)], 0
        rows = list(rdr)

    part_ids = manifest_part_ids(root) if (root / MANIFEST_REL).exists() else None
    ups = site_upstreams(site) if site else {}
    malformed: list[str] = []
    findings: list[str] = []
    seen: set[str] = set()
    covered: set[str] = set()
    registered: set[str] = set()
    for n, r in enumerate(rows, start=2):
        did = (r["diagram_id"] or "").strip()
        tag = "%s (line %d)" % (did or "<no id>", n)
        if not did:
            malformed.append("%s: empty diagram_id" % tag)
        elif did in seen:
            malformed.append("%s: duplicate diagram_id" % tag)
        seen.add(did)
        if not (r["title"] or "").strip():
            malformed.append("%s: empty title (the manual uses it as the caption)" % tag)
        status = (r["review_status"] or "").strip()
        if status not in REVIEW_STATES:
            malformed.append("%s: review_status %r not in %s"
                             % (tag, status, sorted(REVIEW_STATES)))
            continue
        covered.update(split_list(r["site_asset_path"]))
        registered.update(split_list(r["source_asset_path"]))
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
            if s.startswith(SITE_SOURCE_PREFIX):
                # DQ-0140: a RETIRED row may name evidence that lives only in the
                # site tree (its legacy archive), e.g. a raster whose original
                # never entered this tree. Checked with --site, a note without.
                rel = s[len(SITE_SOURCE_PREFIX):]
                if status != "retired":
                    findings.append("%s: source %s is in the site tree; only a retired row "
                                    "may name a site-only source" % (tag, s))
                elif not rel.lower().endswith(exts):
                    findings.append("%s: source %s does not match kind %s (%s)"
                                    % (tag, s, kind, "/".join(exts)))
                elif site is None:
                    notes.append("%s: retired source %s lives in the site tree; not checked "
                                 "without --site" % (tag, s))
                elif not (site / rel).exists():
                    findings.append("%s: source %s does not exist in the site tree" % (tag, s))
                continue
            if "*" in s or "?" in s:
                hits = sorted(Path(h).relative_to(root).as_posix()
                              for h in glob.glob(str(root / s)))
                if not hits and gitignored(root, s):
                    # OI-068 shape: the input is gitignored, so a clean clone or
                    # worktree cannot have it. Unrun here, not a defect of the row.
                    notes.append("%s: source pattern %s matches no file; it is gitignored, "
                                 "so this tree cannot have it (UNRUN-local, OI-068)" % (tag, s))
                elif not hits and LOCAL_ONLY_SOURCE in (r["notes"] or ""):
                    # The row declares its source local-only (owner 2026-12-19:
                    # SDLCPARALLEL-002's storyboard PNGs stay local until they are
                    # rebuilt in Mermaid). Reported, not a finding.
                    notes.append("%s: source pattern %s matches no file; the row declares it "
                                 "%s (UNRUN-local)" % (tag, s, LOCAL_ONLY_SOURCE))
                elif not hits:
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

        targets = manual_targets(r)
        if status == "promoted" and not split_list(r["manual_targets"]):
            findings.append("%s: promoted but names no manual target; a site-only "
                            "diagram stays a candidate with its reason in notes" % tag)
        if part_ids is not None:
            for tok in split_list(r["manual_targets"]):
                pid = target_part_id(tok)
                if pid not in part_ids:
                    findings.append("%s: manual target %s is not a part of %s"
                                    % (tag, tok, MANIFEST_REL.as_posix()))

        if status == "promoted" and targets:
            asset = manual_asset(r)
            if asset is None:
                findings.append("%s: the manual has no image to show for kind %s"
                                % (tag, kind))
            elif not (root / asset).exists():
                how = (" (render it: tools/fullstack_docs/render_manual_mermaid.py)"
                       if kind == "mermaid" else "")
                findings.append("%s: manual image %s does not exist%s" % (tag, asset, how))
            elif kind == "mermaid":
                findings += render_findings(root, tag, asset, expanded)

        if site is None:
            continue
        assets = split_list(r["site_asset_path"])
        webs = split_list(r["website_targets"])
        for a in assets:
            if not (site / a).exists():
                findings.append("%s: site asset %s does not exist in the site tree"
                                % (tag, a))
            elif a in ups and status != "retired" and ups[a] not in expanded:
                findings.append("%s: site asset %s is a copy of %s, which is not "
                                "this row's source" % (tag, a, ups[a]))
        if webs and not assets and status == "promoted":
            findings.append("%s: website_targets set but no site_asset_path" % tag)
        urls = ["/" + a[len("public/"):] if a.startswith("public/") else "/" + a
                for a in assets]
        for t in webs:
            page = page_for_route(site, t)
            if page is None and is_local_only_route(t, local_only):
                notes.append("%s: website target %s is a local-only site section with no "
                             "page in this tree (UNRUN-local)" % (tag, t))
                continue
            if page is None:
                findings.append("%s: website target %s has no page in the site" % (tag, t))
                continue
            text = page.read_text(encoding="utf-8", errors="replace")
            if urls and not any(u in text for u in urls):
                findings.append("%s: website target %s does not show %s"
                                % (tag, t, " or ".join(urls)))

    findings.extend(orphan_mermaid_findings(root, registered))

    if site is not None:
        for asset, pages in sorted(site_shown_diagrams(site).items()):
            if asset not in covered:
                findings.append("site diagram %s (shown on %s) has no matrix row; add "
                                "one so the manual and the site stay co-anchored"
                                % (asset, ", ".join(sorted(pages)[:3])))

    if malformed:
        return 2, malformed + findings, len(rows)
    return (1 if findings else 0), findings, len(rows)


def orphan_mermaid_findings(root: Path, registered: set[str]) -> list[str]:
    """A .mmd in a diagram source folder that no row names as its source."""
    out = []
    for d in MERMAID_SOURCE_DIRS:
        for p in sorted((root / d).rglob("*.mmd")):
            rel = p.relative_to(root).as_posix()
            if not any(fnmatch.fnmatchcase(rel, pat) for pat in registered):
                out.append("orphan mermaid source %s has no matrix row; register it "
                           "(candidate is fine) or move it out of %s" % (rel, d))
    return out


def render_findings(root: Path, tag: str, asset: str, sources: list[str]) -> list[str]:
    out = []
    render = root / asset
    side = render.with_name(render.name + ".provenance.json")
    if not side.exists():
        return ["%s: render %s has no provenance sidecar" % (tag, asset)]
    prov = json.loads(side.read_text(encoding="utf-8"))
    if prov.get("output_sha256") not in sha_variants(render):
        out.append("%s: render %s is not the file its provenance names "
                   "(tools/fullstack_docs/render_manual_mermaid.py --site ...)" % (tag, asset))
    src = next((root / s for s in sources if s.endswith(".mmd")), None)
    if src is not None and src.exists() and prov.get("source_sha256") not in sha_variants(src):
        out.append("%s: render %s was made from an older %s; re-render (site: "
                   "npm run generate:diagrams) then render_manual_mermaid.py --site ..."
                   % (tag, asset, Path(src).relative_to(root).as_posix()))
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    ap.add_argument("--engine", default=".", help="ccode root (default: cwd)")
    ap.add_argument("--site", default=None,
                    help="x64base-site root; enables the website and coverage checks")
    args = ap.parse_args(argv)
    root = Path(args.engine).resolve()
    site = Path(args.site).resolve() if args.site else None
    if site is not None and not site.exists():
        print("diagram matrix: UNRUN -- site root %s not found" % site)
        return 2
    notes: list[str] = []
    rc, msgs, n = check(root, site, notes)
    for m in msgs:
        print("  - " + m)
    for m in notes:
        print("  note " + m)
    scope = ("site columns and coverage checked" if site
             else "site columns and coverage NOT checked (no --site)")
    verdict = {0: "PASS", 1: "FAIL", 2: "MALFORMED"}[rc]
    print("diagram matrix: %s -- %d rows, %d finding(s); %s"
          % (verdict, n, len(msgs), scope))
    return rc


if __name__ == "__main__":
    sys.exit(main())
