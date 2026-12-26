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
import orf_company as co  # noqa: E402  (also puts the kit on the path)
from company_kit.bom import Bom, used_in  # noqa: E402


def main() -> int:
    if len(sys.argv) < 4 or sys.argv[2] not in ("cost", "need", "used"):
        print(__doc__)
        return 2
    conn = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
    ask, part = sys.argv[2], sys.argv[3]
    known = {m: (text, unit) for m, text, unit in conn.execute("SELECT PART, NAME, UNIT FROM PARTS")}
    if part not in known:
        print(f"No part {part}. The parts are in PARTS, and in BUILD_SHEETS.md.")
        return 2
    bom = Bom.of(conn, part, co)
    if ask == "used":
        rows = used_in(conn, part, co)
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
