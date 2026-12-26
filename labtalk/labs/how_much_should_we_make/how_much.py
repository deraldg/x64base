#!/usr/bin/env python3
"""Rebuild Long Tom Creamery's year with your rule for how much yogurt to make, and count what ran short and what got too old.

    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1
    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 1 --kinds
    python labtalk/labs/how_much_should_we_make/how_much.py --weeks 0.5 1 1.5 3

The rule: milk goes into yogurt until every kind has this many usual weeks of orders on the shelf or on its way. Milk beyond that becomes cheese.
Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file. The lesson is
labtalk/lessons/student/how_much_should_we_make_v0.md. The company is fictional.
"""
from __future__ import annotations

import argparse
import contextlib
import io
import sqlite3
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "dottalkpp/data/systems/long_tom_creamery/scripts"))
import generate_ltc  # noqa: E402
import ltc_company as co  # noqa: E402

SHORT = {co.YOGURT: "plain", co.HONEY_TUB: "honey", co.BERRY_CUP: "berry cup", co.STRAINED: "strained", co.CHEESE: "cheese"}


@contextlib.contextmanager
def year_database(weeks, seed=None):
    """Build the year in a temporary folder with this rule, and open its SQLite copy."""
    old = co.LEFTOVER[co.CHEESE]
    with tempfile.TemporaryDirectory() as folder:
        try:
            co.LEFTOVER[co.CHEESE] = weeks
            with contextlib.redirect_stdout(io.StringIO()):
                if generate_ltc.main(["--out", folder] + (["--seed", str(seed)] if seed is not None else [])):
                    raise SystemExit("The year did not build.")
        finally:
            co.LEFTOVER[co.CHEESE] = old
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            yield db


def by_kind(db):
    """[(kind, filled, ordered, sent, short, too old to send)] in tubs, cups and wheels. Short is what a store ordered for this year and
    did not get. Left out: orders held back because the store had not paid, and orders for the first days of the next year."""
    def add(sql):
        return dict(db.execute(sql + " GROUP BY 1"))

    ordered = add("SELECT l.PART, SUM(l.QTY) FROM ORDER_LINES l JOIN ORDERS o ON o.SALESORDER = l.SALESORDER "
                  "WHERE o.CREDIT <> 'BLOCKED' AND o.WANTED <= (SELECT MAX(DAY) FROM MOVES)")
    filled = add("SELECT PART, SUM(QTY) FROM MOVES WHERE KIND = 'BUILT'")
    sent = add("SELECT PART, -SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED'")
    old = add("SELECT m.PART, -SUM(m.QTY) FROM MOVES m LEFT JOIN TESTS t ON t.BATCH = m.BATCH WHERE m.KIND = 'THROWN' AND COALESCE(t.RESULT, '') <> 'FAILED'")
    return [(SHORT[m], filled.get(m, 0), ordered[m], sent.get(m, 0), ordered[m] - sent.get(m, 0), old.get(m, 0)) for m in co.MAKES]


def answers(db):
    """(vats of cheese, yogurt short, yogurt too old, profit before business tax)"""
    yogurt = [k for k in by_kind(db) if k[0] != "cheese"]
    vats = db.execute("SELECT COUNT(*) FROM MOVES WHERE KIND = 'BUILT' AND PART = ?", (co.CHEESE,)).fetchone()[0]
    profit = -db.execute("SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ACCOUNTS a USING (ACCOUNT) WHERE a.KIND IN ('INCOME', 'COST') AND a.ACCOUNT <> '660000'").fetchone()[0]
    return vats, sum(k[4] for k in yogurt), sum(k[5] for k in yogurt), profit


def one_yogurt(db):
    """[(kind, a store pays, parts, hours)]: dollars for one tub or cup."""
    out = []
    for part in co.YOGURTS:
        parts = db.execute("SELECT SUM(l.QTY * (1 + l.OFFCUT / 100.0) * k.COST / k.COST_PER) FROM BOMS b JOIN BOM_LINES l ON l.BOM = b.BOM "
                           "JOIN STOCK k ON k.PART = l.PART WHERE b.PART = ?", (part,)).fetchone()[0]
        hours = db.execute("SELECT SUM(s.MINUTES) / 60 FROM BOM_STEPS s JOIN BOMS b ON b.BOM = s.BOM WHERE b.PART = ?", (part,)).fetchone()[0]
        out.append((SHORT[part], co.PRICES[part] * (100 - co.TRADE_DISCOUNT["YOGURT"]) / 100, parts, hours * co.LABOR_RATE))
    return out


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--weeks", type=float, nargs="+", help="usual weeks of orders to keep on the shelf; several numbers make several years")
    what.add_argument("--one", action="store_true", help="what one tub or cup brings in and costs")
    ap.add_argument("--kinds", action="store_true", help="each kind on its own line")
    ap.add_argument("--seed", type=int, help="another year of chance events")
    a = ap.parse_args(argv)
    if a.one:
        with year_database(co.LEFTOVER[co.CHEESE]) as db:
            print(f"{'':12}{'a store pays':>14}{'parts':>8}{'hours':>8}")
            for name, price, parts, hours in one_yogurt(db):
                print(f"{name:12}{price:>14.2f}{parts:>8.2f}{hours:>8.2f}")
        return 0
    if not all(0 <= w <= 52 for w in a.weeks):
        ap.error("weeks must be from 0 to 52")
    print("weeks  vats of cheese  yogurt short  yogurt too old  profit before business tax")
    for weeks in a.weeks:
        with year_database(weeks, a.seed) as db:
            vats, short, old, profit = answers(db)
            print(f"{weeks:>5g}{vats:>16}{short:>14,.0f}{old:>16,.0f}{profit:>28,.0f}", flush=True)
            if a.kinds:
                print(f"\n{'':10}{'filled':>10}{'ordered':>10}{'sent':>10}{'short':>10}{'too old':>10}")
                for name, *numbers in by_kind(db):
                    print(f"{name:10}" + "".join(f"{n:>10,.0f}" for n in numbers))
                print()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
