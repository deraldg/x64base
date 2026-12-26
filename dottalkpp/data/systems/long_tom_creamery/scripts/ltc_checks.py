#!/usr/bin/env python3
"""Does the creamery's year hold together? Thirteen random years, every check on each, and mistakes planted for the checks to find.

    python -I ltc_checks.py                    all of it, in a temporary folder. It leaves nothing
    python -I ltc_checks.py <sqlite file>      the checks on one year that is there already
"""
from __future__ import annotations

import contextlib
import io
import os
import sqlite3
import sys
import tempfile
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import generate_ltc  # noqa: E402
import ltc_company as co  # noqa: E402
import ltc_people  # noqa: E402
from ltc_schema import LINES, T  # noqa: E402  (also puts the kit on the path)
from company_kit import batch_checks, books, checks, flow_checks  # noqa: E402

SEEDS = (1959, *range(1, 13))
A_RUN = "(SELECT MIN(RUN) FROM RUNS)"
LAST_STEP = f"RUN = {A_RUN} AND STEP = (SELECT MAX(STEP) FROM RUN_STEPS WHERE RUN = {A_RUN})"
A_PASSED = "(SELECT MIN(BATCH) FROM TESTS WHERE RESULT = 'PASSED')"
A_FAILED = "(SELECT MIN(BATCH) FROM TESTS WHERE RESULT = 'FAILED')"
AN_ORDER = "(SELECT MIN(SALESORDER) FROM ORDERS WHERE SALESORDER IN (SELECT SALESORDER FROM INVOICES))"
A_CREDIT = "(SELECT MIN(CREDIT) FROM CREDITS)"
A_WHEY = "(SELECT MIN(MOVE) FROM MOVES WHERE KIND = 'BUILT' AND PART = 'BP-WHEY')"
A_CHEESE = "(SELECT MIN(BATCH) FROM MOVES WHERE KIND = 'SHIPPED' AND PART = 'FG-CHEESE-2LB')"
# what someone could get wrong, and the start of the check that must find it
MISTAKES = [
    ("UPDATE MOVES SET DAY = DATE(DAY, '+1 day') WHERE KIND = 'BOUGHT' AND PART = 'RM-MILK' AND MOVE = (SELECT MIN(MOVE) FROM MOVES WHERE KIND = 'BOUGHT' AND PART = 'RM-MILK')", "every pickup came"),
    ("DELETE FROM MOVES WHERE KIND = 'BOUGHT' AND PART = 'RM-MILK' AND MOVE = (SELECT MAX(MOVE) FROM MOVES WHERE KIND = 'BOUGHT' AND PART = 'RM-MILK')", "every pickup came"),
    ("UPDATE PURCHASES SET SUPPLIER = (SELECT SUPPLIER FROM SUPPLIERS WHERE NAME = 'Quiet Heifer Dairy') WHERE PURCHASE = (SELECT MIN(PURCHASE) FROM PURCHASES JOIN SUPPLIERS USING (SUPPLIER) WHERE NAME = 'Marsh Hawk Dairy')", "every pickup came"),
    (f"UPDATE RUNS SET OPENED = DATE(OPENED, '-1 day') WHERE RUN = {A_RUN}", "a run was never put off"),
    ("UPDATE STANDING_LINES SET QTY = QTY * 20 WHERE PART = 'FG-STRAINED-32'", "of the goods that share a main input"),
    ("UPDATE RUNS SET BOM = (SELECT BOM FROM BOMS WHERE PART = 'FG-CHEESE-2LB') WHERE RUN = (SELECT MAX(RUN) FROM RUNS JOIN BOMS USING (BOM) WHERE PART = 'FG-PLAIN-32')", "of the goods that share a main input"),
    (f"UPDATE MOVES SET QTY = QTY - 60 WHERE MOVE = {A_WHEY} AND PART = 'BP-WHEY'", "what comes out beside"),
    (f"DELETE FROM MOVES WHERE MOVE = {A_WHEY} AND PART = 'BP-WHEY'", "what comes out beside"),
    ("UPDATE STOCK SET SOURCE = 'WITH' WHERE PART = 'FG-CHEESE-2LB'", "a part's source fits"),
    (f"UPDATE BATCHES SET MADE = DATE(MADE, '+30 days') WHERE BATCH = {A_CHEESE}", "nothing is used or sent before it is old enough"),
    ("UPDATE ORDERS SET WANTED = DATE(WANTED, '-42 days') WHERE SALESORDER = (SELECT MIN(SALESORDER) FROM ORDER_LINES WHERE PART = 'FG-CHEESE-2LB')", "an order from a standing order"),
    (f"UPDATE RUN_STEPS SET SCRAP = SCRAP + 100 WHERE {LAST_STEP}", "what a run lost"),
    (f"UPDATE RUN_STEPS SET GOOD = GOOD - 100, SCRAP = SCRAP + 100 WHERE {LAST_STEP}", "only the good ones"),
    (f"DELETE FROM TESTS WHERE BATCH = {A_PASSED}", "every batch we make that needs a test"),
    (f"UPDATE TESTS SET ANSWERED = NULL WHERE BATCH = {A_PASSED}", "a test has a day and an answer together"),
    (f"UPDATE TESTS SET ANSWERED = DATE(ANSWERED, '+20 days') WHERE BATCH = {A_PASSED}", "nothing leaves a batch before"),
    (f"UPDATE TESTS SET RESULT = 'FAILED' WHERE BATCH = {A_PASSED}", "nothing leaves a batch before"),
    (f"DELETE FROM MOVES WHERE KIND = 'THROWN' AND BATCH = {A_FAILED}", "a batch that failed is thrown out whole"),
    (f"UPDATE TESTS SET RESULT = 'PASSED' WHERE BATCH = {A_FAILED}", "nothing is used, sent or trucked after"),
    (f"UPDATE ORDERS SET WANTED = DATE(WANTED, '+1 day') WHERE SALESORDER = {AN_ORDER}", "a standing order comes once a week"),
    (f"UPDATE ORDER_LINES SET QTY = QTY * 3 WHERE SALESORDER = {AN_ORDER}", "an order from a standing order"),
    (f"UPDATE ORDERS SET CUSTOMER = (SELECT MAX(CUSTOMER) FROM CUSTOMERS) WHERE SALESORDER = {AN_ORDER}", "an order from a standing order"),
    (f"UPDATE MOVES SET DAY = DATE(DAY, '+1 day') WHERE SALESORDER = {AN_ORDER}", "a wholesale order goes out on the day"),
    (f"UPDATE MOVES SET QTY = QTY + 60 WHERE SALESORDER = {AN_ORDER}", "nobody gets less than they ordered"),
    (f"UPDATE MOVES SET QTY = QTY - 60 WHERE SALESORDER = {AN_ORDER}", "an order is sent once, and never more"),
    ("UPDATE MOVES SET BATCH = (SELECT MAX(b.BATCH) FROM BATCHES b WHERE b.PART = MOVES.PART AND b.MADE < MOVES.DAY) WHERE KIND = 'SHIPPED'", "the oldest batch"),
    (f"UPDATE CREDIT_LINES SET QTY = QTY + 200 WHERE CREDIT = {A_CREDIT}", "a credit is for goods"),
    (f"UPDATE CREDIT_LINES SET BATCH = '0000000001' WHERE CREDIT = {A_CREDIT}", "a credit is for goods"),
    (f"UPDATE CREDITS SET SALESORDER = (SELECT MAX(SALESORDER) FROM CREDITS) WHERE CREDIT = {A_CREDIT}", "a credit is for goods"),
    (f"UPDATE CREDITS SET DAY = DATE(DAY, '-10 days') WHERE CREDIT = {A_CREDIT}", "a credit is given when"),
    (f"UPDATE CREDITS SET OFF_INVOICE = (SELECT MIN(INVOICE) FROM INVOICES) WHERE CREDIT = (SELECT MAX(CREDIT) FROM CREDITS)", "a credit is taken off"),
    (f"UPDATE CREDIT_LINES SET QTY = QTY + 1 WHERE CREDIT = {A_CREDIT}", "each credit is in the books"),
    (f"DELETE FROM CREDITS WHERE CREDIT = {A_CREDIT}", "each entry names the paper"),
]


