"""Co-anchored figures (owner direction 2026-12-09).

Every promoted row of the diagram attachment matrix appears as a figure at the
end of each manual part it names, inside that part's anchor region, and the
"Figures" headings stay out of the table of contents and the index.
"""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

MANUALGEN_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MANUALGEN_ROOT))

import assemble_manual as am  # noqa: E402


class FigureTests(unittest.TestCase):
    def ctx(self):
        return {"output_dir": str(Path(am.ROOT) / "docs/manuals/developer/manualgen/generated/assembled")}

    def test_figures_land_inside_the_part_region(self):
        ctx = self.ctx()
        figs = am.figures_block("dev-25", ctx)
        self.assertIn("### Figures", figs)
        self.assertIn("locking_lifecycle_v1.svg", figs)
        self.assertIn("Matrix row `DIAG-LOCKING-035`", figs)
        part = {"id": "dev-25", "region_mode": "authored", "title": "DEV-25",
                "status": "greenfield"}
        md = am.render_part(part, ctx)
        end = am.anchor_end("dev-25")
        self.assertLess(md.index("### Figures"), md.index(end))

    def test_image_path_is_relative_to_the_assembled_markdown(self):
        figs = am.figures_block("dev-25", self.ctx())
        self.assertIn("](../../../../assets/diagrams/locking_lifecycle_v1.svg)", figs)

    def test_part_without_figures_is_unchanged(self):
        self.assertEqual(am.figures_block("no-such-part", self.ctx()), "")

    def test_refused_figure_is_not_placed(self):
        # MDO figure rule 4: the assembler skips a refused figure and records why.
        ctx = self.ctx()
        am.figures_block("no-such-part", ctx)  # load the matrix into ctx
        ctx["figure_problems"] = lambda row: ["%s: stale" % row["diagram_id"]]
        self.assertEqual(am.figures_block("dev-25", ctx), "")
        self.assertIn("DIAG-LOCKING-035: stale", ctx["figures_refused"])
        self.assertEqual(ctx["figures_placed"], 0)

    def test_figures_heading_stays_out_of_toc_and_index(self):
        ctx = {"headings": [(2, "DEV-25 ACID", "dev-25-acid", "dev-25"),
                            (3, "Figures", "figures", "dev-25")],
               "command_names": [], "function_names": []}
        self.assertNotIn("Figures", am.gen_toc(ctx))
        self.assertNotIn("[Figures]", am.gen_index(ctx))


if __name__ == "__main__":
    unittest.main()
