#!/usr/bin/env python3
"""Oregon Rain Forest's books: profit and loss, balance sheet and cash by month, read from the journal.

    python -I orf_books.py                       write BOOKS.md
    python -I orf_books.py --check               run the checks, and say if BOOKS.md is out of date
    python -I orf_books.py --line "Sales"        list the journal entries behind one line of a statement
    add --db <path>/s4style_erp.sqlite to read another year

It only reads. Every statement line is a list of accounts, and every account belongs to exactly one line, so a
new account stops the script until someone decides where it goes. In the journal a plus is a debit (what we own,
what we spend) and a minus is a credit (what we owe, what we earn); the statements turn the signs so they read plainly.

Fictional company; every price, wage and volume behind these numbers is an estimate.
"""
from __future__ import annotations

import argparse
import datetime as dt
import sys
from decimal import Decimal
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402  (also puts the kit on the path)
from company_kit import books  # noqa: E402
from company_kit.books import SALES_BY_GROUP, Lines, checks, dollars, show_line, usd  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
OUT = BUNDLE / "BOOKS.md"
DB = BUNDLE / "y2025" / "sqlite" / "s4style_erp.sqlite"

GROUP_NAMES = {"BOATS": "Boats we build", "MOTORS": "Motors, resold", "TRAILERS": "Trailers, resold",
               "GEAR": "Gear, resold", "OPTIONS": "Boat options"}
# our words for the lines that say what we make, or whose tax it is. The rest are the kit's
WORDS = {
    "Parts we made ourselves": "Hulls, seats and kits",
    "Unfinished work": "Unfinished boats",
    "Finished products and options": "Finished boats and options",
    "Wages already counted in the products": "Wages already counted in the boats",
    "Customer deposits on orders not delivered": "Customer deposits on boats not delivered",
    "Business tax, due next year": "Oregon business tax, due in April",
    "Business tax": "Oregon business tax",
}
LINES = Lines(WORDS)
ALL_LINES, PROFIT, INCOME, PEOPLE = LINES.ALL, LINES.PROFIT, LINES.INCOME, LINES.PEOPLE
OWN, OWE, OWNERS, MOVES_ONLY = LINES.OWN, LINES.OWE, LINES.OWNERS, LINES.MOVES_ONLY


class Books(books.Books):
    def __init__(self, path):
        super().__init__(path, LINES)


