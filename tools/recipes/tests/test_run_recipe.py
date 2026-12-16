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
