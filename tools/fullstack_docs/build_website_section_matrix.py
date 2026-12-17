#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the per-section website matrix -- every published page and every H2/H3
#       section of it, classified static|dynamic x manual|automatic|ai
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
"""build_website_section_matrix.py -- the website matrix, one row per section.

WHAT THIS IS (AIF-033 M2, reframed 2026-12-07)
----------------------------------------------
The page manifest (website_content_manifest.yaml) classifies every PAGE. A
full-stack run needs one level finer: which SECTION of which page goes stale
when which source changes, and who updates it. Owner ruling 2026-12-07: "the
matrix links every page and every section, and categorizes each as static,
dynamic, manual, automatic or AI, so each full-stack run knows what to update
and why."

So this tool JOINS, and asserts nothing of its own:

    site content     content/**/*.mdx headings (H2/H3 rows; every level for slugs)
    generated routes app/<x>/[seg]/page.tsx pages listed by a site artifact, one
                     page row each (the manifest's `generated_routes:` block,
                     DQ-0040: /schemas/<family>/ from schema-catalog-v1.json)
    site app routes  app/**/page.tsx with no dynamic segment -- pages written as
                     code (home, /news, /products, /downloads ...). One page row
                     each, no section rows: their headings are JSX, not Markdown,
                     and carry no derivable anchors. Classified by the manifest's
                     `app_routes:` block (added 2026-12-10, owner-approved: the
                     walker used to see .mdx only, so 21 routes had no row and
                     /news went stale for three months unnoticed).
    page manifest    website_content_manifest.yaml -- the legacy class per page
    overrides        website_section_overrides_v1.yaml -- the hand-kept exceptions
    M1 table         WEBSITE_CONTENT_MANIFEST_M1_CLASSIFICATION_V1.md -- the
                     per-page source-of-record text, for pages that declare none
    freshness        <site>/scripts/site-freshness-contracts.json -- contract ids,
                     located to the section that holds the bound sentence

ANCHORS MATCH THE SITE'S SLUGGER. The site renders with remark -> rehype-slug,
which uses github-slugger over the heading's text content, one slugger per
page, counting every heading level for duplicates. `github_slug` below
reproduces that; `--verify-built` compares it to the ids in a built site's HTML.

DEFAULT MAPPING from the page's legacy class (sections inherit their page):

    generated           dynamic / automatic
    derived             dynamic / automatic if the page names a generator, else ai
    maintained          dynamic / manual
    maintained_current  dynamic / manual
    reported            dynamic / automatic
    static              static  / manual

MODES
    --write          write the CSV and the Markdown view
    --check          exit 2 if a published page or section is unclassified, a
                     row points at a page or anchor that no longer exists, or the
                     CSV differs from a fresh derivation
    --stale-report   with --changed-paths and/or --range A..B (--engine-root),
                     list the sections whose source paths changed, grouped by
                     update_by: the full-stack run's worklist
    --verify-built   compare derived anchors with the ids in <site>/out
"""
from __future__ import annotations

import argparse
import csv
import fnmatch
import html
import io
import json
import re
import subprocess
import sys
import unicodedata
from collections import Counter, defaultdict
from pathlib import Path

try:
    import yaml
except ImportError:
    print("build_website_section_matrix: PyYAML required -- use .venv312")
    raise SystemExit(2)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MANIFEST = HERE / "website_content_manifest.yaml"
OVERRIDES = HERE / "website_section_overrides_v1.yaml"
CSV_PATH = HERE / "website_section_matrix_v1.csv"
MD_PATH = ROOT / "docs/maintenance/lanes/full_stack_documentation/WEBSITE_SECTION_MATRIX_V1.md"
M1_DOC = ROOT / "docs/maintenance/WEBSITE_CONTENT_MANIFEST_M1_CLASSIFICATION_V1.md"
SITE_URL = "https://x64base.com"

# Routes the site strips from every published build (scripts/strip-local-only-output.mjs,
# LOCAL_ONLY_DIRS). They are classified by the page manifest but are not published.
LOCAL_ONLY_DIRS = ("reports", "retro", "lab", "portal")

CONTENT_KINDS = ("static", "dynamic")
UPDATE_BY = ("manual", "automatic", "ai")
LEGACY_CLASSES = ("generated", "derived", "maintained", "maintained_current", "reported", "static")

COLUMNS = [
    "route", "section_anchor", "url", "level", "heading", "content_kind", "update_by",
    "legacy_class", "source_of_record", "stale_trigger", "freshness_contract",
    "last_reconciled_commit", "last_reconciled_date",
]

STALE_TRIGGER_DEFAULT = {
    "generated": "its generator's output differs from the page (regenerate every push)",
    "derived": "a change to a source_of_record path",
    "maintained": "a change to the tracked subject named in source_of_record",
    "maintained_current": "new state in the named authorities (refresh the present-state region)",
    "reported": "a new report or measurement snapshot (append; never overwrite)",
    "static": "owner decision only",
}


