"""Regression checks for the manual assembler's heading ids and page cleanup.

Covers three defects found in the 2026-12-07 scratch build of the full manual:
TOC/index links built with an id rule pandoc does not use (32 dead targets),
YAML front matter from user pages bleeding into the render, and `# comment`
lines inside fenced code being demoted and collected as headings.
"""

from __future__ import annotations

import shutil
import subprocess
import sys
import unittest
from pathlib import Path


MANUALGEN_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MANUALGEN_ROOT))

import assemble_manual as am  # noqa: E402


CASES = {
    "Command Surface, Dispatch & Entry Variants": "command-surface-dispatch--entry-variants",
    "DEV-08 DBF x32 / x64 Formats": "dev-08-dbf-x32--x64-formats",
    "Colophon \u2014 build provenance": "colophon--build-provenance",
    "2. Establish a fresh evidence directory": "2-establish-a-fresh-evidence-directory",
    "The `SET ORDER` command": "the-set-order-command",
    "See [DEV-02](dev-02.md) first": "see-dev-02-first",
    "snake_case and dot.names": "snake_case-and-dotnames",
}


class HeadingIdTests(unittest.TestCase):
    def test_known_cases(self) -> None:
        for text, expected in CASES.items():
            with self.subTest(text=text):
                self.assertEqual(am.heading_id(text), expected)

    @unittest.skipUnless(shutil.which("pandoc"), "pandoc not on PATH")
    def test_matches_pandoc_gfm(self) -> None:
        md = "\n\n".join("## " + text for text in CASES)
        html = subprocess.run(
            ["pandoc", "--from=gfm", "--to=html5"],
            input=md.encode("utf-8"), stdout=subprocess.PIPE, check=True,
        ).stdout.decode("utf-8")
        for text in CASES:
            with self.subTest(text=text):
                self.assertIn('id="%s"' % am.heading_id(text), html)

    def test_duplicates_number_like_pandoc(self) -> None:
        headings: list = []
        used = {"table-of-contents"}
        am.collect_headings("p", "## Overview\n\n## Overview\n\n## Table of Contents\n", headings, used)
        self.assertEqual([h[2] for h in headings],
                         ["overview", "overview-1", "table-of-contents-1"])


class PageCleanupTests(unittest.TestCase):
    def test_front_matter_is_stripped(self) -> None:
        page = "---\npage_id: USER-X\ntitle: X\n---\n# X\n\nBody\n"
        self.assertEqual(am.strip_front_matter(page), "# X\n\nBody\n")

    def test_fenced_yaml_header_and_plain_rule_are_kept(self) -> None:
        fenced = "# DEV-21 Build System\n\n```yaml\npage_id: DEV-21\n```\n"
        self.assertEqual(am.strip_front_matter(fenced), fenced)
        rule = "# Title\n\n---\n\ntext\n"
        self.assertEqual(am.strip_front_matter(rule), rule)

    def test_code_comments_are_not_headings(self) -> None:
        md = "# Real\n\n```powershell\n# not a heading\ncd D:\\code\n```\n\n## Also real\n"
        self.assertIn("\n# not a heading\n", am.demote(md, 1))
        headings: list = []
        am.collect_headings("p", md, headings, set())
        self.assertEqual([h[1] for h in headings], ["Real", "Also real"])


if __name__ == "__main__":
    unittest.main()
