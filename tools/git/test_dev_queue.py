#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for tools/git/dev_queue.py: lint, order, states, the agent filter, the ledger rows
# project: project.coordination
# lane: AIF-208
# owner: member.derald
# status: candidate
# entry: python tools/git/test_dev_queue.py
# invoked_by: by hand, and the lane's check script
"""Offline tests for dev_queue.py: no GitHub, no engine. Stdlib only:

    python tools/git/test_dev_queue.py
"""
import csv
import datetime as dt
import importlib.util
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("dev_queue", HERE / "dev_queue.py")
dq = importlib.util.module_from_spec(spec)
sys.modules["dev_queue"] = dq
spec.loader.exec_module(dq)

TODAY = dt.date(2026, 12, 17)


def it(n, raised="2026-12-10", **kw):
    kw.setdefault("title", f"item {n}")
    return dq.Item(item=f"DQ-{n:04d}", raised=raised, **kw)


def oi(n, next_look="2026-12-01", where="repo", raised="2026-11-01"):
    return dq.Item(item=f"OI-{n:03d}", title=f"open item {n}", kind="open_item", lane=f"OI-{n:03d}",
                   priority="P3", size="", raised=raised, next_look=next_look, where=where)


def order(items, ois=(), prs=None):
    prs = prs or {}
    placed, gone = dq.order_queue(list(items), list(ois), TODAY, lambda n: prs.get(n, "missing"))
    return [(i.item, i.state) for i in placed], {i.item: i for i in placed}


class Order(unittest.TestCase):
    def test_priority_then_age_then_id(self):
        got, _ = order([it(1, priority="P3"), it(2, raised="2026-12-12"), it(3), it(4, raised="2026-12-12")])
        self.assertEqual([g[0] for g in got], ["DQ-0003", "DQ-0002", "DQ-0004", "DQ-0001"])

    def test_dependency_waits_and_goes_first(self):
        got, by = order([it(1, depends=["DQ-0002"]), it(2, priority="P3")])
        self.assertEqual(got, [("DQ-0002", "READY"), ("DQ-0001", "WAIT")])
        self.assertIn("DQ-0002 (open)", by["DQ-0001"].why[0])

    def test_done_dependency_frees_dropped_blocks(self):
        got, by = order([it(1, depends=["DQ-0002"]), it(2, status="done"),
                         it(3, depends=["DQ-0004"]), it(4, status="dropped")])
        self.assertEqual(dict(got), {"DQ-0001": "READY", "DQ-0003": "BLOCKED"})
        self.assertIn("dropped", by["DQ-0003"].why[0])

    def test_pr_dependency(self):
        got, by = order([it(1, depends=["#5"]), it(2, depends=["#6"]), it(3, depends=["#7"]),
                         it(4, depends=["#8"])], prs={5: "open", 6: "merged", 7: "closed", 8: "unchecked"})
        self.assertEqual(dict(got), {"DQ-0001": "WAIT", "DQ-0002": "READY", "DQ-0003": "BLOCKED",
                                     "DQ-0004": "WAIT"})
        self.assertIn("not checked", by["DQ-0004"].why[0])

    def test_lane_dependency_waits_for_every_live_item_of_the_lane(self):
        got, _ = order([it(1, lane="AIF-200"), it(2, lane="AIF-200", status="done"),
                        it(3, depends=["AIF-200"]), it(4, depends=["AIF-999"])])
        self.assertEqual(dict(got), {"DQ-0001": "READY", "DQ-0003": "WAIT", "DQ-0004": "READY"})

    def test_open_item_dependency(self):
        got, _ = order([it(1, depends=["OI-050"]), it(2, depends=["OI-051"])], ois=[oi(50, "2027-01-01")])
        self.assertEqual(dict(got)["DQ-0001"], "WAIT")
        self.assertEqual(dict(got)["DQ-0002"], "READY")  # OI-051 row deleted = closed

    def test_states(self):
        got, by = order([it(1, status="doing", owner="claude"), it(2, needs_ruling="D1-D4"),
                         it(3, status="parked", note="later"), it(4)])
        self.assertEqual(got, [("DQ-0001", "DOING"), ("DQ-0002", "BLOCKED"), ("DQ-0004", "READY"),
                               ("DQ-0003", "PARKED")])
        self.assertEqual(by["DQ-0002"].why, ["needs owner ruling: D1-D4"])

    def test_cycle_blocked_after_the_rest(self):
        got, _ = order([it(1, depends=["DQ-0002"]), it(2, depends=["DQ-0001"]), it(3)])
        self.assertEqual(got, [("DQ-0003", "READY"), ("DQ-0001", "BLOCKED"), ("DQ-0002", "BLOCKED")])

    def test_open_items(self):
        got, _ = order([], ois=[oi(1, "2026-12-01"), oi(2, "2027-01-05"), oi(3, where="decision")])
        self.assertEqual(dict(got), {"OI-001": "READY", "OI-002": "WAIT", "OI-003": "BLOCKED"})


