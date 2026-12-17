"""Full-stack run 3 (2026-12-17): the driver and reader rules that run found broken.

Each test pins one defect the run measured, so a later edit cannot quietly
bring it back:
  - contract_inventory: an indented contract line is never a key (engine rule)
  - glossary_sync: a drive path never reaches the public vocabulary index
  - run_fullstack_docs: containment is a path relation, not a string prefix
  - run_fullstack_docs: the demo's A2 check holds the count, not the wording
  - run_fullstack_docs: CMDHELP harvests the folders the store was built from
"""
from __future__ import annotations

import re
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import contract_inventory as ci  # noqa: E402
import glossary_sync as gs  # noqa: E402
import run_fullstack_docs as rf  # noqa: E402


class IndentedLineIsNotAKey(unittest.TestCase):
    BODY = "\n".join([
        "// @dottalk.usage v1",
        "// owner: DOT|ODBC",
        "// command: ODBC",
        "// notes:",
        "//   First note.",
        "//   Aliases: a letter, then letters, digits or _, at most 30.",
        "//",
        "// risk:",
        "//   mutates_table_data: no",
    ])

    def test_indented_aliases_line_stays_a_note(self):
        c = ci.parse_contract(self.BODY)
        self.assertNotIn("ALIASES", c.sections)
        self.assertIn("Aliases: a letter, then letters, digits or _, at most 30.",
                      c.sections.get("NOTES", []))

    def test_unindented_key_still_opens_a_section(self):
        c = ci.parse_contract(self.BODY)
        self.assertEqual(c.command, "ODBC")
        self.assertIn("First note.", c.sections.get("NOTES", []))


class GlossaryScrubsDrivePaths(unittest.TestCase):
    def test_backticked_drive_path_is_replaced(self):
        out = gs.md_cell("an old name for `C:\\x64base`, not a mirror")
        self.assertNotRegex(out, r"[A-Za-z]:[\\/]")
        self.assertIn("a local folder on the build host", out)

    def test_bare_drive_path_is_replaced(self):
        self.assertNotRegex(gs.md_cell("see D:/code/ccode/x"), r"[A-Za-z]:[\\/]")

    def test_url_is_left_alone(self):
        self.assertIn("http://example.org/a", gs.md_cell("see http://example.org/a"))

    def test_pipes_still_escaped(self):
        self.assertEqual(gs.md_cell("a|b"), "a\\|b")


class ContainmentIsAPathRelation(unittest.TestCase):
    def test_sibling_with_shared_prefix_is_outside(self):
        with tempfile.TemporaryDirectory() as t:
            wt = Path(t) / "_fullstack_run3"
            out = Path(t) / "_fullstack_run3_out"
            wt.mkdir()
            out.mkdir()
            self.assertFalse(rf._inside(out, wt))

    def test_child_and_self_are_inside(self):
        with tempfile.TemporaryDirectory() as t:
            wt = Path(t) / "wt"
            (wt / "tmp").mkdir(parents=True)
            self.assertTrue(rf._inside(wt / "tmp", wt))
            self.assertTrue(rf._inside(wt, wt))


class DemoCountNotWording(unittest.TestCase):
    PAT = dict((n, p) for n, p, _ in rf.DEMO_EXPECT)["A2 customers"]

    def test_both_wordings_of_six(self):
        for line in ("6 record(s) listed.",
                     "6 cdx(lmdb) indexed record(s) (tag=CUSTOMER_I) listed."):
            self.assertRegex(line, re.compile(self.PAT, re.M))

    def test_other_counts_fail(self):
        for line in ("16 record(s) listed.", "5 cdx(lmdb) indexed record(s) listed."):
            self.assertIsNone(re.search(self.PAT, line, re.M))


class HelpRootsMatchTheStore(unittest.TestCase):
    def test_store_roots(self):
        self.assertEqual(rf.HELP_ROOTS, ["src", "include", "bindings"])


if __name__ == "__main__":
    unittest.main()