# --------------------------------------------------------------------------
# github-slugger, as rehype-slug uses it
# --------------------------------------------------------------------------
def _slug_keep(ch: str) -> bool:
    if ch in (" ", "-", "_"):
        return True
    cat = unicodedata.category(ch)
    return cat[0] in ("L", "M") or cat in ("Nd", "Nl", "Pc")


def github_slug(text: str) -> str:
    """github-slugger's `slug()`: lowercase, drop punctuation, space -> '-'.

    Each space becomes its own '-', so "a -- b" is "a----b"; nothing collapses.
    """
    lowered = text.lower()
    kept = "".join(ch for ch in lowered if _slug_keep(ch))
    return kept.replace(" ", "-")


class Slugger:
    """github-slugger's stateful `slug()`: duplicates get -1, -2, ..."""

    def __init__(self) -> None:
        self.occurrences: dict[str, int] = {}

    def slug(self, text: str) -> str:
        result = github_slug(text)
        original = result
        while result in self.occurrences:
            self.occurrences[original] += 1
            result = f"{original}-{self.occurrences[original]}"
        self.occurrences[result] = 0
        return result


# --------------------------------------------------------------------------
# Headings: the text content remark/rehype would produce
# --------------------------------------------------------------------------
_CODE_SPAN = re.compile(r"(`+)(.+?)\1")
_IMAGE = re.compile(r"!\[([^\]]*)\]\([^)]*\)")
_LINK = re.compile(r"\[([^\]]*)\]\([^)]*\)")
_REFLINK = re.compile(r"\[([^\]]*)\]\[[^\]]*\]")
_TAG = re.compile(r"</?[A-Za-z][^>]*>")
_ESCAPE = re.compile(r"\\([!-/:-@\[-`{-~])")


def heading_text(raw: str) -> str:
    """Plain text of a Markdown heading, as rehype's toString would see it."""
    parts: list[str] = []
    pos = 0
    for m in _CODE_SPAN.finditer(raw):
        parts.append(_inline_text(raw[pos:m.start()]))
        parts.append(m.group(2).strip() if m.group(2).strip() else m.group(2))
        pos = m.end()
    parts.append(_inline_text(raw[pos:]))
    return "".join(parts).strip()


def _inline_text(s: str) -> str:
    s = _IMAGE.sub(r"\1", s)
    s = _LINK.sub(r"\1", s)
    s = _REFLINK.sub(r"\1", s)
    s = _TAG.sub("", s)
    s = s.replace("**", "").replace("__", "").replace("~~", "")
    s = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"\1", s)
    s = re.sub(r"(?<!\w)_(?!\s)(.+?)(?<!\s)_(?!\w)", r"\1", s)
    s = _ESCAPE.sub(r"\1", s)
    return html.unescape(s)


_FENCE = re.compile(r"^ {0,3}(`{3,}|~{3,})")
_ATX = re.compile(r"^ {0,3}(#{1,6})(?:[ \t]+(.*?))?(?:[ \t]+#+)?[ \t]*$")


def parse_headings(text: str) -> list[dict]:
    """Every ATX heading outside fenced code, with its body text and anchor."""
    lines = text.split("\n")
    # drop YAML frontmatter
    start = 0
    if lines and lines[0].strip() == "---":
        for i in range(1, len(lines)):
            if lines[i].strip() == "---":
                start = i + 1
                break
    slugger = Slugger()
    out: list[dict] = []
    fence: str | None = None
    for i in range(start, len(lines)):
        line = lines[i]
        fm = _FENCE.match(line)
        if fence:
            if fm and fm.group(1)[0] == fence[0] and len(fm.group(1)) >= len(fence):
                fence = None
            continue
        if fm:
            fence = fm.group(1)
            continue
        m = _ATX.match(line)
        if not m:
            continue
        raw = (m.group(2) or "").strip()
        txt = heading_text(raw)
        out.append({"level": len(m.group(1)), "heading": txt, "anchor": slugger.slug(txt), "line": i})
    # body text of each heading: up to the next heading of the same or higher level
    for idx, h in enumerate(out):
        end = len(lines)
        for nxt in out[idx + 1:]:
            if nxt["level"] <= h["level"]:
                end = nxt["line"]
                break
        h["body"] = "\n".join(lines[h["line"] + 1:end])
    return out


# --------------------------------------------------------------------------
# Inputs
# --------------------------------------------------------------------------
def _page_path(value) -> str:
    if isinstance(value, str):
        return value
    if isinstance(value, dict) and isinstance(value.get("path"), str):
        return value["path"]
    return ""


