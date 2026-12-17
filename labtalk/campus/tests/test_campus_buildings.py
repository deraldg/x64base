"""Checks for labtalk/registries/campus_buildings.yaml.

A building groups ids that other registries define. These tests refuse a
building row that names an id nobody defines, and a campus service whose
`building:` value has no building row. Static: reads YAML only.
"""
from __future__ import annotations

import unittest
from pathlib import Path

import yaml

CCODE_ROOT = Path(__file__).resolve().parents[3]
REGISTRIES = CCODE_ROOT / "labtalk" / "registries"

PROOF_STATES_HEADER = REGISTRIES / "proofs.d" / "_header.yaml"


def _rows(name: str, key: str) -> list[dict]:
    data = yaml.safe_load((REGISTRIES / name).read_text(encoding="utf-8")) or {}
    return [row for row in data.get(key) or [] if isinstance(row, dict)]


def _ids(name: str, key: str) -> set[str]:
    return {str(row["id"]) for row in _rows(name, key) if "id" in row}


class CampusBuildingsTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.buildings = _rows("campus_buildings.yaml", "campus_buildings")
        cls.defined = {
            "labs": _ids("labs.yaml", "labs"),
            "apps": _ids("apps.yaml", "apps"),
            "datasets": _ids("datasets.yaml", "datasets"),
            "services": _ids("campus_services.yaml", "campus_services"),
            "lessons": _ids("lessons.yaml", "lessons"),
        }

    def test_ids_and_slugs_are_unique_and_consistent(self) -> None:
        ids = [b["id"] for b in self.buildings]
        slugs = [b["slug"] for b in self.buildings]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(len(slugs), len(set(slugs)))
        for b in self.buildings:
            self.assertEqual(b["id"], "building." + b["slug"], b["id"])

    def test_every_member_id_is_defined(self) -> None:
        for b in self.buildings:
            for field, known in self.defined.items():
                for member in b.get(field) or []:
                    self.assertIn(member, known, f"{b['id']} {field}: {member}")

    def test_every_service_building_has_a_row(self) -> None:
        slugs = {b["slug"] for b in self.buildings}
        for svc in _rows("campus_services.yaml", "campus_services"):
            if "building" in svc:
                self.assertIn(svc["building"], slugs, svc.get("id"))

    def test_best_proof_state_uses_the_proof_vocabulary(self) -> None:
        header = yaml.safe_load(PROOF_STATES_HEADER.read_text(encoding="utf-8"))
        states = {s["id"] for s in header["proof_states"]}
        for b in self.buildings:
            self.assertIn(b["best_proof_state"], states, b["id"])

    def test_repo_relative_docs_exist(self) -> None:
        for b in self.buildings:
            for doc in (b.get("docs") or []) + (b.get("entrypoints") or []):
                self.assertTrue((CCODE_ROOT / doc).exists(), f"{b['id']}: {doc}")

    def test_website_buildings_are_all_present(self) -> None:
        # The seven names on the x64base.com LabTalk page (2026-12-17) plus the
        # Academic Start Here pathway. A rename on the site starts here.
        names = {b.get("website_name") for b in self.buildings}
        for name in (
            "x64base Systems Hall", "Runtime Lab", "History Lab", "SelfDoc Lab",
            "Case Library", "Dataset Library", "Interface Lab", "Academic Start Here",
        ):
            self.assertIn(name, names)


if __name__ == "__main__":
    unittest.main()
