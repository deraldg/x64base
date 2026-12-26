#!/usr/bin/env python3
"""Tests for tools/recipes/run_recipe.py (AIF-207).

Pure-function tests run anywhere. The engine round trip runs only when a dottalkpp binary is
present (DOTTALKPP_EXE); it writes to a scratch copy of the bench folder, never the real one.
Run: python -m unittest tools/recipes/tests/test_run_recipe.py
"""
from __future__ import annotations

import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "recipes"))
import run_recipe as rr  # noqa: E402

REPORT = """CORES: this machine has 4 logical CPU(s).
ENGINE: SET PARALLEL: OFF (asked: SET PARALLEL OFF); 0 statement(s) used parallel workers.
DUCKDB: run 'default' = threads 4; run '1' = threads 1 (default = all cores; vectorized, multi-threaded)
PASS Q01 pricing summary report: 4 row(s); duckdb 120 ms; duckdb threads=1 110 ms; in-session engine 23 ms, duckdb 6 ms, duckdb threads=1 5 ms
PASS (empty) Q18 large volume customer: 0 row(s); duckdb 90 ms; in-session engine 19 ms, duckdb 3 ms
GAP  Q20 potential part promotion: engine refused: SQLSEL: something unsupported; in-session engine 4 ms
FAIL Q09 product type profit measure: engine 3 rows, duckdb 4; engine-only []; duckdb-only [['x']]
ERROR Q21 suppliers who kept orders waiting: missing from transcript (the engine stopped before answering; a harness error, not a GAP)
IN-SESSION (one process per side, query time only, no process starts): answered queries (2): engine 0.04 s
TOTAL 2 pass, 1 fail, 1 gap of 5 (1 of the passes empty on both sides); 1 harness error(s), run INCOMPLETE; correctness FAIL; engine run 1.0 s
"""


def recipe(**kw):
    base = {"RECIPE_ID": "RCP.TPCH.SF0_01.SQLSEL", "VERSION": "1", "FAMILY": "tpch", "TITLE": "t",
            "SCALE": "sf=0.01", "SEED": "", "PATH": "sqlsel", "FLAVOR": "lmdb", "PARALLEL": "OFF",
            "ORACLE": "duckdb", "ORACLE_THREADS": "default,1", "REPEATS": "1", "TIMEOUT_S": "600",
            "BAND_PCT": "10", "TIER": "daily", "EST_MIN": "2", "EXTERNAL": "", "STATUS": "active", "NOTES": ""}
    base.update(kw)
    return base


def write_catalog(rows) -> Path:
    d = Path(tempfile.mkdtemp())
    p = d / "recipes.csv"
    import csv
    with p.open("w", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]))
        w.writeheader()
        w.writerows(rows)
    return p


class Catalog(unittest.TestCase):
    def test_shipped_catalog_is_valid(self):
        rows = rr.load_catalog()
        self.assertTrue(any(r["TIER"] == "milestone" for r in rows))
        self.assertTrue(all(r["RECIPE_ID"].startswith("RCP.") for r in rows))

    def test_shipped_catalog_fits_sysrecipe(self):
        rr.rp.check_widths("SYSRECIPE", rr.SYSRECIPE, rr.table_rows(rr.load_catalog()))

    def test_bad_rows_refused(self):
        for bad in (dict(TIER="hourly"), dict(PATH="odbc"), dict(REPEATS="0"), dict(RECIPE_ID="tpch-1"),
                    dict(ORACLE="oracle"), dict(BAND_PCT="ten")):
            with self.assertRaises(rr.RecipeError, msg=str(bad)):
                rr.load_catalog(write_catalog([recipe(**bad)]))

    def test_duplicate_id_refused(self):
        with self.assertRaises(rr.RecipeError):
            rr.load_catalog(write_catalog([recipe(), recipe()]))

    def test_scale(self):
        self.assertEqual(rr.scale_of(recipe(SCALE="customers=1000; days=10")), {"customers": "1000", "days": "10"})
        self.assertEqual(rr.scale_of(recipe(SCALE="mini")), {"mini": ""})


