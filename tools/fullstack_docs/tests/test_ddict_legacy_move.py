# @dottalk.file v1
# subsystem: datadict
# layer: test
# owns: gate check that the older DD* dictionary files stay a read-only record and
#       that the move tool, the C++ reader and the table definitions agree (DQ-0097)
# project: project.x64base.runtime
# lane: AIF-201
# owner: member.derald
# status: supported
# entry: python -m unittest tools.fullstack_docs.tests.test_ddict_legacy_move
"""The older DD* files are a read-only record. Needs no engine build.

Git cannot store a read-only flag, so this is the guard: a changed, missing or added
DD* file fails here, on every clone.
"""
from __future__ import annotations

import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))
from tools.datadict.catalog import legacy_move as move


class FrozenRecordTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(prefix="ddict-frozen-")
        self.catalog = Path(self.temp.name) / "datadict"
        self.catalog.mkdir()
        for path in move.older_files(move.CATALOG):
            shutil.copyfile(path, self.catalog / path.name)

    def tearDown(self):
        self.temp.cleanup()

    def test_older_set_in_this_tree_is_unchanged(self):
        self.assertEqual([], move.frozen(move.CATALOG))

    def test_changed_byte_is_reported(self):
        path = self.catalog / "DDEDGE.dbf"
        data = bytearray(path.read_bytes())
        data[900] ^= 1
        path.write_bytes(data)
        self.assertEqual(1, len(move.frozen(self.catalog)))

    def test_missing_file_is_reported(self):
        (self.catalog / "DDRUN.dbf").unlink()
        self.assertEqual(1, len(move.frozen(self.catalog)))

    def test_added_file_is_reported(self):
        (self.catalog / "DDEDGE.dtx").write_bytes(b"x")
        self.assertEqual(1, len(move.frozen(self.catalog)))


class DefinitionTests(unittest.TestCase):
    def test_every_bound_field_is_in_its_table_definition(self):
        for binding in move.bindings():
            names = {f["name"] for f in move.schema_of(binding["new"])["fields"]}
            for old, new in binding["fields"]:
                self.assertIn(new, names, f"{binding['old']}.{old}")

    def test_record_covers_all_eleven_tables(self):
        recorded = json.loads(move.EVIDENCE.read_text(encoding="utf-8"))
        names = {Path(f["name"]).stem.upper() for f in recorded["older_files"]}
        self.assertEqual({b["old"] for b in move.bindings()}, names)


if __name__ == "__main__":
    unittest.main()
