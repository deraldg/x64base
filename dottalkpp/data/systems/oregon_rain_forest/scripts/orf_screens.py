#!/usr/bin/env python3
"""Oregon Rain Forest's screens: writes the data and the boat models that screens/index.html shows.

    python -I orf_screens.py                  write screens/data.js from the year's x64base tables, and screens/models.js
    python -I orf_screens.py --check          say if either is out of date
    python -I orf_screens.py --single FILE    also write everything as one HTML file, to send to someone
    add --engine <dottalkpp> to name the program that reads the tables; without it, the one datarun.ps1 put in dottalkpp/bin
    add --year <folder> to read another year; its folder must be under dottalkpp/data

It reads the company's x64base tables, so build them first (run_orf.ps1). SQLite is asked the same questions, and must give the same
answers. The page gets a saved copy of the year, not a live link.
Nobody's pay is exported: PAYRATES and PAYLINES are never read.
The models are the catalog's own (catalog/draw), thinned out for a browser. Making them needs numpy; --check does not,
because it compares a fingerprint of the catalog's drawing code and of this file.
"""
from __future__ import annotations

import base64
import hashlib
import json
import sys
from collections import defaultdict
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(BUNDLE / "scripts"))
sys.path.insert(0, str(BUNDLE / "catalog"))
sys.path.insert(0, str(BUNDLE.parent))
from company_kit import Problem, screens as kit  # noqa: E402
from company_kit.screens import num, short  # noqa: E402
from orf_books import LINES  # noqa: E402
from orf_schema import T  # noqa: E402

SCREENS, YEAR = BUNDLE / "screens", BUNDLE / "y2025"


