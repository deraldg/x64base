#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for tools/git/queue_core.py: dependency order, the ledger (clean, CSVs, rebuild counts, check), output
# project: project.coordination
# lane: OI-095
# owner: member.derald
# status: candidate
# entry: python tools/git/test_queue_core.py
# invoked_by: by hand, and the lane's check script
"""Offline tests for queue_core.py: no GitHub, no engine. Stdlib only:

    python tools/git/test_queue_core.py
"""
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("queue_core", HERE / "queue_core.py")
qc = importlib.util.module_from_spec(spec)
sys.modules["queue_core"] = qc
spec.loader.exec_module(qc)


def ledger(**kw):
    tables = (("SYSTA", "SYSTA_LOG_v1.csv", ["ID", "N", "D"]),
              ("SYSTB", "SYSTB_LOG_v1.csv", ["ID", "NOTE"]))
    kw.setdefault("width", {"ID": 6, "NOTE": 10})
    return qc.Ledger(name="test_queue", tables=tables, seed_rel=Path("seed.dts"), import_tag="SYST",
                     numeric={"N"}, dates={"D"}, **kw)


class TopoOrder(unittest.TestCase):
    def order(self, deps, age=None):
        age = age or {k: k for k in deps}
        return qc.topo_order(deps, lambda k: deps[k], lambda k: (age[k], k))

    def test_free_items_go_by_sort_key(self):
        self.assertEqual(self.order({3: [], 1: [], 2: []}), ([1, 2, 3], []))

    def test_waits_for_dependency_even_when_older(self):
        self.assertEqual(self.order({1: [2], 2: []}), ([2, 1], []))

    def test_dependency_outside_the_queue_is_ignored(self):
        self.assertEqual(self.order({1: [99], 2: []}), ([1, 2], []))

    def test_cycle_is_returned_not_hidden(self):
        ordered, cyclic = self.order({1: [2], 2: [1], 3: [], 4: [1]})
        self.assertEqual(ordered, [3])
        self.assertEqual(cyclic, [1, 2, 4])

    def test_string_keys(self):
        deps = {"DQ-0002": ["DQ-0001"], "DQ-0001": [], "OI-095": []}
        self.assertEqual(qc.topo_order(deps, lambda k: deps[k], lambda k: (k,))[0],
                         ["DQ-0001", "DQ-0002", "OI-095"])


class LedgerRows(unittest.TestCase):
    def test_clean(self):
        lg = ledger()
        self.assertEqual(lg.clean("NOTE", "a|b\n  c\u2014d and more"), "a/b c?d an")
        self.assertEqual(lg.clean("OTHER", None), "")

    def test_csvs_and_lock(self):
        lg = ledger()
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            lg.ensure_csvs(root)
            with lg.lock(root):
                self.assertTrue((root / lg.log_rel / ".test_queue.lock").exists())
                lg.append(root, "SYSTA_LOG_v1.csv", [{"ID": "a", "N": "1", "D": "20261216"}])
            self.assertFalse((root / lg.log_rel / ".test_queue.lock").exists())
            self.assertEqual(lg.read(root, "SYSTA_LOG_v1.csv"), [{"ID": "a", "N": "1", "D": "20261216"}])
            self.assertEqual(lg.read(root, "SYSTB_LOG_v1.csv"), [])
            self.assertEqual(lg.work_rel.as_posix(), "dottalkpp/data/tmp/test_queue")

    def test_norm(self):
        lg = ledger()
        self.assertEqual(lg.norm([{"ID": " a ", "N": "1.0", "D": "2026-12-16"}], ["ID", "N", "D"]),
                         [("a", "1", "20261216")])


class LedgerRebuild(unittest.TestCase):
    def run_with(self, rows_a, rows_b, engine_text):
        lg = ledger()
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            exe = root / "fake.exe"
            exe.write_text("x")
            lg.ensure_csvs(root)
            lg.append(root, "SYSTA_LOG_v1.csv", [{"ID": str(i), "N": "1", "D": "20261216"} for i in range(rows_a)])
            lg.append(root, "SYSTB_LOG_v1.csv", [{"ID": str(i), "NOTE": "x"} for i in range(rows_b)])
            return lg.rebuild(root, exe, run_engine=lambda *a: engine_text)

    def line(self, n, csv_name):
        return f"Imported {n} records from metadata/reports/{csv_name}"

    def test_counts_match(self):
        rc, msg = self.run_with(2, 1, "\n".join([self.line(2, "SYSTA_LOG_v1.csv"), self.line(1, "SYSTB_LOG_v1.csv")]))
        self.assertEqual((rc, msg), (0, "rebuild: SYSTA 2 rows, SYSTB 1 rows"))

    def test_empty_csv_may_import_nothing(self):
        rc, _ = self.run_with(2, 0, self.line(2, "SYSTA_LOG_v1.csv"))
        self.assertEqual(rc, 0)

    def test_short_import_fails(self):
        rc, msg = self.run_with(2, 1, self.line(1, "SYSTA_LOG_v1.csv") + "\n" + self.line(1, "SYSTB_LOG_v1.csv"))
        self.assertEqual(rc, 2)
        self.assertIn("imported [1, 1], the CSVs hold [2, 1]", msg)

    def test_missing_engine(self):
        lg = ledger()
        with tempfile.TemporaryDirectory() as t:
            rc, msg = lg.rebuild(Path(t), Path(t) / "none.exe")
        self.assertEqual(rc, 2)
        self.assertIn("no engine", msg)

    def test_dts_read_names_every_table(self):
        text = ledger().dts_read()
        self.assertIn("SETPATH DBF metadata/reports", text)
        self.assertIn("SQLSEL SELECT ID, N, D FROM SYSTA", text)
        self.assertIn("SQLSEL SELECT ID, NOTE FROM SYSTB", text)


class Output(unittest.TestCase):
    def test_text_and_markdown(self):
        head = ["#", "Item"]
        rows = [["1", "a|b"], ["2", "x" * 70]]
        text = qc.render_text(head, rows, width=10).splitlines()
        self.assertEqual(text[0], "#  Item")
        self.assertTrue(text[3].endswith("xxxxxxx..."))
        md = qc.render_markdown(head, rows).splitlines()
        self.assertEqual(md[1], "|---|---|")
        self.assertEqual(md[2], "| 1 | a\\|b |")


if __name__ == "__main__":
    unittest.main(verbosity=1)
