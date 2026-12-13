"""AIF-198: the CANVAS command's endpoint list and the LMS registry agree.

src/cli/cmd_canvas.cpp (kEndpoints) is what the engine calls; the
canvas_endpoints: block in labtalk/registries/lms.yaml is the auditable copy
the site matrix reads. Each CNV* table named there must have its
schema_json_v1 file under dottalkpp/data/schemas/canvas/.
"""
from __future__ import annotations

import json
import re
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[3]
CPP = ROOT / "src" / "cli" / "cmd_canvas.cpp"
REGISTRY = ROOT / "labtalk" / "registries" / "lms.yaml"
SCHEMAS = ROOT / "dottalkpp" / "data" / "schemas" / "canvas"
ROW = re.compile(r'\{\s*"([A-Z]+)",\s*"(/api/v1/[a-z0-9_/:]+)",\s*"([A-Z,]+)"\s*\}')


def cpp_endpoints() -> list[tuple[str, str, str]]:
    text = CPP.read_text(encoding="utf-8")
    start = text.index("kEndpoints[] = {")
    end = text.index("};", start)
    return ROW.findall(text[start:end])


class CanvasRegistryTest(unittest.TestCase):
    def test_cpp_list_is_not_empty(self) -> None:
        self.assertGreaterEqual(len(cpp_endpoints()), 8)

    def test_cpp_and_registry_match(self) -> None:
        reg = yaml.safe_load(REGISTRY.read_text(encoding="utf-8"))["canvas_endpoints"]
        listed = [(r["verb"], r["path"], r["table"]) for r in reg]
        self.assertEqual(cpp_endpoints(), listed)
        for r in reg:
            self.assertEqual(r["method"], "GET", r["id"])

    def test_paths_are_api_v1(self) -> None:
        for _verb, path, _table in cpp_endpoints():
            self.assertTrue(path.startswith("/api/v1/"), path)
            self.assertNotIn("..", path)

    def test_every_table_has_a_schema(self) -> None:
        for _verb, _path, tables in cpp_endpoints():
            for table in tables.split(","):
                path = SCHEMAS / f"{table}.schema.json"
                self.assertTrue(path.is_file(), path)
                doc = json.loads(path.read_text(encoding="utf-8"))
                self.assertEqual(doc["table"], table)
                names = [f["name"] for f in doc["fields"]]
                self.assertEqual(names[:2], ["SITE", "PULLED_AT"], table)
                for f in doc["fields"]:
                    self.assertLessEqual(len(f["name"]), 10, f["name"])
                    if f["name"].endswith("ID") and f["type"] == "N":
                        self.assertEqual(f["length"], 20, f"{table}.{f['name']}: Canvas ids need N(20,0)")


if __name__ == "__main__":
    unittest.main()