class Guards(unittest.TestCase):
    def test_milestone_needs_flag(self):
        with self.assertRaises(rr.RecipeError):
            rr.check_tier(recipe(TIER="milestone"), milestone=False)
        rr.check_tier(recipe(TIER="milestone"), milestone=True)

    def test_retired_recipe_refused(self):
        with self.assertRaises(rr.RecipeError):
            rr.check_tier(recipe(STATUS="retired"), milestone=True)

    def test_external_kit_inside_repo_refused(self):
        with self.assertRaises(rr.RecipeError):
            rr.check_external(recipe(EXTERNAL=f"egen:{REPO / 'tools'}"))

    def test_external_kit_outside_repo_ok(self):
        d = tempfile.mkdtemp()
        try:
            rr.check_external(recipe(EXTERNAL=f"egen:{d}"))
        finally:
            shutil.rmtree(d)

    def test_cook_lock_refuses_second_and_reclaims_dead(self):
        d = Path(tempfile.mkdtemp())
        try:
            lock = d / "_cook.lock"
            with rr.CookLock(lock):
                with self.assertRaises(rr.RecipeError):
                    rr.CookLock(lock).__enter__()
            self.assertFalse(lock.exists())
            lock.write_text("999999999 2026-01-01T00:00:00\n")       # a pid that is not running
            with rr.CookLock(lock):
                self.assertTrue(lock.exists())
        finally:
            shutil.rmtree(d)


class Reports(unittest.TestCase):
    def test_oracle_report(self):
        r = rr.parse_oracle_report(REPORT)
        self.assertEqual((r["N_PASS"], r["N_FAIL"], r["N_GAP"], r["N_ITEMS"], r["N_ERROR"]), (2, 1, 1, 5, 1))
        by = {i["ITEM"]: i for i in r["items"]}
        self.assertEqual(by["Q01"]["ENGINE_MS"], 23.0)
        self.assertEqual(by["Q01"]["ORACLE_MS"], 6.0)
        self.assertEqual(by["Q01"]["ROWS"], 4)
        self.assertEqual(by["Q18"]["VERDICT"], "PASS-EMPTY")
        self.assertEqual(by["Q20"]["VERDICT"], "GAP")
        self.assertIn("unsupported", by["Q20"]["WHY"])
        self.assertEqual(by["Q09"]["VERDICT"], "FAIL")
        self.assertEqual(by["Q21"]["VERDICT"], "ERROR")
        self.assertAlmostEqual(rr.answered_seconds(r["items"], "ENGINE_MS"), 0.042)

    def test_report_without_total_is_an_error(self):
        with self.assertRaises(ValueError):
            rr.parse_oracle_report(REPORT.rsplit("TOTAL", 1)[0])

    def test_per_query_detail(self):
        doc = {"queries": [
            {"qid": "Q01", "verdict": "PASS", "rows": 4, "duckdb_rows": 4, "sqlsel_ms": 900.0, "duckdb_ms": 40.0, "peak_mb": 210.0},
            {"qid": "Q18", "verdict": "PASS", "rows": 0, "duckdb_rows": 0, "sqlsel_ms": 50.0, "duckdb_ms": 5.0, "peak_mb": 90.0},
            {"qid": "Q20", "verdict": "TIMEOUT", "why": "killed after 3600 s", "duckdb_ms": 30.0},
            {"qid": "Q21", "verdict": "GAP", "why": "refused", "duckdb_ms": 30.0}]}
        r = rr.parse_per_query_detail(doc)
        self.assertEqual((r["N_PASS"], r["N_FAIL"], r["N_GAP"], r["N_ERROR"], r["N_ITEMS"]), (2, 0, 1, 1, 4))
        by = {i["ITEM"]: i for i in r["items"]}
        self.assertEqual(by["Q18"]["VERDICT"], "PASS-EMPTY")
        self.assertEqual(by["Q20"]["VERDICT"], "ERROR")
        self.assertEqual(by["Q01"]["PEAK_MB"], 210.0)


