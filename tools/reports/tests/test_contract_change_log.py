"""Tests for contract_change_log.py, the append-only contract change log.

Pins the rule and the record:
  - a subject is logged only when its state changes (overlapping windows and
    reruns add nothing), and every run gets a run row;
  - the CSVs are only ever appended to, numbered 1..n;
  - daily CTR_MOVED is new / yes / no against the subject's last logged row;
  - values are cut to the table widths and never carry the SQLSEL separator;
  - a second Monday report on the same day no longer overwrites the first;
  - with the engine present: rebuild loads both tables and check reads them back
    equal through SQLSEL.
"""

import json
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "reports"))
import contract_change_log as ccl  # noqa: E402
import build_contract_change_audit as cca  # noqa: E402


def weekly_payload(generated, head, files):
    return {"provenance": {"generated": generated, "head": head},
            "files": [dict(path=p, verdict=v, contract_changed=m, commits=["%s 2026-12-05" % sha],
                           findings=[["REVIEW", "f"]] if v != "OK" else [])
                      for p, v, m, sha in files],
            "scripts": []}


def card(cmd, path, usage="USE <table>", status="supported"):
    return dict(file=path, command=cmd, status=status, category="data", summary="s",
                envelope={}, sections={"USAGE": [usage]}, window_last_date="2026-12-05")