class LaneStatus(unittest.TestCase):
    """R155, 213.1: a lane's status is worked out from its items."""

    def test_rule(self):
        for live, gone, authored, want in (
                ([], [], 2, 2),                                 # no items: the intake row's word
                ([], ["done", "dropped"], 1, 3), ([], ["dropped"], 1, 1),
                ([], ["done"], 4, 4), ([], ["done"], 5, 5),     # closed / retired stand once nothing is live
                (["READY"], ["done"], 4, 1),                    # but not over live work
                (["BLOCKED", "DOING"], ["done"], 1, 2),
                (["PARKED"], ["done"], 1, 2), (["PARKED"], [], 1, 0),
                (["PARKED", "READY"], ["done"], 1, 1),
                (["DOING"], [], 0, 1), (["READY", "WAIT"], [], 1, 0)):
            self.assertEqual(dq.lane_status(live, gone, authored), want, (live, gone, authored))

    def test_through_the_queue(self):
        def it(n, lane, status, ruling=""):
            return dq.Item(item=f"DQ-{n:04d}", title="t", lane=lane, status=status, needs_ruling=ruling)
        items = [it(1, "AIF-001", "done"), it(2, "AIF-002", "open", "which?"), it(3, "AIF-003", "doing"),
                 it(4, "", "open"), it(5, "AIF-004", "done"), it(6, "AIF-004", "open")]
        items[5].depends = ["#12"]                              # offline: waits, is not blocked
        got = dq.lane_statuses(items, [], dt.date(2026, 12, 26), {f"AIF-00{n}": 0 for n in range(1, 6)})
        self.assertEqual(got, {"AIF-001": 3, "AIF-002": 2, "AIF-003": 1, "AIF-004": 1, "AIF-005": 0})


class Agent(unittest.TestCase):
    def test_codex_gets_small_no_deadline_only(self):
        placed, _ = dq.order_queue([it(1, size="M"), it(2, size="S", deadline="2026-12-20"),
                                    it(3, size="S", owner="claude"), it(4, size="S")], [oi(9)], TODAY)
        self.assertEqual(dq.next_item(placed).item, "DQ-0001")
        self.assertEqual(dq.next_item(placed, "codex").item, "DQ-0004")
        self.assertEqual(dq.next_item(placed, "claude").item, "DQ-0001")


class Lint(unittest.TestCase):
    def test_good_and_bad(self):
        self.assertEqual(dq.lint([it(1, depends=["#3", "AIF-200", "OI-050"])], set()), [])
        errs = dq.lint([it(1, kind="x", priority="P9", size="XL", status="busy", raised="12/10",
                           depends=["DQ-0009", "foo"], title="a|b"),
                        it(1), it(2, status="doing")], set())
        text = "\n".join(errs)
        for want in ("KIND 'x'", "PRIORITY 'P9'", "SIZE 'XL'", "STATUS 'busy'", "RAISED",
                     "DQ-0009, which is not in the queue", "'foo'", "duplicate ITEM", "needs an OWNER", "'|'"):
            self.assertIn(want, text)


