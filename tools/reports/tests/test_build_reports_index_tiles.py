"""Every count tile on the AI index opens the list it counts.

Owner 2026-12-14, on the live view at localhost:3000/AI/: "links from the number
cards to the items". Each tile links to its list's own anchor, and that anchor
must exist on the page the builder emits. In a --public build a tile whose page
is restricted stays a plain tile (no dead link).

build_reports.py runs on import, so the test runs it into a temp dir, like
test_build_reports_closed_lanes.py. It needs the BBS and identity DBFs, which are
local runtime data (dottalkpp/data/metadata/bbs, .../identity); a clone without
them skips.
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
MD = REPO / "dottalkpp" / "data" / "metadata"

TILE = re.compile(r'<(a|div) class="kpi"(?: href="([^"]+)")?><div class="n">([^<]*)</div>'
                  r'<div class="l">([^<]*)</div>')

EXPECTED = {
    "BBS boards": "BBS_BOARDS_REPORT.html#boards",
    "Posts": "BBS_BOARDS_REPORT.html#posts",
    "Members": "BBS_ACCESS_REPORT.html#members",
    "Lanes": "AI_PORTAL_REPORT.html#lanes",
    "Open rulings": "AIF_RULINGS_REPORT.html#open",
    "Open items due": "OPEN_ITEMS_REPORT.html#due",
}
RESTRICTED_PAGES = {"BBS_ACCESS_REPORT.html", "AIF_RULINGS_REPORT.html", "OPEN_ITEMS_REPORT.html"}


def _data_ok() -> bool:
    return (MD / "bbs" / "SYSBOARD.dbf").is_file() and (MD / "identity" / "SYSMEMBER.dbf").is_file()


def _build(out: Path, *extra: str) -> subprocess.CompletedProcess:
    return subprocess.run(
        [sys.executable, str(BUILDER), "--root", str(REPO), "--out", str(out),
         "--source", "fragments", *extra],
        cwd=str(REPO), capture_output=True, text=True, encoding="utf-8",
        errors="replace", timeout=300, check=False)


def _index_tiles(out: Path) -> dict:
    html = (out / "index.html").read_text(encoding="utf-8", errors="replace")
    return {label: href for _tag, href, _n, label in TILE.findall(html)}


@unittest.skipUnless(importlib.util.find_spec("yaml") is not None, "pyyaml not installed")
@unittest.skipUnless(_data_ok(), "no local BBS/identity DBFs in this clone")
class IndexTileLinkTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls._tmp = tempfile.TemporaryDirectory(prefix="dottalk-tiles-")
        base = Path(cls._tmp.name)
        cls.internal, cls.public = base / "internal", base / "public"
        cls.r_int = _build(cls.internal)
        cls.r_pub = _build(cls.public, "--public")

    @classmethod
    def tearDownClass(cls):
        cls._tmp.cleanup()

    def test_builds_succeed(self):
        self.assertEqual(self.r_int.returncode, 0, self.r_int.stderr[-800:])
        self.assertEqual(self.r_pub.returncode, 0, self.r_pub.stderr[-800:])

    def test_internal_tiles_link_to_their_lists(self):
        tiles = _index_tiles(self.internal)
        for label in ("BBS boards", "Posts", "Members", "Lanes"):
            self.assertIn(label, tiles)
        for label, href in tiles.items():
            with self.subTest(tile=label):
                self.assertEqual(href, EXPECTED[label])
                page, _, frag = href.partition("#")
                target = self.internal / page
                self.assertTrue(target.is_file(), f"{page} not emitted")
                self.assertIn(f'id="{frag}"', target.read_text(encoding="utf-8", errors="replace"))

    def test_public_tiles_never_link_to_a_restricted_page(self):
        tiles = _index_tiles(self.public)
        for label, href in tiles.items():
            with self.subTest(tile=label):
                if EXPECTED[label].split("#")[0] in RESTRICTED_PAGES:
                    self.assertFalse(href, f"{label} links to a restricted page in a public build")
                else:
                    self.assertEqual(href, EXPECTED[label])
                    page, _, frag = href.partition("#")
                    self.assertIn(f'id="{frag}"', (self.public / page).read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
