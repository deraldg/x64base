"""The BOM as an object: ask it what a thing costs, what it weighs, what to make and buy for ten of them.

A BOM is what one thing is made of (BOM_LINES) and the chain of Ergs that makes it (BOM_STEPS). Each line names the
step that takes it in, so an Erg's inputs are read from the BOM and never stored twice. A line can have a BOM too.
"""
from __future__ import annotations


class Bom:
    """One row of BOMS, with its lines and steps."""

    def __init__(self, conn, bom, co):
        self.conn, self.bom, self.co = conn, bom, co
        self.part, self.plant, self.version, self.from_day = conn.execute(
            "SELECT PART, PLANT, VERSION, FROM_DAY FROM BOMS WHERE BOM = ?", (bom,)).fetchone()
        self.lines = conn.execute("SELECT PART, QTY, OFFCUT, STEP FROM BOM_LINES WHERE BOM = ? ORDER BY LINE", (bom,)).fetchall()
        self.steps = conn.execute("SELECT STEP, ERG, WORK, MINUTES, MAKES FROM BOM_STEPS WHERE BOM = ? ORDER BY STEP",
                                  (bom,)).fetchall()
        self.also = conn.execute("SELECT PART, QTY FROM ALSO_MADE WHERE BOM = ? ORDER BY LINE", (bom,)).fetchall() if co.ALSO_MAKES else []

    @classmethod
    def of(cls, conn, part, co, plant=None):
        """The newest version for a part, made in this plant if it can be. None for a part we buy."""
        row = conn.execute("SELECT BOM FROM BOMS WHERE PART = ? ORDER BY PLANT <> COALESCE(?, PLANT), VERSION DESC LIMIT 1",
                           (part, plant)).fetchone()
        return cls(conn, row[0], co) if row else None

    def cost(self):
        """Parts with offcuts, plus labor, less what the by-products carry. Made parts are costed from their own BOMs."""
        carried = sum(qty * self.conn.execute("SELECT 1.0 * COST / COST_PER FROM STOCK WHERE PART = ? AND PLANT = ?", (part, self.plant)).fetchone()[0] for part, qty in self.also)
        return round(sum(c for _part, _qty, c in self.line_costs()) + self.labor() - carried, 2)

    def labor(self):
        return sum(step[3] for step in self.steps) / 60 * self.co.LABOR_RATE

    def line_costs(self):
        for part, qty, offcut, _step in self.lines:
            made = Bom.of(self.conn, part, self.co, self.plant)
            each = made.cost() if made else self.conn.execute(
                "SELECT 1.0 * COST / COST_PER FROM STOCK WHERE PART = ? AND PLANT = ?", (part, self.plant)).fetchone()[0]
            yield part, qty, round(qty * (1 + offcut / 100) * each, 2)

    def weight(self):
        """Pounds in the finished thing: offcuts and gas are left behind in the shop, and by-products are counted on their own."""
        total = -sum(qty * self.conn.execute("SELECT WEIGHT FROM PARTS WHERE PART = ?", (part,)).fetchone()[0] for part, qty in self.also) if self.also else 0.0
        for part, qty, _offcut, _step in self.lines:
            made = Bom.of(self.conn, part, self.co, self.plant)
            if part not in self.co.USED_UP:
                total += qty * (made.weight() if made else self.conn.execute(
                    "SELECT WEIGHT FROM PARTS WHERE PART = ?", (part,)).fetchone()[0])
        return total

    def need(self, count, shelf=None, out=None):
        """What `count` more of this take, using the shelf first: {(part, plant): [needed, from the shelf, short, make or buy]}."""
        if shelf is None:
            shelf = {(m, w): q for m, w, q in self.conn.execute("SELECT PART, PLANT, ON_HAND FROM STOCK")}
        out = {} if out is None else out
        for part, qty, offcut, _step in self.lines:
            made, key = Bom.of(self.conn, part, self.co, self.plant), (part, self.plant)
            wanted = count * qty * (1 + offcut / 100)
            taken = min(wanted, max(shelf.get(key, 0), 0))
            shelf[key] = shelf.get(key, 0) - taken
            row = out.setdefault(key, [0, 0, 0, "make" if made else "buy"])
            for i, q in enumerate((wanted, taken, wanted - taken)):
                row[i] += q
            if made and wanted > taken:
                made.need(wanted - taken, shelf, out)
        return out


def used_in(conn, part, co, qty=1.0):
    """Every BOM a part goes into, up to the products: (level, thing made, plant, how much of the part is in one)."""
    def climb(what, plant, q, level):
        for bom, into, into_plant, n in conn.execute("SELECT b.BOM, b.PART, b.PLANT, l.QTY FROM BOM_LINES l JOIN BOMS b USING (BOM) "
                                                     "WHERE l.PART = ? ORDER BY b.PART, b.PLANT", (what,)).fetchall():
            maker = Bom.of(conn, what, co, into_plant)
            if plant is None or maker.plant == plant:
                yield level, into, into_plant, q * n
                yield from climb(into, into_plant, q * n, level + 1)
    return list(climb(part, None, qty, 0))
