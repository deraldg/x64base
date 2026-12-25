#!/usr/bin/env python3
"""Write BUILD_SHEETS.md: for each boat, its parts, what is on the shelf, and its build steps with where each is done.

    python -I orf_sheets.py            write it
    python -I orf_sheets.py --check    say if it is out of date

Everything comes from orf_company.py. The database has the same facts: parts in STPO, steps in PLPO, places in CRHD,
opening stock in MATDOC (movement type 561).
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402

OUT = Path(__file__).resolve().parents[1] / "BUILD_SHEETS.md"
PLACE = {(code, plant): text for code, plant, text, _cc in co.WORK_CENTERS}
TOWN = {plant: town for plant, _name, town, _state in co.PLANTS}
UNIT = {"EA": "each", "LB": "lb", "FT": "ft", "FT3": "cu ft", "GLL": "gallon"}


def text_of(m):
    return co.MADE[m][3] if m in co.MADE else co.BOUGHT[m][4]


def word(term):
    """Our word for an SAP production term, as a heading."""
    return co.WORDS[term][:1].upper() + co.WORDS[term][1:]


def number(q):
    return f"{q:g}"


def made_in(m, plant):
    """The plant that makes a part for a boat built in `plant`."""
    return plant if plant in co.MADE_AT[m] else co.MADE_AT[m][0]


def tree(m, plant, level=0, qty=1):
    """Every part of one boat, each under the part it goes into: (level, material, quantity, offcut %, where from)."""
    for part, q, scrap in co.MADE[m][5]:
        where = TOWN[made_in(part, plant)] if part in co.MADE else co.SUPPLIERS[co.BOUGHT[part][5]][0]
        yield level, part, q * qty, scrap, where
        if part in co.MADE:
            yield from tree(part, made_in(part, plant), level + 1, q * qty)


def steps(m, plant):
    """Every build step of one boat, the parts it needs first: (what is being made, where, step, hours)."""
    for part, q, _scrap in co.MADE[m][5]:
        if part in co.MADE:
            for made, where, text, hours in steps(part, made_in(part, plant)):
                yield made, where, text, hours * q
    for code, text, hours in co.MADE[m][6]:
        yield m, f"{PLACE[code, plant]}, {TOWN[plant]}", text, hours


def sheet(boat, plant):
    lines = [f"## {text_of(boat)} (`{boat}`), {TOWN[plant]}", "", f"### {word('bill of materials')} for one boat", "",
             "| Part | Number | Quantity | Unit | Offcuts | From |", "|---|---|---|---|---|---|"]
    for level, m, q, scrap, where in tree(boat, plant):
        unit = "each" if m in co.MADE else UNIT[co.BOUGHT[m][2]]
        lines.append(f"| {'-- ' * level}{text_of(m)} | `{m}` | {number(q)} | {unit} | {f'{scrap}%' if scrap else ''} | {where} |")
    lines += ["", f"### {word('routing')}", "", f"| {word('operation')} | {word('work center')} | Making | What is done | Hours |",
              "|---|---|---|---|---|"]
    total = 0
    for i, (made, where, text, hours) in enumerate(steps(boat, plant), 1):
        total += hours
        lines.append(f"| {i} | {where} | {text_of(made)} | {text} | {number(hours)} |")
    return lines + [f"| | | | **Total** | **{number(total)}** |", ""]


def page():
    lines = ["# Build sheets: parts, stock and build steps", "",
             "Written by `scripts/orf_sheets.py` from `scripts/orf_company.py`. Do not edit by hand. Quantities and hours are estimates.",
             "Parts marked `--` go into the part above them. The jet sled and the two wooden boats get their sheets in step 5.", "",
             "## Made parts on the shelf on January 1", "",
             "Hulls are welded at a steady pace all year. The others are made in batches when few are left.", "",
             "| Part | Plant | On the shelf | Batch | Make more below |", "|---|---|---|---|---|"]
    for (m, plant), n in co.OPENING_STOCK.items():
        lot, low = co.RUN_LOT.get((m, plant), ("", ""))
        lines.append(f"| {text_of(m)} | {TOWN[plant]} | {n} | {lot or ('one' if m in co.HULLS else 'by truck')} | {low} |")
    lines += ["", "Bought parts open with enough for the supplier's lead time and four more weeks, then are ordered once a week.", ""]
    for line in co.LINES.values():
        for boat in line["builds"]:
            lines += sheet(boat, line["plant"])
    return "\n".join(lines).rstrip() + "\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        current = OUT.exists() and OUT.read_text(encoding="utf-8") == page()
        print(f"{OUT.name}: {'up to date' if current else 'OUT OF DATE, run orf_sheets.py'}")
        raise SystemExit(0 if current else 1)
    OUT.write_text(page(), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