def ask(db):
    with contextlib.closing(sqlite3.connect(db)) as conn, contextlib.closing(books.Books(db, LINES)) as b:
        return checks.run(conn, co, ltc_people, T, LINES) + books.checks(b, co.LABOR_RATE)


def one_year(job):
    """(the year's seed, its answers, a line of figures)"""
    folder, seed = job
    with contextlib.redirect_stdout(io.StringIO()):
        generate_ltc.main(["--out", folder, "--seed", str(seed)])
    db = Path(folder) / "sqlite" / "s4style_erp.sqlite"
    return seed, ask(db), figures(db)


def figures(db):
    with contextlib.closing(books.Books(db, LINES)) as b:
        made, thrown, lost, tubs, short, never = b.conn.execute(
            "SELECT (SELECT SUM(QTY) FROM RUNS JOIN (SELECT DISTINCT RUN FROM MOVES WHERE KIND = 'BUILT') USING (RUN)), "
            "(SELECT -COALESCE(SUM(QTY), 0) FROM MOVES WHERE KIND = 'THROWN' AND PART LIKE 'FG-%'), (SELECT SUM(SCRAP) FROM RUN_STEPS), "
            "(SELECT -SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED' AND PART LIKE 'FG-%'), "
            "(SELECT COUNT(DISTINCT l.SALESORDER) FROM ORDER_LINES l LEFT JOIN (SELECT SALESORDER, ORDERLINE, SUM(QTY) Q FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1, 2) m "
            "ON m.SALESORDER = l.SALESORDER AND m.ORDERLINE = l.LINE WHERE l.PART LIKE 'FG-%' AND l.SALESORDER IN (SELECT SALESORDER FROM MOVES) AND -COALESCE(m.Q, 0) < l.QTY), "
            "(SELECT COUNT(*) FROM ORDERS WHERE WANTED <= (SELECT MAX(DAY) FROM ENTRIES) AND SALESORDER IN (SELECT SALESORDER FROM ORDER_LINES WHERE PART LIKE 'FG-%') AND SALESORDER NOT IN (SELECT SALESORDER FROM MOVES WHERE KIND = 'SHIPPED'))").fetchone()
        return (f"{tubs:,.0f} tubs, cups and wheels sold, sales {books.dollars(b.total(LINES.INCOME))}, profit {books.dollars(b.profit)}; lost in the making {100 * lost / made:.1f}%, "
                f"thrown out {100 * thrown / made:.1f}%; {short} orders short, {never} not filled at all; least cash at a month's end {books.dollars(min(b.cash_at_month_ends()))}")