# -- the year ---------------------------------------------------------------------------------------------------------
def year_data(source):
    y = kit.Year(source, LINES)
    day, rows = y.day, y.rows
    parts = {r["PART"]: dict(name=r["NAME"], kind=r["KIND"], family=r["FAMILY"], unit=r["UNIT"], lb=num(r["WEIGHT"])) for r in rows("SELECT * FROM PARTS ORDER BY PART")}
    customers = {r["CUSTOMER"]: r for r in rows("SELECT * FROM CUSTOMERS")}
    plants = {r["SALESORDER"]: r["PLANT"] for r in rows("SELECT SALESORDER, PLANT FROM ORDERS")}
    lines, shipped, deposits, invoices = defaultdict(list), {}, {}, {}
    for r in rows("SELECT * FROM ORDER_LINES ORDER BY SALESORDER, LINE"):
        lines[r["SALESORDER"]].append([r["PART"], num(r["QTY"]), num(r["QTY"] * r["PRICE"]), plants[r["SALESORDER"]]])
    for r in rows("SELECT DISTINCT SALESORDER, DAY FROM MOVES WHERE KIND = 'SHIPPED'"):
        if r["SALESORDER"] in shipped:
            raise Problem(f"order {r['SALESORDER']} left on more than one day; the screens show one")
        shipped[r["SALESORDER"]] = day(r["DAY"])
    for r in rows("SELECT l.SALESORDER, e.DAY, l.AMOUNT FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY "
                  "WHERE l.ACCOUNT = '212000' AND (e.KIND = 'RECEIVED' OR e.KIND = 'OPENING') ORDER BY l.ENTRY, l.LINE"):
        d = deposits.setdefault(r["SALESORDER"], [day(r["DAY"]), 0])
        d[1] = num(d[1] - r["AMOUNT"])
    booked = {r["ENTRY"]: day(r["DAY"]) for r in rows("SELECT ENTRY, DAY FROM ENTRIES")}
    for r in rows("SELECT l.SALESORDER, e.DAY, l.AMOUNT, l.SETTLED_BY FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY WHERE l.ACCOUNT = '121000' AND e.KIND = 'INVOICE'"):
        if r["SALESORDER"] in invoices:
            raise Problem(f"order {r['SALESORDER']} has more than one invoice; the screens show one")
        invoices[r["SALESORDER"]] = [day(r["DAY"]), num(r["AMOUNT"]), booked.get(r["SETTLED_BY"])]
    orders = []
    outlets = {r["OUTLET"]: r for r in rows("SELECT * FROM OUTLETS")}
    for r in rows("SELECT * FROM ORDERS ORDER BY SALESORDER"):
        c, u, k = customers[r["CUSTOMER"]], outlets[r["OUTLET"]], r["SALESORDER"]
        orders.append(dict(id=short(k), who=c["NAME"], town=f"{c['CITY']}, {c['STATE']}", ordered=day(r["DAY"]), office=u["NAME"],
                           channel=u["CHANNEL"], wanted=day(r["WANTED"]), net=num(r["SHIPPING"] + sum(x[2] for x in lines[k])), shipping=num(r["SHIPPING"]), credit=r["CREDIT"],
                           limit=None if c["CREDITLIMIT"] is None else num(c["CREDITLIMIT"]), lines=lines[k], left=shipped.get(k), deposit=deposits.get(k), invoice=invoices.get(k)))

    boms = {r["BOM"]: r for r in rows("SELECT * FROM BOMS ORDER BY BOM")}
    steps, takes = defaultdict(list), defaultdict(list)
    for r in rows("SELECT * FROM BOM_STEPS ORDER BY BOM, STEP"):
        steps[r["BOM"]].append(dict(erg=r["ERG"], work=r["WORK"], minutes=num(r["MINUTES"]), makes=r["MAKES"]))
    for r in rows("SELECT * FROM BOM_LINES ORDER BY BOM, LINE"):
        takes[r["BOM"]].append([r["PART"], num(r["QTY"]), r["STEP"]])
    recipes = {b: dict(part=r["PART"], plant=r["PLANT"], steps=steps[b], takes=takes[b]) for b, r in boms.items()}

    first, built = {}, {}
    for r in rows("SELECT RUN, KIND, MIN(DAY) AS FIRST_DAY, MAX(DAY) AS LAST_DAY FROM MOVES WHERE RUN IS NOT NULL GROUP BY RUN, KIND"):
        if r["KIND"] == "USED":
            first[r["RUN"]] = day(r["FIRST_DAY"])
        elif r["KIND"] == "BUILT":
            built[r["RUN"]] = day(r["LAST_DAY"])
    crew, minutes, on = defaultdict(lambda: defaultdict(list)), defaultdict(dict), defaultdict(dict)
    for r in rows("SELECT * FROM RUN_CREW ORDER BY RUN, STEP, PERSON"):
        crew[r["RUN"]][r["STEP"]].append(r["PERSON"])
    for r in rows("SELECT RUN, STEP, MINUTES, DONE_DAY FROM RUN_STEPS WHERE DONE_DAY IS NOT NULL"):
        minutes[r["RUN"]][r["STEP"]] = num(r["MINUTES"])
        on[r["RUN"]][r["STEP"]] = day(r["DONE_DAY"])
    hull = {r["RUN"]: r["HULL"] for r in rows("SELECT * FROM HULLS")}
    runs = []
    for r in rows("SELECT * FROM RUNS ORDER BY RUN"):
        k, n = r["RUN"], len(steps[r["BOM"]])
        order = short(r["SALESORDER"]) if r["SALESORDER"] else None
        runs.append(dict(id=short(k), bom=r["BOM"], qty=num(r["QTY"]), opened=day(r["OPENED"]), planned=day(r["START_DAY"]), due=day(r["DUE_DAY"]),
                         order=order, began=first.get(k), done=built.get(k), hull=hull.get(k),
                         crew=[crew[k].get(i, []) for i in range(1, n + 1)], minutes=[minutes[k].get(i) for i in range(1, n + 1)]))
        if len(set(on[k].values())) > 1:        # its steps were reported one by one, not all on the last day
            runs[-1]["on"] = [on[k].get(i) for i in range(1, n + 1)]

    return dict(year=y.year, days=y.days, parts=parts, orders=orders, recipes=recipes, runs=runs, shelf=y.shelf(), purchases=y.purchases(), books=y.books(), ergs=y.ergs(), people=y.people(), read=y.read())


# -- the models -------------------------------------------------------------------------------------------------------
GROUPS = ["shell", "frame", "guard", "floor", "seat", "bench", "fit", "console", "oars", "anchor", "motor", "extra"]


def load_drawing():
    global np, boats, gear, MATERIALS, Model
    try:
        import numpy as np
    except ImportError:
        raise Problem("the models need numpy: python -m pip install numpy") from None
    from draw import boats, gear
    from company_kit.pictures.render import MATERIALS
    from company_kit.pictures.shapes import Model