class Compare(unittest.TestCase):
    def items(self, **ms):
        return [{"ITEM": k, "ENGINE_MS": v} for k, v in ms.items()]

    def test_band_and_noise_floor(self):
        c = rr.compare_items(self.items(Q01=100, Q02=100, Q03=5, Q04=100),
                             self.items(Q01=109, Q02=130, Q03=15, Q04=80), 10)
        self.assertEqual(c["slower"], ["Q02"])          # Q01 inside the band; Q03 under the noise floor
        self.assertEqual(c["faster"], ["Q04"])
        self.assertAlmostEqual(c["total_change"], (334 - 305) / 305 * 100)

    def test_median_of_repeats(self):
        old = [{"ITEM": "Q01", "ENGINE_MS": v} for v in (100, 300, 110)]
        self.assertEqual(rr.median_by_item(old, "ENGINE_MS"), {"Q01": 110})

    def test_item_missing_on_one_side(self):
        c = rr.compare_items(self.items(Q01=100), self.items(Q02=100), 10)
        self.assertEqual([r[0] for r in c["rows"]], ["Q01", "Q02"])
        self.assertEqual(c["slower"] + c["faster"], [])
        self.assertEqual((c["total_change"], c["one_side"]), (0.0, 2))

    def test_newly_answered_item_is_not_a_slowdown(self):
        c = rr.compare_items(self.items(Q01=100), self.items(Q01=100, Q02=500), 10)
        self.assertEqual(c["total_change"], 0.0)


class ReviewCall(unittest.TestCase):
    """R4: smoke-size runs and machine-wide slowdowns are not REVIEW (Grimwood 2026-12-16 3:09 PM PT)."""

    def c(self, old, new):
        return {"total_old": old, "total_new": new, "total_change": (new - old) / old * 100.0}

    def test_engine_slower_oracle_steady_is_review(self):
        self.assertTrue(rr.review_call(self.c(49844, 58980), self.c(1070, 1070), 10)[0])

    def test_oracle_slowed_too_is_not_review(self):
        # TPC-DS SF0.01, Grimwood run 3: engine +15.2%, DuckDB +17.6%
        is_review, why = rr.review_call(self.c(54858, 63195), self.c(1190, 1400), 10)
        self.assertFalse(is_review)
        self.assertIn("machine was slower", why)

    def test_partly_load(self):
        # engine +30%, oracle +10%: 20% is the engine's
        self.assertTrue(rr.review_call(self.c(10000, 13000), self.c(1000, 1100), 10)[0])

    def test_smoke_size_never_review(self):
        # Cascade, run 3: 135 -> 217 ms
        is_review, why = rr.review_call(self.c(135, 217), self.c(20, 30), 10)
        self.assertFalse(is_review)
        self.assertIn("smoke size", why)

    def test_inside_band_says_nothing(self):
        self.assertEqual(rr.review_call(self.c(4673, 4775), self.c(230, 240), 10), (False, ""))


SQLITE_REPORT = """PASS Q01 genres by track count: 25 row(s); in-session engine 12 ms, sqlite 3 ms
PASS Q02 empty set: 0 row(s); in-session engine 4 ms, sqlite 1 ms
FAIL Q03 wrong: engine 2 rows, sqlite 3
TOTAL 2/3 pass
"""


