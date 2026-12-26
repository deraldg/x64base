#!/usr/bin/env python3
"""Rebuild Oregon Rain Forest's year with your trailer price and cost, and show what the books say.

    python labtalk/labs/what_should_we_charge/trailer_price.py --price 3000 --cost 3700

Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file.
Leave out --price or --cost to use the company's own figure from orf_company.py. The lesson is
labtalk/lessons/student/what_should_we_charge_v0.md. The company is fictional.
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
sys.path.insert(0, str(ROOT / "dottalkpp/data/systems/oregon_rain_forest/scripts"))
import orf_company as co  # noqa: E402
import generate_orf  # noqa: E402

TRAILER, BOAT = "TG-TRL-DB16", "FG-DB16"     # material numbers of the drift boat and its trailer
STANDARD_PRICE = 6      # where orf_company.BOUGHT keeps what we pay for one


def rebuild(price: float, cost: float) -> dict:
    """Run the year with this trailer price and cost, and read the answers back from its tables."""
    old_price, old_row, old_argv = co.PRICES[TRAILER], co.BOUGHT[TRAILER], sys.argv
    row = list(old_row)
    row[STANDARD_PRICE] = cost
    with tempfile.TemporaryDirectory() as folder:
        try:
            co.PRICES[TRAILER], co.BOUGHT[TRAILER] = price, tuple(row)
            sys.argv = ["generate_orf.py", "--out", folder]
            with contextlib.redirect_stdout(io.StringIO()):
                if generate_orf.main():
                    raise SystemExit("The year did not build.")
        finally:
            co.PRICES[TRAILER], co.BOUGHT[TRAILER], sys.argv = old_price, old_row, old_argv
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            return read_answers(db)


def read_answers(db) -> dict:
    def one(sql, *args):
        return db.execute(sql, args).fetchone()[0] or 0

    def journal(account, material):
        return one("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = ? AND PART = ?", account, material)

    out = {}
    for name, material in (("trailer", TRAILER), ("boat", BOAT)):
        out[name] = dict(sold=one("SELECT SUM(l.QTY) FROM INVOICES i JOIN ORDER_LINES l ON l.SALESORDER = i.SALESORDER WHERE l.PART = ?", material),
                         sales=-journal("400000", material), cost=journal("500000", material))
    # every profit-and-loss account but Oregon's business tax (660000), which moves a little with the sales;
    # in the journal, income is negative
    out["profit"] = -one("SELECT SUM(l.AMOUNT) FROM ENTRY_LINES l JOIN ACCOUNTS a USING (ACCOUNT) "
                         "WHERE a.KIND IN ('INCOME', 'COST') AND a.ACCOUNT <> '660000'")
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="What should we charge for a trailer?")
    ap.add_argument("--price", type=float, default=co.PRICES[TRAILER], help="what a customer pays us")
    ap.add_argument("--cost", type=float, default=co.BOUGHT[TRAILER][STANDARD_PRICE], help="what we pay for one")
    a = ap.parse_args()
    if a.price <= 0 or a.cost <= 0:
        ap.error("price and cost must be more than zero")
    r = rebuild(a.price, a.cost)
    print(f"Trailer price {a.price:,.2f}, our cost {a.cost:,.2f}")
    print(f"{'':20}{'sold':>6}{'sales':>14}{'cost':>14}{'left over':>14}")
    for name, text in (("trailer", "drift boat trailers"), ("boat", "drift boats")):
        x = r[name]
        print(f"{text:20}{x['sold']:>6.0f}{x['sales']:>14,.2f}{x['cost']:>14,.2f}{x['sales'] - x['cost']:>14,.2f}")
    print(f"Whole company, profit before business tax: {r['profit']:,.2f}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
