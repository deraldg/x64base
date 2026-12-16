#!/usr/bin/env python3
"""The progress deriver selects governed state, never the newest directory."""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from derive_documentation_progress import DeriveError, resolve_run_dir  # noqa: E402


class TestRunSelection(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        self.runs = (
            self.root
            / "docs"
            / "maintenance"
            / "lanes"
            / "full_stack_documentation"
            / "runs"
        )
        self.runs.mkdir(parents=True)
        (self.runs / "DOCFLUSH-20261013-001").mkdir()
        (self.runs / "DOCFLUSH-20261013-002").mkdir()
        self.pointer = (
            self.root / "labtalk" / "registries" / "current_fullstack_doc_push.yaml"
        )
        self.pointer.parent.mkdir(parents=True)

    def tearDown(self):
        self.temp.cleanup()

    def write_pointer(self, run_id="DOCFLUSH-20261013-001", schema=None):
        schema = schema or "dottalk.fullstack.current.v1"
        self.pointer.write_text(
            f"schema: {schema}\ncurrent:\n  run_id: {run_id}\n",
            encoding="utf-8",
        )

    def test_pointer_beats_lexically_newer_directory(self):
        self.write_pointer()
        selected = resolve_run_dir(self.root)
        self.assertEqual(selected.name, "DOCFLUSH-20261013-001")

    def test_explicit_override_selects_named_run(self):
        self.write_pointer()
        selected = resolve_run_dir(self.root, "DOCFLUSH-20261013-002")
        self.assertEqual(selected.name, "DOCFLUSH-20261013-002")

    def test_missing_pointer_fails_closed(self):
        with self.assertRaisesRegex(DeriveError, "pointer not found"):
            resolve_run_dir(self.root)

    def test_wrong_pointer_schema_fails_closed(self):
        self.write_pointer(schema="wrong.schema")
        with self.assertRaisesRegex(DeriveError, "unexpected current-run pointer schema"):
            resolve_run_dir(self.root)

    def test_non_mapping_pointer_fails_closed(self):
        for text in ("- a\n- b\n", "just a string\n"):
            with self.subTest(text=text):
                self.pointer.write_text(text, encoding="utf-8")
                with self.assertRaisesRegex(DeriveError, "not a mapping"):
                    resolve_run_dir(self.root)

    def test_missing_selected_run_fails_closed(self):
        self.write_pointer(run_id="DOCFLUSH-20261013-999")
        with self.assertRaisesRegex(DeriveError, "directory not found"):
            resolve_run_dir(self.root)

    def test_noncanonical_or_traversal_run_id_is_rejected(self):
        for run_id in ("DOCFLUSH-latest", "../DOCFLUSH-20261013-001"):
            with self.subTest(run_id=run_id):
                with self.assertRaisesRegex(DeriveError, "invalid DOCFLUSH run id"):
                    resolve_run_dir(self.root, run_id)


if __name__ == "__main__":
    unittest.main()
