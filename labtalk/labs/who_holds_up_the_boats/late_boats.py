#!/usr/bin/env python3
"""Rebuild Oregon Rain Forest's year, show how full each Erg was, and trace every late boat order to what it waited for.

    python labtalk/labs/who_holds_up_the_boats/late_boats.py
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --list
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --forecast
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --more-hulls 10
    python labtalk/labs/who_holds_up_the_boats/late_boats.py --queue POR-WELD --spots 1

An Erg is a place where a crew turns inputs into an output; SAP calls it a work center.
Safe to repeat: it works in a temporary folder, deletes it afterwards, and changes no project file. The lesson is
labtalk/lessons/student/who_holds_up_the_boats_v0.md. The company is fictional.
"""
from __future__ import annotations

import argparse
import contextlib
import datetime as dt
import io
import sqlite3
import sys
import tempfile
from collections import Counter, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "dottalkpp/data/systems/oregon_rain_forest/scripts"))
import orf_company as co  # noqa: E402
import generate_orf  # noqa: E402

MEDFORD_HULLS = (co.DRIFT_HULL, co.LAKE_HULL)
CREDIT, HULL, PART, GOODS, OTHER = ("the customer's credit", "a hull", "a bought part", "goods sold with the boat",
                                   "something else")
CITY = {co.MEDFORD: "Medford", co.PORTLAND: "Portland"}


@contextlib.contextmanager
def year_database(more_hulls=0, seed=None):
    """Build the year in a temporary folder and open its SQLite copy. more_hulls: extra on Medford's shelf on
    January 1, of each of its two kinds."""
    old_stock, old_argv = dict(co.OPENING_STOCK), sys.argv
    with tempfile.TemporaryDirectory() as folder:
        try:
            for hull in MEDFORD_HULLS:
                co.OPENING_STOCK[hull, co.MEDFORD] += more_hulls
            sys.argv = ["generate_orf.py", "--out", folder] + (["--seed", str(seed)] if seed is not None else [])
            with contextlib.redirect_stdout(io.StringIO()):
                if generate_orf.main():
                    raise SystemExit("The year did not build.")
        finally:
            co.OPENING_STOCK.clear()
            co.OPENING_STOCK.update(old_stock)
            sys.argv = old_argv
        with contextlib.closing(sqlite3.connect(Path(folder, "sqlite", "s4style_erp.sqlite"))) as db:
            yield db


# ------------------------------------------------------------ how full
def fullness(db):
    """[(Erg, spots, percent full over the year, busiest month, percent full in it)], fullest month first.

    Open hours are spots x hours a day x weekdays. Holidays are not taken off."""
    worked, erg_of = defaultdict(float), {}
    for erg, spots, hours, month, h in db.execute(
            "SELECT e.ERG, e.SPOTS, e.HOURS, SUBSTR(s.DONE_DAY, 1, 7), SUM(s.MINUTES) / 60.0 FROM RUN_STEPS s "
            "JOIN RUNS r ON r.RUN = s.RUN JOIN BOM_STEPS b ON b.BOM = r.BOM AND b.STEP = s.STEP "
            "JOIN ERGS e ON e.ERG = b.ERG WHERE s.DONE_DAY IS NOT NULL GROUP BY 1, 2, 3, 4"):
        worked[erg, month], erg_of[erg] = h, (spots, hours)
    year = min(m for _e, m in worked)[:4]
    weekdays = Counter()
    day = dt.date(int(year), 1, 1)
    while day.year == int(year):
        weekdays[day.isoformat()[:7]] += day.weekday() < 5
        day += dt.timedelta(days=1)
    out = []
    for erg, (spots, hours) in erg_of.items():
        months = {m: h / (spots * hours * weekdays[m]) for (e, m), h in worked.items() if e == erg}
        top = max(months, key=months.get)
        whole = sum(h for (e, _m), h in worked.items() if e == erg) / (spots * hours * sum(weekdays.values()))
        out.append((erg, spots, 100 * whole, top, 100 * months[top]))
    return sorted(out, key=lambda x: -x[4])


