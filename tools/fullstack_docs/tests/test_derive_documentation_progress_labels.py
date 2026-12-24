#!/usr/bin/env python3
"""A driver run (FSRUN-runN) names itself, and --labels-only moves no count."""
from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import derive_documentation_progress as MOD  # noqa: E402

GATE4 = "DOCFLUSH-20261013-001"
RECORD = f"""schema: {MOD.RUN_RECORD_SCHEMA}
run_id: FSRUN-run5
state: complete
finished_on: 2026-12-22
recipe_book_version: v8
gate4_run: {GATE4}
"""


class TestLabels(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        base = Path(self.temp.name)
        self.root, self.site = base / "engine", base / "site"
        self.run = self.root / MOD.RUNS_REL / "FSRUN-run5"
        gate4 = self.root / MOD.RUNS_REL / GATE4
        self.run.mkdir(parents=True)
        gate4.mkdir()
        (gate4 / "gate4_apply_authorization.json").write_text(
            json.dumps({"plan_run": "MANRUN-1"}), encoding="utf-8")
        self.write_record(RECORD)
        pointer = self.root / MOD.CURRENT_RUN_POINTER_REL
        pointer.parent.mkdir(parents=True)
        pointer.write_text(
            "schema: dottalk.fullstack.current.v1\ncurrent:\n  run_id: FSRUN-run5\n",
            encoding="utf-8")
        self.artifact = self.site / MOD.ARTIFACT_REL
        self.artifact.parent.mkdir(parents=True)
        self.artifact.write_text(json.dumps({
            "as_of_date": "2026-12-19",
            "publication_state": "v9-published-github-pages",
            "current_vertical": {
                "run_id": GATE4,
                "state": "website-reconciliation-in-progress",
                "help_commands": 480,
                "source_files": 1080,
                "measured_fields": ["help_commands", "run_id"],
                "carried_fields": ["source_files", "state"],
            },
        }), encoding="utf-8")

    def write_record(self, text):
        (self.run / MOD.RUN_RECORD).write_text(text, encoding="utf-8")

    def test_labels_move_and_counts_do_not(self):
        out = json.loads(MOD.render_labels(self.root, self.site))
        v = out["current_vertical"]
        self.assertEqual(v["run_id"], "FSRUN-run5")
        self.assertEqual(v["state"], "complete-e8-publication-record-open")
        self.assertEqual(v["run_finished_on"], "2026-12-22")
        self.assertEqual(v["manual_candidate_run"], "MANRUN-1")
        self.assertEqual(v["manual_candidate_gate4_run"], GATE4)
        self.assertEqual((v["first_open_entry"], v["publication_authorized"]), ("E8", False))
        self.assertEqual(out["as_of_date"], "2026-12-19")
        self.assertEqual(out["publication_state"], "v9-published-github-pages")
        self.assertEqual((v["help_commands"], v["source_files"]), (480, 1080))
        self.assertIn("state", v["measured_fields"])
        self.assertIn("help_commands", v["measured_fields"])
        self.assertEqual(v["carried_fields"], ["source_files"])

    def test_labels_are_stable_on_a_second_pass(self):
        first = MOD.render_labels(self.root, self.site)
        self.artifact.write_text(first, encoding="utf-8")
        self.assertEqual(MOD.render_labels(self.root, self.site), first)

    def test_run_without_a_record_carries_state_and_drops_record_fields(self):
        self.artifact.write_text(MOD.render_labels(self.root, self.site), encoding="utf-8")
        v = json.loads(MOD.render_labels(self.root, self.site, GATE4))["current_vertical"]
        self.assertNotIn("run_finished_on", v)
        self.assertIn("state", v["carried_fields"])
        self.assertNotIn("state", v["measured_fields"])

    def test_bad_records_fail_closed(self):
        cases = {
            "names run": RECORD.replace("run_id: FSRUN-run5", "run_id: FSRUN-run4"),
            "record state": RECORD.replace("state: complete", "state: probably"),
            "no finished_on": RECORD.replace("finished_on: 2026-12-22\n", ""),
            "no usable gate4_run": RECORD.replace(f"gate4_run: {GATE4}\n", ""),
            "schema": RECORD.replace("run_record.v1", "other.v1"),
        }
        for message, text in cases.items():
            with self.subTest(message=message):
                self.write_record(text)
                with self.assertRaisesRegex(MOD.DeriveError, message):
                    MOD.read_labels(self.root)

    def test_driver_run_without_a_record_fails_closed(self):
        (self.run / MOD.RUN_RECORD).unlink()
        with self.assertRaisesRegex(MOD.DeriveError, "no run_record.yaml"):
            MOD.read_labels(self.root)


if __name__ == "__main__":
    unittest.main()
