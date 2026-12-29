"""The inventory's check must notice what it says it notices.

Whether labtalk/INVENTORY.md is up to date is `inventory.py check`, not a test
here, so a pull request that adds a lesson does not fail for the page's sake.

Run: python3 labtalk/registries/tests/test_inventory.py
"""
from __future__ import annotations

import copy
import importlib.util
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location("inventory", ROOT / "tools" / "registries" / "inventory.py")
inventory = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inventory)


class Inventory(unittest.TestCase):
    def setUp(self) -> None:
        self.inv = copy.deepcopy(inventory.load("inventory.yaml"))
        self.files = inventory.tracked()

    def found(self, **kw) -> str:
        return "\n".join(inventory.problems(self.inv, self.files, **kw))

    def row(self, rid: str) -> dict:
        return next(r for r in self.inv["outside"] if r["id"] == rid)

    def test_a_new_company_nobody_listed(self) -> None:
        self.assertNotIn("brand_new", self.found())
        self.files.add(f"{inventory.SYSTEMS}/brand_new/README.md")
        self.assertIn("brand_new: made, but in no list", self.found())

    def test_a_listed_company_that_is_gone(self) -> None:
        self.inv["systems"][0]["path"] = f"{inventory.SYSTEMS}/no_such_company"
        self.assertIn("no_such_company is not in the repository", self.found())

    def test_a_source_that_is_gone(self) -> None:
        self.row("inventory.file.orf_people")["source"] = "no/such/PEOPLE.md"
        self.assertIn("no/such/PEOPLE.md is not in the repository", self.found())

    def test_pending_is_dropped_once_merged(self) -> None:
        row = self.row("inventory.file.orf_people")
        self.assertNotIn(row["id"], self.found())
        row["pending"] = 1
        self.assertIn("has arrived", self.found())

    def test_project_files_both_ways(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            (folder / "uploads").mkdir()
            (folder / "uploads" / "from_the_chat").write_text("x")
            (folder / "stray.pdf").write_text("x")
            text = self.found(project_files=folder)
        self.assertIn("project file stray.pdf: made, but in no list", text)
        self.assertNotIn("from_the_chat", text)
        self.assertIn("inventory.file.orf_catalog: pseudo-sap/catalog/ is gone", text)

    def test_a_gap_goes_once_its_list_has_it(self) -> None:
        self.assertNotIn("gap ", self.found())
        self.inv["gaps"].append({"name": "Trust", "doc": "docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md"})
        self.assertIn("lists it now; remove the gap", self.found())

    def test_a_contract_nobody_registered(self) -> None:
        self.files.add("docs/contracts/BRAND_NEW_V1.md")
        rows, loose = inventory.contracts(self.files)
        self.assertIn("docs/contracts/BRAND_NEW_V1.md", loose)
        self.assertNotIn("docs/contracts/PYTHON_BINDING_TRUST_CONTRACT_V1.md", loose)
        self.assertGreater(len(rows), 30)

    def test_a_build_preset_the_matrix_does_not_name(self) -> None:
        real = inventory.text
        presets = '{"configurePresets": [{"name": "pro-md"}, {"name": "brand-new"}, {"name": "base", "hidden": true}]}'
        inventory.text = lambda rel: presets if rel == "CMakePresets.json" else real(rel)
        try:
            self.assertEqual(inventory.builds()[1], ["brand-new"])
        finally:
            inventory.text = real

    def test_a_header_field_over_two_lines(self) -> None:
        self.assertIn("runs one step on request", inventory.header("x64de.ps1")["owns"])

    def test_every_page_link_opens_a_tracked_file(self) -> None:
        import re
        page = inventory.render(self.inv, self.files)
        for target in re.findall(r"\]\((?!https?:)([^)]+)\)", page):
            rel = target[3:] if target.startswith("../") else "labtalk/" + target
            self.assertTrue(rel in self.files or any(f.startswith(rel + "/") for f in self.files), target)


if __name__ == "__main__":
    unittest.main()