def drawing_print():
    """A fingerprint of everything that decides what the models look like. Line endings do not count."""
    kit, draw = BUNDLE.parent / "company_kit" / "pictures", BUNDLE / "catalog" / "draw"
    text = b"".join(p.read_bytes() for p in (kit / "shapes.py", draw / "boats.py", draw / "gear.py", kit / "render.py", Path(__file__)))
    return hashlib.sha256(text.replace(b"\r\n", b"\n")).hexdigest()


def tagged(make, group):
    """Whatever this makes carries the name of its group in its material, so it can be found again inside a whole boat."""
    def made(*a, **k):
        m = make(*a, **k)
        m.patches = [(p, x if "|" in x else f"{x}|{group}", y if "|" in y else f"{y}|{group}") for p, x, y in m.patches]
        return m
    return made


def with_groups(make):
    """Build one of the catalog's boats with every piece tagged. Puts the catalog's own functions back afterwards."""
    marks = [(boats.Hull, "shell", "shell"), (boats.Hull, "rails", "frame"), (boats.Hull, "ribs", "frame"), (boats.Hull, "floor", "floor"), (boats.Hull, "bench", "bench"),
             (boats, "bow_deck", "floor"), (boats, "cushion_seat", "bench"), (boats, "oarlock", "fit"), (boats, "cleat", "fit"), (boats, "console", "console"),
             (boats, "oar", "oars"), (boats, "outboard", "motor"), (boats, "pulley", "anchor"), (boats, "pyramid_anchor", "anchor")]
    kept = [(where, name, getattr(where, name)) for where, name, _g in marks]
    try:
        for where, name, group in marks:
            setattr(where, name, tagged(getattr(where, name), group))
        return make()
    finally:
        for where, name, was in kept:
            setattr(where, name, was)


def loose(p, mat, boat):
    """The group of a piece the boat adds by itself, from what it is made of and where it sits."""
    x = p[..., 0].mean()
    if boat == "DB16":
        if mat == "rope" and x > 1.5 or mat == "alu" and x < 2.8 or mat == "alu_rail" and 2 < x < 2.5:
            return "seat"
        if mat in ("alu", "alu_rail") and x > 2.95:
            return "bench"
        if mat == "alu_rail" and x > 2.5:
            return "fit"
        if x < 0.8:
            return "anchor"
    if boat == "BS17" and mat == "steel":
        return "fit"
    if boat == "JS18":
        return {"alu_rail": "frame", "alu": "bench"}.get(mat) or ("fit" if x < 1 else "floor")      # diamond plate: the tank box, the bow deck
    if boat == "DE14":
        return "frame" if mat == "oak" else "fit"
    if boat == "SD20":
        return {"oak": "frame", "teal": "fit"}.get(mat, "motor")                                    # the painted band; the fuel tank
    raise Problem(f"{boat}: no group for a piece of {mat} at x={x:.2f}; the catalog's model has changed")


def flat_sheet(p):
    """Where each point of a hull panel lies before it is bent: the same panel, unrolled on the floor."""
    q = np.array(p)
    side = np.sign(p[..., 1].mean()) if abs(p[..., 1].mean()) > 1e-6 else 0
    if side:                                                        # a side: laid next to the bottom, bottom edge inward
        if p[:, 0, 2].mean() > p[:, -1, 2].mean():
            return flat_sheet(p[:, ::-1])[:, ::-1]
        up = np.concatenate([np.zeros((len(p), 1)), np.cumsum(np.linalg.norm(np.diff(p, axis=1), axis=2), 1)], 1)
        q[..., 1] = side * (1.05 + up)
    elif np.ptp(p[..., 0]) < 0.4:                                    # the stern, laid down behind
        q[..., 0] = -0.35 - (p[..., 2] - p[..., 2].min())
    q[..., 2] = 0.012
    return q


def thin(p, along, around):
    """The same surface with fewer points. The edges stay where they are."""
    def pick(n, most):
        return np.arange(n) if n <= most else np.unique(np.linspace(0, n - 1, most).round().astype(int))
    return p[pick(p.shape[0], along)][:, pick(p.shape[1], around)]


