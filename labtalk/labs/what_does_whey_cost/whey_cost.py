#!/usr/bin/env python3
"""Split the cost of one vat of cheese between the cheese and the whey, and rebuild Long Tom Creamery's year with other choices.

    python labtalk/labs/what_does_whey_cost/whey_cost.py --vat
    python labtalk/labs/what_does_whey_cost/whey_cost.py --split weight
    python labtalk/labs/what_does_whey_cost/whey_cost.py --split 300
    python labtalk/labs/what_does_whey_cost/whey_cost.py --year
    python labtalk/labs/what_does_whey_cost/whey_cost.py --year --no-cheese
    python labtalk/labs/what_does_whey_cost/whey_cost.py --year --free-whey

Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file. The lesson is
labtalk/lessons/student/what_does_whey_cost_v0.md. The company is fictional.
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

WHEELS, WHEEL_POUNDS = co.VATS[co.CHEESE], 2
WHEY_POUNDS = WHEELS * co.ALSO_MAKES[co.CHEESE][co.WHEY]
TO_US = co.PRICES[co.CHEESE] * (100 - co.TRADE_DISCOUNT["CHEESE"]) / 100      # what a store pays for a wheel
NEVER = 10 ** 6      # weeks of yogurt that must be on the shelf before a vat becomes cheese


@contextlib.contextmanager
def year_database(free_whey=False, cheese=True, seed=None):
    """Build the year in a temporary folder and open its SQLite copy."""
    old_price, old_weeks = co.PRICES[co.WHEY], co.LEFTOVER[co.CHEESE]
    with tempfile.TemporaryDirectory() as folder:
        try:
            if free_whey:
                co.PRICES[co.WHEY] = 0.0
            if not cheese:
                co.LEFTOVER[co.CHEESE] = NEVER
            with contextlib.redirect_stdout(io.StringIO()):
                if generate_ltc.main(["--out", folder] + (["--seed", str(seed)] if seed is not None else [])):
                    raise SystemExit("The year did not build.")
        finally:
            co.PRICES[co.WHEY], co.LEFTOVER[co.CHEESE] = old_price, old_weeks
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            yield db


# ------------------------------------------------------------ one vat
def vat_cost(db):
    """[(what, dollars)]: what one vat of cheese is planned to cost."""
    parts = [(name, qty * cost / per) for name, qty, cost, per in db.execute(
        "SELECT p.NAME, l.QTY * ?, k.COST, k.COST_PER FROM BOMS b JOIN BOM_LINES l ON l.BOM = b.BOM JOIN PARTS p ON p.PART = l.PART "
        "JOIN STOCK k ON k.PART = l.PART WHERE b.PART = ? ORDER BY l.LINE", (WHEELS, co.CHEESE))]
    whole = sum(WHEELS * cost / per if part == co.CHEESE else WHEY_POUNDS * cost / per for part, cost, per in db.execute(
        "SELECT PART, COST, COST_PER FROM STOCK WHERE PART IN (?, ?)", (co.CHEESE, co.WHEY)))
    return [*parts, ("Hours on the vat, at $%g each" % co.LABOR_RATE, whole - sum(c for _n, c in parts))]


def whey_share(way, whole):
    """What the whey carries: a rule by name, or an amount in dollars."""
    whey, cheese = WHEY_POUNDS * co.PRICES[co.WHEY], WHEELS * TO_US
    rules = {"nothing": 0.0, "sales": whey, "weight": whole * WHEY_POUNDS / (WHEY_POUNDS + WHEELS * WHEEL_POUNDS), "worth": whole * whey / (whey + cheese)}
    share = rules[way] if way in rules else float(way)
    if not 0 <= share <= whole:
        raise ValueError(f"the whey can carry from 0 to {whole:,.2f} dollars")
    return share


def show_vat(db):
    whole = 0.0
    for name, dollars in vat_cost(db):
        print(f"{name:<42}{dollars:>10,.2f}")
        whole += dollars
    print(f"{'One vat':<42}{whole:>10,.2f}\n")
    print(f"Out of it come {WHEELS} wheels of {WHEEL_POUNDS} pounds and {WHEY_POUNDS:,.0f} pounds of whey.")
    print(f"A store pays us {TO_US:.2f} for a wheel. The pig farm pays {co.PRICES[co.WHEY]:.2f} for a pound of whey.")


def show_split(db, way):
    whole = sum(c for _n, c in vat_cost(db))
    share = whey_share(way, whole)
    print(f"{'':10}{'carries':>10}{'for one':>10}{'brings in':>12}{'left over':>12}")
    sales = (WHEELS * TO_US, WHEY_POUNDS * co.PRICES[co.WHEY])
    for name, cost, count, brings in (("cheese", whole - share, WHEELS, sales[0]), ("whey", share, WHEY_POUNDS, sales[1])):
        print(f"{name:10}{cost:>10,.2f}{cost / count:>10,.2f}{brings:>12,.2f}{brings - cost:>12,.2f}")
    print(f"{'the vat':10}{whole:>10,.2f}{'':10}{sum(sales):>12,.2f}{sum(sales) - whole:>12,.2f}")


# ------------------------------------------------------------ the whole year
def year(db):
    """The year's answers in dollars and counts, read from the moves and the entries."""
    def one(sql, *args):
        return db.execute(sql, args).fetchone()[0] or 0

    made = "SELECT SUM(QTY) FROM MOVES WHERE KIND = 'BUILT' AND PART = ?"
    return {"vats of cheese": one("SELECT COUNT(*) FROM MOVES WHERE KIND = 'BUILT' AND PART = ?", co.CHEESE),
            "wheels sold": -one("SELECT SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED' AND PART = ?", co.CHEESE),
            "yogurt tubs and cups filled": sum(one(made, m) for m in co.YOGURTS),
            "tubs and cups too old to send": -one("SELECT SUM(m.QTY) FROM MOVES m LEFT JOIN TESTS t ON t.BATCH = m.BATCH WHERE m.KIND = 'THROWN' "
                                                  "AND m.PART LIKE 'FG-%' AND t.RESULT = 'PASSED'"),
            "pounds of whey sold": -one("SELECT SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED' AND PART = ?", co.WHEY),
            "paid to the farms for milk": one("SELECT SUM(VALUE) FROM MOVES WHERE KIND = 'BOUGHT' AND PART = ?", co.MILK),
            "pay for hours worked": one("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '620000'"),
            "profit before business tax": -one("SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ACCOUNTS a USING (ACCOUNT) "
                                               "WHERE a.KIND IN ('INCOME', 'COST') AND a.ACCOUNT <> '660000'")}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--vat", action="store_true", help="what one vat costs, and what comes out")
    what.add_argument("--split", metavar="WAY", help="what the whey carries: nothing, sales, weight, worth, or an amount such as 300")
    what.add_argument("--year", action="store_true", help="the whole year")
    ap.add_argument("--no-cheese", action="store_true", help="with --year: never make cheese")
    ap.add_argument("--free-whey", action="store_true", help="with --year: the pig farm takes the whey and pays nothing")
    ap.add_argument("--seed", type=int, help="another year of chance events")
    a = ap.parse_args(argv)
    if (a.no_cheese or a.free_whey) and not a.year:
        ap.error("--no-cheese and --free-whey go with --year")
    with year_database(a.free_whey, not a.no_cheese, a.seed) as db:
        if a.vat:
            show_vat(db)
        elif a.split:
            try:
                show_split(db, a.split)
            except ValueError:
                print("--split takes nothing, sales, weight or worth, or an amount in dollars that is not more than the vat costs.")
                return 1
        else:
            for name, value in year(db).items():
                print(f"{name:<34}{value:>14,.0f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
