#!/usr/bin/env python3
"""Tests for accomplishments.py (the SYSACCOMP / SYSACCANCH ledger, 2026-12-10).

No engine and no git: SQLSEL output is a saved-log string, commit and tag anchors
are given no repo (so they are reported as not resolved, never run), and spec and
proof anchors resolve against sets passed in.
"""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import accomplishments as L  # noqa: E402

LOG = """. SETPATH: DBF = metadata
. ACC_ID | ACC_DATE | KIND | STATE | TITLE | HREF | WRITEUP | NOTE | VIEWS | SUMMARY
acc.20261208.keyed-seek | 20261208 | engine | validated | Keyed SEEK works | /news |  |  | log,pinocchio | It found the row, twice.
acc.20260301.launch | 20260301 | press | historical_review_needed | Launch |  | /news/press-releases/launch | no commit located |  | The site went up.
2 row(s) selected.
. ACC_ID | AKIND | REPO | REF | SHOWN | NOTE
acc.20261208.keyed-seek | spec |  | CNX_SEEK | T |
1 row(s) selected.
"""

STATES = {"validated", "runtime_observed", L.HISTORICAL}


def entry(**kw) -> dict:
    e = {"ACC_ID": "acc.20261208.keyed-seek", "ACC_DATE": "20261208", "KIND": "engine",
         "STATE": "validated", "TITLE": "Keyed SEEK works", "HREF": "/news", "WRITEUP": "",
         "NOTE": "", "VIEWS": "log,pinocchio", "SUMMARY": "It found the row, twice."}
    e.update(kw)
    return e


def anchor(**kw) -> dict:
    a = {"ACC_ID": "acc.20261208.keyed-seek", "AKIND": "spec", "REPO": "", "REF": "CNX_SEEK",
         "SHOWN": "T", "NOTE": ""}
    a.update(kw)
    return a


def run_check(entries, anchors, routes=None):
    return L.check(entries, anchors, csv_entries=entries, csv_anchors=anchors, states=STATES,
                   proofs={"proof.x"}, specs={"CNX_SEEK"}, repos={"ccode": None, "site": None},
                   routes=routes)


class ParseTests(unittest.TestCase):
    def test_parses_both_tables_including_empty_and_trailing_columns(self) -> None:
        acc = L.parse_select(LOG, L.ACC_COLS)
        anch = L.parse_select(LOG, L.ANCH_COLS)
        self.assertEqual(2, len(acc))
        self.assertEqual("", acc[0]["WRITEUP"])
        self.assertEqual("It found the row, twice.", acc[0]["SUMMARY"])
        self.assertEqual([anchor()], anch)
        self.assertEqual("log,pinocchio", acc[0]["VIEWS"])

    def test_row_count_mismatch_is_an_error(self) -> None:
        with self.assertRaises(ValueError):
            L.parse_select(LOG.replace("2 row(s)", "3 row(s)"), L.ACC_COLS)

    def test_missing_result_is_an_error(self) -> None:
        with self.assertRaises(ValueError):
            L.parse_select("SQLSEL: table 'SYSACCOMP' is not open.", L.ACC_COLS)


