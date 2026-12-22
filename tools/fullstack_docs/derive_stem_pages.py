#!/usr/bin/env python3
"""Derive the website STEM pages from the STEM source chapter.

@dottalk.file tools/fullstack_docs/derive_stem_pages.py
owns: x64base-site content/docs/labtalk/stem.mdx and content/docs/labtalk/stem/*.mdx

Source of record: labtalk/stem/LABTALK_STEM_NEEDS_V1.md (manual part art-stem,
anchor ANCHOR-LABTALK-STEM). The manual chapter is the source and the site pages
are derived from it, so the two never drift: edit the source, then re-run this.

The source marks each page with an HTML comment:
    <!-- stem-hub | <title> | <description> -->
    <!-- stem-page: <slug> | <title> | <description> -->
Text after a marker, up to the next marker, is that page's body. The first
"## " heading of a field page repeats its title and is dropped (the site prints
the title from front matter).

Usage:
    python tools/fullstack_docs/derive_stem_pages.py --site-root <x64base-site> [--check]
--check writes nothing and exits 1 if any derived page differs or is missing,
or if the site holds a stem page the source no longer names.
"""
from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "labtalk" / "stem" / "LABTALK_STEM_NEEDS_V1.md"
SOURCE_REL = "labtalk/stem/LABTALK_STEM_NEEDS_V1.md"
HUB_ROUTE = "/docs/labtalk/stem"
MARKER = re.compile(r"^<!-- stem-(hub|page: ([a-z0-9-]+)) \| (.+?) \| (.+?) -->\s*$")


def parse(text: str) -> list[dict]:
    pages: list[dict] = []
    cur: dict | None = None
    for line in text.splitlines():
        m = MARKER.match(line)
        if m:
            cur = {
                "slug": None if m.group(1) == "hub" else m.group(2),
                "title": m.group(3).strip(),
                "description": m.group(4).strip(),
                "body": [],
            }
            pages.append(cur)
            continue
        if cur is not None:
            cur["body"].append(line)
    if not pages or pages[0]["slug"] is not None:
        raise SystemExit("source must start its pages with a stem-hub marker")
    slugs = [p["slug"] for p in pages[1:]]
    if len(set(slugs)) != len(slugs):
        raise SystemExit("duplicate stem-page slug in source")
    return pages


def esc(s: str) -> str:
    return s.replace("\\", "\\\\").replace('"', '\\"')


def render(page: dict) -> str:
    body = list(page["body"])
    if page["slug"] is not None:
        # drop the repeated "## Title" heading
        for i, line in enumerate(body):
            if line.strip():
                if line.startswith("## "):
                    del body[i]
                break
    text = "\n".join(body).strip("\n")
    out = [
        "---",
        # A YAML comment: the site renders pages as Markdown, so a {/* */} note
        # in the body would show up as visible text.
        f"# Derived from {SOURCE_REL} by tools/fullstack_docs/derive_stem_pages.py. Do not edit; edit the source and re-run.",
        f'title: "{esc(page["title"])}"',
        f'description: "{esc(page["description"])}"',
        "---",
        "",
        text,
        "",
    ]
    if page["slug"] is not None:
        out += [
            "---",
            "",
            f"This page is one field of [STEM: Where x64base Could Fill a Need]({HUB_ROUTE}),",
            "which explains the question, the definition we use, and the credits.",
            "",
        ]
    return "\n".join(out)


def targets(site_root: Path, pages: list[dict]) -> dict[Path, str]:
    base = site_root / "content" / "docs" / "labtalk"
    result: dict[Path, str] = {}
    for p in pages:
        path = base / "stem.mdx" if p["slug"] is None else base / "stem" / f"{p['slug']}.mdx"
        result[path] = render(p)
    return result


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", required=True, type=Path)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--source", type=Path, default=SOURCE)
    a = ap.parse_args()

    pages = parse(a.source.read_text(encoding="utf-8"))
    want = targets(a.site_root, pages)
    stem_dir = a.site_root / "content" / "docs" / "labtalk" / "stem"
    extra = sorted(p for p in stem_dir.glob("*.mdx") if p not in want) if stem_dir.exists() else []

    bad = 0
    for path, text in want.items():
        have = path.read_text(encoding="utf-8") if path.exists() else None
        if have == text:
            print(f"SAME   {path.relative_to(a.site_root)}")
            continue
        bad += 1
        if a.check:
            print(f"{'MISSING' if have is None else 'DRIFT':6} {path.relative_to(a.site_root)}")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(text.encode("utf-8"))
            print(f"WROTE  {path.relative_to(a.site_root)}")
    for path in extra:
        bad += 1
        print(f"EXTRA  {path.relative_to(a.site_root)} (not in source; remove it by hand)")
    print(f"{len(want)} pages, {bad} {'differ' if a.check else 'changed or extra'}")
    if a.check and bad:
        return 1
    return 1 if extra else 0


if __name__ == "__main__":
    sys.exit(main())
