"""The tables of a company's statements, as Markdown. What the numbers mean is for the company's own page to say, around them."""
from __future__ import annotations

import argparse
import datetime as dt
from decimal import Decimal
from pathlib import Path

from .books import SALES_BY_GROUP, checks, show_line, usd

MONTHS = [dt.date(2000, m, 1).strftime("%b") for m in range(1, 13)]


def used(b, lines):
    """The lines something was ever posted to. A company without a parcel carrier should not have to read about one."""
    ever = {a for (a,) in b.conn.execute("SELECT DISTINCT account FROM ledger")}
    return [x for x in lines if ever & set(b.lines.ALL[x][0])]


def profit_and_loss(b):
    out = ["| Line | Amount | Accounts |", "|---|---:|---|"]
    for x in used(b, b.lines.PROFIT):
        out.append(f"| {x} | {usd((1 if x in b.lines.INCOME else -1) * b.value(x))} | {', '.join(b.lines.PROFIT[x][0])} |")
    return out + [f"| **Profit** | **{usd(b.profit)}** | |"]


def what_earns_it(b, names):
    """names: {family: what the page calls it}."""
    out = ["| What we sell | Sales | Cost | Left | Of each dollar |", "|---|---:|---:|---:|---:|"]
    for group, sold, cost in b.conn.execute(SALES_BY_GROUP):
        out.append(f"| {names[group]} | {usd(sold)} | {usd(cost)} | {usd(sold - cost)} | {100 * (sold - cost) / sold:.0f} cents |")
    return out


def balance_sheet(b):
    out = [f"| | {b.first} | {b.year}-12-31 | Accounts |", "|---|---:|---:|---|"]
    for title, lines, more in (("We own", b.lines.OWN, 0), ("We owe", b.lines.OWE, 0), ("The owners' share", b.lines.OWNERS, b.profit)):
        for x in used(b, lines):
            out.append(f"| {x} | {usd(b.value(x, b.opening))} | {usd(b.value(x))} | {', '.join(b.lines.ALL[x][0])} |")
        if lines is b.lines.OWNERS:
            out.append(f"| Profit of the year | {usd(0)} | {usd(more)} | |")
        out.append(f"| **{title}** | **{usd(b.total(lines, b.opening))}** | **{usd(b.total(lines) + more)}** | |")
    return out


def cash_by_month(b):
    def whole(cents):
        n = int(round(Decimal(cents) / 100))
        return f"({-n:,})" if n < 0 else f"{n:,}"
    start, ends = b.opening["110000"], b.cash_at_month_ends()
    out = ["| | " + " | ".join(["Year", *MONTHS]) + " |", "|---|" + "---:|" * 13,
           "| Cash at the start | " + " | ".join(map(whole, [start, start, *ends[:-1]])) + " |"]
    for x, v in b.cash().items():
        if not any(v):
            continue
        out.append(f"| {x} | " + " | ".join(map(whole, [sum(v), *v])) + " |")
    return out + ["| **Cash at the end** | " + " | ".join(f"**{whole(v)}**" for v in [ends[-1], *ends]) + " |",
                  "| Profit, to compare | " + " | ".join(map(whole, [b.profit, *b.profit_by_month()])) + " |"]


def profit_to_cash(b):
    out = ["| | Amount |", "|---|---:|"]
    for name, v in b.bridge():
        if name != "Profit" and not used(b, [name]):
            continue
        if name != "Profit":        # cash comes in when we own less of a thing, or owe more
            name += f": {'less' if (name in b.lines.OWN) == (v > 0) else 'more'} than at the start"
        out.append(f"| {name} | {usd(v)} |")
    return out + [f"| **Cash grew by** | **{usd(b.balance['110000'] - b.opening['110000'])}** |"]


def every_account(b):
    place = {a: x for x, (accounts, _s) in b.lines.ALL.items() for a in accounts}
    return ["| Account | Name in the data | Balance | Where it goes |", "|---|---|---:|---|",
            *(f"| {a} | {b.names[a]} | {usd(b.balance[a])} | {place[a]} |" for a in sorted(b.balance)),
            f"| | **Together** | **{usd(sum(b.balance.values()))}** | |"]


def main(open_books, page, out: Path, db: Path, labor_rate, script, generate) -> int:
    """Write the page, check it, or show the entries behind one line. open_books(path) -> Books. page(books) -> text."""
    ap = argparse.ArgumentParser()
    ap.add_argument("--db", type=Path, default=db)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--line")
    a = ap.parse_args()
    if not a.db.exists():
        raise SystemExit(f"STOP: no {a.db}. Run {generate} first.")
    b = open_books(a.db)
    if a.line:
        return show_line(b, a.line)
    results = checks(b, labor_rate)
    bad = sum(off != 0 for _n, off in results)
    if a.check or bad:
        for name, off in results:
            print(f"{'FAIL' if off else 'PASS'}  {name}  ({off})")
        print(f"{len(results) - bad}/{len(results)} checks pass")
    if bad:
        return 1
    text = page(b)
    if a.check:
        if a.db == db and (not out.exists() or out.read_text(encoding="utf-8") != text):
            print(f"{out.name} is out of date: run {script}")
            return 1
        return 0
    out.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {out.name}")
    return 0