class Sources(unittest.TestCase):
    def test_csv_and_open_items(self):
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / "q.csv"
            with p.open("w", newline="", encoding="ascii") as fh:
                w = csv.DictWriter(fh, fieldnames=dq.COLS, lineterminator="\n")
                w.writeheader()
                w.writerow({c: "" for c in dq.COLS} | {"ITEM": "DQ-0001", "TITLE": "t", "KIND": "fix",
                                                        "PRIORITY": "P1", "SIZE": "S", "STATUS": "open",
                                                        "DEPENDS": "DQ-0002  #4", "RAISED": "2026-12-16"})
            items = dq.read_items(p)
            self.assertEqual(items[0].depends, ["DQ-0002", "#4"])
            o = Path(t) / "OPEN_ITEMS.md"
            o.write_text("| OI-001 | 2026-08-17 | 2026-12-15 | dns | **Bold** thing. More text. |\n"
                         "| OI-002 | bad row |\n", encoding="utf-8")
            got = dq.read_open_items(o)
            self.assertEqual([(g.item, g.title, g.next_look, g.where) for g in got],
                             [("OI-001", "Bold thing.", "2026-12-15", "dns")])

    def test_site_impact_and_unquoted_comma(self):
        # run 3 finish (DQ-0065): SITE_IMPACT overrides the milestones titration, and
        # an unquoted comma in a free-text field pushes fields past the last column,
        # which the reader drops without a word (DQ-0047's NOTE, found 2026-12-17).
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / "q.csv"
            row = {c: "" for c in dq.COLS} | {"ITEM": "DQ-0001", "TITLE": "t", "KIND": "fix",
                                              "PRIORITY": "P1", "SIZE": "S", "STATUS": "open",
                                              "RAISED": "2026-12-16", "SITE_IMPACT": "milestone"}
            with p.open("w", newline="", encoding="ascii") as fh:
                w = csv.DictWriter(fh, fieldnames=dq.COLS, lineterminator="\n")
                w.writeheader()
                w.writerow(row)
                w.writerow(row | {"ITEM": "DQ-0002", "SITE_IMPACT": "huge"})
                fh.write(",".join(row[c] if c != "ITEM" else "DQ-0003" for c in dq.COLS)
                         + ",spilled,over\n")
            items = dq.read_items(p)
            self.assertEqual(items[0].site_impact, "milestone")
            self.assertEqual(items[2].extra_fields, 2)
            text = "\n".join(dq.lint(items, set()))
            self.assertIn("SITE_IMPACT 'huge'", text)
            self.assertIn("2 field(s) past the last column", text)

    def test_repo_queue_lints_clean(self):
        root = HERE.parents[1]
        items = dq.read_items(root / dq.CSV_REL)
        self.assertEqual(dq.lint(items, set()), [])


class PrLinks(unittest.TestCase):
    def test_declared_items(self):
        body = "Depends-on: #3\nItem: DQ-0012, DQ-0013\n- items: DQ-0014 and DQ-0012\nnot an Item DQ-0099 line"
        self.assertEqual(dq.declared_items(body), ["DQ-0012", "DQ-0013", "DQ-0014"])
        self.assertEqual(dq.declared_items("Item: none"), [])

    def test_apply_links(self):
        items = [it(1), it(2), it(3, owner="codex"), it(4, status="parked"), it(5, status="done")]
        links = {"DQ-0001": [(40, "merged", "claude/x")], "DQ-0002": [(41, "open", "grok/y")],
                 "DQ-0003": [(42, "open", "claude/z"), (39, "merged", "claude/z")],
                 "DQ-0004": [(43, "open", "claude/w")], "DQ-0005": [(44, "merged", "claude/v")]}
        notes = dq.apply_links(items, links)
        self.assertEqual(notes, ["DQ-0001: PR #40 merged; set STATUS done in coordination/DEV_QUEUE.csv"])
        self.assertEqual([(i.status, i.owner, i.pr) for i in items],
                         [("done", "", 0), ("doing", "grok", 41), ("doing", "codex", 42),
                          ("parked", "", 0), ("done", "", 0)])
        placed, gone = dq.order_queue(items, [], TODAY)
        by = {i.item: i for i in placed}
        self.assertEqual(by["DQ-0002"].state, "DOING")
        self.assertEqual(by["DQ-0002"].why, ["grok has it (PR #41 open)"])
        self.assertIn("DQ-0001", [g.item for g in gone])


