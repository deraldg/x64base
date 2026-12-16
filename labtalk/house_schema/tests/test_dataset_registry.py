"""AIF-200 S2: labtalk/registries/datasets.yaml checks (no engine needed).

- every `dataset.*` id named by labs.yaml / lessons.yaml / lessons.d is defined;
- every dataset.house.<table> row matches its DDL (table, primary key) and its feed (rows, paths);
- the bundle row's totals match the feed;
- the frozen original's sha256 matches the zip in the tree.

Run: python3 labtalk/house_schema/tests/test_dataset_registry.py
"""
import hashlib
import json
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[3]
REG = ROOT / "labtalk" / "registries"
HOUSE = ROOT / "labtalk" / "house_schema"


def feed_rows(path):
    with open(path, encoding="utf-8") as f:
        return sum(1 for line in f if line.strip()) - 1


def referenced_ids():
    refs = set()
    for lab in yaml.safe_load((REG / "labs.yaml").read_text(encoding="utf-8"))["labs"]:
        refs.update(lab.get("datasets") or [])
    for lesson in yaml.safe_load((REG / "lessons.yaml").read_text(encoding="utf-8"))["lessons"]:
        refs.update(lesson.get("datasets") or [])
    for frag in sorted((REG / "lessons.d").glob("*.yaml")):
        refs.update((yaml.safe_load(frag.read_text(encoding="utf-8")) or {}).get("datasets") or [])
    return refs


class DatasetRegistry(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        doc = yaml.safe_load((REG / "datasets.yaml").read_text(encoding="utf-8"))
        cls.rows = {d["id"]: d for d in doc["datasets"]}

    def test_ids_unique(self):
        doc = yaml.safe_load((REG / "datasets.yaml").read_text(encoding="utf-8"))
        ids = [d["id"] for d in doc["datasets"]]
        self.assertEqual(len(ids), len(set(ids)))

    def test_every_referenced_dataset_is_defined(self):
        missing = sorted(referenced_ids() - set(self.rows))
        self.assertEqual(missing, [], "datasets named by labs/lessons but not in datasets.yaml")

    def test_house_tables_match_ddl_and_feed(self):
        schemas = sorted((HOUSE / "schemas").glob("*.schema.json"))
        self.assertTrue(schemas)
        for p in schemas:
            ddl = json.loads(p.read_text(encoding="utf-8"))
            table = ddl["table"]
            row = self.rows.get("dataset.house." + table.lower())
            self.assertIsNotNone(row, table)
            self.assertEqual(row["kind"], "table")
            self.assertEqual(row["part_of"], "dataset.house.mcc")
            self.assertEqual(row["table"], table)
            self.assertEqual(row["primary_key"], ddl["x-house"]["primary_key"], table)
            self.assertEqual(ROOT / row["schema"], p)
            feed = ROOT / row["feed"]
            self.assertTrue(feed.is_file(), row["feed"])
            self.assertEqual(row["rows"], feed_rows(feed), table)

    def test_bundle_totals(self):
        bundle = self.rows["dataset.house.mcc"]
        tables = [r for r in self.rows.values() if r.get("part_of") == "dataset.house.mcc"]
        self.assertEqual(bundle["tables"], len(tables))
        self.assertEqual(bundle["rows"], sum(r["rows"] for r in tables))
        self.assertTrue(bundle["fictional_people"])
        for key in ("source", "schemas", "feed"):
            self.assertTrue((ROOT / bundle[key]).exists(), bundle[key])

    def test_original_is_frozen_and_hash_matches(self):
        orig = self.rows["dataset.mcc.original"]
        self.assertEqual(orig["mutability"], "frozen")
        data = (ROOT / orig["source"]).read_bytes()
        self.assertEqual(hashlib.sha256(data).hexdigest(), orig["sha256"])

    def test_people_datasets_come_from_the_house_copy(self):
        # Ruling H-h: labs and lessons name the house copy, never the frozen original.
        for ref in referenced_ids():
            self.assertNotEqual(ref, "dataset.mcc.original", ref)
            if ref.endswith((".students", ".teachers")):
                self.assertTrue(ref.startswith("dataset.house."), ref)


if __name__ == "__main__":
    unittest.main()
