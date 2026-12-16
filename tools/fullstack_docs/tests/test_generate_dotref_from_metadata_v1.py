from __future__ import annotations

import importlib.util
import sys
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[3]
PATH = ROOT / "dottalkpp/tools/help/generate_dotref_from_metadata_v1.py"
SPEC = importlib.util.spec_from_file_location("generate_dotref_from_metadata_v1", PATH)
assert SPEC and SPEC.loader
MOD = importlib.util.module_from_spec(SPEC)
sys.modules[SPEC.name] = MOD
SPEC.loader.exec_module(MOD)


class DotrefMetadataParserTests(unittest.TestCase):
    def test_parse_header_preserves_raw_summary_exactly(self) -> None:
        summary = (
            'Build one tuple row.\n\n'
            'Notes:\n'
            '    #n prefixes a work area slot; "*" means all fields.\n'
            '    Braces remain data: {field}.\n'
            '    Output separator is 0x1F.'
        )
        header = (
            "prefix std::vector<Item> k = {\n"
            '  {"TUPLE", "TUPLE " "<spec>", R"TAG(' + summary + ')TAG", true},\n'
            "};\nreturn k;\nsuffix"
        )

        prefix, items, suffix = MOD.parse_header(header)

        self.assertEqual(1, len(items))
        self.assertEqual("TUPLE <spec>", items[0].syntax)
        self.assertEqual(summary, items[0].summary)
        self.assertTrue(items[0].supported)
        self.assertTrue(prefix.endswith("{"))
        self.assertTrue(suffix.startswith("};"))

    def test_parse_entry_supports_adjacent_raw_and_ordinary_strings(self) -> None:
        item = MOD._parse_entry(
            '"NAME", R"(first "quoted" part)" " plus", "summary", false'
        )

        self.assertEqual('first "quoted" part plus', item.syntax)
        self.assertEqual("summary", item.summary)
        self.assertFalse(item.supported)

    def test_parse_current_backup_recovers_complete_tuple_summary(self) -> None:
        backup = ROOT / (
            "docs/maintenance/lanes/full_stack_documentation/runs/"
            "DOCFLUSH-20261013-002/dotref_m3/m3e_apply_v1/backup/include/dotref.hpp"
        )
        if not backup.is_file():
            self.skipTest("M3E backup is not available in this checkout")

        _prefix, items, _suffix = MOD.parse_header(backup.read_text(encoding="utf-8"))
        tuple_item = next(item for item in items if item.name == "TUPLE")

        self.assertTrue(tuple_item.summary.startswith("Build one tuple row"))
        self.assertIn('"*" means all fields for that area.', tuple_item.summary)
        self.assertTrue(tuple_item.summary.endswith("ASCII Unit Separator (0x1F)."))


if __name__ == "__main__":
    unittest.main()
