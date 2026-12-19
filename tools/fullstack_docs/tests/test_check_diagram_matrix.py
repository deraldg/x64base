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
        self.write(str(MODULE.MANIFEST_REL), "parts:\n  - id: dev-01\n  - id: art-x\n")

    def tearDown(self):
        self.tmp.cleanup()

    def write(self, rel, text, base=None):
        p = (base or self.root) / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")

    def matrix(self, **over):
        row = {f: "" for f in MODULE.FIELDS}
        row.update(diagram_id="DIAG-T-001", title="Test diagram", owner_lane="t",
                   source_asset_path="d/a.svg", source_kind="hand-svg",
                   manual_targets="DEV-01", proof_level="x", review_status="promoted")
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

    def test_orphan_mermaid_source_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.write("labtalk/diagrams/stray_v1.mmd", "flowchart TB\n  a-->b\n")
        self.matrix()
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertTrue(any("orphan mermaid source labtalk/diagrams/stray_v1.mmd" in m
                            for m in msgs), msgs)

    def test_registered_candidate_mermaid_is_not_an_orphan(self):
        self.write("labtalk/diagrams/kept_v1.mmd", "flowchart TB\n  a-->b\n")
        self.matrix(source_asset_path="labtalk/diagrams/kept_v1.mmd",
                    source_kind="mermaid", manual_targets="", review_status="candidate")
        rc, msgs, _ = self.run_check()
        self.assertEqual((rc, msgs), (0, []))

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

    def local_only_site(self):
        self.write("scripts/strip-local-only-output.mjs",
                   'export const LOCAL_ONLY_DIRS = ["reports", "retro", "lab", "portal"];\n',
                   self.site)

    def test_site_local_only_list_is_read_from_the_site(self):
        self.local_only_site()
        self.assertEqual(MODULE.site_local_only_dirs(self.site),
                         ["reports", "retro", "lab", "portal"])

    def test_missing_local_only_page_is_a_note_not_a_finding(self):
        self.local_only_site()
        self.write("d/a.svg", GOOD_SVG)
        self.write("public/images/a.svg", GOOD_SVG, self.site)
        self.matrix(site_asset_path="public/images/a.svg", website_targets="/portal/overview")
        notes = []
        rc, msgs, _ = MODULE.check(self.root, self.site, notes)
        self.assertEqual((rc, msgs), (0, []))
        self.assertIn("local-only", notes[0])

    def test_present_local_only_page_is_still_checked(self):
        self.local_only_site()
        self.write("d/a.svg", GOOD_SVG)
        self.write("public/images/a.svg", GOOD_SVG, self.site)
        self.write("content/portal/overview.mdx", "no image\n", self.site)
        self.matrix(site_asset_path="public/images/a.svg", website_targets="/portal/overview")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("does not show", msgs[0])

    def test_without_the_site_list_a_missing_page_still_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.write("public/images/a.svg", GOOD_SVG, self.site)
        self.matrix(site_asset_path="public/images/a.svg", website_targets="/portal/overview")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("has no page in the site", msgs[0])

    def test_gitignored_source_pattern_is_unrun_local(self):
        import subprocess
        if subprocess.run(["git", "init", "-q", str(self.root)]).returncode != 0:
            self.skipTest("git not available")
        self.write(".gitignore", "media/*.png\n")
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(source_asset_path="d/a.svg;media/slide-*.png")
        notes = []
        rc, msgs, _ = MODULE.check(self.root, None, notes)
        self.assertFalse(any("matches no file" in m for m in msgs), msgs)
        self.assertTrue(any("UNRUN-local" in n for n in notes), notes)

    def test_tracked_source_pattern_with_no_file_still_fails(self):
        import subprocess
        if subprocess.run(["git", "init", "-q", str(self.root)]).returncode != 0:
            self.skipTest("git not available")
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(source_asset_path="d/a.svg;media/slide-*.svg")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertTrue(any("matches no file" in m for m in msgs), msgs)

    def test_retired_site_only_source_is_a_note_without_site(self):
        self.matrix(source_asset_path="site:public/images/old.jpg", source_kind="raster",
                    review_status="retired")
        notes = []
        rc, msgs, _ = MODULE.check(self.root, None, notes)
        self.assertEqual(rc, 0, msgs)
        self.assertTrue(any("lives in the site tree" in n for n in notes), notes)

    def test_retired_site_only_source_is_checked_with_site(self):
        self.matrix(source_asset_path="site:public/images/old.jpg", source_kind="raster",
                    review_status="retired")
        rc, msgs, _ = self.run_check(site=True)
        self.assertTrue(any("does not exist in the site tree" in m for m in msgs), msgs)
        self.write("public/images/old.jpg", "x", base=self.site)
        self.assertFalse(any("old.jpg" in m for m in self.run_check(site=True)[1]))

    def test_site_only_source_on_live_row_fails(self):
        self.write("public/images/a.svg", GOOD_SVG, base=self.site)
        self.matrix(source_asset_path="site:public/images/a.svg")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertTrue(any("only a retired row" in m for m in msgs), msgs)

    def test_row_declared_local_only_source_is_a_note(self):
        # SDLCPARALLEL-002 (owner 2026-12-19): untracked storyboard PNGs stay
        # local until the Mermaid rebuild; the row says so in its notes.
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(source_asset_path="d/a.svg;media/slide-*.svg",
                    notes="LOCAL-ONLY-SOURCE until the Mermaid rebuild")
        notes = []
        rc, msgs, _ = MODULE.check(self.root, None, notes)
        self.assertFalse(any("matches no file" in m for m in msgs), msgs)
        self.assertTrue(any("LOCAL-ONLY-SOURCE" in n for n in notes), notes)

    def test_missing_site_asset_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(site_asset_path="public/images/gone.svg")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("does not exist in the site tree", msgs[0])

    def test_unknown_manual_target_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(manual_targets="DEV-99")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertIn("is not a part of", msgs[0])
        self.matrix(manual_targets="DEV-01; art-x; DEV-01 references only")
        self.assertEqual(self.run_check()[0], 0)

    def test_promoted_row_needs_a_manual_target(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(manual_targets="")
        self.assertEqual(self.run_check()[0], 1)
        self.matrix(manual_targets="", review_status="candidate")
        self.assertEqual(self.run_check()[0], 0)

    def _mermaid_with_render(self, src_text, render_src_text):
        import hashlib, json
        self.write("d/a.mmd", src_text)
        self.write(str(MODULE.MANUAL_RENDER_DIR / "a.svg"), GOOD_SVG)
        side = {"source_sha256": hashlib.sha256(render_src_text.encode()).hexdigest(),
                "output_sha256": hashlib.sha256(GOOD_SVG.encode()).hexdigest()}
        self.write(str(MODULE.MANUAL_RENDER_DIR / "a.svg.provenance.json"), json.dumps(side))
        self.matrix(source_asset_path="d/a.mmd", source_kind="mermaid")

    def test_mermaid_render_current(self):
        self._mermaid_with_render("flowchart TB\n  a-->b\n", "flowchart TB\n  a-->b\n")
        self.assertEqual(self.run_check()[0], 0)

    def test_mermaid_render_from_older_source_fails(self):
        self._mermaid_with_render("flowchart TB\n  a-->c\n", "flowchart TB\n  a-->b\n")
        rc, msgs, _ = self.run_check()
        self.assertEqual(rc, 1)
        self.assertIn("older", msgs[0])

    def test_site_diagram_without_a_row_fails(self):
        self.write("d/a.svg", GOOD_SVG)
        self.write("public/images/a.svg", GOOD_SVG, self.site)
        self.write("public/images/b.svg", GOOD_SVG, self.site)
        self.write("content/docs/p.mdx", "![a](/images/a.svg) ![b](/images/b.svg)\n", self.site)
        self.matrix(site_asset_path="public/images/a.svg", website_targets="/docs/p")
        rc, msgs, _ = self.run_check(site=True)
        self.assertEqual(rc, 1)
        self.assertIn("public/images/b.svg", msgs[0])
        self.assertIn("no matrix row", msgs[0])

    def test_figures_by_target(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix(manual_targets="DEV-01; art-x references only")
        figs = MODULE.figures_by_target(self.root)
        self.assertEqual(list(figs), ["dev-01"])
        self.assertEqual(MODULE.manual_asset(figs["dev-01"][0]), "d/a.svg")

    def placement(self):
        return MODULE.placement_problems(self.root, MODULE.read_rows(self.root)[0])

    def test_placement_current_figures_are_placed(self):
        self.write("d/a.svg", GOOD_SVG)
        self.matrix()
        self.assertEqual(self.placement(), [])
        self._mermaid_with_render("flowchart TB\n  a-->b\n", "flowchart TB\n  a-->b\n")
        self.assertEqual(self.placement(), [])

    def test_placement_refuses_stale_render(self):
        # MDO figure rule 4: a render from an older .mmd is refused.
        self._mermaid_with_render("flowchart TB\n  a-->c\n", "flowchart TB\n  a-->b\n")
        problems = self.placement()
        self.assertEqual(len(problems), 1)
        self.assertIn("older", problems[0])

    def test_placement_refuses_missing_image(self):
        self.matrix()  # d/a.svg never written
        self.assertIn("does not exist", self.placement()[0])

    def test_wrong_columns_is_malformed(self):
        path = self.root / MODULE.MATRIX_REL
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text("diagram_id,other\nX,y\n", encoding="utf-8")
        self.assertEqual(self.run_check()[0], 2)


if __name__ == "__main__":
    unittest.main()
