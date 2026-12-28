#!/usr/bin/env python3
"""Tests for tools/passes/run_passes.py (AIF-193).

Pure-function tests run anywhere. The engine round trip runs only when a
dottalkpp binary is present (DOTTALKPP_EXE, or dottalkpp/bin/dottalkpp.exe).
Run: python -m unittest tools/passes/tests/test_run_passes.py
"""
from __future__ import annotations

import datetime as dt
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import run_passes as rp  # noqa: E402

UTC = dt.timezone.utc
NOW = dt.datetime(2026, 12, 11, 15, 0, 0, tzinfo=UTC)


def task(name, result=0, hours_ago=2, state="Ready", found=True):
    last = (NOW - dt.timedelta(hours=hours_ago)).strftime("%Y-%m-%dT%H:%M:%SZ")
    return {"Name": name, "Found": found, "State": state, "LastRun": last, "LastResult": result}


def watch(name, kind="schedule", max_age="26", ok="0", req="yes", log_glob="", log_regex="", log_ok=""):
    return {"TASK": name, "KIND": kind, "MAX_AGE_H": max_age, "OK_CODES": ok, "REQUIRED": req,
            "LOG_GLOB": log_glob, "LOG_REGEX": log_regex, "LOG_OK": log_ok, "NOTE": ""}


class Cadence(unittest.TestCase):
    def test_never_run_is_due_now(self):
        self.assertEqual(rp.next_due("daily", None), dt.date.min)

    def test_daily_weekly_monthly_quarterly(self):
        d = dt.date(2026, 12, 10)                       # a Thursday
        self.assertEqual(rp.next_due("daily", d), dt.date(2026, 12, 11))
        self.assertEqual(rp.next_due("weekly", d), dt.date(2026, 12, 17))
        self.assertEqual(rp.next_due("weekly:mon", d), dt.date(2026, 12, 14))
        self.assertEqual(rp.next_due("weekly:thu", d), dt.date(2026, 12, 17))   # never the same day
        self.assertEqual(rp.next_due("monthly", dt.date(2027, 1, 31)), dt.date(2027, 2, 28))
        self.assertEqual(rp.next_due("quarterly", dt.date(2026, 11, 30)), dt.date(2027, 2, 28))

    def test_unknown_cadence_refused(self):
        with self.assertRaises(ValueError):
            rp.next_due("fortnightly", dt.date(2026, 12, 10))

    def test_skipped_run_does_not_move_due(self):
        cat = [{"PASS_ID": "P", "TIER": "CHECK", "CADENCE": "daily", "STATUS": "active"}]
        runs = [{"PASS_ID": "P", "STARTED": "20261210150000", "VERDICT": "SKIPPED"}]
        row = rp.due_table(cat, runs, dt.date(2026, 12, 11))[0]
        self.assertTrue(row["DUE"])
        self.assertEqual(row["NEXT_DUE"], dt.date.min)

    def test_proposed_passes_are_not_listed(self):
        cat = [{"PASS_ID": "P", "TIER": "CHECK", "CADENCE": "daily", "STATUS": "proposed"}]
        self.assertEqual(rp.due_table(cat, [], dt.date(2026, 12, 11)), [])


