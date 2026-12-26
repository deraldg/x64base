#!/usr/bin/env python3
"""Rebuild Long Tom Creamery's year and follow one bad tub: back to the milk, then forward to everyone who got some of it.

    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --batch 0000000749
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --run 000001000314
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --suspect berries
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --rounds 3
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --recall 0000000749 --day 2025-10-06
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --no-numbers 2025-10-13
    python labtalk/labs/who_got_the_bad_batch/bad_batch.py --lab

Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file. The lesson is
labtalk/lessons/student/who_got_the_bad_batch_v0.md. The company is fictional.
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

SUSPECTS = {"milk": "RM-MILK", "berries": "RM-BERRIES", "culture": "RM-CULTURE", "rennet": "RM-RENNET"}
WHEY = "BP-WHEY"      # sold to a farm by the pound, so it is never counted as a tub


@contextlib.contextmanager
def year_database(seed=None):
    """Build the year in a temporary folder and open its SQLite copy."""
    with tempfile.TemporaryDirectory() as folder:
        with contextlib.redirect_stdout(io.StringIO()):
            if generate_ltc.main(["--out", folder] + (["--seed", str(seed)] if seed is not None else [])):
                raise SystemExit("The year did not build.")
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            yield db


def marks(values):
    return ", ".join("?" * len(values))


# ------------------------------------------------------------ one row at a time
def moves(db, column, number):
    """Every row of MOVES about one batch, or about one run."""
    return db.execute(f"SELECT m.DAY, m.KIND, p.NAME, m.QTY, m.RUN, m.BATCH, COALESCE(c.NAME, s.NAME) FROM MOVES m "
                      f"JOIN PARTS p ON p.PART = m.PART LEFT JOIN PURCHASES b ON b.PURCHASE = m.PURCHASE LEFT JOIN SUPPLIERS s ON s.SUPPLIER = b.SUPPLIER "
                      f"LEFT JOIN ORDERS o ON o.SALESORDER = m.SALESORDER LEFT JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER "
                      f"WHERE m.{column} = ? AND m.BATCH IS NOT NULL ORDER BY m.DAY, m.MOVE, m.LINE", (number,)).fetchall()


def show_moves(rows):
    print("day         what     how many  batch       run           what of, and who sold or got it")
    for day, kind, name, qty, run, batch, who in rows:
        print(f"{day}  {kind:<8}{qty:>9,g}  {batch}  {run or '-':<12}  {name}" + (f" {'from' if qty > 0 else 'to'} {who}" if who else ""))


# ------------------------------------------------------------ the whole recall
def sisters(db, batch, suspect="RM-MILK", rounds=1):
    """(the suspect's batches, every batch we made from them). One round goes back once and forward once."""
    ours, theirs = {batch}, set()
    for _ in range(rounds):
        theirs = {r[0] for r in db.execute(
            f"SELECT DISTINCT u.BATCH FROM MOVES b JOIN MOVES u ON u.RUN = b.RUN AND u.KIND = 'USED' AND u.PART = ? "
            f"WHERE b.KIND = 'BUILT' AND b.BATCH IN ({marks(ours)})", (suspect, *ours))}
        found = ours | {r[0] for r in db.execute(
            f"SELECT DISTINCT b.BATCH FROM MOVES u JOIN MOVES b ON b.RUN = u.RUN AND b.KIND = 'BUILT' "
            f"WHERE u.KIND = 'USED' AND u.BATCH IN ({marks(theirs)})", tuple(theirs))}
        if found == ours:
            break
        ours = found
    return sorted(theirs), sorted(ours)


def follow(db, batches, day="9999-12-31"):
    """[(batch, name, made, use by, lab, lab's day, filled, sent, thrown out, still here)] at the end of a day."""
    return db.execute(
        f"SELECT b.BATCH, p.NAME, b.MADE, b.USE_BY, MAX(t.RESULT), MAX(t.ANSWERED), SUM(CASE WHEN m.KIND = 'BUILT' THEN m.QTY ELSE 0 END), "
        f"-SUM(CASE WHEN m.KIND = 'SHIPPED' THEN m.QTY ELSE 0 END), -SUM(CASE WHEN m.KIND = 'THROWN' THEN m.QTY ELSE 0 END), SUM(m.QTY) "
        f"FROM BATCHES b JOIN PARTS p ON p.PART = b.PART JOIN MOVES m ON m.BATCH = b.BATCH LEFT JOIN TESTS t ON t.BATCH = b.BATCH "
        f"WHERE b.BATCH IN ({marks(batches)}) AND m.DAY <= ? GROUP BY 1, 2, 3, 4 ORDER BY 1", (*batches, day)).fetchall()


def to_call(db, batches, day="9999-12-31"):
    """[(customer, city, tubs)], and the whey farm apart: ([...], pounds of whey)."""
    rows = db.execute(
        f"SELECT c.NAME, c.CITY, m.PART = '{WHEY}', -SUM(m.QTY) FROM MOVES m JOIN ORDERS o ON o.SALESORDER = m.SALESORDER "
        f"JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER WHERE m.KIND = 'SHIPPED' AND m.DAY <= ? AND m.BATCH IN ({marks(batches)}) "
        f"GROUP BY 1, 2, 3 ORDER BY 1", (day, *batches)).fetchall()
    return [(n, c, q) for n, c, whey, q in rows if not whey], sum(q for _n, _c, whey, q in rows if whey)


def in_date(db, day):
    """Every yogurt and cheese batch that was made by a day and was still good on it: all you can call back if no tub has a number."""
    return [r[0] for r in db.execute("SELECT BATCH FROM BATCHES WHERE PART LIKE 'FG-%' AND MADE <= ? AND USE_BY >= ? ORDER BY 1", (day, day))]


def lab(db):
    """The batches that the lab did not pass."""
    return db.execute("SELECT t.BATCH, p.NAME, t.ANSWERED, t.RESULT FROM TESTS t JOIN BATCHES b ON b.BATCH = t.BATCH JOIN PARTS p ON p.PART = b.PART "
                      "WHERE t.RESULT <> 'PASSED' ORDER BY 1").fetchall()


def show(db, batches, day):
    print("batch       made        good until  lab     on          filled   sent  thrown  still here  what")
    for batch, name, made, use_by, result, tested, filled, sent, thrown, here in follow(db, batches, day):
        if tested and tested > day:
            result, tested = "not yet", ""
        print(f"{batch}  {made}  {use_by}  {result or '-':<7} {tested or '-':<10}{filled:>8,.0f}{sent:>7,.0f}{thrown:>8,.0f}{here:>12,.0f}  {name}")
    print()
    summary(db, batches, day)


def summary(db, batches, day):
    stores, whey = to_call(db, batches, day)
    print(f"To call: {len(stores)} customers, {sum(q for *_x, q in stores):,.0f} tubs, cups and wheels."
          + (f" And the pig farm: {whey:,.0f} pounds of whey." if whey else ""))


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--batch", help="everything that happened to one batch")
    what.add_argument("--run", help="everything one run used and made")
    what.add_argument("--recall", metavar="BATCH", help="everything made from the same milk, and who got it")
    what.add_argument("--no-numbers", metavar="DAY", help="what you would call back on a day if no tub had a number")
    what.add_argument("--lab", action="store_true", help="the batches that did not pass")
    ap.add_argument("--suspect", choices=SUSPECTS, default="milk", help="what may be bad")
    ap.add_argument("--rounds", type=int, default=1, help="how often to go back and forward")
    ap.add_argument("--day", default="9999-12-31", help="stop at the end of this day, such as 2025-10-06")
    ap.add_argument("--names", action="store_true", help="name every customer")
    ap.add_argument("--seed", type=int, help="another year of chance events")
    a = ap.parse_args(argv)
    with year_database(a.seed) as db:
        if a.batch or a.run:
            rows = moves(db, "BATCH" if a.batch else "RUN", a.batch or a.run)
            if not rows:
                print("Nothing has that number. Type all the zeros too.")
                return 1
            show_moves(rows)
        elif a.recall:
            if not any(kind == "BUILT" for _d, kind, *_x in moves(db, "BATCH", a.recall)):
                print("We made no batch with that number. Type all the zeros too.")
                return 1
            theirs, ours = sisters(db, a.recall, SUSPECTS[a.suspect], max(1, a.rounds))
            print(f"Batches of {a.suspect} in question: {', '.join(theirs[:8]) or 'none'}{' and more' if len(theirs) > 8 else ''}")
            print(f"Batches of ours to call back: {len(ours)}\n")
            if len(ours) > 12:
                summary(db, ours, a.day)
            else:
                show(db, ours, a.day)
            if a.names:
                for name, city, tubs in to_call(db, ours, a.day)[0]:
                    print(f"  {name:<28}{city:<14}{tubs:>7,.0f}")
        elif a.no_numbers:
            ours = in_date(db, a.no_numbers)
            print(f"Batches made by {a.no_numbers} and still good on that day: {len(ours)}\n")
            summary(db, ours, a.no_numbers)
        else:
            for batch, name, day, result in lab(db):
                print(f"{batch}  {day}  {result}  {name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