class Base(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="ccl_"))

    def tearDown(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def chg(self):
        return ccl.read_csv(ccl.log_dir(self.root) / ccl.CHG_CSV, ccl.CHG_COLS)

    def runs(self):
        return ccl.read_csv(ccl.log_dir(self.root) / ccl.RUN_CSV, ccl.RUN_COLS)

    def weekly(self, generated, head, files):
        p = weekly_payload(generated, head, files)
        return ccl.append_run(self.root, "weekly", generated, head, "r.md", ccl.weekly_observations(p))


class WeeklyRule(Base):
    def test_only_changes_are_logged(self):
        files = [("src/cli/cmd_a.cpp", "OK", True, "aaa1111"),
                 ("src/cli/cmd_b.cpp", "REVIEW", False, "bbb2222")]
        _, seen, added = self.weekly("2026-12-07T07:00:00-08:00", "h1", files)
        self.assertEqual((seen, added), (2, 2))
        # next Monday: the window overlaps, a is unchanged, b went LIKELY_STALE
        files[1] = ("src/cli/cmd_b.cpp", "LIKELY_STALE", False, "bbb2222")
        _, seen, added = self.weekly("2026-12-14T07:00:00-08:00", "h2", files)
        self.assertEqual((seen, added), (2, 1))
        rows = self.chg()
        self.assertEqual([r["CHG_NO"] for r in rows], ["1", "2", "3"])
        self.assertEqual(rows[-1]["VERDICT"], "LIKELY_STALE")
        self.assertEqual(rows[-1]["LAST_DATE"], "20261205")
        self.assertEqual([r["ADDED"] for r in self.runs()], ["2", "1"])

    def test_rerun_of_same_run_is_idempotent(self):
        files = [("src/cli/cmd_a.cpp", "OK", True, "aaa1111")]
        self.weekly("2026-12-07T07:00:00-08:00", "h1", files)
        before = (ccl.log_dir(self.root) / ccl.CHG_CSV).read_bytes()
        _, _, added = self.weekly("2026-12-07T07:00:00-08:00", "h1", files)
        self.assertEqual(added, 0)
        self.assertEqual(len(self.runs()), 1)
        self.assertEqual((ccl.log_dir(self.root) / ccl.CHG_CSV).read_bytes(), before)

    def test_run_with_no_changes_still_gets_a_run_row(self):
        files = [("src/cli/cmd_a.cpp", "OK", True, "aaa1111")]
        self.weekly("2026-12-07T07:00:00-08:00", "h1", files)
        self.weekly("2026-12-14T07:00:00-08:00", "h1", files)
        self.assertEqual(len(self.chg()), 1)
        self.assertEqual([r["ADDED"] for r in self.runs()], ["1", "0"])

    def test_append_only(self):
        self.weekly("2026-12-07T07:00:00-08:00", "h1", [("a.cpp", "OK", True, "a1")])
        first = (ccl.log_dir(self.root) / ccl.CHG_CSV).read_bytes()
        self.weekly("2026-12-14T07:00:00-08:00", "h2", [("a.cpp", "FAIL", False, "a2")])
        self.assertTrue((ccl.log_dir(self.root) / ccl.CHG_CSV).read_bytes().startswith(first))


class DailyRule(Base):
    def daily(self, ts, cards, shas):
        obs = ccl.daily_observations({"cards": cards}, shas)
        return ccl.append_run(self.root, "daily", ts, "h", "c.html", obs)

    def test_ctr_moved_new_yes_no(self):
        shas = {"src/cli/cmd_use.cpp": ("abc1234", "2026-12-05")}
        self.daily("2026-12-10T06:30:00-08:00", [card("USE", "src/cli/cmd_use.cpp")], shas)
        # same day-to-day state: nothing
        _, _, added = self.daily("2026-12-11T06:30:00-08:00", [card("USE", "src/cli/cmd_use.cpp")], shas)
        self.assertEqual(added, 0)
        # new commit, contract text unchanged
        shas2 = {"src/cli/cmd_use.cpp": ("def5678", "2026-12-11")}
        self.daily("2026-12-12T06:30:00-08:00", [card("USE", "src/cli/cmd_use.cpp")], shas2)
        # contract text changed
        shas3 = {"src/cli/cmd_use.cpp": ("0123abc", "2026-12-12")}
        self.daily("2026-12-13T06:30:00-08:00",
                   [card("USE", "src/cli/cmd_use.cpp", usage="USE <table> [SHARED]")], shas3)
        self.assertEqual([r["CTR_MOVED"] for r in self.chg()], ["new", "no", "yes"])

    def test_no_contract_file_is_logged(self):
        obs = ccl.daily_observations({"no_contract": ["src/cli/cmd_x.cpp"]},
                                     {"src/cli/cmd_x.cpp": ("aa11", "2026-12-09")})
        ccl.append_run(self.root, "daily", "2026-12-10T06:30:00-08:00", "h", "c.html", obs)
        r = self.chg()[0]
        self.assertEqual((r["VERDICT"], r["CTR_MOVED"], r["LAST_SHA"]), ("NO_CONTRACT", "", "aa11"))


class Values(unittest.TestCase):
    def test_clean(self):
        self.assertEqual(ccl.clean("FINDINGS", "a | b\nc"), "a / b c")
        self.assertEqual(len(ccl.clean("FINDINGS", "x" * 500)), 200)
        self.assertEqual(ccl.clean("PATH", "caf\u00e9"), "caf?")

    def test_ymd(self):
        self.assertEqual(ccl.ymd("2026-12-05"), "20261205")
        with self.assertRaises(ValueError):
            ccl.ymd("12/05/2026")


class ReportStamp(unittest.TestCase):
    def test_second_run_same_day_keeps_both(self):
        d = Path(tempfile.mkdtemp(prefix="ccl_w_"))
        try:
            self.assertEqual(cca.report_stamp(d, "2026-12-14T07:00:03-08:00"), "2026-12-14")
            (d / "CONTRACT_CHANGE_AUDIT_2026-12-14.md").write_text("x")
            self.assertEqual(cca.report_stamp(d, "2026-12-14T09:15:30-08:00"), "2026-12-14_091530")
        finally:
            shutil.rmtree(d, ignore_errors=True)


EXE = REPO / ccl.DEFAULT_EXE


@unittest.skipUnless(EXE.exists(), "engine not built/staged at %s" % EXE)
class EngineRoundTrip(Base):
    def test_rebuild_then_check(self):
        seed = self.root / ccl.SEED_REL
        seed.parent.mkdir(parents=True)
        shutil.copy(REPO / ccl.SEED_REL, seed)
        self.weekly("2026-12-07T07:00:00-08:00", "h1",
                    [("src/cli/cmd_a.cpp", "OK", True, "aaa1111"),
                     ("src/cli/cmd_b.cpp", "REVIEW", False, "bbb2222")])
        ccl.append_run(self.root, "daily", "2026-12-10T06:30:00-08:00", "h", "c.html",
                       ccl.daily_observations({"cards": [card("USE", "src/cli/cmd_use.cpp")]},
                                              {"src/cli/cmd_use.cpp": ("abc1234", "2026-12-05")}))
        rc, msg = ccl.rebuild(self.root, EXE)
        self.assertEqual(rc, 0, msg)
        self.assertIn("SYSCONTRACTCHG 3 rows, SYSCONTRACTRUN 2 rows", msg)
        rc, errs = ccl.check(self.root, EXE)
        self.assertEqual((rc, errs), (0, []))
        # an edited log is caught
        p = ccl.log_dir(self.root) / ccl.CHG_CSV
        p.write_text(p.read_text().replace("REVIEW", "OK"))
        rc, errs = ccl.check(self.root, EXE)
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
