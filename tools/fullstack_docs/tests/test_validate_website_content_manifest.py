from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path


REPO_ROOT = Path(__file__).resolve().parents[3]
MODULE_PATH = REPO_ROOT / "tools" / "fullstack_docs" / "validate_website_content_manifest.py"
SPEC = importlib.util.spec_from_file_location("validate_website_content_manifest", MODULE_PATH)
assert SPEC and SPEC.loader
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)


class WebsiteContentManifestTests(unittest.TestCase):
    def test_exact_classification_passes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            content = root / "content"
            (content / "docs").mkdir(parents=True)
            (content / "docs" / "one.mdx").write_text("one", encoding="utf-8")
            (content / "two.mdx").write_text("two", encoding="utf-8")
            manifest = root / "manifest.yaml"
            manifest.write_text(
                """classes:
  generated: {pages: [docs/one]}
  derived: {pages: []}
  maintained: {pages: [two]}
  maintained_current: {pages: []}
  reported: {pages: []}
  static: {pages: []}
totals: {generated: 1, derived: 0, maintained: 1, maintained_current: 0, reported: 0, static: 0, total: 2}
publication_check:
  required_gates:
    - {id: content_inventory, mode: hard}
    - {id: fullstack_publication_entry, mode: hard}
    - {id: command_diagram, mode: hard}
    - {id: function_catalog, mode: hard}
    - {id: error_codes, mode: hard}
    - {id: locales, mode: hard}
    - {id: generated_pages, mode: hard}
    - {id: section_inventory, mode: hard}
""",
                encoding="utf-8",
            )
            self.assertEqual([], MODULE.validate(manifest, content))

    def test_missing_duplicate_and_bad_total_fail(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            content = root / "content"
            content.mkdir()
            (content / "one.mdx").write_text("one", encoding="utf-8")
            manifest = root / "manifest.yaml"
            manifest.write_text(
                """classes:
  generated: {pages: [ghost, ghost]}
  derived: {pages: []}
  maintained: {pages: []}
  maintained_current: {pages: []}
  reported: {pages: []}
  static: {pages: []}
totals: {generated: 1, derived: 0, maintained: 0, maintained_current: 0, reported: 0, static: 0, total: 1}
publication_check:
  required_gates:
    - {id: content_inventory, mode: advisory}
""",
                encoding="utf-8",
            )
            findings = MODULE.validate(manifest, content)
            self.assertTrue(any("duplicate" in finding for finding in findings))
            self.assertTrue(any("missing from manifest" in finding for finding in findings))
            self.assertTrue(any("missing on disk" in finding for finding in findings))
            self.assertTrue(any("total generated" in finding for finding in findings))
            self.assertTrue(any("must be hard" in finding for finding in findings))
            self.assertTrue(any("missing publication gates" in finding for finding in findings))

    def test_private_pages_are_excluded_and_cannot_be_classified(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            content = root / "content"
            (content / "portal").mkdir(parents=True)
            (content / "one.mdx").write_text("one", encoding="utf-8")
            (content / "portal" / "preview.mdx").write_text("p", encoding="utf-8")
            gates = """publication_check:
  required_gates:
    - {id: content_inventory, mode: hard}
    - {id: fullstack_publication_entry, mode: hard}
    - {id: command_diagram, mode: hard}
    - {id: function_catalog, mode: hard}
    - {id: error_codes, mode: hard}
    - {id: locales, mode: hard}
    - {id: generated_pages, mode: hard}
    - {id: section_inventory, mode: hard}
"""
            manifest = root / "manifest.yaml"
            manifest.write_text(
                """private: [portal/preview]
classes:
  generated: {pages: []}
  derived: {pages: []}
  maintained: {pages: [one]}
  maintained_current: {pages: []}
  reported: {pages: []}
  static: {pages: []}
totals: {generated: 0, derived: 0, maintained: 1, maintained_current: 0, reported: 0, static: 0, total: 1}
""" + gates,
                encoding="utf-8",
            )
            self.assertEqual([], MODULE.validate(manifest, content))

            manifest.write_text(
                """private: [portal/preview]
classes:
  generated: {pages: []}
  derived: {pages: []}
  maintained: {pages: [one, portal/preview]}
  maintained_current: {pages: []}
  reported: {pages: []}
  static: {pages: []}
totals: {generated: 0, derived: 0, maintained: 2, maintained_current: 0, reported: 0, static: 0, total: 2}
""" + gates,
                encoding="utf-8",
            )
            findings = MODULE.validate(manifest, content)
            self.assertTrue(any("private pages declared in a class" in f for f in findings))

    def test_app_routes_declared_exactly_once(self) -> None:
        # 2026-12-10: pages written as code (app/**/page.tsx) are part of the inventory.
        gates = """publication_check:
  required_gates:
    - {id: content_inventory, mode: hard}
    - {id: fullstack_publication_entry, mode: hard}
    - {id: command_diagram, mode: hard}
    - {id: function_catalog, mode: hard}
    - {id: error_codes, mode: hard}
    - {id: locales, mode: hard}
    - {id: generated_pages, mode: hard}
    - {id: section_inventory, mode: hard}
"""
        classes = """classes:
  generated: {pages: []}
  derived: {pages: []}
  maintained: {pages: [one]}
  maintained_current: {pages: []}
  reported: {pages: []}
  static: {pages: []}
"""
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            content = root / "content"
            content.mkdir()
            (content / "one.mdx").write_text("one", encoding="utf-8")
            for d in ("app", "app/news", "app/news/[slug]", "app/reports"):
                (root / d).mkdir(parents=True, exist_ok=True)
                (root / d / "page.tsx").write_text("x", encoding="utf-8")
            manifest = root / "manifest.yaml"
            totals = "totals: {generated: 0, derived: 0, maintained: 1, maintained_current: 0, reported: 0, static: 0, total: 1, app_routes: %d}\n"
            manifest.write_text(classes + (totals % 2) + gates + """app_routes:
  - {path: /, class: static}
  - {path: news, class: maintained_current}
""", encoding="utf-8")
            self.assertEqual([], MODULE.validate(manifest, content))

            manifest.write_text(classes + (totals % 1) + gates + """app_routes:
  - {path: /, class: bogus}
""", encoding="utf-8")
            findings = MODULE.validate(manifest, content)
            self.assertTrue(any("app routes missing from manifest app_routes: news" in f for f in findings))
            self.assertTrue(any("unknown class 'bogus'" in f for f in findings))



class UnmergedDeclarationTests(unittest.TestCase):
    """Run 5: a page missing from HEAD's manifest names the branch that declares it."""

    def _git(self, cwd, *args):
        import subprocess
        subprocess.run(["git", "-C", str(cwd), *args], check=True, capture_output=True)

    def test_names_the_unmerged_branch(self) -> None:
        import shutil
        if shutil.which("git") is None:
            self.skipTest("git not installed")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            self._git(root, "init", "-q", "-b", "main")
            self._git(root, "config", "user.email", "t@example.invalid")
            self._git(root, "config", "user.name", "t")
            manifest = root / "manifest.yaml"
            manifest.write_text("classes:\n  static: {pages: [old]}\n", encoding="utf-8")
            self._git(root, "add", "manifest.yaml")
            self._git(root, "commit", "-q", "-m", "base")
            self._git(root, "checkout", "-q", "-b", "lane/stem")
            manifest.write_text("classes:\n  static: {pages: [old, docs/stem, docs/stem/math]}\n",
                                encoding="utf-8")
            self._git(root, "commit", "-q", "-am", "stem rows")
            self._git(root, "checkout", "-q", "main")
            found = MODULE.unmerged_declarations(manifest, ["docs/stem", "docs/stem/math", "docs/other"])
            self.assertEqual(found, {"lane/stem": ["docs/stem", "docs/stem/math"]})
            # Once the branch is merged it is no longer named.
            self._git(root, "merge", "-q", "--ff-only", "lane/stem")
            self.assertEqual(MODULE.unmerged_declarations(manifest, ["docs/stem"]), {})

    def test_note_says_sync_when_development_has_them(self) -> None:
        note = MODULE.unmerged_note({"lane/x": ["a"], "origin/development": ["a", "b"]}, 3)
        self.assertIn("2 of the 3 missing page(s) are declared on origin/development", note)
        self.assertIn("Sync-Development.ps1", note)

    def test_note_names_the_lane_branch(self) -> None:
        note = MODULE.unmerged_note({"lane/stem": ["a", "b"]}, 2)
        self.assertIn("only on unmerged branch(es) lane/stem", note)
        self.assertIn("land that branch (by PR) first", note)
        self.assertEqual(MODULE.unmerged_note({}, 2), "")

    def test_outside_git_is_silent(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            manifest = Path(tmp) / "manifest.yaml"
            manifest.write_text("classes: {}\n", encoding="utf-8")
            self.assertEqual(MODULE.unmerged_declarations(manifest, ["docs/x"]), {})


if __name__ == "__main__":
    unittest.main()