# ------------------------------------------------------------ what each late boat waited for
class Shelf:
    """What was on the shelf at the end of any day: all moves of a part up to then, added up."""

    def __init__(self, db):
        self.moves = defaultdict(list)
        for part, plant, day, qty in db.execute("SELECT PART, PLANT, DAY, SUM(QTY) FROM MOVES GROUP BY PART, PLANT, DAY ORDER BY DAY"):
            self.moves[part, plant].append((day, qty))

    def on(self, part, plant, day):
        return round(sum(q for d, q in self.moves[part, plant] if d <= day), 3)

    def lowest(self, part, plant):
        return min((self.on(part, plant, d), d) for d, _q in self.moves[part, plant])


def weekdays_between(first, last):
    """The weekdays from `first` up to, not including, `last`."""
    a, z = dt.date.fromisoformat(first), dt.date.fromisoformat(last)
    days = (a + dt.timedelta(days=i) for i in range((z - a).days))
    return [d.isoformat() for d in days if d.weekday() < 5]


def late_orders(db):
    """One dictionary for each boat order that left after the day the customer asked for."""
    shelf, out = Shelf(db), []
    began = dict(db.execute("SELECT RUN, MIN(DAY) FROM MOVES WHERE KIND = 'USED' GROUP BY RUN"))
    for order, wanted, credit, sent in db.execute(
            "SELECT DISTINCT o.SALESORDER, o.WANTED, o.CREDIT, m.DAY FROM ORDERS o JOIN RUNS r ON r.SALESORDER = o.SALESORDER "
            "JOIN MOVES m ON m.SALESORDER = o.SALESORDER WHERE m.DAY > o.WANTED ORDER BY o.WANTED, o.SALESORDER").fetchall():
        # the boat that was finished last is the one the customer waited for
        done, run, boat, plant, opened, start = max(db.execute(
            "SELECT s.DONE_DAY, r.RUN, b.PART, b.PLANT, r.OPENED, r.START_DAY FROM RUNS r JOIN BOMS b ON b.BOM = r.BOM "
            "JOIN RUN_STEPS s ON s.RUN = r.RUN WHERE r.SALESORDER = ?", (order,)).fetchall())
        waited, missing = weekdays_between(start, began[run]), []
        if done <= wanted:                          # built in time, so something else in the order was missing
            days = weekdays_between(wanted, sent)
            needs = db.execute("SELECT PART, SUM(QTY) FROM ORDER_LINES WHERE SALESORDER = ? GROUP BY PART", (order,)).fetchall()
            missing = [p for p, q in needs if days and shelf.on(p, plant, days[-1]) < q]
            cause = GOODS if missing else OTHER
        elif credit == "RELEASED" and opened == start:     # released from a credit block, too late for the usual week of notice
            cause = CREDIT
        elif waited:
            needs = db.execute("SELECT PART, SUM(QTY) FROM RUN_PARTS WHERE RUN = ? GROUP BY PART", (run,)).fetchall()
            missing = [p for p, q in needs if shelf.on(p, plant, waited[-1]) < q]
            cause = HULL if any(p in co.HULLS for p in missing) else PART if missing else OTHER
        else:
            cause = OTHER
        out.append(dict(order=order, boat=boat, plant=plant, wanted=wanted, sent=sent, late=len(weekdays_between(wanted, sent)),
                        cause=cause, missing=missing))
    return out


def summary(db):
    late = late_orders(db)
    boats = db.execute("SELECT COUNT(DISTINCT r.SALESORDER) FROM RUNS r JOIN MOVES m ON m.SALESORDER = r.SALESORDER").fetchone()[0]
    return late, boats