def page(b):
    wages, profit, sales = b.total(PEOPLE), b.profit, b.total(INCOME)
    start, ends, cash = b.opening["110000"], b.cash_at_month_ends(), b.cash()
    owners = b.total(OWNERS)
    added = wages + profit
    unfinished, labor = b.unfinished(), b.labor_in_builds()
    owed_out = b.value("Customer deposits on boats not delivered") + b.value("Sales tax collected, not yet paid over")
    months = [dt.date(2000, m, 1).strftime("%b") for m in range(1, 13)]
    monthly = b.profit_by_month()
    losing = [months[m] for m in range(12) if monthly[m] < 0]
    out = [f"# Oregon Rain Forest LLC: the books for {b.year}", "",
           "Written by `scripts/orf_books.py` from the journal; do not edit by hand. The company is fictional, and every",
           "price, wage and volume is an estimate. What is still missing from these books: `BOOKS_PLAN.md`. PSAP (PseudoSAP) is fictional too.",
           "Not affiliated with or endorsed by SAP SE.", "",
           "**To see the entries behind any line:** `python -I scripts/orf_books.py --line \"Sales\"`, with the line's name.",
           "Dollars and cents. Brackets mean minus.", "",
           "## What the books say", "",
           f"- **To the people who work here:** pay, payroll taxes and benefits cost {dollars(wages)}, {100 * wages / sales:.0f} cents of each sales dollar.",
           f"  After paying everyone else, {dollars(added)} was left to share: {100 * wages / added:.0f}% went to workers and {100 * profit / added:.0f}% to the owners.",
           "  Who they are, and how an hour becomes pay: `PEOPLE.md`.",
           f"- **To the owners and investors:** the company earned {dollars(profit)} on the {dollars(owners)} they had in it, {100 * profit / owners:.0f}%.",
           "  That is still too good: the owners pay income tax on it themselves, and our customers never react to a price.",
           f"- **To whoever runs it:** the bank grew by {dollars(ends[-1] - start)}, {(ends[-1] - start) / profit:.1f} times the profit. The rest comes from",
           "  using up stock, bills and taxes not paid yet, and wear on equipment, which costs no cash. It is not extra earnings.",
           f"- **To customers and the states:** {dollars(owed_out)} of the cash is not ours. It is deposits on boats not delivered and sales tax.",
           f"  The states got {dollars(-sum(cash['Sales tax to the states']))} of sales tax in the year, each on its own due days.",
           f"- **Season:** {len(losing)} months lose money ({', '.join(losing)}). Spring has to carry them." if losing else "- **Season:** no month lost money.",
           "", "## Did we make money? (profit and loss)", "", "| Line | Amount | Accounts |", "|---|---:|---|"]
    for x in PROFIT:
        sign = 1 if x in INCOME else -1
        out.append(f"| {x} | {usd(sign * b.value(x))} | {', '.join(PROFIT[x][0])} |")
    out += [f"| **Profit** | **{usd(profit)}** | |", "",
            "**Why wages appear twice.** All pay is on the four lines for people. The hours spent building are also part of what each boat costs,",
            f"so they would count twice when the boat is sold. {usd(labor)} of labor went into builds, and that much is taken back out.",
            f"What went into builds that were open on December 31, {usd(unfinished)}, is not used up. It is in what we own, as unfinished boats.", "",
            "### What earns it", "", "| What we sell | Sales | Cost | Left | Of each dollar |", "|---|---:|---:|---:|---:|"]
    for group, sold, cost in b.conn.execute(SALES_BY_GROUP):
        out.append(f"| {GROUP_NAMES[group]} | {usd(sold)} | {usd(cost)} | {usd(sold - cost)} | {100 * (sold - cost) / sold:.0f} cents |")
    out += ["", "The cost of a boat holds its parts and the hours to build it. Rent and office pay are not in these costs.",
            "", "## What do we own, and whose is it? (balance sheet)", "", f"| | {b.first} | {b.year}-12-31 | Accounts |", "|---|---:|---:|---|"]

    def block(title, lines, extra=()):
        for x in lines:
            out.append(f"| {x} | {usd(b.value(x, b.opening))} | {usd(b.value(x))} | {', '.join(ALL_LINES[x][0])} |")
        for name, value in extra:
            out.append(f"| {name} | {usd(0)} | {usd(value)} | |")
        more = sum(v for _n, v in extra)
        out.append(f"| **{title}** | **{usd(b.total(lines, b.opening))}** | **{usd(b.total(lines) + more)}** | |")
    block("We own", OWN)
    block("We owe", OWE)
    block("The owners' share", OWNERS, [("Profit of the year", profit)])
    out += ["", "What we own equals what we owe plus the owners' share, on both days.", "",
            f"The set-aside for warranty repairs is {co.WARRANTY_PERCENT:g}% of each boat's price. It only grows, because the data has no repairs yet.",
            f"The bank loan was {dollars(b.value('Bank loan', b.opening))} at {co.LOAN_PERCENT:g}% a year. Paying it back is not a cost; only the interest is.",
            "What the equipment is worth, the loan, the ERP fee and the warranty share are our estimates, with no source.", "",
            "## Where did the cash go? (cash by month)", "", "| | " + " | ".join(["Year", *months]) + " |", "|---|" + "---:|" * 13]

    def whole(cents):
        n = int(round(Decimal(cents) / 100))
        return f"({-n:,})" if n < 0 else f"{n:,}"
    out.append("| Cash at the start | " + " | ".join(map(whole, [start, start, *ends[:-1]])) + " |")
    for x, v in cash.items():
        out.append(f"| {x} | " + " | ".join(map(whole, [sum(v), *v])) + " |")
    out.append("| **Cash at the end** | " + " | ".join(f"**{whole(v)}**" for v in [ends[-1], *ends]) + " |")
    out.append("| Profit, to compare | " + " | ".join(map(whole, [profit, *monthly])) + " |")
    out += ["", "Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid in April. No owner payment appears because none was made.", "",
            "### From profit to cash", "", "| | Amount |", "|---|---:|"]
    for name, v in b.bridge():
        if name != "Profit":        # cash comes in when we own less of a thing, or owe more
            name += f": {'less' if (name in OWN) == (v > 0) else 'more'} than at the start"
        out.append(f"| {name} | {usd(v)} |")
    out += [f"| **Cash grew by** | **{usd(ends[-1] - start)}** |", "",
            "## Every account (trial balance)", "", "Plus is a debit, brackets a credit. The column adds up to zero.", "",
            "| Account | Name in the data | Balance | Where it goes |", "|---|---|---:|---|"]
    place = {a: x for x, (accounts, _s) in ALL_LINES.items() for a in accounts}
    for a in sorted(b.balance):
        out.append(f"| {a} | {b.names[a]} | {usd(b.balance[a])} | {place[a]} |")
    out += [f"| | **Together** | **{usd(sum(b.balance.values()))}** | |", "",
            "Statements and wording: Claude (Anthropic). Who found the facts behind them: `BOOKS_PLAN.md`, section 5.", ""]
    return "\n".join(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--db", type=Path, default=DB)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--line")
    a = ap.parse_args()
    if not a.db.exists():
        raise SystemExit(f"STOP: no {a.db}. Run generate_orf.py first (run_orf.ps1 does).")
    b = Books(a.db)
    if a.line:
        return show_line(b, a.line)
    results = checks(b, co.LABOR_RATE)
    bad = sum(off != 0 for _n, off in results)
    if a.check or bad:
        for name, off in results:
            print(f"{'FAIL' if off else 'PASS'}  {name}  ({off})")
        print(f"{len(results) - bad}/{len(results)} checks pass")
    if bad:
        return 1
    text = page(b)
    if a.check:
        if a.db == DB and (not OUT.exists() or OUT.read_text(encoding="utf-8") != text):
            print("BOOKS.md is out of date: run orf_books.py")
            return 1
        return 0
    OUT.write_text(text, encoding="utf-8", newline="\n")
    print(f"wrote {OUT.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
