"""The timing log's CSV holds, and the lint refuses what it says it refuses. No engine is needed.

Run: python3 tools/registries/tests/test_timing_log.py
"""
from __future__ import annotations

import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("timing_log", ROOT / "tools" / "registries" / "timing_log.py")
tl = importlib.util.module_from_spec(spec)
spec.loader.exec_module(tl)


class TimingLog(unittest.TestCase):
    def setUp(self) -> None:
        self.fields = tl.layout(ROOT / tl.SEED_REL)
        self.rows = tl.ledger(ROOT).read(ROOT, tl.CSV_NAME)

    def refuses(self, text: str, **change) -> None:
        bad = tl.lint([{**self.rows[0], **change}], self.fields)
        self.assertTrue(any(text in b for b in bad), f"{text!r} not in {bad}")

    def test_the_tracked_csv_passes(self) -> None:
        self.assertEqual(tl.lint(self.rows, self.fields), [])

    def test_the_document_names_every_field(self) -> None:
        doc = (ROOT / "docs" / "datadict" / "TIMING_LOG_V1.md").read_text(encoding="utf-8")
        self.assertEqual([n for n, _, _ in self.fields], list(self.rows[0]))
        for name, typ, _ in self.fields:
            self.assertIn(f"| {name} | {typ} | ", doc)

    def test_bad_rows(self) -> None:
        self.refuses("the field holds 80", WHAT="x" * 81)
        self.refuses("without '|'", CHANGE="a | b")
        self.refuses("is not YYYYMMDD", ON_DATE="20261340")
        self.refuses("TIM_ID must be", TIM_ID="tim.20260101.other_day")
        self.refuses("two decimals", BEFORE_MS="")
        self.refuses("two decimals", AFTER_MS="2 s")
        self.refuses("does not say when", AFTER_MS="", NOTE="")
        self.refuses("MACHINE", MACHINE="laptop")
        self.refuses("not a pull request number", PR="soon")
        self.assertTrue(any("repeated" in b for b in tl.lint([self.rows[0]] * 2, self.fields)))

    def test_read_back_compares_decimals(self) -> None:
        led, cols = tl.ledger(ROOT), [n for n, _, _ in self.fields]
        self.assertEqual(led.norm([{**self.rows[0], "BEFORE_MS": "474100"}], cols), led.norm([self.rows[0]], cols))
        self.assertNotEqual(led.norm([{**self.rows[0], "BEFORE_MS": "474100.40"}], cols), led.norm([self.rows[0]], cols))


if __name__ == "__main__":
    unittest.main()
