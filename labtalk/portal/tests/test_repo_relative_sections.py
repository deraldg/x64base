"""proofs.yaml and campus_buildings.yaml write paths from the repository root.

Before 2026-12-17 the portal resolved every relative path from labtalk/, so the
truth audit reported real evidence (for example the AIF-120 workbench proofs
under gui/uidef/) as missing. These tests pin the repo-relative reading.
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

PORTAL_DIR = Path(__file__).resolve().parents[1]
if str(PORTAL_DIR) not in sys.path:
    sys.path.insert(0, str(PORTAL_DIR))

import labtalk_portal as lp  # noqa: E402


def _item(section_id: str, **data) -> "lp.PortalItem":
    return lp.PortalItem(section_id=section_id, section_label=section_id,
                         item_id="t", label="t", kind="registry_item", data=data)


class RepoRelativeSectionTests(unittest.TestCase):
    def test_proof_paths_resolve_from_repo_root(self) -> None:
        item = _item("portal.proofs", source="gui/uidef/WORKBENCH.md",
                     related=["docs/cases/CASE_FRAMEWORK.md"])
        paths = dict(lp.item_paths(item))
        self.assertEqual(paths["source"], lp.REPO_ROOT / "gui/uidef/WORKBENCH.md")
        self.assertEqual(paths["related"], lp.REPO_ROOT / "docs/cases/CASE_FRAMEWORK.md")

    def test_other_sections_still_resolve_from_labtalk_root(self) -> None:
        item = _item("portal.lessons", path="lessons/student/README.md")
        self.assertEqual(dict(lp.item_paths(item))["path"],
                         lp.LABTALK_ROOT / "lessons/student/README.md")

    def test_no_registered_gui_proof_path_is_missing(self) -> None:
        _sections, items = lp.load_portal_items()
        gui = [i for i in items if i.item_id.startswith("proof.gui.uidef_workbench_")]
        self.assertTrue(gui)
        for item in gui:
            for field, path in lp.item_paths(item):
                if field == "source":
                    self.assertTrue(path.exists(), f"{item.item_id}: {path}")


if __name__ == "__main__":
    unittest.main()