def load_manifest(path: Path) -> tuple[dict, set]:
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    pages: dict[str, dict] = {}
    for value in data.get("app_routes") or []:
        if not isinstance(value, dict) or not isinstance(value.get("path"), str):
            continue
        c = value.get("contract") or []
        pages[value["path"]] = {
            "class": str(value.get("class") or ""), "generator": str(value.get("generator") or ""),
            "source": str(value.get("source") or ""), "contract": [c] if isinstance(c, str) else list(c),
            "app": True,
        }
    for cls, spec in (data.get("classes") or {}).items():
        for value in (spec or {}).get("pages", []):
            p = _page_path(value)
            if not p:
                continue
            entry = {"class": cls, "generator": "", "source": "", "contract": []}
            if isinstance(value, dict):
                entry["generator"] = str(value.get("generator") or "")
                entry["source"] = str(value.get("source") or "")
                c = value.get("contract") or []
                entry["contract"] = [c] if isinstance(c, str) else list(c)
            pages[p] = entry
    private = {_page_path(v) for v in (data.get("private") or [])}
    return pages, private


def load_generated_routes(path: Path) -> list[dict]:
    """The manifest's `generated_routes:` block (DQ-0040, 2026-12-16): app pages
    under a [segment] whose pages are listed by a site artifact, e.g. one
    /schemas/<family>/ page per family in public/artifacts/schema-catalog-v1.json.
    The walker skips a [segment] page (it usually renders content rows), so
    without this block such pages have no row at all."""
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    out = []
    for value in data.get("generated_routes") or []:
        if isinstance(value, dict) and isinstance(value.get("template"), str):
            out.append(value)
    return out


def load_staged_reports(path: Path) -> list[dict]:
    """The manifest's `staged_reports:` block: generated HTML staged into the
    site's public/ tree (the /AI/ snapshot pages). Neither the MDX walk nor the
    app walk sees them, so before 2026-12-16 they had no matrix row at all.
    Owner 2026-12-16 PT ("normalize", DQ-0043): one page row each, route = the
    file path under public/ (e.g. AI/index.html). Page rows only: their headings
    are generated from live data and change on every refresh."""
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    out = []
    for value in data.get("staged_reports") or []:
        if isinstance(value, dict) and isinstance(value.get("path"), str):
            out.append(value)
    return out


def expand_generated(site: Path, g: dict) -> tuple[list[str], list[str]]:
    """(routes, findings) for one generated_routes entry."""
    template = g["template"].strip("/")
    names = re.findall(r"\[(\w+)\]", template)
    params = g.get("params") or {}
    if len(names) != 1 or not params.get("artifact") or not params.get("list") or not params.get("key"):
        return [], [f"generated_routes entry needs one [segment] and params artifact/list/key: {template}"]
    if not (site / "app" / template / "page.tsx").is_file():
        return [], [f"generated_routes template has no app page.tsx: {template}"]
    art = site / params["artifact"]
    if not art.is_file():
        return [], [f"generated_routes artifact is missing: {params['artifact']} (for {template})"]
    items = (json.loads(art.read_text(encoding="utf-8")) or {}).get(params["list"]) or []
    routes, findings = [], []
    for it in items:
        val = str((it or {}).get(params["key"]) or "")
        if not re.fullmatch(r"[a-z0-9][a-z0-9-]*", val):
            findings.append(f"generated route value {val!r} is not a lowercase slug ({template})")
            continue
        routes.append(template.replace(f"[{names[0]}]", val))
    if not routes and not findings:
        findings.append(f"generated_routes artifact lists no pages: {params['artifact']} (for {template})")
    return routes, findings


def load_overrides(path: Path) -> dict:
    if not path.exists():
        return {"pages": {}, "sections": {}}
    data = yaml.safe_load(path.read_text(encoding="utf-8")) or {}
    return {"pages": data.get("pages") or {}, "sections": data.get("sections") or {}}


def load_m1_sources(path: Path) -> dict[str, str]:
    """route -> the 'Source-of-record' cell of the M1 classification tables."""
    out: dict[str, str] = {}
    if not path.exists():
        return out
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.startswith("|"):
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if len(cells) < 2:
            continue
        route = cells[0].strip("`* ")
        if "/" in route and " " not in route and not route.startswith("-"):
            src = cells[1].strip()
            if src and not set(src) <= {"-", " "}:
                out.setdefault(route, src)
    return out


def _value_at(source, expression: str) -> str:
    key_path, _, fmt = expression.partition(":")
    cur = source
    for key in key_path.split("."):
        cur = cur[key]
    if fmt == "comma":
        return f"{cur:,}"
    return str(cur)


