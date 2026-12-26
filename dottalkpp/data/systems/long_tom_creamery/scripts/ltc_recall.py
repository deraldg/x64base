#!/usr/bin/env python3
"""One bad tub: the milk in it, the sister batches made from that milk, and every store that got a tub.

    python -I ltc_recall.py                         the recall in recall.dts, by x64base and by a plain count, compared
    python -I ltc_recall.py --batch 0000000750      another tub
    python -I ltc_recall.py --every                 every batch of yogurt in the year, one recall each
    python -I ltc_recall.py --page                  write ../RECALL.md
    add --engine <dottalkpp> on Linux

Run ltc_x64base.py first: it makes the year and builds its tables. The plain count reads the rows of the SQLite file one at a time and adds
them up in Python. It uses no join, no view and nothing of recall.dts, so the two can only agree if both are right, or wrong in the same way.
"""
from __future__ import annotations

import argparse
import re
import sqlite3
import sys
from collections import defaultdict
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import ltc_schema  # noqa: E402,F401  (puts the kit on the path)
from company_kit import x64base  # noqa: E402
from s4style_oracle import parse  # noqa: E402

YEAR, SCRIPT, PAGE = HERE.parent / "y2025", HERE / "recall.dts", HERE.parent / "RECALL.md"
PARTS = ["the tub", "the milk in it", "every batch to call back", "every store to call", "tubs a store already took off its shelf", "stores and tubs in all"]
TUB = re.compile(r"^VIEW ADD TUB AS .*BATCH = '(\d+)'$", re.M)


def rows(conn, table):
    cur = conn.execute(f"SELECT * FROM {table}")
    names = [d[0] for d in cur.description]
    return [dict(zip(names, r)) for r in cur]


class Year:
    """The year's rows, read once."""

    def __init__(self, conn):
        self.moves = rows(conn, "MOVES")
        self.batch = {b["BATCH"]: b for b in rows(conn, "BATCHES")}
        self.name = {p["PART"]: p["NAME"] for p in rows(conn, "PARTS")}
        self.result = {t["BATCH"]: t["RESULT"] for t in rows(conn, "TESTS")}
        self.customer = {c["CUSTOMER"]: c for c in rows(conn, "CUSTOMERS")}
        self.buyer = {o["SALESORDER"]: o["CUSTOMER"] for o in rows(conn, "ORDERS")}
        farm = {s["SUPPLIER"]: s["NAME"] for s in rows(conn, "SUPPLIERS")}
        self.farm = {p["PURCHASE"]: farm[p["SUPPLIER"]] for p in rows(conn, "PURCHASES")}
        self.credit = {c["CREDIT"]: c["SALESORDER"] for c in rows(conn, "CREDITS")}
        self.credit_lines = rows(conn, "CREDIT_LINES")

    def recall(self, tub):
        """The six answers of recall.dts, counted one row at a time."""
        run = {m["RUN"] for m in self.moves if m["KIND"] == "BUILT" and m["BATCH"] == tub}
        milk = {m["BATCH"] for m in self.moves if m["KIND"] == "USED" and m["PART"] == "RM-MILK" and m["RUN"] in run}
        runs = {m["RUN"] for m in self.moves if m["KIND"] == "USED" and m["BATCH"] in milk}
        recalled = {tub} | {m["BATCH"] for m in self.moves if m["KIND"] == "BUILT" and m["RUN"] in runs}
        came, here = {}, defaultdict(float)
        filled, sent, thrown, stores, taken_off = (defaultdict(float) for _ in range(5))
        for m in self.moves:
            b, qty = m["BATCH"], m["QTY"]
            if b in milk or b in recalled:
                here[b] += qty
            if b in milk and m["KIND"] in ("BOUGHT", "OPENING"):
                came[b] = (self.farm.get(m["PURCHASE"]), qty)
            if b in recalled:
                if qty > 0:
                    filled[b] += qty
                if m["KIND"] == "THROWN":
                    thrown[b] -= qty
                if m["KIND"] == "SHIPPED":
                    sent[b] -= qty
                    c = self.customer[self.buyer[m["SALESORDER"]]]
                    stores[c["CUSTOMER"], c["NAME"], c["CITY"], self.name[m["PART"]], b, m["DAY"]] -= qty
        for x in self.credit_lines:
            if x["BATCH"] in recalled:
                taken_off[self.buyer[self.credit[x["CREDIT"]]], x["BATCH"]] += x["QTY"]
        in_all = defaultdict(lambda: [set(), 0.0])
        for (customer, _name, _city, what, *_when), tubs in stores.items():
            in_all[what][0].add(customer)
            in_all[what][1] += tubs
        day = self.batch
        return [[(tub, day[tub]["MADE"], day[tub]["USE_BY"])],
                [(b, day[b]["MADE"], *came[b], here[b]) for b in sorted(milk)],
                [(b, self.name[day[b]["PART"]], day[b]["MADE"], day[b]["USE_BY"], self.result.get(b), filled[b], sent[b], thrown[b], here[b]) for b in sorted(recalled)],
                [(*key, tubs) for key, tubs in sorted(stores.items(), key=lambda s: (s[0][0], *s[0][4:]))],
                [(*key, tubs) for key, tubs in sorted(taken_off.items())],
                [(what, len(who), tubs) for what, (who, tubs) in sorted(in_all.items())]]