class R2Parsers(unittest.TestCase):
    """R2: the SQLite-oracle report, the TPC-C saved-run reader, $ENV kits and the catalog widths."""

    def test_sqlite_oracle_report(self):
        res = rr.parse_sqlite_oracle_report(SQLITE_REPORT)
        self.assertEqual((res["N_ITEMS"], res["N_PASS"], res["N_FAIL"]), (3, 2, 1))
        by = {i["ITEM"]: i for i in res["items"]}
        self.assertEqual(by["Q01"]["ENGINE_MS"], 12.0)
        self.assertEqual(by["Q01"]["ORACLE_MS"], 3.0)
        self.assertEqual(by["Q02"]["VERDICT"], "PASS-EMPTY")
        self.assertIn("engine 2 rows", by["Q03"]["WHY"])

    def test_sqlite_report_without_total_is_an_error(self):
        with self.assertRaises(ValueError):
            rr.parse_sqlite_oracle_report(SQLITE_REPORT.replace("TOTAL 2/3 pass", ""))

    def _tpcc_folder(self, txns=200, replay="  VERDICT: PASS", name="replay_engine.txt"):
        import json
        d = Path(tempfile.mkdtemp())
        types = {"new_order": {"n": 2, "rollback": 0, "avg_ms": 10.0, "max_ms": 12.0},
                 "payment": {"n": 1, "rollback": 0, "avg_ms": 5.0, "max_ms": 5.0}}
        se = {"w": 1, "mini": True, "txns": txns, "new_orders_per_minute_tpcc_derived": 77.1, "types": types,
              "consistency": [["C1", True, "ok"], ["C2", False, "off by one"]]}
        ss = dict(se, new_orders_per_minute_tpcc_derived=4272.1,
                  types={k: dict(v, avg_ms=0.5) for k, v in types.items()})
        (d / "summary_engine.json").write_text(json.dumps(se))
        (d / "summary_sqlite.json").write_text(json.dumps(ss))
        (d / name).write_text("REPLAY engine vs sqlite: 3 transactions\n" + replay + "\n")
        return d

    def tpcc(self):
        r = recipe(RECIPE_ID="RCP.TPCC.W1_MINI.PIPE", FAMILY="tpcc", SCALE="w=1;mini;txns=200",
                   PATH="engine-pipe", ORACLE="sqlite")
        return rr.TpccAdapter(r, sys.executable, None, Path("dottalkpp"))

    def test_tpcc_saved_run(self):
        d = self._tpcc_folder()
        try:
            res = self.tpcc().parse_saved(d)
        finally:
            shutil.rmtree(d)
        by = {i["ITEM"]: i for i in res["items"]}
        self.assertEqual(by["T.NEW_ORDER"]["ENGINE_MS"], 20.0)
        self.assertEqual(by["T.NEW_ORDER"]["ORACLE_MS"], 1.0)
        self.assertEqual(by["REPLAY"]["VERDICT"], "PASS")
        self.assertEqual(by["C2"]["VERDICT"], "FAIL")
        self.assertEqual(res["N_FAIL"], 1)
        self.assertIn("engine-pipe 77.1, sqlite 4272.1", res["METRIC"])

    def test_tpcc_failed_replay_fails_every_type(self):
        d = self._tpcc_folder(replay="  VERDICT: FAIL", name="replay.txt")
        try:
            res = self.tpcc().parse_saved(d)
        finally:
            shutil.rmtree(d)
        self.assertTrue(all(i["VERDICT"] == "FAIL" for i in res["items"] if i["ITEM"].startswith("T.")))

    def test_tpcc_other_size_refused(self):
        d = self._tpcc_folder(txns=100)
        try:
            with self.assertRaises(rr.RecipeError):
                self.tpcc().parse_saved(d)
        finally:
            shutil.rmtree(d)

    def test_external_kit_from_env(self):
        d = tempfile.mkdtemp()
        os.environ["X64BASE_TEST_KIT"] = d
        try:
            rr.check_external(recipe(EXTERNAL="egen:$X64BASE_TEST_KIT"))
            del os.environ["X64BASE_TEST_KIT"]
            with self.assertRaises(rr.RecipeError):
                rr.check_external(recipe(EXTERNAL="egen:$X64BASE_TEST_KIT"))
        finally:
            os.environ.pop("X64BASE_TEST_KIT", None)
            shutil.rmtree(d)

    def test_catalog_width_refused(self):
        p = write_catalog([recipe(TITLE="x" * 81)])
        try:
            with self.assertRaises(rr.RecipeError):
                rr.load_catalog(p)
        finally:
            shutil.rmtree(p.parent)

    def test_every_family_has_an_adapter(self):
        fams = {r["FAMILY"] for r in rr.load_catalog()}
        self.assertEqual(fams - set(rr.ADAPTERS), set())

    def test_sqld_saved_run(self):
        with tempfile.TemporaryDirectory() as d:
            job = {"name": "one_row", "rows": 1, "median": 2.04, "min": 1.9, "p90": 2.1, "max": 2.2}
            doc = {"rounds": 50, "login": 120.3, "node": "v22", "items": [job, {**job, "name": "count", "rows": 0}]}
            (Path(d) / "timing.json").write_text(rr.json.dumps(doc), encoding="utf-8")
            got = rr.SqldAdapter(recipe(FAMILY="sqld", SCALE="rounds=50"), sys.executable, None, Path("x")).parse_saved(Path(d))
        self.assertEqual((got["N_PASS"], got["N_FAIL"]), (1, 1))
        self.assertEqual(rr.ledger_items("r", [{**i, "REPEAT": 1} for i in got["items"]])[0]["ENGINE_MS"], "2.0")

    def test_ledger_items_shape(self):
        rows = rr.ledger_items("RUN", [{"ITEM": "Q" * 50, "VERDICT": "PASS", "ROWS": 1, "ENGINE_MS": 1.25,
                                        "ORACLE_MS": None, "PEAK_MB": None, "WHY": ""}])
        self.assertEqual(len(rows[0]["ITEM"]), 40)
        self.assertEqual((rows[0]["ENGINE_MS"], rows[0]["ORACLE_MS"], rows[0]["REPEAT"]), ("1.2", "", 1))