def load_freshness(site: Path) -> list[dict]:
    """Each contract with its mustContain templates expanded against its authority."""
    cfg = site / "scripts" / "site-freshness-contracts.json"
    if not cfg.exists():
        return []
    out = []
    for c in json.loads(cfg.read_text(encoding="utf-8")).get("contracts", []):
        sentences: list[str] = []
        try:
            auth = json.loads((site / c["authority"]).read_text(encoding="utf-8"))
            for t in c.get("mustContain", []):
                sentences.append(re.sub(r"\{([^{}]+)\}", lambda m: _value_at(auth, m.group(1)), t))
        except (OSError, KeyError, ValueError, TypeError):
            pass
        out.append({"id": c["id"], "target": c.get("target", ""), "sentences": sentences})
    return out


_STAMP = re.compile(
    r"(?:engine commit|checked against[^`\n]{0,40}|derived from[^`\n]{0,40}|development commit)\s*"
    r"`([0-9a-f]{7,40})`\s*\((\d{4}-\d{2}-\d{2})\)",
    re.IGNORECASE,
)


def find_stamp(text: str) -> tuple[str, str]:
    m = _STAMP.search(text)
    return (m.group(1)[:9], m.group(2)) if m else ("", "")


# --------------------------------------------------------------------------
# Derivation
# --------------------------------------------------------------------------
def default_kind_update(cls: str, has_generator: bool) -> tuple[str, str]:
    if cls == "static":
        return "static", "manual"
    if cls in ("generated", "reported"):
        return "dynamic", "automatic"
    if cls == "derived":
        return "dynamic", ("automatic" if has_generator else "ai")
    return "dynamic", "manual"


def page_source(route: str, entry: dict, ov: dict, m1: dict, fresh_auth: list[str]) -> str:
    if ov.get("source_of_record"):
        return str(ov["source_of_record"])
    bits: list[str] = []
    if entry.get("generator"):
        bits.append(f"generator: {entry['generator']}")
    if entry.get("source"):
        bits.append(entry["source"])
    if entry.get("contract"):
        bits.append("contract: " + ", ".join(entry["contract"]))
    if not bits and route in m1:
        bits.append(m1[route])
    for a in fresh_auth:
        bits.append(f"site:{a}")
    return "; ".join(bits)


HOME_ROUTE = "/"


def app_route_of(app: Path, page: Path) -> str | None:
    """Route of a static app/**/page.tsx, or None for a dynamic segment.

    `app/page.tsx` is the home page, route "/". A path with a [segment] renders
    content pages (already rows of their own) and is not a page of its own;
    a (group) segment does not appear in the URL.
    """
    parts = page.parent.relative_to(app).parts
    if any(s.startswith("[") for s in parts):
        return None
    parts = tuple(s for s in parts if not (s.startswith("(") and s.endswith(")")))
    return "/".join(parts) if parts else HOME_ROUTE


def published_app_routes(site: Path, private: set) -> dict[str, Path]:
    app = site / "app"
    pages: dict[str, Path] = {}
    if not app.is_dir():
        return pages
    for p in sorted(app.rglob("page.tsx")):
        route = app_route_of(app, p)
        if route is None or route.split("/")[0] in LOCAL_ONLY_DIRS or route in private:
            continue
        pages[route] = p
    return pages


def published_pages(content: Path, private: set) -> dict[str, Path]:
    pages = {}
    for p in sorted(content.rglob("*.mdx")):
        route = p.relative_to(content).as_posix()[:-4]
        if route.split("/")[0] in LOCAL_ONLY_DIRS or route in private:
            continue
        pages[route] = p
    return pages


def route_url(route: str) -> str:
    return f"{SITE_URL}/" if route == HOME_ROUTE else f"{SITE_URL}/{route}/"


