"""Tests for build_open_items_report.py against a fixture tree.

The point of the generator is that it cannot disagree with the pre-push gate,
so the first test asserts the page's due count against check_open_items.py run
over the same fixture. The rest pin the behaviour that is easy to break
quietly: --daily upserts rather than duplicates, a plain run never writes
history, and a malformed row is shown rather than dropped.
"""

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
GEN = REPO / "tools" / "reports" / "build_open_items_report.py"
GATE = REPO / "tools" / "coordination" / "check_open_items.py"

REGISTER = """# Open items

| id | raised | next look | where | item |
| --- | --- | --- | --- | --- |
| OI-001 | 2026-08-01 | 2026-09-01 | repo | **Long overdue thing.** Detail with `code` here. |
| OI-002 | 2026-11-01 | 2026-12-01 | decision | Due today. Second sentence. |
| OI-003 | 2026-11-20 | 2027-01-15 | dns | Still parked. |
| OI-004 | not-a-date | broken row |
"""

R_REGISTER = """# R register

| R | ruling |
| --- | --- |
| R1 | first |
| R2 | second |
"""


def _fixture(root: Path) -> None:
    (root / "coordination").mkdir(parents=True)
    (root / "coordination" / "OPEN_ITEMS.md").write_text(REGISTER, encoding="utf-8")
    (root / "docs" / "ai-friendly").mkdir(parents=True)
    (root / "docs" / "ai-friendly" / "R_RULING_REGISTER_V1.md").write_text(
        R_REGISTER, encoding="utf-8")
    (root / "docs" / "maintenance").mkdir(parents=True)
    (root / "docs" / "maintenance" / "NOTE.md").write_text(
        "Cites R1, R7 and R9.\n", encoding="utf-8")


def _run(*args: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(GEN), *args], capture_output=True,
                          text=True, encoding="utf-8", timeout=120, check=False)


class OpenItemsReportTests(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        base = Path(self._tmp.name)
        self.root, self.out, self.daily = base / "tree", base / "out", base / "daily"
        _fixture(self.root)
        self.common = ("--root", str(self.root), "--out", str(self.out),
                       "--daily-dir", str(self.daily), "--today", "2026-12-01")

    def tearDown(self):
        self._tmp.cleanup()

    def test_due_count_matches_the_gate(self):
        gate = subprocess.run([sys.executable, str(GATE), "--root", str(self.root),
                               "--today", "2026-12-01"], capture_output=True, text=True,
                              timeout=60, check=False)
        self.assertIn("2 of 3 item(s) DUE", gate.stdout)
        r = _run(*self.common)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("(2 due of 3, 2 R no row)", r.stdout)

    def test_page_content(self):
        _run(*self.common)
        page = (self.out / "OPEN_ITEMS_REPORT.html").read_text(encoding="utf-8")
        self.assertIn("RESTRICTED -- DO NOT PUBLISH", page)
        self.assertIn("<b>Long overdue thing.</b>", page)   # inline markdown rendered
        self.assertIn("<code>code</code>", page)
        self.assertIn("due today", page)
        self.assertIn("Still parked", page)
        self.assertIn("R7", page)
        self.assertIn("R9", page)
        self.assertIn("do not parse", page)                # malformed row surfaced
        self.assertLess(page.index("OI-001"), page.index("OI-002"))  # oldest first

    def test_plain_run_writes_no_history(self):
        _run(*self.common)
        self.assertFalse(self.daily.exists())

    def test_daily_upserts_one_row_per_day(self):
        _run(*self.common, "--daily")
        _run(*self.common, "--daily")
        hist = (self.daily / "open_items_history.jsonl").read_text(encoding="utf-8")
        rows = [json.loads(l) for l in hist.splitlines() if l.strip()]
        self.assertEqual(len(rows), 1)
        self.assertEqual(rows[0]["due"], 2)
        self.assertEqual(rows[0]["r_undeclared"], 2)
        self.assertTrue((self.daily / "OPEN_ITEMS_2026-12-01.html").is_file())


if __name__ == "__main__":
    unittest.main()