class Watch(unittest.TestCase):
    def run_watch(self, tasks, rows, log=(None, None, [])):
        return rp.check_watch(NOW, tasks=tasks, watch=rows, log_reader=lambda g, r: log)

    def test_all_good(self):
        v, m, s, f = self.run_watch([task("A")], [watch("A")])
        self.assertEqual((v, f), ("OK", []))
        self.assertIn("1 of 1", s)

    def test_missing_required_task_fails_optional_is_silent(self):
        v, _, _, f = self.run_watch([], [watch("A"), watch("B", req="no")])
        self.assertEqual(v, "FAIL")
        self.assertEqual([x["key"] for x in f], ["PASS.WATCH:a:missing"])

    def test_bad_exit_code_fails_and_allowed_code_passes(self):
        v, _, _, f = self.run_watch([task("A", result=1)], [watch("A")])
        self.assertEqual(v, "FAIL")
        self.assertTrue(f[0]["key"].endswith(":exit"))
        v, _, _, _ = self.run_watch([task("A", result=3)], [watch("A", ok="0;3")])
        self.assertEqual(v, "OK")

    def test_running_now_is_not_a_bad_exit(self):
        v, _, _, _ = self.run_watch([task("A", result=rp.SCHED_RUNNING)], [watch("A")])
        self.assertEqual(v, "OK")

    def test_stale_run_is_missed(self):
        v, _, _, f = self.run_watch([task("A", hours_ago=50)], [watch("A")])
        self.assertEqual(v, "FAIL")
        self.assertTrue(f[0]["key"].endswith(":missed"))

    def test_never_ran_is_review(self):
        v, _, _, f = self.run_watch([task("A", result=rp.SCHED_NEVER_RAN)], [watch("A")])
        self.assertEqual(v, "REVIEW")
        self.assertTrue(f[0]["key"].endswith(":never-ran"))

    def test_service_must_be_running(self):
        v, _, _, f = self.run_watch([task("D", state="Ready")], [watch("D", kind="service", max_age="")])
        self.assertEqual(v, "FAIL")
        v, _, _, _ = self.run_watch([task("D", state="Running")], [watch("D", kind="service", max_age="")])
        self.assertEqual(v, "OK")

    def test_partial_log_fails_even_with_good_exit(self):
        """The 2026-12-08/09 backups: the log said PARTIAL. Exit code alone must not be trusted."""
        log = ("PARTIAL", "D:/x/run_1.log", ["push refs to private off-site repo FAILED: ref reset failed"])
        v, _, _, f = self.run_watch([task("B")], [watch("B", log_glob="x", log_regex="r", log_ok="OK")], log)
        self.assertEqual(v, "FAIL")
        self.assertIn("status=PARTIAL", f[0]["text"])
        self.assertIn("off-site", f[0]["text"])

    def test_a_run_cut_off_in_the_middle_fails(self):
        """2026-12-26/27: the backup's log ended without its DONE line."""
        row = watch("B", log_glob="x", log_regex="r", log_ok="OK")
        with tempfile.TemporaryDirectory() as d:
            log = Path(d) / "run_1.log"
            log.write_text("== bundle x64base-site\n", encoding="utf-8")
            old = (NOW - dt.timedelta(hours=10)).timestamp()
            os.utime(log, (old, old))
            v, _, _, f = self.run_watch([task("B")], [row], (None, str(log), []))
            self.assertEqual(v, "FAIL")
            self.assertIn("cut off", f[0]["text"])
            fresh = (NOW - dt.timedelta(minutes=5)).timestamp()
            os.utime(log, (fresh, fresh))
            v, _, _, _ = self.run_watch([task("B")], [row], (None, str(log), []))
            self.assertEqual(v, "OK")

    def test_log_status_reader(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "run_1.log"
            p.write_text("21:00 start\n21:07 push FAILED: ref reset failed\n21:08 DONE status=PARTIAL errors=1\n")
            st, path, errs = rp.newest_log_status(str(Path(d) / "run_*.log"), r"DONE status=(\w+)")
            self.assertEqual(st, "PARTIAL")
            self.assertEqual(len(errs), 1)
            self.assertEqual(rp.newest_log_status(str(Path(d) / "none_*.log"), "x"), (None, None, []))


class Findings(unittest.TestCase):
    F = {"key": "PASS.X:a", "severity": "REVIEW", "text": "thing"}

    def test_repeat_is_one_row_and_becomes_oi_due_after_two_runs(self):
        rows, fresh = rp.merge_findings([], "PASS.X", [self.F], NOW)
        self.assertEqual((len(rows), len(fresh), rows[0]["STATE"]), (1, 1, "open"))
        rows, fresh = rp.merge_findings(rows, "PASS.X", [self.F], NOW + dt.timedelta(days=1))
        self.assertEqual((len(rows), fresh), (1, []))
        self.assertEqual(rows[0]["SEEN_RUNS"], "2")
        self.assertEqual(rows[0]["STATE"], "oi-due")
        self.assertEqual(rows[0]["FIRST_SEEN"], rp.tstamp(NOW))        # never moves

    def test_fail_never_becomes_oi_due(self):
        f = dict(self.F, severity="FAIL")
        rows, _ = rp.merge_findings([], "PASS.X", [f], NOW)
        rows, _ = rp.merge_findings(rows, "PASS.X", [f], NOW)
        self.assertEqual(rows[0]["STATE"], "open")

    def test_cleared_finding_closes_then_ages_out_and_reopens_as_new(self):
        rows, _ = rp.merge_findings([], "PASS.X", [self.F], NOW)
        rows, _ = rp.merge_findings(rows, "PASS.X", [], NOW + dt.timedelta(days=1))
        self.assertEqual(rows[0]["STATE"], "closed")
        rows, fresh = rp.merge_findings(rows, "PASS.X", [self.F], NOW + dt.timedelta(days=2))
        self.assertEqual((len(rows), len(fresh), rows[0]["SEEN_RUNS"]), (1, 1, "1"))
        rows, _ = rp.merge_findings(rows, "PASS.X", [], NOW + dt.timedelta(days=3))
        rows, _ = rp.merge_findings(rows, "PASS.X", [], NOW + dt.timedelta(days=40))
        self.assertEqual(rows, [])

    def test_other_passes_findings_untouched(self):
        other = {"FIND_KEY": "PASS.Y:b", "PASS_ID": "PASS.Y", "STATE": "open", "SEEN_RUNS": "5",
                 "LAST_SEEN": rp.tstamp(NOW)}
        rows, _ = rp.merge_findings([other], "PASS.X", [], NOW)
        self.assertEqual(rows, [other])


class Tables(unittest.TestCase):
    def test_real_catalog_is_valid(self):
        cat = rp.read_catalog()
        self.assertTrue(any(p["STATUS"] == "active" for p in cat))
        for p in [p for p in cat if p["STATUS"] == "active" and p["TIER"] == "CHECK"]:
            if not rp.task_runner(p):
                self.assertIn(p["PASS_ID"], rp.CHECKS, f"{p['PASS_ID']} is active but has no check")
        watched = {w["PASS_ID"] for w in rp.read_watch() if w["PASS_ID"]}
        for p in cat:
            if p["STATUS"] == "active" and rp.task_runner(p):
                self.assertIn(p["PASS_ID"], watched, f"{p['PASS_ID']} is recorded from a task nobody watches")
        cal = rp.read_calendar()
        for p in cat:
            if p["STATUS"] == "active" and p["TIER"] == "SERVICE":
                self.assertIn(p["PASS_ID"], cal, f"{p['PASS_ID']} has no calendar slot")
        self.assertEqual(len(set(cal.values())), len(cal), "two service passes share a first slot")

    def test_width_overflow_is_refused_not_truncated(self):
        with self.assertRaises(ValueError):
            rp.check_widths("SYSPASS", rp.SYSPASS, [{"PASS_ID": "x" * 41}])

    def test_csv_flattens_memo_newlines_and_separator(self):
        text = rp.csv_text(rp.SYSPASSRUN, [{"RUN_ID": "r", "SUMMARY": "a\nb | c"}])
        self.assertIn("a b / c", text)

    def test_tstamp_round_trip(self):
        self.assertEqual(rp.parse_tstamp(rp.tstamp(NOW)), NOW)

    def test_parse_select_counts_rows(self):
        out = ". A | B\nx | y\n1 row(s) selected.\n"
        self.assertEqual(rp.parse_select(out, ["A", "B"]), [{"A": "x", "B": "y"}])
        with self.assertRaises(ValueError):
            rp.parse_select(". A | B\nx | y\n2 row(s) selected.\n", ["A", "B"])


class ReviewFixes(unittest.TestCase):
    """The six Copilot review findings on PR 27 (2026-12-11)."""
    F = {"key": "PASS.X:a", "severity": "REVIEW", "text": "thing"}

    def test_review_becoming_fail_is_alert_worthy(self):
        rows, _ = rp.merge_findings([], "PASS.X", [self.F], NOW)
        rows, fresh = rp.merge_findings(rows, "PASS.X", [dict(self.F, severity="FAIL")], NOW)
        self.assertEqual([r["FIND_KEY"] for r in fresh], ["PASS.X:a"])
        self.assertEqual(len(rows), 1)
        rows, fresh = rp.merge_findings(rows, "PASS.X", [dict(self.F, severity="FAIL")], NOW)
        self.assertEqual(fresh, [])                          # still FAIL: not a new alert

    def test_incomplete_check_closes_nothing(self):
        rows, _ = rp.merge_findings([], "PASS.X", [self.F], NOW)
        err = {"key": "PASS.X:runner-error", "severity": "FAIL", "text": "boom"}
        rows, _ = rp.merge_findings(rows, "PASS.X", [err], NOW, complete=False)
        states = {r["FIND_KEY"]: r["STATE"] for r in rows}
        self.assertEqual(states, {"PASS.X:a": "open", "PASS.X:runner-error": "open"})

    def test_malformed_next_look_keyed_by_oi_id(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / "coordination").mkdir()
            shutil.copytree(REPO / "tools" / "coordination", root / "tools" / "coordination",
                            ignore=shutil.ignore_patterns("__pycache__"))
            (root / "coordination" / "OPEN_ITEMS.md").write_text(
                "| OI-001 | 2026-01-01 | 2026-13-40 | repo | a |\n| OI-002 | 2026-01-01 | 2026-14-01 | repo | b |\n")
            _, _, _, finds = rp.check_open_items(root, dt.date(2026, 12, 11))
            self.assertEqual(sorted(f["key"] for f in finds),
                             ["PASS.OPENITEMS:malformed:OI-001", "PASS.OPENITEMS:malformed:OI-002"])

    def test_engine_nonzero_exit_raises(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / "dottalkpp" / "data").mkdir(parents=True)
            store = rp.Store(root, Path(sys.executable))     # python rejects --script: exit 2
            with self.assertRaises(OSError):
                store.engine("QUIT", "x")

    def test_self_watch_reads_the_persisted_previous_exit(self):
        with tempfile.TemporaryDirectory() as d:
            store = rp.Store(Path(d), Path(sys.executable))
            store.dir.mkdir(parents=True)
            self.assertEqual(rp.self_watch(store, NOW), [])  # first run ever: nothing to say
            (store.dir / rp.LAST_EXIT).write_text(f"2 {(NOW - dt.timedelta(hours=24)).isoformat()}\n")
            self.assertEqual([f["severity"] for f in rp.self_watch(store, NOW)], ["FAIL"])
            (store.dir / rp.LAST_EXIT).write_text(f"0 {(NOW - dt.timedelta(hours=72)).isoformat()}\n")
            self.assertEqual([f["key"] for f in rp.self_watch(store, NOW)], ["PASS.WATCH:pass-runner:missed"])

    def test_undelivered_fail_is_marked_pending(self):
        class A:
            notify_bbs, notify_email, dry_run = True, False, False
            bbs_member, bbs_board = "member.nobody.test", "board.notice"
        row = {"FIND_KEY": "PASS.X:a", "TEXT": "t", "LINK": ""}
        out = rp.notify(REPO, "PASS.X", [row], A())
        self.assertFalse(any(o.startswith(rp.DELIVERED) for o in out))
        self.assertEqual(row["LINK"], "notify-pending")


class Schedule(unittest.TestCase):
    """2026-12-17: service passes on a calendar, jobs recorded from Task Scheduler."""
    CAT = [{"PASS_ID": "PASS.A", "TIER": "SERVICE", "CADENCE": "quarterly", "STATUS": "active", "RUNNER": "x"},
           {"PASS_ID": "PASS.B", "TIER": "SERVICE", "CADENCE": "monthly", "STATUS": "active", "RUNNER": "x"},
           {"PASS_ID": "PASS.C", "TIER": "SERVICE", "CADENCE": "monthly", "STATUS": "proposed", "RUNNER": "x"}]
    CAL = {"PASS.A": dt.date(2026, 12, 21), "PASS.B": dt.date(2027, 1, 4)}

    def test_never_run_waits_for_its_slot(self):
        rows = rp.service_due(self.CAT, {}, self.CAL, dt.date(2026, 12, 17))
        self.assertEqual([r["PASS_ID"] for r in rows], ["PASS.A", "PASS.B"])     # proposed not listed
        self.assertFalse(any(r["DUE"] for r in rows))
        rows = rp.service_due(self.CAT, {}, self.CAL, dt.date(2026, 12, 21))
        self.assertEqual(rp.pick_service(rows, set())["PASS_ID"], "PASS.A")

    def test_landed_pass_moves_by_its_cadence_and_pick_skips_open_prs(self):
        when = dt.datetime(2026, 12, 22, 18, 0, tzinfo=UTC)
        ledger = {"PASS.A": [{"sha": "a" * 40, "when": when, "subject": "msg service"}]}
        rows = rp.service_due(self.CAT, ledger, self.CAL, dt.date(2027, 1, 5))
        by = {r["PASS_ID"]: r for r in rows}
        self.assertEqual(by["PASS.A"]["NEXT_DUE"], rp.next_due("quarterly", when.astimezone().date()))
        self.assertTrue(by["PASS.B"]["DUE"])
        self.assertEqual(rp.pick_service(rows, set())["PASS_ID"], "PASS.B")
        self.assertIsNone(rp.pick_service(rows, {"PASS.B"}))

    def test_service_pass_without_a_slot_is_refused(self):
        with self.assertRaises(ValueError):
            rp.service_due(self.CAT, {}, {"PASS.A": dt.date(2026, 12, 21)}, dt.date(2026, 12, 17))

    def test_ledger_rows_recorded_once(self):
        when = dt.datetime(2026, 12, 22, 18, 0, tzinfo=UTC)
        ledger = {"PASS.A": [{"sha": "a" * 40, "when": when, "subject": "s"}], "PASS.Z": []}
        rows = rp.ledger_runs(ledger, [], self.CAT)
        self.assertEqual([(r["RUN_ID"], r["RUN_BY"], r["COMMIT"]) for r in rows],
                         [(f"PASS.A-{rp.tstamp(when)}", "pr", "a" * 9)])
        self.assertEqual(rp.ledger_runs(ledger, rows, self.CAT), [])

    def test_git_ledger_reads_pass_lines(self):
        with tempfile.TemporaryDirectory() as d:
            def g(*a):
                import subprocess
                subprocess.run(["git", "-C", d, *a], check=True, capture_output=True)
            g("init", "-q")
            g("-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty", "-m", "plain")
            g("-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "--allow-empty",
              "-m", "Add missing en-US texts\n\nPass: PASS.MSG.SERVICE")
            led = rp.git_ledger(Path(d))
            self.assertEqual(list(led), ["PASS.MSG.SERVICE"])
            self.assertEqual(led["PASS.MSG.SERVICE"][0]["subject"], "Add missing en-US texts")

    def test_task_runs_mirrored_once_with_verdicts(self):
        cat = [{"PASS_ID": p, "TIER": "CHECK", "STATUS": "active", "RUNNER": "task:x"}
               for p in ("PASS.R", "PASS.C", "PASS.B")]
        w = [dict(watch("Reports"), PASS_ID="PASS.R"),
             dict(watch("Audit", ok="0;3"), PASS_ID="PASS.C"),
             dict(watch("Backup", log_glob="x", log_regex="DONE status=(\\w+)", log_ok="OK"), PASS_ID="PASS.B"),
             dict(watch("Daemon", kind="service"), PASS_ID="")]
        seen = {"watch": w, "tasks": [task("Reports"), task("Audit", result=3), task("Backup"),
                                      task("Daemon", state="Running")],
                "log_reader": lambda g, r: ("PARTIAL", "run_1.log", [])}
        rows = rp.mirror_task_runs(seen, [], cat)
        self.assertEqual({r["PASS_ID"]: r["VERDICT"] for r in rows},
                         {"PASS.R": "OK", "PASS.C": "REVIEW", "PASS.B": "FAIL"})
        self.assertEqual(rp.mirror_task_runs(seen, rows, cat), [])           # same task run: not again
        seen["tasks"][0] = task("Reports", result=rp.SCHED_RUNNING)
        self.assertNotIn("PASS.R", {r["PASS_ID"] for r in rp.mirror_task_runs(seen, [], cat)})


class TaskMetricFitsTheColumn(unittest.TestCase):
    """2026-12-26: 0x800710E0 did not fit METRIC N(12,2) and the whole import was refused."""

    def test_refused_start_is_recorded_with_its_code_in_the_summary(self):
        cat = [{"PASS_ID": "PASS.R", "TIER": "CHECK", "STATUS": "active", "RUNNER": "task:x"}]
        seen = {"watch": [dict(watch("Reports"), PASS_ID="PASS.R")], "tasks": [task("Reports", result=0x800710E0)]}
        row = rp.mirror_task_runs(seen, [], cat)[0]
        self.assertEqual((row["VERDICT"], row["METRIC"]), ("FAIL", "-1.00"))
        self.assertLessEqual(len(row["METRIC"]), 12)
        self.assertIn("2147946720 (0x800710E0)", row["SUMMARY"])
        self.assertEqual(rp.task_metric(3), "3.00")


class DryRunWritesNothing(unittest.TestCase):
    """2026-12-17: the owner's first `run --due --dry-run` recorded prq./dvq. ledger rows."""

    def test_checks_with_their_own_ledger_get_record_false(self):
        seen = {}

        class Fake:
            def check_prqueue(self, root, now, record=True):
                seen["pr"] = record
                return "OK", 0.0, "", []

            def check_devqueue(self, root, now, record=True):
                seen["dev"] = record
                return "OK", 0.0, "", []

        old_up, old_rec, old_dry = rp._upkeep, rp.check_recipes, rp.DRY_RUN
        rp._upkeep = lambda: Fake()
        rp.check_recipes = lambda root, tier, dry_run=False: (seen.__setitem__(tier, dry_run), ("OK", 0.0, "", []))[1]
        try:
            for dry in (True, False):
                rp.DRY_RUN = dry
                for pid in ("PASS.PRQUEUE", "PASS.DEVQUEUE", "PASS.RECIPES.DAILY", "PASS.RECIPES.WEEKLY"):
                    rp.CHECKS[pid](REPO, NOW)
                self.assertEqual(seen, {"pr": not dry, "dev": not dry, "daily": dry, "weekly": dry})
        finally:
            rp._upkeep, rp.check_recipes, rp.DRY_RUN = old_up, old_rec, old_dry


class TempPass(unittest.TestCase):
    """PASS.TEMP (AIF-204 A5 step 2): the CLEANUP agent's dry run, reported only."""
    OUT = ("AGENT CLEANUP TEMP: TMP is D:/code/ccode/dottalkpp/data/tmp\n"
           "  candidates (older than 14 day(s)): {n} file(s), {b} bytes{kb}\n"
           "AGENT CLEANUP: dry run, {n} candidate(s)\n"
           "AGENT CLEANUP TRASH: {r} run(s) in TMP/.trash\n")
    LIM = dict(rp.TEMP_DEFAULTS)

    def out(self, n, b, r):
        return self.OUT.format(n=n, b=b, r=r, kb=" (1.0 MB)" if b > 1024 else "")

    def test_small_is_ok_and_counts_files(self):
        v, metric, summary, finds = rp.grade_temp(self.out(3, 900, 1), self.LIM)
        self.assertEqual((v, metric, finds), ("OK", 3.0, []))
        self.assertIn("nothing moved", summary)

    def test_many_files_big_or_many_trash_runs_is_review_never_fail(self):
        for n, b, r, keys in ((250, 10, 0, ["candidates"]), (1, 200 * 1024 * 1024, 0, ["candidates"]),
                              (0, 0, 9, ["trash"])):
            v, _, _, finds = rp.grade_temp(self.out(n, b, r), self.LIM)
            self.assertEqual(v, "REVIEW")
            self.assertEqual([f["key"].split(":")[1] for f in finds], keys)

    def test_missing_line_raises_so_the_runner_records_fail(self):
        with self.assertRaises(ValueError):
            rp.grade_temp("AGENT CLEANUP: did not understand 'DAYS'\n", self.LIM)

    def test_body_never_applies_and_limits_come_from_the_catalog(self):
        self.assertNotIn("APPLY", rp.temp_body(30).upper())
        row = {"PASS_ID": "PASS.TEMP", "ENTRY": "check_temp days=21 files_review=7 bogus=3"}
        lim = rp.temp_limits([row])
        self.assertEqual((lim["days"], lim["files_review"], lim["mb_review"]), (21, 7, 100))
        self.assertNotIn("bogus", lim)

    def test_check_runs_through_the_runner_engine(self):
        seen = []

        class Fake:
            def engine(s, body, name):
                seen.append(body)
                return self.out(0, 0, 0)

        old = rp.ENGINE
        rp.ENGINE = Fake()
        try:
            self.assertEqual(rp.CHECKS["PASS.TEMP"](REPO, NOW)[0], "OK")
        finally:
            rp.ENGINE = old
        self.assertEqual(len(seen), 1)
        self.assertIn("AGENT CLEANUP TEMP DAYS", seen[0])
        self.assertNotIn("APPLY", seen[0].upper())

    def test_without_engine_the_check_raises(self):
        old = rp.ENGINE
        rp.ENGINE = None
        try:
            with self.assertRaises(OSError):
                rp.check_temp(REPO, NOW)
        finally:
            rp.ENGINE = old


def engine_exe() -> Path | None:
    for c in (os.environ.get("DOTTALKPP_EXE"), REPO / "dottalkpp" / "bin" / "dottalkpp.exe"):
        if c and Path(c).is_file():
            return Path(c)
    return None


@unittest.skipUnless(engine_exe(), "no dottalkpp binary")
class EngineRoundTrip(unittest.TestCase):
    def test_append_rebuild_read(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / "dottalkpp" / "data").mkdir(parents=True)
            store = rp.Store(root, engine_exe())
            rows = [{"RUN_ID": "r1", "PASS_ID": "PASS.X", "STARTED": rp.tstamp(NOW), "ENDED": rp.tstamp(NOW),
                     "VERDICT": "OK", "N_FIND": "0", "METRIC": "1.50", "SUMMARY": "one, two\nthree"}]
            store.append("SYSPASSRUN", rp.SYSPASSRUN, rows)
            store.append("SYSPASSRUN", rp.SYSPASSRUN, [dict(rows[0], RUN_ID="r2", VERDICT="FAIL")])
            back = store.read("SYSPASSRUN", rp.SYSPASSRUN)
            self.assertEqual([r["RUN_ID"] for r in back], ["r1", "r2"])
            self.assertEqual(back[0]["STARTED"], rp.tstamp(NOW))
            self.assertEqual(back[0]["SUMMARY"], "one, two three")
            f, _ = rp.merge_findings([], "PASS.X", [{"key": "PASS.X:a", "severity": "FAIL", "text": "t"}], NOW)
            store.rebuild("SYSPASSFIND", rp.SYSPASSFIND, f)
            store.rebuild("SYSPASSFIND", rp.SYSPASSFIND, f)            # swap over an existing table
            self.assertEqual([r["FIND_KEY"] for r in store.read("SYSPASSFIND", rp.SYSPASSFIND)], ["PASS.X:a"])
            shutil.rmtree(store.dir)


if __name__ == "__main__":
    unittest.main()