def derive(site: Path, manifest: Path = MANIFEST, overrides: Path = OVERRIDES,
           m1_doc: Path = M1_DOC) -> tuple[list[dict], list[str]]:
    """Return (rows, findings). Findings are the --check failures except CSV drift."""
    content = site / "content"
    mpages, private = load_manifest(manifest)
    ov = load_overrides(overrides)
    m1 = load_m1_sources(m1_doc)
    fresh = load_freshness(site)
    findings: list[str] = []
    rows: list[dict] = []
    seen_sections: set[str] = set()
    pages = published_pages(content, private)
    app_pages = published_app_routes(site, private)
    for route in sorted(set(pages) & set(app_pages)):
        findings.append(f"route is both content/{route}.mdx and an app page.tsx: {route}")
    for route in sorted(r for r, e in mpages.items() if e.get("app") and r not in app_pages):
        findings.append(f"app_routes entry names no static app page.tsx: {route}")

    for route, path in pages.items():
        entry = mpages.get(route)
        if not entry:
            findings.append(f"unclassified page (not in the page manifest): {route}")
            continue
        if entry.get("app"):
            findings.append(f"content page declared under app_routes: {route}")
            continue
        pov = ov["pages"].get(route) or {}
        cls = entry["class"]
        kind, upd = default_kind_update(cls, bool(entry.get("generator")))
        kind = pov.get("content_kind", kind)
        upd = pov.get("update_by", upd)
        target = f"content/{route}.mdx"
        page_contracts = [c for c in fresh if c["target"] == target]
        src = page_source(route, entry, pov, m1, sorted({
            json_auth for c in page_contracts for json_auth in [_authority_of(site, c["id"])] if json_auth}))
        trig = str(pov.get("stale_trigger") or STALE_TRIGGER_DEFAULT[cls])
        text = path.read_text(encoding="utf-8")
        p_commit, p_date = find_stamp(text)
        heads = parse_headings(text)
        base = {
            "route": route, "content_kind": kind, "update_by": upd, "legacy_class": cls,
            "source_of_record": src, "stale_trigger": trig,
        }
        for problem in _validate_values(route, "", kind, upd, src):
            findings.append(problem)
        rows.append({
            **base, "section_anchor": "", "url": f"{SITE_URL}/{route}/", "level": "0",
            "heading": "(page)", "freshness_contract": ";".join(c["id"] for c in page_contracts),
            "last_reconciled_commit": p_commit, "last_reconciled_date": p_date,
        })
        for h in heads:
            if h["level"] not in (2, 3):
                continue
            key = f"{route}#{h['anchor']}"
            seen_sections.add(key)
            sov = ov["sections"].get(key) or {}
            s_kind = sov.get("content_kind", kind)
            s_upd = sov.get("update_by", upd)
            s_src = str(sov.get("source_of_record") or src)
            s_trig = str(sov.get("stale_trigger") or trig)
            here = [c["id"] for c in page_contracts
                    if any(s and s in h["body"] for s in c["sentences"])]
            s_commit, s_date = find_stamp(h["body"])
            for problem in _validate_values(route, h["anchor"], s_kind, s_upd, s_src):
                findings.append(problem)
            rows.append({
                **base, "section_anchor": h["anchor"],
                "url": f"{SITE_URL}/{route}/#{h['anchor']}", "level": str(h["level"]),
                "heading": h["heading"], "content_kind": s_kind, "update_by": s_upd,
                "source_of_record": s_src, "stale_trigger": s_trig,
                "freshness_contract": ";".join(here),
                "last_reconciled_commit": s_commit or p_commit,
                "last_reconciled_date": s_date or p_date,
            })

    for route, path in sorted(app_pages.items(), key=lambda kv: (kv[0] != HOME_ROUTE, kv[0])):
        if route in pages:
            continue
        entry = mpages.get(route)
        if not entry or not entry.get("app"):
            findings.append(f"unclassified app route (not in the manifest's app_routes): "
                            f"{route} ({path.relative_to(site).as_posix()})")
            continue
        cls = entry["class"]
        if cls not in LEGACY_CLASSES:
            findings.append(f"app route with unknown class {cls!r}: {route}")
            continue
        pov = ov["pages"].get(route) or {}
        kind, upd = default_kind_update(cls, bool(entry.get("generator")))
        kind = pov.get("content_kind", kind)
        upd = pov.get("update_by", upd)
        src = page_source(route, entry, pov, m1, [])
        trig = str(pov.get("stale_trigger") or STALE_TRIGGER_DEFAULT[cls])
        for problem in _validate_values(route, "", kind, upd, src):
            findings.append(problem)
        rows.append({
            "route": route, "section_anchor": "", "url": route_url(route), "level": "0",
            "heading": "(page)", "content_kind": kind, "update_by": upd, "legacy_class": cls,
            "source_of_record": src, "stale_trigger": trig, "freshness_contract": "",
            "last_reconciled_commit": "", "last_reconciled_date": "",
        })

    generated: set[str] = set()
    for g in load_generated_routes(manifest):
        routes, problems = expand_generated(site, g)
        findings.extend(problems)
        cls = str(g.get("class") or "")
        if routes and cls not in LEGACY_CLASSES:
            findings.append(f"generated route with unknown class {cls!r}: {g['template']}")
            continue
        entry = {"generator": str(g.get("generator") or ""), "source": str(g.get("source") or ""),
                 "contract": []}
        for route in routes:
            if route in pages or route in app_pages or route in generated:
                findings.append(f"generated route is also another page: {route}")
                continue
            generated.add(route)
            pov = ov["pages"].get(route) or {}
            kind, upd = default_kind_update(cls, bool(entry["generator"]))
            kind = pov.get("content_kind", kind)
            upd = pov.get("update_by", upd)
            src = page_source(route, entry, pov, m1, [])
            trig = str(pov.get("stale_trigger") or g.get("stale_trigger") or STALE_TRIGGER_DEFAULT[cls])
            for problem in _validate_values(route, "", kind, upd, src):
                findings.append(problem)
            rows.append({
                "route": route, "section_anchor": "", "url": route_url(route), "level": "0",
                "heading": "(page)", "content_kind": kind, "update_by": upd, "legacy_class": cls,
                "source_of_record": src, "stale_trigger": trig, "freshness_contract": "",
                "last_reconciled_commit": "", "last_reconciled_date": "",
            })

    for st in load_staged_reports(manifest):
        route = str(st["path"]).strip("/")
        cls = str(st.get("class") or "")
        if cls not in LEGACY_CLASSES:
            findings.append(f"staged report with unknown class {cls!r}: {route}")
            continue
        if not (site / "public" / route).is_file():
            findings.append(f"staged report not in the site's public/ tree: {route}")
            continue
        if route in pages or route in app_pages or route in generated:
            findings.append(f"staged report is also another page: {route}")
            continue
        generated.add(route)
        pov = ov["pages"].get(route) or {}
        kind, upd = default_kind_update(cls, bool(st.get("generator")))
        upd = str(st.get("update_by") or upd)
        kind = pov.get("content_kind", kind)
        upd = pov.get("update_by", upd)
        entry = {"generator": str(st.get("generator") or ""), "source": str(st.get("source") or ""),
                 "contract": []}
        src = page_source(route, entry, pov, m1, [])
        trig = str(pov.get("stale_trigger") or st.get("stale_trigger") or STALE_TRIGGER_DEFAULT[cls])
        every = st.get("review_every_days")
        if every and "periodic" not in trig:
            trig = f"{trig}; periodic: at least every {every} days"
        for problem in _validate_values(route, "", kind, upd, src):
            findings.append(problem)
        rows.append({
            "route": route, "section_anchor": "", "url": f"{SITE_URL}/{route}", "level": "0",
            "heading": "(page)", "content_kind": kind, "update_by": upd, "legacy_class": cls,
            "source_of_record": src, "stale_trigger": trig, "freshness_contract": "",
            "last_reconciled_commit": "", "last_reconciled_date": "",
        })

    for key in sorted(ov["sections"]):
        if key not in seen_sections:
            findings.append(f"override points at a section that no longer exists: {key}")
    for route in sorted(ov["pages"]):
        if route not in pages and route not in app_pages and route not in generated:
            findings.append(f"override points at a page that is not published: {route}")
    return rows, findings


