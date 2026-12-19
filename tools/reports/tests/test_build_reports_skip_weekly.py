"""build_reports.py --skip-weekly leaves the weekly inventory to its scheduled run.

Owner 2026-12-19: the Command Contract Inventory is weekly (run_daily_reports.py,
cadence weekly:mon), so the live gateway's five-minute build must not rebuild it.
With --skip-weekly the builder does not run the inventory generator and does not
emit its page; the index card still shows, labeled with the scheduled copy's
date from the run's history file (or "not built yet").

build_reports.py runs on import, so the test runs it into a temp dir with the
same data guard as test_build_reports_index_tiles.py.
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


def _data_ok() -> bool:
    return (MD / "bbs" / "SYSBOARD.dbf").is_file() and (MD / "identity" / "SYSMEMBER.dbf").is_file()


@unittest.skipUnless(importlib.util.find_spec("yaml") is not None, "pyyaml not installed")
@unittest.skipUnless(_data_ok(), "no local BBS/identity DBFs in this clone")
class SkipWeeklyTests(unittest.TestCase):
    def test_inventory_is_skipped_and_card_names_the_weekly_copy(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            r = subprocess.run(
                [sys.executable, str(BUILDER), "--root", str(REPO), "--out", str(out),
                 "--source", "fragments", "--skip-weekly"],
                cwd=str(REPO), capture_output=True, text=True, encoding="utf-8",
                errors="replace", timeout=300, check=False)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
            self.assertIn("SKIPPED (weekly:mon per run_daily_reports.py", r.stdout)
            self.assertFalse((out / "CONTRACT_INVENTORY_REPORT.html").exists())
            index = (out / "index.html").read_text(encoding="utf-8", errors="replace")
        self.assertRegex(index, r"Command Contract Inventory -- weekly, "
                                r"(built \d{4}-\d{2}-\d{2}|not built yet)")
        self.assertIn('href="CONTRACT_INVENTORY_REPORT.html"', index)


if __name__ == "__main__":
    unittest.main()