PASS_OUT = """engine: x
VERDICT OK RCP.CHINOOK.SQLSEL: 14/0/0 pass/fail/gap; engine 0.21 s vs sqlite 0.01 s (answered, in-session, median); run r1
VERDICT REVIEW RCP.TPCH.SF0_01.SQLSEL: 23/0/0 pass/fail/gap; engine 5.50 s vs duckdb 0.23 s (answered, in-session, median); slower
VERDICT FAIL RCP.CASCADE.SQLSEL: 17/1/0 pass/fail/gap; engine 0.14 s vs sqlite 0.02 s (answered, in-session, median); 1 wrong answer(s)
VERDICT ERROR RCP.TPCE.STANDIN.SQLSEL: RecipeError: DuckDB CLI not found
"""


class R3R4(unittest.TestCase):
    """R3: the manual's recipe cards; R4: the scheduled pass reading a tier cook."""

    def test_manual_cards_match_catalog(self):
        page = rr.MANUAL_PAGE.read_text(encoding="utf-8")
        self.assertEqual(rr.splice_cards(page, rr.cards_markdown(rr.load_catalog())), page,
                         "run: python tools/recipes/run_recipe.py cards --write")

    def test_every_recipe_has_a_card(self):
        block = rr.cards_markdown(rr.load_catalog())
        for r in rr.load_catalog():
            self.assertIn(f"`{r['RECIPE_ID']}`", block)

    def test_splice_needs_markers(self):
        with self.assertRaises(rr.RecipeError):
            rr.splice_cards("no markers here", "x")

    def test_pass_findings(self):
        verdict, ok, n, parts, finds = rr.pass_findings(PASS_OUT, 2, "daily")
        self.assertEqual((verdict, ok, n), ("FAIL", 1, 4))
        sev = {f["key"]: f["severity"] for f in finds}
        self.assertEqual(sev, {"PASS.RECIPES:RCP.TPCH.SF0_01.SQLSEL": "REVIEW",
                               "PASS.RECIPES:RCP.CASCADE.SQLSEL": "FAIL",
                               "PASS.RECIPES:RCP.TPCE.STANDIN.SQLSEL": "FAIL"})
        self.assertIn("RCP.CHINOOK.SQLSEL OK 0.21/0.01 s", parts)

    def test_pass_all_ok_leaves_no_finding(self):
        verdict, ok, n, _parts, finds = rr.pass_findings(PASS_OUT.splitlines()[1] + "\n", 0, "daily")
        self.assertEqual((verdict, ok, n, finds), ("OK", 1, 1, []))

    def test_pass_refused_and_busy(self):
        v, _ok, _n, _p, f = rr.pass_findings("REFUSED: DuckDB CLI not found\n", 2, "daily")
        self.assertEqual((v, f[0]["severity"]), ("FAIL", "FAIL"))
        v, _ok, _n, _p, f = rr.pass_findings("REFUSED: another cook is running (pid 9)\n", 2, "daily")
        self.assertEqual((v, f[0]["severity"]), ("REVIEW", "REVIEW"))

    def test_passes_catalog_has_the_recipe_passes(self):
        sys.path.insert(0, str(REPO / "tools" / "passes"))
        import run_passes as rp
        ids = {r["PASS_ID"]: r for r in rp.read_catalog()}
        for pid in ("PASS.RECIPES.DAILY", "PASS.RECIPES.WEEKLY"):
            self.assertEqual(ids[pid]["STATUS"], "active")
            self.assertIn(pid, rp.CHECKS)