def missed(db):
    """Plant each mistake in a year that is right, then take it out again. [(what must hold, 1 if the check did not find it)]"""
    out = []
    with contextlib.closing(sqlite3.connect(db)) as conn:
        for mistake, check in MISTAKES:
            changed = conn.execute(mistake).rowcount
            answers = batch_checks.checks(conn, co) + flow_checks.checks(conn, co) + [(name, conn.execute(sql).fetchone()[0]) for name, sql in checks.questions(co)]
            conn.rollback()
            out.append((f"a planted mistake is found by: {check} ...", int(not (changed and any(n and name.startswith(check) for name, n in answers)))))
    return out


def main() -> int:
    if len(sys.argv) > 1:
        print(f"INFO  {figures(sys.argv[1])}")
        return 1 if checks.report(ask(sys.argv[1])) else 0
    bad = 0
    with tempfile.TemporaryDirectory() as tmp:
        with ProcessPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
            for seed, answers, line in pool.map(one_year, [(str(Path(tmp) / str(seed)), seed) for seed in SEEDS]):
                print(f"random year {seed}: {line}")
                bad += checks.report(answers if seed == SEEDS[0] else [
                    (f"all {len(answers)} checks {[q for q, n in answers if n] or ''}".rstrip(), sum(n != 0 for _q, n in answers))])
        bad += checks.report(missed(Path(tmp) / str(SEEDS[0]) / "sqlite" / "s4style_erp.sqlite"))
    print(f"Long Tom Creamery: {bad} failure(s)")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
