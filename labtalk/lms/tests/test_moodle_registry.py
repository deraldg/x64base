"""AIF-197: the MOODLE command's function list and the LMS registry agree.

src/cli/cmd_moodle.cpp (kFunctions) is what the engine calls; the
moodle_functions: block in labtalk/registries/lms.yaml is the auditable copy
the site matrix reads. Each MDL* table named there must have its
schema_json_v1 file under dottalkpp/data/schemas/moodle/.
"""
from __future__ import annotations

import json
import re
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[3]
CPP = ROOT / "src" / "cli" / "cmd_moodle.cpp"
REGISTRY = ROOT / "labtalk" / "registries" / "lms.yaml"
SCHEMAS = ROOT / "dottalkpp" / "data" / "schemas" / "moodle"
ROW = re.compile(r'\{\s*"([A-Z]+)",\s*"([a-z0-9_]+)",\s*"([A-Z,]+)"\s*\}')


def cpp_functions() -> list[tuple[str, str, str]]:
    text = CPP.read_text(encoding="utf-8")
    start = text.index("kFunctions[] = {")
    end = text.index("};", start)
    return ROW.findall(text[start:end])


class MoodleRegistryTest(unittest.TestCase):
    def test_cpp_and_registry_match(self) -> None:
        reg = yaml.safe_load(REGISTRY.read_text(encoding="utf-8"))["moodle_functions"]
        listed = [(r["verb"], r["wsfunction"], r["table"]) for r in reg]
        self.assertEqual(cpp_functions(), listed)

    def test_functions_are_read_only(self) -> None:
        for _verb, fn, _table in cpp_functions():
            self.assertTrue("_get_" in fn or "_search_" in fn, fn)
            self.assertNotIn("_view_", fn)

    def test_every_table_has_a_schema(self) -> None:
        for _verb, _fn, tables in cpp_functions():
            for table in tables.split(","):
                path = SCHEMAS / f"{table}.schema.json"
                self.assertTrue(path.is_file(), path)
                doc = json.loads(path.read_text(encoding="utf-8"))
                self.assertEqual(doc["table"], table)
                names = [f["name"] for f in doc["fields"]]
                self.assertEqual(names[:2], ["SITE", "PULLED_AT"], table)


if __name__ == "__main__":
    unittest.main()