def plain(v):
    """One way to write a value, whichever side it came from: 20251222 for a day, 3 decimals for a number."""
    if v in (None, ".NULL.", "<UNMATCHED>"):      # x64base's words for a blank, and for no such row to join
        return ""
    v = str(v).strip()
    if re.fullmatch(r"\d{4}-\d\d-\d\d", v):
        return v.replace("-", "")
    if re.fullmatch(r"0\d{9}|\d{8}", v):
        return v
    try:
        return f"{float(v) + 0.0:.3f}"
    except ValueError:
        return v


def in_x64base(engine, tubs):
    """{tub: its six answers}, from recall.dts with only the number in its TUB line changed."""
    text = SCRIPT.read_text(encoding="utf-8")
    line = TUB.search(text)
    asks = re.findall(r"^SQLSEL .*$", text, re.M)
    out = [text[:text.index("ECHO ===")]]
    for tub in tubs:
        out += ["VIEW DROP TUB", line[0].replace(line[1], tub)]
        for i, ask in enumerate(asks):
            out += [f"ECHO =={tub} {i}", ask]
    script = YEAR / "scripts" / "recall_check.dts"
    script.write_text("\n".join(out) + "\nECHO ==END\n", encoding="ascii")
    got = parse(x64base.run(engine, script, YEAR / "proofs" / "recall_transcript.txt"))
    return {tub: [got.get(f"{tub} {i}", "no answer") for i in range(len(asks))] for tub in tubs}


def table(head, body):
    right = [any(isinstance(r[i], (int, float)) for r in body) for i in range(len(head))]
    show = [[f"{v:,.0f}" if isinstance(v, (int, float)) else v or "" for v in r] for r in body]
    return "\n".join(["| " + " | ".join(r) + " |" for r in [head, ["--:" if n else "---" for n in right], *show]])