class LedgerRows(unittest.TestCase):
    def test_departures_and_in_order(self):
        placed, gone = dq.order_queue([it(1), it(2, status="done"), it(3, status="dropped")], [], TODAY)
        last = [{"ITEM": "DQ-0002", "POS": "1", "STATE": "READY", "TITLE": "x"},
                {"ITEM": "DQ-0003", "POS": "2", "STATE": "WAIT", "TITLE": "y"},
                {"ITEM": "OI-007", "POS": "3", "STATE": "WAIT", "TITLE": "z"},
                {"ITEM": "DQ-0009", "POS": "4", "STATE": "BLOCKED", "TITLE": "w"},
                {"ITEM": "DQ-0001", "POS": "5", "STATE": "WAIT", "TITLE": "v"}]
        run, rows, done = dq.build_rows(placed, gone, dt.datetime(2026, 12, 17, 9, 0, 0), last, {"DQ-0009"})
        self.assertEqual(run["RUN_ID"], "dvq.20261217T090000")
        self.assertEqual((run["OPEN_N"], run["READY_N"], run["NEXT_ITEM"], run["DONE_N"]), ("1", "1", "DQ-0001", "3"))
        self.assertEqual([(d["ITEM"], d["OUTCOME"], d["IN_ORDER"]) for d in done],
                         [("DQ-0002", "done", "yes"), ("DQ-0003", "dropped", ""), ("OI-007", "closed", "no")])
        self.assertEqual(rows[0]["RAISED"], "20261210")
        self.assertEqual(rows[0]["QUEUE"], "dev")

    def test_record_twice(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            placed, gone = dq.order_queue([it(1), it(2)], [], TODAY)
            run1, done1 = dq.record(root, placed, gone, dt.datetime(2026, 12, 17, 9, 0, 0))
            placed, gone = dq.order_queue([it(1), it(2, status="done")], [], TODAY)
            run2, done2 = dq.record(root, placed, gone, dt.datetime(2026, 12, 17, 10, 0, 0))
            self.assertEqual((done1, [d["ITEM"] for d in done2]), ([], ["DQ-0002"]))
            self.assertEqual(len(dq.LEDGER.read(root, dq.ITEM_CSV)), 3)
            self.assertFalse((root / dq.LEDGER.log_rel / ".dev_queue.lock").exists())

    def test_same_second_runs_get_their_own_id(self):
        with tempfile.TemporaryDirectory() as t:
            root = Path(t)
            stamp = dt.datetime(2026, 12, 17, 9, 0, 0)
            placed, gone = dq.order_queue([it(1), it(2)], [], TODAY)
            r1, _ = dq.record(root, placed, gone, stamp)
            r2, _ = dq.record(root, placed, gone, stamp)
            placed, gone = dq.order_queue([it(1), it(2, status="done")], [], TODAY)
            r3, done = dq.record(root, placed, gone, stamp)
            self.assertEqual(len({r1["RUN_ID"], r2["RUN_ID"], r3["RUN_ID"]}), 3)
            self.assertEqual([d["ITEM"] for d in done], ["DQ-0002"])


if __name__ == "__main__":
    unittest.main(verbosity=1)
