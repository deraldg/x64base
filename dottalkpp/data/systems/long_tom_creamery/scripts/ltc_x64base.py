#!/usr/bin/env python3
"""The creamery's year in x64base. Makes the year, checks it, builds its tables there, and asks x64base and SQLite the same questions.

    python -I ltc_x64base.py                        with datarun.ps1, which uses the newest build
    python -I ltc_x64base.py --engine <dottalkpp>   with one program, as on Linux
    python -I ltc_x64base.py ... --record           and keep the answers in recorded/, for a commit

It writes only to y2025, which git ignores. recorded/ is what git keeps: how many rows each table has, a fingerprint of them, and the answers.
"""
from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import generate_ltc  # noqa: E402
import ltc_checks  # noqa: E402
from ltc_schema import LINES, T  # noqa: E402  (also puts the kit on the path)
from company_kit import checks, record, x64base  # noqa: E402

YEAR, KEPT = HERE.parent / "y2025", HERE.parent / "recorded"
FILES = {record.CONTRACT: YEAR / record.CONTRACT, "oracle_report.txt": YEAR / "proofs" / "oracle_report.txt"}

# what a creamery asks. Each question is asked of both
OWN = [
    ("L01 milk by farm: pickups, pounds and what it cost",
     "SELECT s.NAME, COUNT(*), SUM(m.QTY), SUM(m.VALUE) FROM MOVES AS m JOIN PURCHASES AS p ON p.PURCHASE = m.PURCHASE "
     "JOIN SUPPLIERS AS s ON s.SUPPLIER = p.SUPPLIER WHERE m.PART = 'RM-MILK' AND m.KIND = 'BOUGHT' GROUP BY s.NAME"),
    ("L02 how many batches of each thing", "SELECT p.NAME, COUNT(*) FROM BATCHES AS b JOIN PARTS AS p ON p.PART = b.PART GROUP BY p.NAME"),
    ("L03 what is left of each batch at year end",
     "SELECT b.BATCH, b.PART, b.USE_BY, SUM(m.QTY) FROM BATCHES AS b JOIN MOVES AS m ON m.BATCH = b.BATCH GROUP BY b.BATCH, b.PART, b.USE_BY HAVING SUM(m.QTY) > 0"),
    ("L04 the lab's answers", "SELECT RESULT, COUNT(*) FROM TESTS WHERE RESULT IS NOT NULL GROUP BY RESULT"),
    ("L05 batches still waiting for the lab", "SELECT BATCH, TAKEN FROM TESTS WHERE ANSWERED IS NULL"),
    ("L06 the batches that failed, and what was thrown out of each",
     "SELECT t.BATCH, t.ANSWERED, SUM(m.QTY), SUM(m.VALUE) FROM TESTS AS t JOIN MOVES AS m ON m.BATCH = t.BATCH "
     "WHERE t.RESULT = 'FAILED' AND m.KIND = 'THROWN' GROUP BY t.BATCH, t.ANSWERED"),
    ("L07 thrown out, day by day", "SELECT DAY, PART, SUM(QTY), SUM(VALUE) FROM MOVES WHERE KIND = 'THROWN' GROUP BY DAY, PART"),
    ("L08 tubs lost in a run, by step", "SELECT STEP, COUNT(*), SUM(GOOD), SUM(SCRAP) FROM RUN_STEPS WHERE REPORT IS NOT NULL GROUP BY STEP"),
    ("L09 each standing order, and who it is for",
     "SELECT c.NAME, s.WEEKDAY, l.PART, l.QTY FROM STANDING_ORDERS AS s JOIN STANDING_LINES AS l ON l.STANDING = s.STANDING "
     "JOIN CUSTOMERS AS c ON c.CUSTOMER = s.CUSTOMER"),
    ("L10 a usual week against the year, by standing order",
     "SELECT s.STANDING, COUNT(*), SUM(x.QTY), SUM(l.QTY) FROM STANDING_ORDERS AS s JOIN ORDERS AS o ON o.STANDING = s.STANDING "
     "JOIN ORDER_LINES AS x ON x.SALESORDER = o.SALESORDER JOIN STANDING_LINES AS l ON l.STANDING = s.STANDING GROUP BY s.STANDING"),
    ("L11 tubs sent and what stores ordered, by customer",
     "SELECT c.NAME, COUNT(*), SUM(m.QTY) FROM MOVES AS m JOIN ORDERS AS o ON o.SALESORDER = m.SALESORDER JOIN CUSTOMERS AS c "
     "ON c.CUSTOMER = o.CUSTOMER GROUP BY c.NAME"),
    ("L12 orders never sent",
     "SELECT o.SALESORDER, o.CUSTOMER, o.WANTED FROM ORDERS AS o WHERE NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.SALESORDER = o.SALESORDER)"),
    ("L13 who got yogurt from the first ten batches",
     "SELECT m.BATCH, c.NAME, SUM(m.QTY) FROM MOVES AS m JOIN ORDERS AS o ON o.SALESORDER = m.SALESORDER JOIN CUSTOMERS AS c "
     "ON c.CUSTOMER = o.CUSTOMER WHERE m.BATCH <= '0000000010' GROUP BY m.BATCH, c.NAME"),
    ("L14 the milk that went into each run of January",
     "SELECT m.RUN, m.BATCH, SUM(m.QTY) FROM MOVES AS m WHERE m.KIND = 'USED' AND m.PART = 'RM-MILK' AND m.DAY < '2025-02-01' GROUP BY m.RUN, m.BATCH"),
    ("L15 what stores owe at year end",
     "SELECT c.NAME, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER JOIN CUSTOMERS AS c "
     "ON c.CUSTOMER = o.CUSTOMER WHERE l.ACCOUNT = '121000' AND l.SETTLED_BY IS NULL GROUP BY c.NAME"),
    ("L16 credits by store: how many, and how many tubs",
     "SELECT c.NAME, COUNT(*), SUM(l.QTY) FROM CREDITS AS k JOIN CREDIT_LINES AS l ON l.CREDIT = k.CREDIT JOIN ORDERS AS o ON o.SALESORDER = k.SALESORDER "
     "JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER GROUP BY c.NAME"),
    ("L17 what each credit came to, and the invoice it was taken off",
     "SELECT k.CREDIT, k.OFF_INVOICE, SUM(l.QTY * p.PRICE) FROM CREDITS AS k JOIN CREDIT_LINES AS l ON l.CREDIT = k.CREDIT JOIN ORDER_LINES AS p "
     "ON p.SALESORDER = k.SALESORDER AND p.LINE = l.ORDERLINE GROUP BY k.CREDIT, k.OFF_INVOICE"),
    ("L18 every account by day", "SELECT l.ACCOUNT, e.DAY, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY GROUP BY l.ACCOUNT, e.DAY"),
    ("L19 each thing we make: how it moved", "SELECT p.NAME, m.KIND, COUNT(*), SUM(m.QTY), SUM(m.VALUE) FROM MOVES AS m JOIN PARTS AS p ON p.PART = m.PART WHERE p.KIND = 'PRODUCT' GROUP BY p.NAME, m.KIND"),
    ("L20 the vats of each kind, by the day they were started", "SELECT r.OPENED, b.PART, COUNT(*), SUM(r.QTY) FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM GROUP BY r.OPENED, b.PART"),
    ("L21 whey: what it came out of, and how much",
     "SELECT p.NAME, COUNT(*), SUM(m.QTY), SUM(m.VALUE) FROM MOVES AS m JOIN RUNS AS r ON r.RUN = m.RUN JOIN BOMS AS b ON b.BOM = r.BOM JOIN PARTS AS p ON p.PART = b.PART "
     "WHERE m.KIND = 'BUILT' AND m.PART = 'BP-WHEY' GROUP BY p.NAME"),
    ("L22 the cheese on the shelf at year end, by the day it was made",
     "SELECT b.MADE, SUM(m.QTY), SUM(m.VALUE) FROM BATCHES AS b JOIN MOVES AS m ON m.BATCH = b.BATCH WHERE b.PART = 'FG-CHEESE-2LB' GROUP BY b.MADE HAVING SUM(m.QTY) > 0"),
]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--engine", default=x64base.DATARUN, help="a dottalkpp program; without it, datarun.ps1")
    ap.add_argument("--record", action="store_true", help="keep this run's answers in recorded/")
    a = ap.parse_args()
    if generate_ltc.main(["--out", str(YEAR)]):
        return 1
    if checks.report(ltc_checks.ask(YEAR / "sqlite" / "s4style_erp.sqlite")):
        return 1
    start = time.perf_counter()
    x64base.build(a.engine, YEAR, T)
    print(f"TIMING built in x64base: {time.perf_counter() - start:.1f} s")
    if x64base.ask(a.engine, YEAR, x64base.every_table(T) + x64base.every_line(LINES) + OWN):
        return 1
    KEPT.mkdir(exist_ok=True)
    sys.argv = ["record"] + ["save"] * a.record
    return record.main(FILES, YEAR, KEPT, Path(__file__).name, __doc__)


if __name__ == "__main__":
    raise SystemExit(main())
