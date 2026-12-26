"""Checks on the batches of a company whose goods spoil (KEEPS), asked of its SQLite file. A check counts what is wrong, so 0 is right."""
from __future__ import annotations

from collections import defaultdict


def follow(conn):
    """Go through every move again, in order, with nothing but the tables. Returns how often a batch had fewer than were taken,
    how often an older one was there and was not taken, and how many batches past their day were on a shelf at the end of a day."""
    use_by = dict(conn.execute("SELECT BATCH, USE_BY FROM BATCHES"))
    days = [day for day, in conn.execute("SELECT DISTINCT DAY FROM ENTRIES WHERE KIND = 'MOVE' ORDER BY 1")]
    moves = defaultdict(list)
    for day, *move in conn.execute("SELECT DAY, PART, PLANT, BATCH, QTY, KIND FROM MOVES WHERE BATCH IS NOT NULL ORDER BY DAY, MOVE, LINE"):
        moves[day].append(move)
    shelf, too_few, not_oldest, too_old = defaultdict(lambda: defaultdict(float)), 0, 0, 0
    for day in days:
        for part, plant, batch, qty, kind in moves[day]:
            here = shelf[part, plant]
            not_oldest += qty < 0 and kind != "THROWN" and any(use_by[b] < use_by.get(batch, "") for b, q in here.items() if q > 0)
            here[batch] = round(here[batch] + qty, 3)
            too_few += here[batch] < 0
        too_old += sum(q > 0 and use_by[b] < day for here in shelf.values() for b, q in here.items())
    return too_few, not_oldest, too_old


def checks(conn, co):
    """[(what must hold, how many times it does not)]"""
    def one(sql):
        return conn.execute(sql).fetchone()[0]
    keeps = " ".join(f"WHEN '{part}' THEN {days}" for part, days in co.KEEPS.items())
    names = ", ".join(f"'{part}'" for part in co.KEEPS)
    failed = " AND m.BATCH NOT IN (SELECT BATCH FROM TESTS WHERE RESULT = 'FAILED')" if co.TESTED else ""
    lost = one("SELECT COUNT(*) FROM MOVES m LEFT JOIN BATCHES b USING (BATCH) WHERE m.BATCH IS NOT NULL AND b.BATCH IS NULL")
    too_few, not_oldest, too_old = (lost,) * 3 if lost else follow(conn)
    return [
        ("a move names its batch when the part spoils, and only then, and the batch is of that part",
         lost + one(f"SELECT COUNT(*) FROM MOVES m LEFT JOIN BATCHES b USING (BATCH) WHERE (m.PART IN ({names})) <> (m.BATCH IS NOT NULL) OR b.PART <> m.PART")),
        ("each batch came in once, on the day it says, from one purchase, one run or the opening count",
         one("SELECT COUNT(*) FROM BATCHES b WHERE (SELECT COUNT(*) FROM MOVES m WHERE m.BATCH = b.BATCH AND m.KIND IN ('OPENING', 'BOUGHT', 'BUILT')) <> 1 "
             "OR NOT EXISTS (SELECT 1 FROM MOVES m WHERE m.BATCH = b.BATCH AND m.DAY = b.MADE AND m.KIND IN ('OPENING', 'BOUGHT', 'BUILT'))")),
        ("each batch is good for as many days as its part keeps",
         one(f"SELECT COUNT(*) FROM BATCHES WHERE JULIANDAY(USE_BY) - JULIANDAY(MADE) IS NOT CASE PART {keeps} END")),
        ("nothing is used, sent or trucked after its last good day, and nothing is thrown out before it is over" + (" or its test failed" if failed else ""),
         one("SELECT COUNT(*) FROM MOVES m JOIN BATCHES b USING (BATCH) WHERE CASE WHEN m.KIND = 'THROWN' THEN m.DAY <= b.USE_BY" + failed + " ELSE m.DAY > b.USE_BY END")),
        ("no batch gives more than it had", too_few),
        ("the oldest batch on the shelf goes first", not_oldest),
        ("no shelf keeps a batch past its last good day", too_old),
        ("what was thrown out is a cost in the books, at planned cost",
         one("SELECT ABS(COALESCE((SELECT SUM(CAST(ROUND(AMOUNT * 100) AS INTEGER)) FROM ENTRY_LINES WHERE ACCOUNT = '550000'), 0) "
             "+ COALESCE((SELECT SUM(CAST(ROUND(VALUE * 100) AS INTEGER)) FROM MOVES WHERE KIND = 'THROWN'), 0))")),
    ]