# ------------------------------------------------------------ what the shop expected
def expected(db):
    """{hull: [(month, boats in the first forecast, boats that customers wanted, hulls planned that month)]}, January first.

    The hulls planned come from the forecast in force that month, the last one made that covers it."""
    out = {}
    for hull in co.HULLS:
        first = dict(db.execute("SELECT FOR_MONTH, WANTED FROM FORECAST_LINES WHERE PART = ? AND FORECAST = (SELECT MIN(FORECAST) FROM FORECASTS)", (hull,)))
        if not first:
            continue
        planned = dict(db.execute("SELECT FOR_MONTH, TO_MAKE FROM FORECAST_LINES WHERE PART = ? ORDER BY FORECAST", (hull,)))    # a later one replaces it
        wanted = dict(db.execute(
            "SELECT SUBSTR(o.WANTED, 1, 7) || '-01', SUM(x.QTY) FROM ORDERS o JOIN ORDER_LINES x ON x.SALESORDER = o.SALESORDER JOIN BOMS b ON b.PART = x.PART "
            "JOIN BOM_LINES h ON h.BOM = b.BOM WHERE h.PART = ? GROUP BY 1", (hull,)))
        out[hull] = [(m[:7], first[m], int(wanted.get(m, 0)), planned[m]) for m in sorted(first)]
    return out


def show_forecast(db):
    names = dict(db.execute("SELECT PART, NAME FROM PARTS"))
    for hull, months in expected(db).items():
        print(f"\n{names[hull]}\n{'':28}" + "".join(f"{m[5:]:>4}" for m, *_ in months) + "  year")
        for i, what in enumerate(("expected in November 2024", "customers wanted", "hulls to weld"), 1):
            print(f"  {what:26}" + "".join(f"{row[i]:>4}" for row in months) + f"{sum(row[i] for row in months):>6}")


# ------------------------------------------------------------ what if a job had to wait for a free spot
def queue_for(db, erg, spots=None, hours=8.0, without_sleds=False):
    """Send the year's jobs through one Erg one after another, and count how long each waits for a spot.

    The company's year gives a boat its workdays however full the Erg is. This is a separate, simpler sum that does
    not. It takes the real days on which the runs began, and their real hours in this Erg.
    Returns (jobs, spots, percent of the open hours needed, jobs that wait more than a day, longest wait in workdays,
    average wait in the last ten)."""
    own = db.execute("SELECT SPOTS FROM ERGS WHERE ERG = ?", (erg,)).fetchone()
    if not own:
        raise SystemExit(f"STOP: there is no Erg {erg}. These are: "
                         + ", ".join(e for (e,) in db.execute("SELECT ERG FROM ERGS ORDER BY ERG")))
    spots = spots or own[0]
    days = generate_orf.Calendar(dt.date(2025, 1, 1), dt.date(2025, 12, 31)).days
    index = {d.isoformat(): i for i, d in enumerate(days)}
    jobs = [(float(index[began]), minutes / 60) for part, began, minutes in db.execute(
        "SELECT b.PART, (SELECT MIN(DAY) FROM MOVES m WHERE m.RUN = r.RUN AND m.KIND = 'USED'), SUM(s.MINUTES) FROM RUNS r "
        "JOIN BOMS b ON b.BOM = r.BOM JOIN RUN_STEPS s ON s.RUN = r.RUN JOIN BOM_STEPS w ON w.BOM = r.BOM AND w.STEP = s.STEP "
        "WHERE w.ERG = ? AND s.DONE_DAY IS NOT NULL GROUP BY r.RUN, b.PART", (erg,)) if not (without_sleds and part in (co.SLED_HULL, co.SLED))]
    waits = turns(jobs, spots, hours)
    need = 100 * sum(h for _d, h in jobs) / (spots * hours * len(days))
    return len(jobs), spots, need, sum(w > 1 for w in waits), max(waits), sum(waits[-10:]) / len(waits[-10:])


def turns(jobs, spots, hours):
    """First come, first served: how many workdays each (day it is ready, hours of work) waits for a free spot."""
    free, waits = [0.0] * spots, []         # the moment each spot is free again, in workdays
    for ready, work in sorted(jobs):
        spot = free.index(min(free))
        begins = max(ready, free[spot])
        waits.append(begins - ready)
        free[spot] = begins + work / hours
    return waits