def page(tub, answers):
    """RECALL.md: the same answers, as tables a person can add up."""
    (_, made, use_by), = answers[0]
    farms = sorted({r[2] for r in answers[1]})
    stores, kinds = len({r[0] for r in answers[3]}), len({r[1] for r in answers[2]})
    sent, here = "; ".join(f"{tubs:,.0f} x {what}" for what, _n, tubs in answers[5]), sum(r[8] for r in answers[2])
    its_name = next(r[1] for r in answers[2] if r[0] == tub)
    return f"""# One bad tub

Made by `scripts/ltc_recall.py --page`. Do not edit: run it again. Everything here is made up.

A customer brings one back: {its_name}. The number on it is **{tub}**: made {made}, good until {use_by}. Nobody knows yet what is wrong. It may be the milk, so everything made from that milk has to come back.

**To call back: {len(answers[2])} batches of {kinds} kind{"s" * (kinds > 1)}. {stores} stores got some: {sent}. Another {here:,.0f} are still at the creamery and must not leave.**

## Back to the milk

The number leads to one run, and the run names the milk that went into it. That milk came from {len(farms)} farm{"s" * (len(farms) > 1)}.

{table(["Milk batch", "Picked up", "Farm", "Pounds", "Still in the tank"], answers[1])}

## Forward to the sister batches

The same milk also went into other vats. The lab passed each batch marked PASSED. A passed test is no proof that nothing is wrong: it looks at a few tubs.

We stop there. These vats also used other milk, which went into other vats, and so on: followed to the end, one tub would call back every vat of the year.

{table(["Batch", "Yogurt", "Made", "Good until", "Lab", "Filled", "Sent", "Thrown out", "Still here"], answers[2])}

## Every store to call

{table(["Customer", "Name", "City", "Yogurt", "Batch", "Sent", "How many"], answers[3])}

""" + (table(["Customer", "Batch", "Tubs a store already took off its shelf"], answers[4]) if answers[4] else "No store has taken any of these tubs off its shelf yet.") + """

## Count it yourself

Every line above comes from `MOVES`, where each row is one thing that happened to one batch. Take a pencil:

1. Find the row that says the tub's batch was BUILT. Write down its run.
2. Find the rows where that run USED milk. Write down their batches.
3. Find every row that USED one of those milk batches. Write down the runs.
4. Find what those runs BUILT. These are the batches to call back.
5. Find the rows where one of them was SHIPPED. Each has an order, and the order has the store.
6. For each batch: filled = sent + thrown out + still here. If not, a tub is missing.

`scripts/recall.dts` does the same in x64base: three views, then six questions. To follow another tub, change one number.
"""


def same(one, other):
    return isinstance(one, list) and [[plain(v) for v in r] for r in one] == [[plain(v) for v in r] for r in other]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--engine", default=x64base.DATARUN, help="a dottalkpp program; without it, datarun.ps1")
    ap.add_argument("--batch", help="the number on the tub")
    ap.add_argument("--every", action="store_true", help="one recall for every batch of yogurt")
    ap.add_argument("--page", action="store_true", help="write RECALL.md")
    a = ap.parse_args()
    conn = sqlite3.connect(YEAR / "sqlite" / "s4style_erp.sqlite")
    year = Year(conn)
    conn.close()
    yogurt = [b for b, row in year.batch.items() if row["PART"].startswith("FG-")]
    tub = a.batch or TUB.search(SCRIPT.read_text(encoding="utf-8"))[1]
    if tub not in yogurt:
        print(f"No batch of yogurt has the number {tub}.")
        return 1
    tubs = yogurt if a.every else [tub]
    got, wrong = in_x64base(a.engine, tubs), 0
    for one in tubs:
        for name, x64, hand in zip(PARTS, got[one], year.recall(one)):
            ok = same(x64, hand)
            wrong += not ok
            if not a.every or not ok:
                print(f"{'PASS' if ok else 'FAIL'}  batch {one}, {name}: {len(hand)} row(s)")
                for r in hand if ok else [*hand, "x64base says", *(x64 if isinstance(x64, list) else [x64])]:
                    print("      " + (r if isinstance(r, str) else "  ".join(plain(v) or "-" for v in r)))
    if tub == TUB.search(SCRIPT.read_text(encoding="utf-8"))[1] and not wrong:
        text = page(tub, year.recall(tub))
        if a.page:
            PAGE.write_text(text, encoding="ascii", newline="\n")
            print(f"wrote {PAGE.name}")
        elif not PAGE.is_file() or PAGE.read_text(encoding="ascii") != text:
            print(f"FAIL  {PAGE.name} is not what this year says. Run it again with --page.")
            return 1
    print(f"{len(tubs) * len(PARTS) - wrong}/{len(tubs) * len(PARTS)} answers the same, in {len(tubs)} recall(s)")
    return 1 if wrong else 0


if __name__ == "__main__":
    raise SystemExit(main())
