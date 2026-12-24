"""Lessons link to evidence through two fields, and the links must hold.

- `proofs`  holds proof ids, and each id is defined in proofs.d;
- `related` holds files, relative to labtalk/, and each file exists;
- the older names `proof_links` and `evidence` are not used on lessons.

An absolute path in `related` names a file outside the repository, so a clone
cannot check it; it is skipped here.

Run: python3 labtalk/registries/tests/test_lesson_links.py
"""
from __future__ import annotations

import unittest
from pathlib import Path

import yaml

LABTALK = Path(__file__).resolve().parents[2]
REG = LABTALK / "registries"


def records(folder: str) -> list[dict]:
    return [yaml.safe_load(p.read_text(encoding="utf-8"))
            for p in sorted((REG / folder).glob("*.yaml")) if p.name != "_header.yaml"]


class LessonLinks(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.lessons = records("lessons.d")
        cls.proof_ids = {p["id"] for p in records("proofs.d")}

    def test_proofs_are_defined_ids(self) -> None:
        bad = [(x["id"], p) for x in self.lessons for p in x.get("proofs") or []
               if p not in self.proof_ids]
        self.assertEqual(bad, [])

    def test_related_files_exist(self) -> None:
        bad = [(x["id"], r) for x in self.lessons for r in x.get("related") or []
               if ":" not in r and not (LABTALK / r).exists()]
        self.assertEqual(bad, [])

    def test_retired_field_names_are_gone(self) -> None:
        bad = [(x["id"], f) for x in self.lessons for f in ("proof_links", "evidence") if f in x]
        self.assertEqual(bad, [])


if __name__ == "__main__":
    unittest.main()