def _authority_of(site: Path, contract_id: str) -> str:
    cfg = site / "scripts" / "site-freshness-contracts.json"
    for c in json.loads(cfg.read_text(encoding="utf-8")).get("contracts", []):
        if c["id"] == contract_id:
            return c.get("authority", "")
    return ""


def unsourced_pages(rows: list[dict]) -> list[str]:
    return [r["route"] for r in rows
            if r["level"] == "0" and r["source_of_record"].startswith("UNSOURCED")]


def _validate_values(route: str, anchor: str, kind: str, upd: str, src: str) -> list[str]:
    where = f"{route}#{anchor}" if anchor else route
    out = []
    if kind not in CONTENT_KINDS:
        out.append(f"unclassified content_kind {kind!r}: {where}")
    if upd not in UPDATE_BY:
        out.append(f"unclassified update_by {upd!r}: {where}")
    if kind != "static" and not src.strip():
        out.append(f"dynamic row without a source_of_record: {where}")
    return out


# --------------------------------------------------------------------------
# Output
# --------------------------------------------------------------------------
def render_csv(rows: list[dict]) -> str:
    buf = io.StringIO()
    w = csv.DictWriter(buf, fieldnames=COLUMNS, lineterminator="\n")
    w.writeheader()
    for r in rows:
        w.writerow({k: r.get(k, "") for k in COLUMNS})
    return buf.getvalue()


def _ascii(s: str) -> str:
    """House style for the generated .md: ASCII only (CLAUDE.md; check_house_style.py).

    Site headings carry em-dashes and curly quotes. The rule's own doctrine is
    to fix the PRODUCER, so the Markdown view transliterates them with the same
    table tools/staging/ascii_normalize.py applies, and refuses a codepoint that
    table does not know rather than guessing. The CSV keeps the site's heading
    text verbatim: it is data, matched against the site, and the anchors and
    URLs in both files are ASCII already.
    """
    if s.isascii():
        return s
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "ascii_normalize", ROOT / "tools" / "staging" / "ascii_normalize.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    out, counts = mod.normalize(s)
    unmapped = [k for k in counts if k.startswith("UNMAPPED:")]
    if unmapped or not out.isascii():
        raise SystemExit(f"website-section-matrix: no ASCII mapping for {unmapped} in {s!r}; "
                         "add it to tools/staging/ascii_normalize.py CHAR_MAP")
    return out


def _md_cell(s: str) -> str:
    return _ascii(s).replace("|", "\\|").replace("\n", " ")


