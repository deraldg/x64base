#!/usr/bin/env python3
"""Tests of check_scratch_links.py."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import check_scratch_links as c  # noqa: E402


class Links(unittest.TestCase):
    def test_lines_that_make_a_link(self):
        for s in (r"cmd /c mklink /J $scratch\data D:\code\ccode\dottalkpp\data",
                  "New-Item -ItemType Junction -Path $l -Target $t", "new-item -itemtype 'SymbolicLink' -Path x",
                  "os.symlink(a, b)", "(d / 'data').symlink_to(live)", "_winapi.CreateJunction(a, b)", "ln -sfn a b"):
            self.assertTrue(c.makes_link(s), s)

    def test_lines_that_do_not(self):
        for s in ("# mklink /J is forbidden here", "New-Item -ItemType Directory -Path $d", "if p.is_symlink():",
                  "if ($_.LinkType -eq 'Junction') { }", "println -summary",
                  "os.symlink(a, b)  # live-link-ok: both ends are in the test's own folder"):
            self.assertFalse(c.makes_link(s), s)

    def test_an_escape_needs_a_reason(self):
        self.assertTrue(c.makes_link("os.symlink(a, b)  # live-link-ok:"))

    def test_added_lines_only(self):
        diff = ("--- a/x.py\n+++ b/x.py\n@@ -3 +7,2 @@\n-os.symlink(old, old)\n+a = 1\n+os.symlink(a, b)\n"
                "--- a/gone.py\n+++ /dev/null\n@@ -1 +0,0 @@\n-os.symlink(a, b)\n")
        self.assertEqual(c.offenders(diff), [("x.py", 8, "os.symlink(a, b)")])


if __name__ == "__main__":
    unittest.main()
