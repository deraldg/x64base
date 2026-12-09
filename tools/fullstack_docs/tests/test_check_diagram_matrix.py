from __future__ import annotations

import csv
import importlib.util
import tempfile
import unittest
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[3]
MODULE_PATH = REPO_ROOT / "tools" / "fullstack_docs" / "check_diagram_matrix.py"
SPEC = importlib.util.spec_from_file_location("check_diagram_matrix", MODULE_PATH)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)

GOOD_SVG = '<svg xmlns="http://www.w3.org/2000/svg"><rect width="1" height="1"/></svg>\n'


class DiagramMatrixTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name) / "ccode"
        self.site = Path(self.tmp.name) / "site"
        (self.root / "d").mkdir(parents=True)
        (self.site / "public/images").mkdir(parents=True)
        (self.site / "content/docs").mkdir(parents=True)

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, rel, text, base=None):
        p = (base or self.root) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")

    def matrix(self, **over):
        row = {f: "" for f in MODULE.FIELDS}
        row.update(diagram_id="DIAG-T-001", owner_lane="t",
                   source_asset_path="d/a.svg", source_kind="hand-svg",
                   manual_targets="DEV-1", proof_level="x", review_status="promoted")
        row.update(over)
        path = self.root / MODULE.MATRIX_REL
        path.parent.mkdir(parents=True, exist_ok=True)
        with path.open("w", newline="", encoding="utf-8") as f:
            w = csv.DictWriter(f, fieldnames=MODULE.FIELDS, quoting=csv.QUOTE_ALL)
            w.writeheader()
            w.writerow(row)

    def run_check(self, site=False):
        return MODULE.check(self.root, self.site if site else None)

    def test_good_hand_svg_passes(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix()
        self.assertEqual(self.run_check()[0], 0)

    def test_raster_kind_on_promoted_row_fails(self):
        self.write("d/a.png", "x")
        self.matrix(source_asset_path="d/a.png", source_kind="raster")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertIn("not a free-tool kind", msgs[0])

    def test_raster_kind_on_retired_row_passes(self):
        self.write("d/a.png", "x")
        self.matrix(source_asset_path="d/a.png", source_kind="raster",
                    review_status="retired")
        self.assertEqual(self.run_check()[0], 0)

    def test_svg_wrapping_a_png_fails(self):
        self.write("d/a.svg", '<svg><image href="data:image/png;base64,AAAA"/></svg>')
        self.matrix()
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertIn("embeds a raster", msgs[0])

    def test_fenced_mermaid_fails(self):
        self.write("d/a.mmd", "```mermaid\nflowchart TB\n  a-->b\n```\n")
        self.matrix(source_asset_path="d/a.mmd", source_kind="mermaid")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertIn("markdown fence", msgs[0])

    def test_svg_template_needs_template(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(source_kind="svg-template")
        self.assertEqual(self.run_check()[0], 1)
        self.write("d/templates/a.svg.in", GOOD_SVG)
        self.assertEqual(self.run_check()[0], 0)

    def test_missing_source_fails(self):
        self.matrix()
        self.assertEqual(self.run_check()[0], 1)

    def test_site_target_must_show_asset(self):
        self.write("d/a.svg", GOOD_SVG)
        self.write("public/images/a.svg", GOOD_SVG, self.site)
        self.write("content/docs/p.mdx", "no image here\n", self.site)
        self.matrix(site_asset_path="public/images/a.svg", website_targets="/docs/p")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("does not show", msgs[0])
        self.write("content/docs/p.mdx", "![a](/images/a.svg)\n", self.site)
        self.assertEqual(self.run_check(site=True)[0], 0)

    def test_missing_site_asset_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(site_asset_path="public/images/gone.svg")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("does not exist in the site tree", msgs[0])

    def test_wrong_columns_is_malformed(self):
        path = self.root / MODULE.MATRIX_REL
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("diagram_id,other\nX,y\n", encoding="utf-8")
        self.assertEqual(self.run_check()[0], 2)


if __name__ == "__main__":
    unittest.main()