def render_md(rows: list[dict]) -> str:
    pages = [r for r in rows if r["level"] == "0"]
    sections = [r for r in rows if r["level"] != "0"]
    grid = Counter((r["content_kind"], r["update_by"]) for r in rows)
    out = [
        "# Website section matrix (v1)",
        "",
        "GENERATED by `tools/fullstack_docs/build_website_section_matrix.py --write` from",
        "the site's content, `website_content_manifest.yaml` and",
        "`website_section_overrides_v1.yaml`. Do not hand-edit: change an override and",
        "re-run. The machine-readable form is `tools/fullstack_docs/website_section_matrix_v1.csv`.",
        "",
        "Owner ruling 2026-12-07: every page and every section is categorized as static",
        "or dynamic, and as updated manually, automatically, or by AI, so each full-stack",
        "run knows what to update and why (AIF-033 M2).",
        "",
        f"Rows: {len(rows)} ({len(pages)} pages, {len(sections)} sections).",
        "",
        "| content_kind | manual | automatic | ai |",
        "| --- | ---: | ---: | ---: |",
    ]
    for k in CONTENT_KINDS:
        out.append(f"| {k} | " + " | ".join(str(grid[(k, u)]) for u in UPDATE_BY) + " |")
    uns = unsourced_pages(rows)
    if uns:
        out += ["", f"**Awaiting an owner decision:** {len(uns)} dynamic page(s) have no tracked",
                "source path yet (`UNSOURCED` in the overrides file), so no stale report can",
                "reach them: " + ", ".join(f"`{u}`" for u in uns) + "."]
    out += ["", "## Pages", "",
            "| Page | Class | Kind | Update by | Sections | Source of record |",
            "| --- | --- | --- | --- | ---: | --- |"]
    per_page = Counter(r["route"] for r in sections)
    for r in pages:
        out.append(f"| [{r['route']}]({r['url']}) | {r['legacy_class']} | {r['content_kind']} | "
                   f"{r['update_by']} | {per_page[r['route']]} | {_md_cell(r['source_of_record'])} |")
    out += ["", "## Sections", "",
            "Sections inherit their page's values unless an override says otherwise; an",
            "inherited value is not repeated here.", "",
            "| Section | Kind | Update by | Freshness contract | Reconciled |",
            "| --- | --- | --- | --- | --- |"]
    page_vals = {r["route"]: r for r in pages}
    for r in sections:
        p = page_vals[r["route"]]
        kind = r["content_kind"] if r["content_kind"] != p["content_kind"] else ""
        upd = r["update_by"] if r["update_by"] != p["update_by"] else ""
        rec = f"`{r['last_reconciled_commit']}` {r['last_reconciled_date']}" if r["last_reconciled_commit"] else ""
        indent = "&nbsp;&nbsp;" if r["level"] == "3" else ""
        out.append(f"| {indent}[{_md_cell(r['route'])} -- {_md_cell(r['heading'])}]({r['url']}) | "
                   f"{kind} | {upd} | {r['freshness_contract']} | {rec} |")
    return "\n".join(out) + "\n"


# --------------------------------------------------------------------------
# Stale report
# --------------------------------------------------------------------------
_PATHLIKE = re.compile(r"(?:site:)?[A-Za-z0-9_.\-]+(?:/[A-Za-z0-9_.\-*]+)+|[A-Za-z0-9_\-]+\.(?:cpp|hpp|h|py|yaml|yml|json|md|csv|dts|txt|mjs|ts|tsx|ps1|cmake)")


def source_paths(text: str) -> list[str]:
    return [m.group(0).rstrip(".,;:") for m in _PATHLIKE.finditer(text)]


def _matches(spec: str, changed: str) -> bool:
    if spec.startswith("site:"):
        return False
    if "/" not in spec:
        return changed.rsplit("/", 1)[-1] == spec
    if any(ch in spec for ch in "*?["):
        return fnmatch.fnmatch(changed, spec)
    return changed == spec or changed.startswith(spec.rstrip("/") + "/")


def stale_report(rows: list[dict], changed: list[str]) -> dict[str, list[tuple[dict, list[str]]]]:
    grouped: dict[str, list[tuple[dict, list[str]]]] = defaultdict(list)
    for r in rows:
        specs = source_paths(r["source_of_record"] + " " + r["stale_trigger"])
        hit = sorted({c for c in changed for s in specs if _matches(s, c)})
        if hit:
            grouped[r["update_by"]].append((r, hit))
    return grouped


def changed_from_range(engine: Path, rng: str) -> list[str]:
    out = subprocess.run(["git", "--no-optional-locks", "diff", "--name-only", rng],
                         cwd=engine, capture_output=True, text=True, check=True).stdout
    return [line.strip() for line in out.splitlines() if line.strip()]


# --------------------------------------------------------------------------
# Built-site verification
# --------------------------------------------------------------------------
_HID = re.compile(r"<h([23])[^>]*\bid=\"([^\"]+)\"")


