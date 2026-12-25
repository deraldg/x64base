#!/usr/bin/env python3
"""The BOM as an object: ask it what a boat costs, what it weighs, what to make and buy for ten of them.

    python -I orf_bom.py <sqlite file> cost FG-DB16           cost and weight, line by line
    python -I orf_bom.py <sqlite file> need FG-DB16 10        what to make and buy for 10, after what is on the shelf
    python -I orf_bom.py <sqlite file> used RM-AL-PLATE       everything a part goes into

A BOM is what one thing is made of (BOM_LINES) and the chain of Ergs that makes it (BOM_STEPS). Each line names the
step that takes it in, so an Erg's inputs are read from the BOM and never stored twice. A line can have a BOM too.
"""
from __future__ import annotations

import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402

USED_UP = ("RM-WELD-GAS",)      # needed for the job, but not in the boat when it leaves


class Bom:
    """One row of BOMS, with its lines and steps."""

    def __init__(self, conn, bom):
        self.conn, self.bom = conn, bom
        self.part, self.plant, self.version, self.from_day = conn.execute(
            "SELECT PART, PLANT, VERSION, FROM_DAY FROM BOMS WHERE BOM = ?", (bom,)).fetchone()
        self.lines = conn.execute("SELECT PART, QTY, OFFCUT, STEP FROM BOM_LINES WHERE BOM = ? ORDER BY LINE", (bom,)).fetchall()
        self.steps = conn.execute("SELECT STEP, ERG, WORK, MINUTES, MAKES FROM BOM_STEPS WHERE BOM = ? ORDER BY STEP",
                                  (bom,)).fetchall()

    @classmethod
    def of(cls, conn, part, plant=None):
        """The newest version for a part, made in this plant if it can be. None for a part we buy."""
        row = conn.execute("SELECT BOM FROM BOMS WHERE PART = ? ORDER BY PLANT <> COALESCE(?, PLANT), VERSION DESC LIMIT 1",
                           (part, plant)).fetchone()
        return cls(conn, row[0]) if row else None

    def cost(self):
        """Parts with offcuts, plus labor. Made parts are costed from their own BOMs."""
        return round(sum(c for _part, _qty, c in self.line_costs()) + self.labor(), 2)

    def labor(self):
        return sum(step[3] for step in self.steps) / 60 * co.LABOR_RATE

    def line_costs(self):
        for part, qty, offcut, _step in self.lines:
            made = Bom.of(self.conn, part, self.plant)
            each = made.cost() if made else self.conn.execute(
                "SELECT 1.0 * STPRS / PEINH FROM MBEW WHERE MATNR = ? AND BWKEY = ?", (part, self.plant)).fetchone()[0]
            yield part, qty, round(qty * (1 + offcut / 100) * each, 2)

    def weight(self):
        """Pounds in the finished thing: offcuts and gas are left behind in the shop."""
        total = 0.0
        for part, qty, _offcut, _step in self.lines:
            made = Bom.of(self.conn, part, self.plant)
            if part not in USED_UP:
                total += qty * (made.weight() if made else self.conn.execute(
                    "SELECT NTGEW FROM MARA WHERE MATNR = ?", (part,)).fetchone()[0])
        return total

    def need(self, count, shelf=None, out=None):
        """What `count` more of this take, using the shelf first: {(part, plant): [needed, from the shelf, short, make or buy]}."""
        if shelf is None:
            shelf = {(m, w): q for m, w, q in self.conn.execute("SELECT MATNR, WERKS, SUM(LABST) FROM MARD GROUP BY 1, 2")}
        out = {} if out is None else out
        for part, qty, offcut, _step in self.lines:
            made, key = Bom.of(self.conn, part, self.plant), (part, self.plant)
            wanted = count * qty * (1 + offcut / 100)
            taken = min(wanted, max(shelf.get(key, 0), 0))
            shelf[key] = shelf.get(key, 0) - taken
            row = out.setdefault(key, [0, 0, 0, "make" if made else "buy"])
            for i, q in enumerate((wanted, taken, wanted - taken)):
                row[i] += q
            if made and wanted > taken:
                made.need(wanted - taken, shelf, out)
        return out


def used_in(conn, part, qty=1.0):
    """Every BOM a part goes into, up to the boats: (level, thing made, plant, how much of the part is in one)."""
    def climb(what, plant, q, level):
        for bom, into, into_plant, n in conn.execute("SELECT b.BOM, b.PART, b.PLANT, l.QTY FROM BOM_LINES l JOIN BOMS b USING (BOM) "
                                                     "WHERE l.PART = ? ORDER BY b.PART, b.PLANT", (what,)).fetchall():
            maker = Bom.of(conn, what, into_plant)
            if plant is None or maker.plant == plant:
                yield level, into, into_plant, q * n
                yield from climb(into, into_plant, q * n, level + 1)
    return list(climb(part, None, qty, 0))


def main() -> int:
    if len(sys.argv) < 4 or sys.argv[2] not in ("cost", "need", "used"):
        print(__doc__)
        return 2
    conn = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
    ask, part = sys.argv[2], sys.argv[3]
    known = {m: (text, unit) for m, text, unit in conn.execute("SELECT MATNR, MAKTX, MEINS FROM MAKT JOIN MARA USING (MATNR)")}
    if part not in known:
        print(f"No part {part}. The parts are in MARA, and in BUILD_SHEETS.md.")
        return 2
    bom = Bom.of(conn, part)
    if ask == "used":
        rows = used_in(conn, part)
        for level, into, plant, q in rows:
            print(f"{'  ' * level}{known[into][0]} ({into}, plant {plant}): {q:g} {known[part][1]}")
        print(f"{known[part][0]}: {'in nothing we make' if not rows else 'net amounts, without offcuts'}")
    elif bom is None:
        print(f"{known[part][0]} is bought, so it has no BOM.")
    elif ask == "cost":
        for p, q, c in bom.line_costs():
            print(f"{c:>10,.2f}  {q:g} {known[p][1]} {known[p][0]}")
        print(f"{bom.labor():>10,.2f}  Labor, {sum(s[3] for s in bom.steps) / 60:g} hours: {' -> '.join(s[1] for s in bom.steps)}")
        print(f"{bom.cost():>10,.2f}  {known[part][0]}, version {bom.version}, about {bom.weight():.0f} lb")
    else:
        count = float(sys.argv[4]) if len(sys.argv) > 4 else 1
        print(f"For {count:g} of {known[part][0]}. The shelf is what the year ends with; open orders and other runs are not counted.")
        for (p, plant), (wanted, taken, short, how) in bom.need(count).items():
            print(f"{how if short > 0.0005 else 'ok':<5}{short:>9,.1f}  of {wanted:,.1f} {known[p][1]} {known[p][0]}, plant {plant} "
                  f"({taken:,.1f} on the shelf)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
