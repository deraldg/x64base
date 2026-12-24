"""The prior-art CSVs hold, and the lint refuses each thing it says it refuses.

No engine is needed. The table round trip is `prior_art.py rebuild` and `check`.

Run: python3 labtalk/registries/tests/test_prior_art.py
"""
from __future__ import annotations

import copy
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("prior_art", ROOT / "tools" / "registries" / "prior_art.py")
pa = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pa)


class PriorArt(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.led = pa.ledger(ROOT)
        cls.lay = pa.layout(ROOT / pa.SEED_REL)
        cls.good = {t: cls.led.read(ROOT, name) for t, name, _ in cls.led.tables}
        cls.proofs, cls.lessons = pa.registries(ROOT)

    def setUp(self) -> None:
        self.rows = copy.deepcopy(self.good)

    def lint(self) -> list[str]:
        return pa.lint(self.rows, self.lay, self.proofs, self.lessons)

    def refuses(self, text: str) -> None:
        bad = self.lint()
        self.assertTrue(any(text in b for b in bad), f"{text!r} not in {bad}")

    def row(self, table: str, key: str, value: str) -> dict:
        return next(r for r in self.rows[table] if r[key] == value)

    def test_tracked_csvs_pass(self) -> None:
        self.assertEqual(self.lint(), [])

    def test_schema_doc_names_every_field(self) -> None:
        doc = (ROOT / "docs" / "datadict" / "PRIOR_ART_TABLES_V1.md").read_text(encoding="utf-8")
        for table, fields in self.lay.items():
            section = doc.split(f"## {table} ", 1)[1].split("\n## ", 1)[0]
            for name, typ, width in fields:
                self.assertIn(f"| {name} | {typ} | {width or '-'} |", section)

    def test_too_wide(self) -> None:
        self.rows[pa.SRC][0]["TITLE"] = "x" * 161
        self.refuses("the field holds 160")

    def test_separator_and_non_ascii(self) -> None:
        self.rows[pa.SRC][0]["FINDING"] = "a | b"
        self.refuses("without '|'")
        self.rows[pa.SRC][0]["FINDING"] = "Per\u00e4l\u00e4"
        self.refuses("one line of ASCII")

    def test_date_form(self) -> None:
        self.rows[pa.SRC][0]["READ_ON"] = "2026-12-24"
        self.refuses("not YYYYMMDD")

    def test_unknown_code(self) -> None:
        self.rows[pa.SRC][0]["READ_LVL"] = "skimmed"
        self.refuses("READ_LVL 'skimmed'")

    def test_repeated_id(self) -> None:
        self.rows[pa.SRC].append(dict(self.rows[pa.SRC][0]))
        self.refuses("repeated in SYSPASRC")

    def test_no_use_here(self) -> None:
        self.rows[pa.SRC][0]["USE_HERE"] = ""
        self.refuses("USE_HERE is blank")

    def test_unread_source_cannot_report_a_finding(self) -> None:
        self.row(pa.SRC, "READ_LVL", "none")["FINDING"] = "It works."
        self.refuses("an unread one (none) states none")

    def test_links_must_resolve(self) -> None:
        self.row(pa.LINK, "REF_KIND", "proof")["REF_ID"] = "proof.not.there"
        self.refuses("proof proof.not.there does not exist")
        self.row(pa.LINK, "REF_KIND", "source")["REF_ID"] = "src.nobody"
        self.refuses("source src.nobody does not exist")
        self.rows[pa.LINK][0]["IDEA_ID"] = "idea.nothing"
        self.refuses("idea.nothing is not in SYSPAIDEA")

    def test_registered_lesson_must_cite_the_proof(self) -> None:
        idea = self.row(pa.IDEA, "STATE", "registered")
        link = next(r for r in self.rows[pa.LINK]
                    if r["IDEA_ID"] == idea["IDEA_ID"] and r["REF_KIND"] == "proof")
        link["REF_ID"] = next(p for p in sorted(self.proofs) if p not in self.lessons[idea["LESSON_ID"]])
        self.refuses("does not cite it")

    def test_state_and_lesson_agree(self) -> None:
        self.row(pa.IDEA, "STATE", "registered")["LESSON_ID"] = ""
        self.refuses("disagree")

    def test_read_back_uses_the_table_folder(self) -> None:
        self.assertIn("SETPATH DBF metadata/reports", self.led.dts_read())
        self.assertNotIn("scripts/metadata", self.led.dts_read())


if __name__ == "__main__":
    unittest.main()