def verify_built(site: Path, rows: list[dict]) -> list[str]:
    problems = []
    by_route: dict[str, set] = defaultdict(set)
    for r in rows:
        if r["level"] != "0":
            by_route[r["route"]].add(r["section_anchor"])
    for route, anchors in by_route.items():
        f = site / "out" / route / "index.html"
        if not f.exists():
            problems.append(f"no built page: {route}")
            continue
        built = {m.group(2) for m in _HID.finditer(f.read_text(encoding="utf-8"))}
        for a in sorted(anchors - built):
            problems.append(f"{route}#{a}: derived anchor not in the built page")
        for a in sorted(built - anchors):
            problems.append(f"{route}#{a}: built anchor not derived")
    return problems


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", required=True, type=Path)
    ap.add_argument("--manifest", type=Path, default=MANIFEST)
    ap.add_argument("--overrides", type=Path, default=OVERRIDES)
    ap.add_argument("--csv", type=Path, default=CSV_PATH)
    ap.add_argument("--md", type=Path, default=MD_PATH)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--check", action="store_true")
    mode.add_argument("--stale-report", action="store_true")
    mode.add_argument("--verify-built", action="store_true")
    ap.add_argument("--changed-paths", nargs="*", default=[],
                    help="changed ccode paths, or @file with one path per line")
    ap.add_argument("--range", help="ccode commit range A..B (needs --engine-root)")
    ap.add_argument("--engine-root", type=Path, default=ROOT)
    a = ap.parse_args(argv)

    site = a.site_root.resolve()
    rows, findings = derive(site, a.manifest, a.overrides)

    if a.write:
        if findings:
            print("website-section-matrix: refusing to write -- unclassified rows:")
            for f in findings:
                print(f"  - {f}")
            return 2
        a.csv.write_text(render_csv(rows), encoding="utf-8", newline="\n")
        a.md.parent.mkdir(parents=True, exist_ok=True)
        a.md.write_text(render_md(rows), encoding="utf-8", newline="\n")
        pages = sum(1 for r in rows if r["level"] == "0")
        print(f"website-section-matrix: wrote {len(rows)} rows ({pages} pages, "
              f"{len(rows) - pages} sections) -> {a.csv.name}, {a.md.name}")
        return 0

    if a.check:
        expected = render_csv(rows)
        actual = a.csv.read_text(encoding="utf-8") if a.csv.exists() else ""
        if actual != expected:
            old = {(r["route"], r["section_anchor"]) for r in csv.DictReader(io.StringIO(actual))} if actual else set()
            new = {(r["route"], r["section_anchor"]) for r in rows}
            for route, anchor in sorted(old - new):
                findings.append(f"matrix row points at a page or anchor that no longer exists: {route}#{anchor}")
            for route, anchor in sorted(new - old):
                findings.append(f"page or section missing from the matrix: {route}#{anchor}")
            if not (old ^ new):
                findings.append("matrix CSV is out of date versus the site (values changed); re-run --write")
        if findings:
            print(f"website-section-matrix: FAIL -- {len(findings)} finding(s)")
            for f in findings[:200]:
                print(f"  - {f}")
            return 2
        pages = sum(1 for r in rows if r["level"] == "0")
        print(f"website-section-matrix: PASS -- {len(rows)} rows ({pages} pages, "
              f"{len(rows) - pages} sections) classified and current")
        unsourced = unsourced_pages(rows)
        if unsourced:
            print(f"website-section-matrix: advisory -- {len(unsourced)} dynamic page(s) "
                  "marked UNSOURCED await an owner decision:")
            for route in unsourced:
                print(f"  - {route}")
        return 0

    if a.verify_built:
        problems = verify_built(site, rows)
        if problems:
            print(f"website-section-matrix: verify-built FAIL -- {len(problems)} mismatch(es)")
            for p in problems[:200]:
                print(f"  - {p}")
            return 2
        print(f"website-section-matrix: verify-built PASS -- every derived anchor is in the built site")
        return 0

    # --stale-report
    changed: list[str] = []
    for item in a.changed_paths:
        if item.startswith("@"):
            changed += [x.strip() for x in Path(item[1:]).read_text(encoding="utf-8").splitlines() if x.strip()]
        else:
            changed.append(item.replace("\\", "/"))
    if a.range:
        changed += changed_from_range(a.engine_root.resolve(), a.range)
    grouped = stale_report(rows, changed)
    total = sum(len(v) for v in grouped.values())
    print(f"website-section-matrix: stale report -- {len(changed)} changed path(s), {total} row(s) to revisit")
    for upd in UPDATE_BY:
        items = grouped.get(upd) or []
        if not items:
            continue
        print(f"\n== {upd} ({len(items)}) ==")
        for r, hit in items:
            where = r["url"]
            print(f"  {where}  [{r['legacy_class']}]  <- {', '.join(hit)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