# ------------------------------------------------------------ the screen
def show(db, listed):
    names = dict(db.execute("SELECT PART, NAME FROM PARTS"))
    print(f"{'Erg':12}{'spots':>6}{'whole year':>12}{'fullest month':>16}")
    for erg, spots, whole, month, top in fullness(db)[:6]:
        print(f"{erg:12}{spots:>6}{whole:>11.0f}%{top:>8.0f}% {month}")
    late, boats = summary(db)
    print(f"\nBoat orders sent: {boats}. Sent after the day the customer asked for: {len(late)}.")
    print(f"{'waited for':28}{'Medford':>9}{'Portland':>10}{'days late, added up':>21}")
    for cause in (HULL, PART, CREDIT, GOODS, OTHER):
        n = Counter(CITY[o["plant"]] for o in late if o["cause"] == cause)
        print(f"{cause:28}{n['Medford']:>9}{n['Portland']:>10}"
              f"{sum(o['late'] for o in late if o['cause'] == cause):>21}")
    shelf = Shelf(db)
    print("\nFewest hulls on the shelf at the end of a day:")
    for hull, plant in ((co.DRIFT_HULL, co.MEDFORD), (co.LAKE_HULL, co.MEDFORD), (co.SKIFF_HULL, co.PORTLAND),
                        (co.SLED_HULL, co.PORTLAND)):
        n, day = shelf.lowest(hull, plant)
        print(f"  {CITY[plant]:9} {names[hull]:31}{n:>4.0f}  first on {day}")
    if listed:
        print(f"\n{'order':>6} {'boat':10}{'wanted':12}{'sent':12}{'days late':>9}  waited for")
        for o in late:
            print(f"{int(o['order']):>6} {o['boat']:10}{o['wanted']:12}{o['sent']:12}{o['late']:>9}  {o['cause']}"
                  + (f": {', '.join(names[m] for m in o['missing'])}" if o["missing"] else ""))


def main() -> int:
    ap = argparse.ArgumentParser(description="Who holds up the boats?")
    ap.add_argument("--list", action="store_true", help="show every late order")
    ap.add_argument("--forecast", action="store_true", help="show what the shop expected to sell, beside what customers wanted")
    ap.add_argument("--more-hulls", type=int, default=0, metavar="N",
                    help="start the year with N more drift boat hulls and N more lake boat hulls in Medford")
    ap.add_argument("--seed", type=int, metavar="N", help="another year, with other customers and other chance events")
    ap.add_argument("--queue", metavar="ERG", help="work out how long jobs would wait for a free spot in this Erg, such as POR-WELD")
    ap.add_argument("--without-sleds", action="store_true", help="with --queue: leave out the jet sleds and their hulls")
    ap.add_argument("--spots", type=int, metavar="N", help="with --queue: N spots instead of the Erg's own, each with its own worker")
    ap.add_argument("--hours", type=float, default=8.0, metavar="H", help="with --queue: hours a day that each spot works")
    a = ap.parse_args()
    if a.more_hulls < 0 or (a.spots is not None and a.spots < 1) or not 0 < a.hours <= 24:
        ap.error("--more-hulls can't be negative; --spots needs 1 or more; --hours needs more than 0, up to 24")
    if not a.queue and (a.without_sleds or a.spots or a.hours != 8):
        ap.error("--without-sleds, --spots and --hours need --queue")
    with year_database(a.more_hulls, a.seed) as db:
        if a.queue:
            jobs, spots, need, waited, longest, end = queue_for(db, a.queue, a.spots, a.hours, a.without_sleds)
            print(f"{a.queue}: {jobs} jobs, {spots} spot(s), {a.hours:g} hours a day")
            print(f"  hours needed, of the hours open: {need:.0f}%")
            print(f"  jobs that wait more than a day:  {waited}")
            print(f"  longest wait for a spot:         {longest:.1f} workdays")
            print(f"  average wait, last ten jobs:     {end:.1f} workdays")
        elif a.forecast:
            show_forecast(db)
        else:
            if a.more_hulls:
                cost = sum(db.execute("SELECT COST FROM STOCK WHERE PART = ? AND PLANT = ?", (hull, co.MEDFORD)).fetchone()[0]
                           for hull in MEDFORD_HULLS)
                print(f"{2 * a.more_hulls} more Medford hulls on the shelf on January 1. They cost {a.more_hulls * cost:,.2f} to make.\n")
            show(db, a.list)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
