#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the one refresh of the website section matrix before a publish -- engine CSV first, then the site's carried copy
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/refresh_site_matrix.py --site-root <site tree>
# invoked_by: whoever prepares an x64base.com publish
"""Refresh the website section matrix once, just before a publish.

WHY (owner "yea" 2026-12-22). Every site pull request used to regenerate the
matrix, so any two of them clashed in the same generated files. Now an ordinary
site pull request carries only its pages (plus, for a new page, its entry in
website_content_manifest.yaml here), and this refresh runs once per publish.

It writes nothing of its own. It runs the two generators that already exist, in
the only order that works:

  1. build_website_section_matrix.py --write     the CSV and its Markdown view, here
  2. derive-section-matrix-authority.mjs         the site's copy of that CSV

The site copy is stamped with the engine commit it came from, so step 2 waits
until step 1's files are committed on a lane branch. Run it, commit what it
names, run it again: it is safe to repeat, and says what is left each time.

  python tools/fullstack_docs/refresh_site_matrix.py --site-root <site tree>

Use lane worktrees for both trees, with the site one at the tip of the site
branch. Two pull requests come out: the engine one merges first (put
"Depends-on: #N" in the site one). publish-github-pages.mjs refuses to publish
until both are merged.

Exit code: 0 both sides current; 1 something is left to commit; 2 it failed.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
ENGINE_FILES = ["tools/fullstack_docs/website_section_matrix_v1.csv",
                "docs/maintenance/lanes/full_stack_documentation/WEBSITE_SECTION_MATRIX_V1.md"]
SITE_FILES = ["public/artifacts/website-section-matrix-v1.json"]


def uncommitted(tree: Path, paths: list[str]) -> list[str]:
    out = subprocess.run(["git", "--no-optional-locks", "-C", str(tree), "status", "--porcelain", "--", *paths],
                         capture_output=True, text=True, check=True).stdout
    return [line[3:] for line in out.splitlines() if line.strip()]


def left_to_commit(tree: Path, paths: list[str]) -> None:
    print(f"\nCommit these on a lane branch in {tree}, then run this again:")
    for p in paths:
        print(f"  {p}")


def refresh(site: Path, root: Path = ROOT, run=subprocess.run) -> int:
    generator = root / "tools" / "fullstack_docs" / "build_website_section_matrix.py"
    if run([sys.executable, str(generator), "--site-root", str(site), "--write"]).returncode:
        return 2
    todo = uncommitted(root, ENGINE_FILES)
    if todo:
        left_to_commit(root, todo)
        return 1

    node = shutil.which("node")
    if not node:
        print("STOP: node not found; the site's generator needs it.", file=sys.stderr)
        return 2
    derive = [node, "scripts/derive-section-matrix-authority.mjs", "--engine", str(root)]
    # The stamp names the engine commit, so compare the rows' hash, not the file:
    # an unrelated engine commit is no reason for a new site commit.
    if not same_rows(site, root):
        if run(derive, cwd=site).returncode:
            return 2
    todo = uncommitted(site, SITE_FILES)
    if todo:
        left_to_commit(site, todo)
        return 1
    print("\nMatrix is current on both sides. Once both pull requests are merged, publish with .\\Publish-Site.ps1.")
    return 0


def same_rows(site: Path, root: Path) -> bool:
    artifact = site / SITE_FILES[0]
    if not artifact.is_file():
        return False
    csv_bytes = (root / ENGINE_FILES[0]).read_bytes().replace(b"\r\n", b"\n")
    return json.loads(artifact.read_text(encoding="utf-8")).get("source_sha256_lf") == \
        hashlib.sha256(csv_bytes).hexdigest()


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--site-root", required=True, type=Path)
    a = ap.parse_args(argv)
    site = a.site_root.resolve()
    if not (site / "scripts" / "derive-section-matrix-authority.mjs").is_file():
        print(f"STOP: {site} is not the x64base.com site tree.", file=sys.stderr)
        return 2
    return refresh(site)


if __name__ == "__main__":
    sys.exit(main())