@unittest.skipUnless(os.environ.get("DOTTALKPP_EXE"), "set DOTTALKPP_EXE to run the engine round trip")
class EngineRoundTrip(unittest.TestCase):
    """The ledger tables through the real engine: rebuild SYSRECIPE, append a run and items, read
    them back with SQLSEL. Uses a scratch bench folder."""

    def test_ledger_round_trip(self):
        exe = Path(os.environ["DOTTALKPP_EXE"]).resolve()
        store = rr.BenchStore(rr.ROOT, exe)
        scratch = Path(tempfile.mkdtemp(dir=rr.DATA, prefix="bench_test_"))
        store.dir, store.work = scratch, scratch / "_work"
        try:
            store.rebuild("SYSRECIPE", rr.SYSRECIPE, rr.table_rows(rr.load_catalog()))
            row = {f: "" for f, _t, _w in rr.SYSBENCHRUN}
            row.update(RUN_ID="20261216T000000Z.RCP.TEST", RECIPE_ID="RCP.TEST", RECIPE_VER="1",
                       STARTED="20261216000000", ENDED="20261216000100", HOST="test", CORES="4",
                       N_ITEMS="2", N_PASS="2", N_FAIL="0", N_GAP="0", N_ERROR="0", ENGINE_S="0.123",
                       ORACLE_S="0.045", VERDICT="OK", REPEATS="1", NOTE="a note")
            store.append("SYSBENCHRUN", rr.SYSBENCHRUN, [row])
            items = [{"RUN_ID": row["RUN_ID"], "ITEM": q, "REPEAT": "1", "VERDICT": "PASS", "ROWS": "3",
                      "ENGINE_MS": ms, "ORACLE_MS": "1.5", "PEAK_MB": "", "WHY": ""} for q, ms in
                     (("Q01", "23.0"), ("Q02", "100.5"))]
            store.append("SYSBENCHITEM", rr.SYSBENCHITEM, items)
            runs = rr.last_runs(store, "RCP.TEST")
            self.assertEqual(len(runs), 1)
            self.assertEqual(runs[0]["VERDICT"], "OK")
            self.assertAlmostEqual(float(runs[0]["ENGINE_S"]), 0.123)
            got = rr.items_of(store, row["RUN_ID"])
            self.assertEqual(sorted(i["ENGINE_MS"] for i in got), [23.0, 100.5])
        finally:
            shutil.rmtree(scratch)


if __name__ == "__main__":
    unittest.main()
