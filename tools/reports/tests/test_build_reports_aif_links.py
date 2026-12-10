"""Every AIF-NNN on the AI Portal report is a live link to its GitHub home.

Owner request 2026-12-10 (lane AIF-060): AIF lanes land by pull request on the
public deraldg/x64base, so the report must not show a bare lane number. Runs the
builder into a temp dir, as the dynamic gateway does per request, and asserts on
the rendered AI_PORTAL_REPORT.html. Skips cleanly if the builder deps are missing.
"""

import importlib.util
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path


REPO = Path(__file__).resolve().parents[3]
BUILDER = REPO / "tools" / "reports" / "build_reports.py"
AIF = re.compile(r"\bAIF-\d{3,}\b")
# Segments where an AIF number is NOT page text: links (already linked), the
# <title>, style/script, and the tags themselves (attribute values).
SKIP = re.compile(r"(<a\b[^>]*>.*?</a>|<(script|style|title)\b.*?</\2>|<[^>]+>)", re.S | re.I)
GH = "https://github.com/deraldg/x64base/"


@unittest.skipUnless(BUILDER.is_file(), "build_reports.py not found")
@unittest.skipUnless(importlib.util.find_spec("yaml") is not None, "pyyaml not installed")
class AifLinkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="dottalk-aiflinks-test-")
        out = Path(cls._tmp.name)
        result = subprocess.run(
            [sys.executable, str(BUILDER), "--root", str(REPO), "--out", str(out)],
            cwd=str(REPO), capture_output=True, text=True, encoding="utf-8",
            errors="replace", timeout=120, check=False,
        )
        cls.returncode, cls.stderr = result.returncode, result.stderr or ""
        portal = out / "AI_PORTAL_REPORT.html"
        cls.html = portal.read_text(encoding="utf-8", errors="replace") if portal.is_file() else ""

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_builder_succeeds(self):
        self.assertEqual(self.returncode, 0, f"build_reports.py failed:\n{self.stderr[-800:]}")
        self.assertTrue(self.html, "AI_PORTAL_REPORT.html was not emitted")

    def test_no_bare_aif_number_in_page_text(self):
        text = SKIP.sub(lambda m: "" if m.group(0)[:2].lower() == "<a" or m.group(2) else " ",
                        self.html)
        bare = sorted(set(AIF.findall(text)))
        self.assertEqual(bare, [], f"AIF numbers shown without a link: {bare[:10]}")

    def test_every_aif_link_points_at_the_repo(self):
        links = re.findall(r'<a\b[^>]*href="([^"]*)"[^>]*>(?:<code>)?(AIF-\d{3,})', self.html)
        self.assertTrue(links, "no AIF links rendered")
        off = [(h, a) for h, a in links if not h.startswith(GH)]
        self.assertEqual(off, [], f"AIF links off the repo: {off[:5]}")

    def test_lane_tables_offer_pull_request_search(self):
        self.assertIn(GH + "pulls?q=is%3Apr+%22AIF-", self.html)


if __name__ == "__main__":
    unittest.main()