class CheckTests(unittest.TestCase):
    def test_good_ledger_passes(self) -> None:
        fails, _ = run_check([entry()], [anchor()])
        self.assertEqual([], fails)

    def test_unanchored_entry_must_be_historical_with_a_note(self) -> None:
        fails, _ = run_check([entry()], [])
        self.assertTrue(any("no anchor" in f for f in fails))
        fails, _ = run_check([entry(STATE=L.HISTORICAL)], [])
        self.assertTrue(any("no NOTE" in f for f in fails))
        fails, _ = run_check([entry(STATE=L.HISTORICAL, NOTE="not located")], [])
        self.assertEqual([], fails)

    def test_unresolved_anchors_fail(self) -> None:
        fails, _ = run_check([entry()], [anchor(REF="NOPE"), anchor(AKIND="proof", REF="proof.y", SHOWN="F")])
        self.assertTrue(any("NOPE is not registered" in f for f in fails))
        self.assertTrue(any("proof.y is not in proofs.yaml" in f for f in fails))

    def test_a_proof_anchor_cannot_be_shown(self) -> None:
        fails, _ = run_check([entry()], [anchor(AKIND="proof", REF="proof.x", SHOWN="T")])
        self.assertTrue(any("cannot be shown" in f for f in fails))

    def test_commits_without_a_repo_are_noted_not_passed_silently(self) -> None:
        fails, notes = run_check([entry()], [anchor(AKIND="commit", REPO="site", REF="abc1234")])
        self.assertEqual([], fails)
        self.assertTrue(any("not resolved" in n for n in notes))

    def test_text_rules_vocabulary_id_and_routes(self) -> None:
        bad = entry(TITLE="DRAFT AIF-186", SUMMARY="see src/xbase/dbf.cpp", KIND="misc", STATE="done",
                    ACC_ID="acc.20261209.keyed-seek", HREF="/nowhere")
        fails, _ = run_check([bad], [anchor(ACC_ID=bad["ACC_ID"])], routes={"/news"})
        joined = " ".join(fails)
        for needle in ("DRAFT", "AIF-186", "src/xbase/dbf.cpp", "KIND 'misc'", "STATE 'done'",
                       "acc.<ACC_DATE>", "/nowhere"):
            self.assertIn(needle, joined)

    def test_views_vocabulary_and_posts_have_none(self) -> None:
        fails, _ = run_check([entry(VIEWS="pinocchio,maturity")], [anchor()])
        self.assertEqual([], fails)
        fails, _ = run_check([entry(VIEWS="log,frontpage")], [anchor()])
        self.assertTrue(any("frontpage" in f for f in fails))
        fails, _ = run_check([entry(KIND="writeup", VIEWS="log")], [anchor()])
        self.assertTrue(any("own page" in f for f in fails))

    def test_href_with_a_fragment_checks_the_page(self) -> None:
        fails, _ = run_check([entry(HREF="/news#x")], [anchor()], routes={"/news"})
        self.assertEqual([], fails)

    def test_table_csv_drift_fails(self) -> None:
        fails, _ = L.check([entry(TITLE="Keyed SEEK work")], [anchor()], csv_entries=[entry()],
                           csv_anchors=[anchor()], states=STATES, proofs=set(), specs={"CNX_SEEK"},
                           repos={}, routes=None)
        self.assertTrue(any("disagrees" in f for f in fails))


class ExportAndAppendTests(unittest.TestCase):
    def test_export_is_newest_first_with_iso_dates_and_anchors(self) -> None:
        acc = L.parse_select(LOG, L.ACC_COLS)
        doc = L.export_doc(acc, L.parse_select(LOG, L.ANCH_COLS))
        self.assertEqual(["2026-12-08", "2026-03-01"], [i["date"] for i in doc["items"]])
        first = doc["items"][0]
        self.assertEqual([{"kind": "spec", "repo": "", "ref": "CNX_SEEK", "shown": True}], first["anchors"])
        self.assertNotIn("writeup", first)
        self.assertEqual(["log", "pinocchio"], first["views"])
        self.assertEqual([], doc["items"][1]["views"])
        self.assertEqual("no commit located", doc["items"][1]["note"])
        self.assertEqual(L.render(doc), L.render(L.export_doc(list(reversed(acc)), L.parse_select(LOG, L.ANCH_COLS))))

    def test_append_keeps_date_order_and_refuses_duplicates(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / L.SCRIPTS_REL).mkdir(parents=True)
            L.write_csv(root / L.SCRIPTS_REL / L.ACC_CSV, L.ACC_COLS, [entry()])
            L.write_csv(root / L.SCRIPTS_REL / L.ANCH_CSV, L.ANCH_COLS, [anchor()])
            early = entry(ACC_ID="acc.20261201.early", ACC_DATE="20261201", TITLE="Early")
            L.append(root, [early], [anchor(ACC_ID=early["ACC_ID"], REF="MEM")])
            rows = L.read_csv(root / L.SCRIPTS_REL / L.ACC_CSV, L.ACC_COLS)
            self.assertEqual(["acc.20261201.early", "acc.20261208.keyed-seek"], [r["ACC_ID"] for r in rows])
            anchors = L.read_csv(root / L.SCRIPTS_REL / L.ANCH_CSV, L.ANCH_COLS)
            self.assertEqual(["MEM", "CNX_SEEK"], [a["REF"] for a in anchors])
            self.assertEqual("2026-12-08", L.newest_date(root))
            with self.assertRaises(ValueError):
                L.append(root, [early], [])


if __name__ == "__main__":
    unittest.main()
