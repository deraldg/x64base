#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: gate
# owns: runs the fail-closed website matrix checks before publication
# project: project.x64base.runtime
# lane:
# owner: member.derald
# status: candidate
# entry: python tools/fullstack_docs/website_matrix_check.py --root <ccode root> --site-root <site root>
# invoked_by: tools/fullstack_docs/run_fullstack_docs.py
"""Run the fail-closed website matrix checks before publication ascent."""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path
from typing import Callable


Runner = Callable[..., subprocess.CompletedProcess[str]]


def commands(root: Path, site_root: Path) -> list[tuple[str, list[str]]]:
    python = sys.executable
    tools = root / "tools" / "fullstack_docs"
    content = site_root / "content"
    return [
        (
            "content_inventory",
            [
                python,
                str(tools / "validate_website_content_manifest.py"),
                "--manifest",
                str(tools / "website_content_manifest.yaml"),
                "--content-root",
                str(content),
            ],
        ),
        (
            "fullstack_publication_entry",
            [
                python,
                str(tools / "docpush_preflight.py"),
                "--root",
                str(root),
                "--site-root",
                str(site_root),
                "--catalog",
                str(content / "docs" / "dottalk" / "command-catalog.mdx"),
            ],
        ),
        (
            # The figure on the command catalog page and in the manual (DEV-05.1)
            # draws two counts. They are calculated from source, never typed
            # (owner 2026-12-28): the site's copy must be the template drawn with
            # this tree's counts.
            "command_diagram",
            [
                python,
                str(tools / "command_catalog_sync.py"),
                "diagram-check",
                "--source-root",
                str(root),
                "--diagram",
                str(site_root / "public" / "images" / "dottalk" / "command_reference_harvest_v1.svg"),
            ],
        ),
        (
            "function_catalog",
            [
                python,
                str(tools / "command_catalog_sync.py"),
                "fn-check",
                "--source-root",
                str(root),
                "--catalog",
                str(content / "docs" / "dottalk" / "function-catalog.mdx"),
            ],
        ),
        (
            "error_codes",
            [
                python,
                str(tools / "command_catalog_sync.py"),
                "err-check",
                "--source-root",
                str(root),
                "--page",
                str(content / "docs" / "engine" / "error-codes.mdx"),
            ],
        ),
        (
            "locales",
            [
                python,
                str(tools / "command_catalog_sync.py"),
                "loc-check",
                "--source-root",
                str(root),
                "--page",
                str(content / "docs" / "engine" / "messaging-and-localization.mdx"),
            ],
        ),
        (
            # The accomplishments ledger (owner rulings 2026-12-10/11): /news,
            # the roadmap's built tables and the Pinocchio proof record and
            # growth chart are views of SYSACCOMP/SYSACCANCH. Every anchor must
            # resolve and the tables must match their import CSVs.
            "accomplishments_ledger",
            [
                python,
                str(tools / "accomplishments.py"),
                "check",
                "--site-root",
                str(site_root),
            ],
        ),
        (
            # ... and the export the site derives from must be current.
            "accomplishments_export",
            [python, str(tools / "accomplishments.py"), "export", "--check"],
        ),
        (
            # Every other output an engine-tree generator owns: the regression
            # list, the capability file, the Vocabulary Index, the STEM pages and
            # the xBase family page. Their generators existed and nothing ran
            # them (AIF-214, 2026-12-28); the full-stack run now rewrites them.
            "generated_pages",
            [
                python,
                str(tools / "site_generated_pages.py"),
                "check",
                "--root",
                str(root),
                "--site-root",
                str(site_root),
            ],
        ),
        (
            "section_inventory",
            [
                python,
                str(tools / "build_website_section_matrix.py"),
                "--site-root",
                str(site_root),
                "--check",
            ],
        ),
    ]


def advisories(root: Path, site_root: Path) -> list[tuple[str, list[str]]]:
    """Checks that report but never fail the matrix.

    news_freshness (owner 2026-12-10): /news is fed by a hand-approved working
    log, so a release with no entry is a reason to draft one, not to block a
    publication. Exit 3 means behind; it prints what is newer than the log.

    staged_reports (owner 2026-12-10): the /AI/ portal report is a generated
    page staged into site public/AI by stage_public.py; it is behind when an
    intake-queue AIF row is missing from it or an AIF number on it is not a link.

    staged_manual (owner 2026-12-28: "updated with each fullstack"): the served
    developer manual under public/downloads/current is staged by the full-stack
    run's site stage. Between runs it falls behind; exit 3 says by how much.
    """
    return [
        (
            "staged_manual",
            [
                sys.executable,
                str(root / "tools" / "fullstack_docs" / "stage_assembled_manual_to_site.py"),
                "--site-root",
                str(site_root),
                "--check",
            ],
        ),
        (
            "staged_reports",
            [
                sys.executable,
                str(root / "tools" / "reports" / "stage_public.py"),
                "--root",
                str(root),
                "--site",
                str(site_root / "public" / "AI"),
                "--check",
            ],
        ),
        (
            "news_freshness",
            [
                sys.executable,
                str(root / "tools" / "fullstack_docs" / "draft_news_milestones.py"),
                "--site-root",
                str(site_root),
                "--engine-root",
                str(root),
                "--check",
            ],
        ),
    ]


def run_matrix_check(root: Path, site_root: Path, runner: Runner = subprocess.run) -> list[str]:
    failed: list[str] = []
    for label, command in commands(root, site_root) + advisories(root, site_root):
        result = runner(
            command,
            cwd=root,
            text=True,
            capture_output=True,
            check=False,
        )
        print(f"== website matrix: {label} ==")
        if result.stdout:
            print(result.stdout.rstrip())
        if result.stderr:
            print(result.stderr.rstrip(), file=sys.stderr)
        if result.returncode != 0 and label not in {lbl for lbl, _ in advisories(root, site_root)}:
            failed.append(label)
        elif result.returncode != 0:
            print(f"(advisory only: {label} does not fail the matrix)")
    return failed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, required=True, help="ccode authority root")
    parser.add_argument("--site-root", type=Path, required=True, help="website source root")
    parser.add_argument(
        "--harvest", type=Path, default=None,
        help="the promoted harvest folder, when it is not inside --root (a run "
             "worktree has none: the folder is gitignored). The checks this one "
             "runs read it from X64BASE_HARVEST_DIR",
    )
    args = parser.parse_args()
    if args.harvest:
        os.environ["X64BASE_HARVEST_DIR"] = str(args.harvest.resolve())
    failed = run_matrix_check(args.root.resolve(), args.site_root.resolve())
    if failed:
        print("website-matrix-check: FAIL -- " + ", ".join(failed))
        return 2
    print("website-matrix-check: PASS -- all hard publication relationships are current")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