def pack(model, group_of, along, around, smallest):
    mats = list(MATERIALS)
    seen, order, tris = {}, [], []
    for p, a, b in model.patches:
        mat, inner = a.split("|")[0], b.split("|")[0]
        group = GROUPS.index(a.split("|")[1] if "|" in a else group_of(p, mat))
        if mat == "rubber" and GROUPS[group] == "frame":
            group = GROUPS.index("guard")
        if np.linalg.norm(np.ptp(p.reshape(-1, 3), 0)) < smallest:
            continue
        p = thin(p, along, around)
        lay = {tuple(k): v for k, v in zip(p.reshape(-1, 3).round(5).tolist(), flat_sheet(p).reshape(-1, 3))} if GROUPS[group] == "shell" else None
        one = Model().grid(p, mat, inner)
        try:
            corners, normals, _o, _i = one.triangles()
        except ValueError:
            continue
        for v, n in zip(corners.reshape(-1, 3), normals.reshape(-1, 3)):
            f = lay[tuple(v.round(5).tolist())] if lay else v
            key = (*np.round(v * 1000).astype(int), *np.round(n * 127).astype(int), mats.index(mat), mats.index(inner), group, *np.round(f * 1000).astype(int))
            if key not in seen:
                seen[key] = len(order)
                order.append(key)
            tris.append(seen[key])
    if len(order) > 65535:
        raise Problem("a model has more points than a browser index can count")
    k = np.array(order)

    def text(x, kind):
        return base64.b64encode(np.ascontiguousarray(x).astype(kind).tobytes()).decode()
    lay = k[:, 9:] if (k[:, 8] == 0).any() else None
    shell = int((k[:, 8] == 0).sum())
    if lay is not None and not (k[:shell, 8] == 0).all():
        raise Problem("the hull's panels must come first in the model")
    return dict(points=len(k), at=text(k[:, :3], "<i2"), facing=text(k[:, 3:6], "i1"), look=text(k[:, 6:9], "u1"), corners=text(np.array(tris), "<u2"),
                shell=shell, flat=text(k[:shell, 9:], "<i2") if shell else "")


def models():
    load_drawing()
    out = {}
    whole = {"DB16": boats.drift_boat, "LB14": boats.lake_boat, "BS17": boats.bay_skiff,
             "JS18": boats.jet_sled, "DE14": boats.double_ender, "SD20": boats.surf_dory}
    for name, make in whole.items():
        m = with_groups(make)
        out[name] = pack(m, lambda p, mat, name=name: loose(p, mat, name), 40, 13, 0.0)
        out[name + "-far"] = pack(m, lambda p, mat, name=name: loose(p, mat, name), 14, 7, 0.12)
    puller = gear.crab_puller()
    puller.patches = [x for x in puller.patches if x[1] not in ("rope", "orange", "rubber")]
    FT = boats.FT
    things = {"OP-SEAT-BOX": gear.box_seat(), "OP-FISH-BOX": gear.fish_box(), "OP-CRAB-PULL": puller, "TG-TRL-DB16": boats.trailer(19 * FT, 1.45),
              "TG-TRL-LB14": boats.trailer(17 * FT, 1.40, r=.26), "TG-TRL-BS17": boats.trailer(21 * FT, 1.70, rollers=True, r=.33),
              "TG-TRL-JS18": boats.trailer(22 * FT, 1.85, r=.33)}
    for name, m in things.items():
        out[name] = pack(m, lambda p, mat: "extra", 20, 13, 0.02)
    look = [[*(round(float(c), 3) for c in color), metal, rough] for color, metal, rough, _pattern in MATERIALS.values()]
    return dict(groups=GROUPS, materials=look, coat=list(MATERIALS).index("coat"), bare=list(MATERIALS).index("alu_in"), meshes=out)


# -- files ------------------------------------------------------------------------------------------------------------
def old_models():
    """The models are not drawn again for a check: models.js carries the fingerprint of the code that drew them."""
    file = SCREENS / "models.js"
    return [] if file.exists() and drawing_print() in file.read_text(encoding="utf-8")[:400] else ["models.js"]


def pictures():
    small = {p.stem: kit.data_url(p, "image/jpeg") for p in sorted((BUNDLE / "catalog" / "images").glob("*.jpg")) if p.stat().st_size < 120_000}
    return f"<script>window.ORF_PICTURES = {json.dumps(small)};</script>\n"


if __name__ == "__main__":
    sys.exit(kit.main(__doc__, YEAR, T, SCREENS, "orf_screens.py", lambda source: {"data.js": kit.script("ORF", year_data(source), "the x64base tables in y2025/dbf", "orf_screens.py")}, old_models,
                      lambda: {"models.js": kit.script("ORF_MODELS", models(), f"the catalog's models, {drawing_print()}", "orf_screens.py", lines=False)}, pictures))
