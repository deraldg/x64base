#!/usr/bin/env python3
"""Write BUILD_SHEETS.md: the Ergs, what is on the shelf, and each boat's parts and steps.

    python -I orf_sheets.py            write it
    python -I orf_sheets.py --check    say if it is out of date

Everything comes from orf_company.py. The database has the same facts: Ergs in ERGS, parts in BOM_LINES, steps
in BOM_STEPS, opening stock in MOVES (kind OPENING).
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402

OUT = Path(__file__).resolve().parents[1] / "BUILD_SHEETS.md"
TOWN = {plant: town for plant, _name, town, _state in co.PLANTS}
UNIT = {"EA": "each", "LB": "lb", "FT": "ft", "FT3": "cu ft", "GLL": "gallon", "SHT": "sheet", "BF": "board foot"}


def text_of(m):
    return co.MADE[m][2] if m in co.MADE else co.BOUGHT[m][4]


def number(q):
    return f"{q:g}"


def made_in(m, plant):
    """The plant that makes a part for a boat built in `plant`."""
    return plant if plant in co.MADE_AT[m] else co.MADE_AT[m][0]


def tree(m, plant, level=0, qty=1):
    """Every part of one boat, each under the part it goes into: (level, material, quantity, offcut %, where from)."""
    for part, q, scrap in co.MADE[m][4]:
        where = TOWN[made_in(part, plant)] if part in co.MADE else co.SUPPLIERS[co.BOUGHT[part][5]][0]
        yield level, part, q * qty, scrap, where
        if part in co.MADE:
            yield from tree(part, made_in(part, plant), level + 1, q * qty)


def uses(part, q, scrap):
    unit = "" if part in co.MADE or co.BOUGHT[part][2] == "EA" else UNIT[co.BOUGHT[part][2]] + " "
    name = text_of(part)
    return f"{number(q)} {unit}{name[0].lower() + name[1:]}" + (f" (+{scrap}%)" if scrap else "")


def jobs(m, plant, feeds):
    """Every job one boat needs, those for its parts first: (Erg, takes in, process, hours, makes, feeds)."""
    for part, q, _scrap in co.MADE[m][4]:
        if part in co.MADE:
            into = co.erg_name(co.MADE[m][5][co.takes_at(m, part)][0], plant)
            for erg, inputs, text, hours, makes, then in jobs(part, made_in(part, plant), into):
                yield erg, inputs, text, hours * q, makes, then
    steps = co.MADE[m][5]
    for i, (code, text, hours) in enumerate(steps):
        inputs = [co.step_makes(m, i - 1)] if i else []
        inputs += [uses(part, q, scrap) for part, q, scrap in co.MADE[m][4] if co.takes_at(m, part) == i]
        yield (co.erg_name(code, plant), "; ".join(inputs), text, hours, co.step_makes(m, i),
               co.erg_name(steps[i + 1][0], plant) if i + 1 < len(steps) else feeds)


def sheet(boat, plant):
    lines = [f"## {text_of(boat)} (`{boat}`), {TOWN[plant]}", "", "### Bill of materials for one boat", "",
             "| Part | Number | Quantity | Unit | Offcuts | From |", "|---|---|---|---|---|---|"]
    for level, m, q, scrap, where in tree(boat, plant):
        unit = "each" if m in co.MADE else UNIT[co.BOUGHT[m][2]]
        lines.append(f"| {'-- ' * level}{text_of(m)} | `{m}` | {number(q)} | {unit} | {f'{scrap}%' if scrap else ''} | {where} |")
    lines += ["", "### From Erg to Erg", "", "Amounts taken in are for one hull, seat or boat; hours are for the whole boat.", "",
              "| Step | Erg | Takes in | Process | Hours | Makes | Feeds |", "|---|---|---|---|---|---|---|"]
    total = 0
    for i, (erg, inputs, text, hours, makes, then) in enumerate(jobs(boat, plant, "Customer"), 1):
        total += hours
        lines.append(f"| {i} | {erg} | {inputs} | {text} | {number(hours)} | {makes} | {then} |")
    return lines + [f"| | | | **Total** | **{number(total)}** | | |", ""]


def page():
    lines = ["# Build sheets: Ergs, parts, stock and build steps", "",
             "Written by `scripts/orf_sheets.py` from `scripts/orf_company.py`. Do not edit by hand. Quantities and hours are estimates.",
             "",
             "## The Ergs", "",
             "An Erg is what SAP calls a work center: a place where a crew turns inputs into an output, and that output is what",
             "the next Erg takes in. Every Erg has the same parts. Hours open are for one day, and spots are jobs it can hold at once.", "",
             "| Erg | Place | Skill | Main tools | Spots | Hours open | Answers for it |", "|---|---|---|---|---|---|---|"]
    for code, plant, text, cc in co.WORK_CENTERS:
        _kind, skill, tools = co.ERG_KINDS[code]
        lines.append(f"| {co.erg_name(code, plant)} | {text}, {TOWN[plant]} | {skill} | {tools} | {co.ERG_SPOTS.get((code, plant), 1)} | "
                     f"{number(co.ERG_HOURS)} | {co.COST_CENTERS[cc][1]} |")
    lines += ["", f"An hour of work costs ${co.LABOR_RATE:.0f} at every Erg.", "", "## Made parts on the shelf on January 1", "",
             "Hulls are welded at a steady pace all year. The others are made in batches when few are left.",
              "A wooden boat has no hull on the shelf: it is built for its order, from the first cut.", "",
             "| Part | Plant | On the shelf | Batch | Make more below |", "|---|---|---|---|---|"]
    for (m, plant), n in co.OPENING_STOCK.items():
        lot, low = co.RUN_LOT.get((m, plant), ("", ""))
        lines.append(f"| {text_of(m)} | {TOWN[plant]} | {n} | {lot or ('one' if m in co.HULLS else 'by truck')} | {low} |")
    lines += ["", "Bought parts open with enough for the supplier's lead time and four more weeks, then are ordered once a week.",
              "Wood and its fittings are bought for one boat at a time, when its run is opened.", ""]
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
