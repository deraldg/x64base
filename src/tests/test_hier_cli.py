#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tests
# layer: test
# owns: DQ-0402 CLI regressions for all HIER commands
# project: project.x64base.runtime
# lane: DQ-0402
# owner: member.derald
# status: candidate
# entry: python src/tests/test_hier_cli.py <dottalkpp>
# invoked_by: ctest dottalkpp_hier_cli_test
"""Exercise HIER in a fresh data directory. Each CLI invocation is time bounded."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ENGINE = str(Path(sys.argv.pop(1)).resolve())
CREATE = ("CREATE X64 HT (NODE_ID C(12), PARENT_ID C(12), PATH_KEY C(60), "
          "NAME C(20), TYPE C(8), SORT_HINT N(6), ACTIVE L)")
ROOT = "HIER CREATE ROOT R NAME Root TYPE Group SORT 1"
TREE = [ROOT, "HIER ADD CHILD R A NAME Alpha SORT 10",
        "HIER ADD CHILD R C NAME Charlie SORT 30",
        "HIER INSERT BETWEEN A C B NAME Bravo SORT 20",
        "HIER ADD CHILD A G NAME Grandchild"]


class HierTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)  # Windows can hold the engine's copy open a moment longer
        self.addCleanup(tmp.cleanup)
        self.data = Path(tmp.name) / "data"
        for sub in ("dbf", "indexes", "lmdb", "tmp", "scripts", "workspaces", "metadata"):
            (self.data / sub).mkdir(parents=True)

        # The CLI resolves its workspace catalog relative to the executable.
        self.engine = self.data.parent / Path(ENGINE).name
        shutil.copyfile(ENGINE, self.engine)
        self.engine.chmod(0o700)
        for dll in Path(ENGINE).parent.glob("*.dll"):
            shutil.copyfile(dll, self.data.parent / dll.name)

    def cli(self, *lines):
        env = dict(os.environ, DOTTALK_DATA=str(self.data), DOTTALKPP_DATA=str(self.data))
        env.pop("DOTTALK_ERRORSTOP", None)
        commands = ["SET TALK OFF", "SET PATH DBF " + (self.data / "dbf").as_posix(),
                    *lines, '? "END" + "HIERTEST"', "QUIT", ""]
        p = subprocess.run([self.engine], cwd=self.data, env=env, timeout=20,
                           input="\n".join(commands), stdout=subprocess.PIPE,
                           stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
        out = re.sub(r"\x1b\[[0-9;]*m", "", p.stdout)
        self.assertEqual(p.returncode, 0, out)
        self.assertIn("ENDHIERTEST", out)
        self.assertNotIn("Command error:", out)
        return re.sub(r"(?m)^(?:\. )+", "", out)

    def open_ht(self):
        from test_two_program_writes_cli import Program
        env = dict(os.environ, DOTTALK_DATA=str(self.data), DOTTALKPP_DATA=str(self.data))
        return Program(str(self.engine), self.data, table="HT", env=env)

    def after_external_append(self, command, expected):
        # Hold the original USE open while a second process grows the table.
        # Reopen independently afterwards to check persisted IDs and paths.
        self.cli(CREATE, *TREE)
        first = self.open_ht()
        try:
            self.assertIn("Child added: X", self.cli("USE HT", "HIER ADD CHILD G X"))
            out = first.say(command)
            self.assertIn(expected, out)
        finally:
            first.quit()
        out = self.cli("USE HT", "HIER VALIDATE", "HIER SUBTREE R")
        self.assertIn("\nOK\n", out)
        return out

    def test_stale_create_root(self):
        out = self.after_external_append("HIER CREATE ROOT X", "CREATE ROOT failed")
        self.assertIn("100.010.010.010 X\n", out)

    def test_stale_add_child(self):
        out = self.after_external_append("HIER ADD CHILD R X", "ADD CHILD failed")
        self.assertIn("100.010.010.010 X\n", out)

    def test_stale_insert_between(self):
        out = self.after_external_append("HIER INSERT BETWEEN A C X", "INSERT BETWEEN failed")
        self.assertIn("100.010.010.010 X\n", out)

    def test_stale_delete_leaf(self):
        out = self.after_external_append("HIER DELETE G", "DELETE failed")
        self.assertIn("100.010.010 G\n100.010.010.010 X\n", out)

    def test_stale_delete_subtree(self):
        out = self.after_external_append("HIER DELETE SUBTREE A", "Subtree deleted")
        self.assertIn("100 R\n100.015 B\n100.020 C\n", out)
        self.assertNotIn(" X\n", out)

    def test_stale_move(self):
        out = self.after_external_append("HIER MOVE A TO C", "Moved: A")
        self.assertIn("100.020.010.010.010 X\n", out)

    def test_stale_rebuild(self):
        self.cli(CREATE, *TREE)
        first = self.open_ht()
        try:
            self.assertIn("Child added: X", self.cli("USE HT", "HIER ADD CHILD R X SORT 5"))
            self.assertIn("Rebuilt", first.say("HIER REBUILD"))
        finally:
            first.quit()
        out = self.cli("USE HT", "HIER VALIDATE", "HIER SUBTREE R")
        self.assertIn("\nOK\n", out)
        self.assertIn("100 R\n100.010 X\n100.020 A\n", out)

    def test_interleaved_appends(self):
        # Deterministic handoffs keep lock contention separate from stale counts.
        self.cli(CREATE, ROOT)
        writers = []
        try:
            for _ in range(4):
                writers.append(self.open_ht())
            for i in range(60):
                out = writers[i % 4].say(f"HIER ADD CHILD R N{i}")
                self.assertIn(f"Child added: N{i}", out)
        finally:
            for writer in writers:
                writer.quit()
        out = self.cli("USE HT", "HIER VALIDATE", "HIER CHILDREN R")
        self.assertIn("\nOK\n", out)
        self.assertCountEqual(re.findall(r"(?m)^(N\d+) (100\.\d+)$", out),
                              [(f"N{i}", f"100.{10*(i+1):03d}") for i in range(60)])

    def test_foreign_locks_block_all_writes(self):
        self.cli(CREATE, *TREE)
        dbf = next(p for p in (self.data / "dbf").iterdir() if p.name.lower() == "ht.dbf")
        before = dbf.read_bytes()
        for lock in ("LOCK TABLE", "LOCK 5"):
            with self.subTest(lock=lock):
                holder = self.open_ht()
                try:
                    self.assertNotIn("failed", holder.say(lock))
                    out = self.cli("USE HT", "HIER CREATE ROOT SECOND", "HIER ADD CHILD R X",
                                   "HIER INSERT BETWEEN A C Y", "HIER MOVE A TO C",
                                   "HIER REBUILD", "HIER DELETE B", "HIER DELETE SUBTREE A")
                    for verb in ("CREATE ROOT", "ADD CHILD", "INSERT BETWEEN", "MOVE",
                                 "REBUILD", "DELETE", "DELETE SUBTREE"):
                        self.assertIn("\n" + verb + " failed\n", out)
                    self.assertEqual(before, dbf.read_bytes())
                finally:
                    holder.quit()
        self.assertIn("Subtree deleted", self.cli("USE HT", "HIER DELETE SUBTREE A"))

    def test_caller_keeps_table_lock(self):
        self.cli(CREATE, *TREE)
        holder = self.open_ht()
        try:
            out = holder.say("LOCK TABLE", "HIER ADD CHILD R D", "HIER REBUILD")
            self.assertIn("Child added: D", out)
            self.assertIn("Rebuilt", out)
            self.assertIn("DELETE failed", self.cli("USE HT", "HIER DELETE B"))
            holder.say("UNLOCK TABLE")
            self.assertIn("Node deleted", self.cli("USE HT", "HIER DELETE B"))
        finally:
            holder.quit()

    def test_ambiguous_paths_are_never_delete_keys(self):
        self.cli(CREATE, *TREE)
        for key in ("100.010", ""):
            with self.subTest(key=key):
                out = self.cli("USE HT", "GO 2", f'REPLACE PATH_KEY WITH "{key}"',
                               "GO 3", f'REPLACE PATH_KEY WITH "{key}"',
                               "HIER DELETE SUBTREE C", "HIER MOVE C TO B", "HIER REBUILD")
                self.assertIn("DELETE SUBTREE failed", out)
                self.assertIn("MOVE failed", out)
                self.assertIn("Rebuilt", out)
                out = self.cli("USE HT", "HIER SUBTREE R")
                self.assertIn("100 R\n100.010 A\n100.010.010 G\n100.020 B\n100.030 C\n", out)

    def test_input_widths(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R BAD NAME " + "x" * 21,
                       "HIER ADD CHILD R BAD SORT 1000000", "HIER CREATE ROOT BAD SORT -100000",
                       "HIER ADD CHILD R BAD SORT 1x", "HIER ADD CHILD R BAD SORT 9999999999999",
                       "HIER ADD CHILD R GOOD NAME " + "x" * 20 + " SORT 999999")
        self.assertIn("NAME exceeds NAME field width 20", out)
        self.assertEqual(out.count("SORT exceeds SORT_HINT field width 6"), 2, out)
        self.assertEqual(out.count("SORT requires an integer"), 2, out)
        self.assertIn("Child added: GOOD", out)
        out = self.cli("USE HT", "HIER SUBTREE R")
        self.assertIn("100 R\n100.010 GOOD\n", out)
        self.assertNotIn("BAD", out)

    def test_insert_sort_survives_rebuild(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R A SORT 10", "HIER ADD CHILD R C SORT 11",
                       "HIER INSERT BETWEEN A C Z", "HIER INSERT BETWEEN A C Y",
                       "HIER INSERT BETWEEN A C X SORT 0", "HIER REBUILD")
        self.assertIn("Rebuilt", out)
        out = self.cli("USE HT", "HIER SUBTREE R")
        self.assertIn("100 R\n100.010 X\n100.020 A\n100.030 Y\n100.040 Z\n100.050 C\n", out)

    def test_insert_sort_overflow_does_not_shift_rows(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R A SORT 999998",
                       "HIER ADD CHILD R C SORT 999999", "HIER INSERT BETWEEN A C B")
        self.assertIn("SORT exceeds SORT_HINT field width 6", out)
        out = self.cli("USE HT", "HIER SUBTREE R")
        self.assertIn("100 R\n100.010 A\n100.020 C\n", out)
        self.assertNotIn(" B\n", out)

    def test_usage(self):
        out = self.cli("HIER", "HIER USAGE", "HIER HELP", "HIER ?")
        self.assertEqual(out.count("HIER CREATE ROOT <node_id>"), 4, out)

    def test_end_of_scan(self):
        # The old missing-id lookup spun forever on the last physical row.
        out = self.cli(CREATE, "HIER VALIDATE", ROOT, "HIER SUBTREE MISSING",
                       "HIER ADD CHILD MISSING BAD", ROOT, "HIER VALIDATE")
        self.assertIn("Root created: R", out)
        self.assertIn("ADD CHILD failed", out)
        self.assertIn("CREATE ROOT failed", out)
        self.assertEqual(out.splitlines().count("OK"), 2, out)

    def test_tree(self):
        out = self.cli(CREATE, *TREE, "HIER CHILDREN R", "HIER SUBTREE R", "HIER VALIDATE")
        self.assertIn("Inserted: B", out)
        self.assertIn("A 100.010\nB 100.015\nC 100.020\n", out)
        self.assertIn("100 R\n100.010 A\n100.010.010 G\n100.015 B\n100.020 C\n", out)
        self.assertIn("\nOK\n", out)
        out = self.cli("USE HT", "HIER MOVE R TO G", "HIER MOVE A TO C",
                       "HIER INSERT BETWEEN A B BAD", "HIER VALIDATE")
        self.assertIn("MOVE failed", out)
        self.assertIn("Moved: A", out)
        self.assertIn("INSERT BETWEEN failed", out)
        self.assertIn("\nOK\n", out)
        out = self.cli("USE HT", "HIER CHILDREN C", "HIER SUBTREE C",
                       "HIER MOVE C TO G", "HIER REBUILD", "HIER VALIDATE")
        self.assertIn("A 100.020.010\n", out)
        self.assertIn("100.020 C\n100.020.010 A\n100.020.010.010 G\n", out)
        self.assertIn("MOVE failed", out)
        self.assertIn("Rebuilt", out)
        self.assertIn("\nOK\n", out)
        out = self.cli("USE HT", "HIER SUBTREE R", "HIER VALIDATE")
        self.assertIn("100 R\n100.010 B\n100.020 C\n100.020.010 A\n100.020.010.010 G\n", out)
        self.assertIn("\nOK\n", out)

    def test_repeated_insert_between(self):
        # 010,015,020 -> add 012 and 011, then force a renumber. The old
        # C branch must move with C even though E now occupies its old key.
        out = self.cli(CREATE, *TREE, "HIER ADD CHILD C Z",
                       "HIER INSERT BETWEEN A C D", "HIER INSERT BETWEEN A C E",
                       "HIER INSERT BETWEEN A C F", "HIER VALIDATE")
        self.assertEqual(out.count("Inserted:"), 4, out)
        self.assertIn("\nOK\n", out)
        out = self.cli("USE HT", "HIER SUBTREE R", "HIER VALIDATE")
        self.assertIn("100 R\n100.010 A\n100.010.010 G\n100.015 F\n"
                      "100.020 E\n100.030 D\n100.040 B\n100.050 C\n100.050.010 Z\n", out)
        self.assertIn("\nOK\n", out)

    def test_move_overflow_keeps_whole_branch(self):
        # A fits after the move, but its descendant G would be truncated.
        out = self.cli(CREATE.replace("C(60)", "C(11)"), *TREE,
                       "HIER MOVE A TO C", "HIER SUBTREE A", "HIER VALIDATE")
        self.assertIn("MOVE failed", out)
        self.assertIn("100.010 A\n100.010.010 G\n", out)
        self.assertIn("\nOK\n", out)

    def test_rebuild_refuses_duplicate_ids(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R A", "GO 2",
                       'REPLACE NODE_ID WITH "R"', "HIER REBUILD", "HIER VALIDATE")
        self.assertIn("REBUILD failed", out)
        self.assertIn("Duplicate NODE_ID: R", out)

    def test_deletes(self):
        out = self.cli(CREATE, *TREE, "HIER DELETE A", "HIER DELETE B",
                       "HIER DELETE SUBTREE A", "HIER DELETE SUBTREE MISSING")
        self.assertIn("DELETE failed", out)
        self.assertIn("Node deleted", out)
        self.assertIn("Subtree deleted", out)
        self.assertIn("DELETE SUBTREE failed", out)
        out = self.cli("USE HT", "SET DELETED OFF", "HIER SUBTREE R",
                       "HIER DELETE C", "HIER DELETE R", "HIER VALIDATE")
        self.assertIn("100 R\n100.020 C\n", out)
        self.assertEqual(out.count("Node deleted"), 2, out)
        self.assertIn("\nOK\n", out)

    def test_workspace_containment(self):
        # Build a real catalog, then project only durable IDs into a scratch
        # hierarchy. PREV_ID is version history, not containment.
        self.cli("WORKSPACE NEW CAMPUS", "WORKSPACE NEW SCHOOL UNDER CAMPUS",
                 "WORKSPACE NEW CLASS1 UNDER SCHOOL", "WORKSPACE NEW LAB UNDER CAMPUS")
        out = self.cli("SET PATH DBF " + (self.data / "workspaces").as_posix(),
                       "USE WORKSPACES", "LIST WS_ID,WS_NAME,PARENT_ID,TREE_DEPTH")
        catalog = re.findall(r"(?m)^ *\d+ +(\d+) +(\w+) +(\d+) +(\d+) *$", out)
        self.assertEqual([r[1] for r in catalog], ["CAMPUS", "SCHOOL", "CLASS1", "LAB"], out)
        ids = {name: key for key, name, _, _ in catalog}
        commands = [CREATE]
        for key, name, parent, _ in catalog:
            if parent == "0":
                commands.append(f"HIER CREATE ROOT {key} NAME {name}")
            else:
                commands.append(f"HIER ADD CHILD {parent} {key} NAME {name}")
        out = self.cli(*commands, "HIER VALIDATE", "HIER SUBTREE " + ids["CAMPUS"])
        self.assertIn("\nOK\n", out)
        paths = dict(re.findall(r"(?m)^(\d+(?:\.\d+)*) (\d+)$", out))
        self.assertEqual(len(paths), len(catalog), out)
        for path, key in paths.items():
            parent, depth = next((p, d) for k, _, p, d in catalog if k == key)
            self.assertEqual(paths.get(path.rpartition(".")[0], "0"), parent)
            self.assertEqual(path.count("."), int(depth))

    def test_rebuild_refuses_cycle(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R A", "GO 1",
                       'REPLACE PARENT_ID WITH "A"', "HIER REBUILD", "HIER VALIDATE")
        self.assertIn("REBUILD failed", out)
        self.assertIn("Cycle detected", out)

    def test_validate_bad_parent(self):
        out = self.cli(CREATE, ROOT, "HIER ADD CHILD R A", "GO 2",
                       'REPLACE PARENT_ID WITH "LOST"', "HIER VALIDATE")
        self.assertIn("Orphan PARENT_ID: A -> LOST", out)


if __name__ == "__main__":
    unittest.main(verbosity=2)
