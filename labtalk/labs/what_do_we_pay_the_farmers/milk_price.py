#!/usr/bin/env python3
"""Rebuild Long Tom Creamery's year with your price for milk, and show what is left for the three farms and for the creamery.

    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py
    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50
    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50 --tub 6.10
    python labtalk/labs/what_do_we_pay_the_farmers/milk_price.py --milk 50 --farm-cost 40

--milk is dollars for a hundred pounds. --tub is what a shopper pays for a 32-ounce tub of plain; the store keeps 30%.
--farm-cost is what a farm spends in cash for a hundred pounds, before anybody in the family is paid.
Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file. The lesson is
labtalk/lessons/student/what_do_we_pay_the_farmers_v0.md. The company and its farms are fictional.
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

PLANNED_PRICE = 6      # where ltc_company.BOUGHT keeps what we pay
FARM_CASH = 31.60      # University of Vermont, 31 grass-fed organic farms in the Northeast, 2025: cash spent for a hundred pounds, unpaid work not counted
FAMILY_YEAR = 48_706   # the same study: what it counts for a year of one operator's work


@contextlib.contextmanager
def year_database(milk=None, tub=None, seed=None):
    """Build the year in a temporary folder with these prices, and open its SQLite copy."""
    old_row, old_tub = co.BOUGHT[co.MILK], co.PRICES[co.YOGURT]
    row = list(old_row)
    row[PLANNED_PRICE] = old_row[PLANNED_PRICE] if milk is None else milk
    with tempfile.TemporaryDirectory() as folder:
        try:
            co.BOUGHT[co.MILK], co.PRICES[co.YOGURT] = tuple(row), old_tub if tub is None else tub
            with contextlib.redirect_stdout(io.StringIO()):
                if generate_ltc.main(["--out", folder] + (["--seed", str(seed)] if seed is not None else [])):
                    raise SystemExit("The year did not build.")
        finally:
            co.BOUGHT[co.MILK], co.PRICES[co.YOGURT] = old_row, old_tub
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            yield db


def farms(db):
    """[(farm, pounds of milk, dollars)], the biggest first."""
    return db.execute("SELECT s.NAME, SUM(m.QTY), SUM(m.VALUE) FROM MOVES m JOIN PURCHASES p ON p.PURCHASE = m.PURCHASE JOIN SUPPLIERS s ON s.SUPPLIER = p.SUPPLIER "
                      "WHERE m.KIND = 'BOUGHT' AND m.PART = ? GROUP BY 1 ORDER BY 2 DESC", (co.MILK,)).fetchall()


def creamery(db):
    """(sales, pay and what goes with it, profit before business tax) in dollars."""
    def total(where):
        return db.execute(f"SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ACCOUNTS a USING (ACCOUNT) WHERE {where}").fetchone()[0] or 0

    return (-total("a.ACCOUNT = '400000'"), total("a.ACCOUNT IN ('620000', '621000', '622000', '623000')"),
            -total("a.KIND IN ('INCOME', 'COST') AND a.ACCOUNT <> '660000'"))


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--milk", type=float, default=co.BOUGHT[co.MILK][PLANNED_PRICE], help="dollars for a hundred pounds of milk")
    ap.add_argument("--tub", type=float, default=co.PRICES[co.YOGURT], help="what a shopper pays for a 32-ounce tub of plain")
    ap.add_argument("--farm-cost", type=float, default=FARM_CASH, help="what a farm spends in cash for a hundred pounds")
    ap.add_argument("--seed", type=int, help="another year of chance events")
    a = ap.parse_args(argv)
    if not (0 < a.milk <= 200 and 0 < a.tub <= 50 and 0 <= a.farm_cost <= 200):
        ap.error("milk must be from 0 to 200 dollars, a tub from 0 to 50, and the farm's cost from 0 to 200")
    with year_database(a.milk, a.tub, a.seed) as db:
        sales, pay, profit = creamery(db)
        print(f"Milk at {a.milk:,.2f} for a hundred pounds. A tub of plain at {a.tub:,.2f} in the store.\n")
        print(f"{'':20}{'pounds of milk':>16}{'we pay':>12}{'cash it spends':>16}{'left for the family':>21}")
        for name, pounds, dollars in farms(db):
            spent = pounds * a.farm_cost / 100
            print(f"{name:20}{pounds:>16,.0f}{dollars:>12,.0f}{spent:>16,.0f}{dollars - spent:>21,.0f}")
        print(f"\nThe creamery: sales {sales:,.0f}, pay and benefits {pay:,.0f}, profit before business tax {profit:,.0f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
