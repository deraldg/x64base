#!/usr/bin/env python3
"""Long Tom Creamery's books: profit and loss, balance sheet, cash by month, and what was wasted, read from the entries.

    python -I ltc_books.py                    write BOOKS.md
    python -I ltc_books.py --check            run the checks, and say if BOOKS.md is out of date
    python -I ltc_books.py --line "Credits"   list the entries behind one line of a statement
    add --db <path>/s4style_erp.sqlite to read another year

It only reads. Fictional company; the prices behind these numbers are in ltc_company.py, each with its source or marked as a guess.
"""
from __future__ import annotations

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ltc_company as co  # noqa: E402
from ltc_schema import LINES  # noqa: E402  (also puts the kit on the path)
from company_kit import statements  # noqa: E402
from company_kit.books import Books, dollars, usd  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
OUT, DB = BUNDLE / "BOOKS.md", BUNDLE / "y2025" / "sqlite" / "s4style_erp.sqlite"
THROWN = "SELECT ROUND(-SUM(m.VALUE) * 100), -SUM(m.QTY) FROM MOVES m LEFT JOIN TESTS t USING (BATCH) WHERE m.KIND = 'THROWN' AND m.PART = '{part}' AND t.RESULT IS {how} 'FAILED'"
SPILT = "SELECT ROUND(SUM(s.SCRAP) * k.COST * 100), SUM(s.SCRAP) FROM RUN_STEPS s JOIN RUNS USING (RUN) JOIN BOMS b USING (BOM) JOIN STOCK k ON k.PART = b.PART WHERE b.PART = '{part}'"
CREDITED = ("SELECT (SELECT ROUND(SUM(AMOUNT) * 100) FROM ENTRY_LINES WHERE ACCOUNT = '410000' AND PART = '{part}'), "
            "(SELECT SUM(c.QTY) FROM CREDIT_LINES c JOIN BATCHES USING (BATCH) WHERE PART = '{part}')")
SHORT = {co.YOGURT: "Plain", co.HONEY_TUB: "Honey", co.BERRY_CUP: "Berry cup", co.STRAINED: "Strained", co.CHEESE: "Cheese"}


def waste(b):
    """[(what happened, {what we make: (cents, how many)}, where it stands in the books)]"""
    def ask(sql, how=""):
        return {part: tuple(int(v or 0) for v in b.conn.execute(sql.format(part=part, how=how)).fetchone()) for part in co.MAKES}
    return [("Lost in the making", ask(SPILT), "in \"Built above or below the planned cost\""),
            ("Failed the lab's test", ask(THROWN, ""), "in \"Milk, yogurt and cheese thrown out\""),
            ("Too old to send", ask(THROWN, "NOT"), "in \"Milk, yogurt and cheese thrown out\""),
            ("Expired in a store, credited", ask(CREDITED), "\"Credits for tubs that expired in a store\"")]


def by_kind(b, lost):
    """[(what we make, filled, wasted, wasted for each one filled, sales, what it cost to make, what the waste cost, left over)]"""
    out = []
    for part in co.MAKES:
        filled = b.one("SELECT SUM(r.QTY) FROM RUNS r JOIN BOMS b USING (BOM) WHERE b.PART = ? AND RUN IN (SELECT RUN FROM MOVES WHERE KIND = 'BUILT')", [part])
        sales, made = (int(b.one("SELECT ROUND(SUM(AMOUNT) * 100) FROM ENTRY_LINES WHERE ACCOUNT = ? AND PART = ?", [a, part])) for a in ("400000", "500000"))
        wasted, cost = sum(each[part][1] for _what, each, _where in lost), sum(each[part][0] for _what, each, _where in lost)
        out.append((part, int(filled), wasted, wasted / filled, -sales, made, cost, -sales - made - cost))
    return out


def whey_three_ways(b):
    """What a vat of cheese costs, and the same sum split between cheese and whey in three ways: [(way, whey's share of it)], all in dollars"""
    wheels, pounds = co.VATS[co.CHEESE], co.VATS[co.CHEESE] * co.ALSO_MAKES[co.CHEESE][co.WHEY]
    each = {part: cost / per for part, cost, per in b.conn.execute("SELECT PART, COST, COST_PER FROM STOCK")}
    vat, to_us = each[co.CHEESE] * wheels + each[co.WHEY] * pounds, co.PRICES[co.CHEESE] * (100 - co.TRADE_DISCOUNT["CHEESE"]) / 100
    rows = []
    for way, share in (("What it brings in (ours)", each[co.WHEY] * pounds), ("Nothing, it is only left over", 0.0), ("By weight: a pound is a pound", vat * pounds / (pounds + 2 * wheels))):
        cheese, whey = to_us * wheels - (vat - share), co.PRICES[co.WHEY] * pounds - share
        says = [f"earns ${x:,.0f}" if x > 0.5 else f"loses ${-x:,.0f}" if x < -0.5 else "comes out even" for x in (cheese, whey, cheese + whey)]
        rows.append(f"| {way} | ${share:,.0f} | ${(vat - share) / wheels:,.2f} | {says[0]} | {says[1]} | {says[2]} |")
    return vat, pounds, wheels, rows


def page(b):
    wages, profit, sales = b.total(LINES.PEOPLE), b.profit, b.total(LINES.INCOME)
    start, ends = b.opening["110000"], b.cash_at_month_ends()
    monthly = b.profit_by_month()
    losing = [statements.MONTHS[m] for m in range(12) if monthly[m] < 0]
    lost = waste(b)
    cents = sum(c for _what, each, _where in lost for c, _n in each.values())
    kinds = by_kind(b, lost)
    yogurts = [k for k in kinds if k[0] in co.YOGURTS]
    worst, best = max(yogurts, key=lambda k: k[3]), min(yogurts, key=lambda k: k[3])
    vat, pounds, wheels, ways = whey_three_ways(b)
    aging, tied_up = b.conn.execute("SELECT SUM(QTY), ROUND(SUM(VALUE) * 100) FROM MOVES WHERE PART = ?", [co.CHEESE]).fetchone()
    whey = b.one("SELECT ROUND(-SUM(AMOUNT) * 100) FROM ENTRY_LINES WHERE ACCOUNT = '400000' AND PART = ?", [co.WHEY])
    milk = b.one("SELECT ROUND(SUM(l.AMOUNT) * 100) FROM BILL_LINES l JOIN PURCH_LINES p ON p.PURCHASE = l.PURCHASE AND p.LINE = l.PURCH_LINE WHERE p.PART = ?", [co.MILK])
    out = [f"# {co.COMPANY}: the books for {b.year}", "",
           "Written by `scripts/ltc_books.py` from the entries; do not edit by hand. The company is made up. Its prices rest on published figures or are",
           "guesses, and `scripts/ltc_company.py` says which. Not affiliated with or endorsed by SAP SE, or by any real creamery.", "",
           "**To see the entries behind any line:** `python -I scripts/ltc_books.py --line \"Sales\"`, with the line's name. Dollars and cents. Brackets mean minus.", "",
           "## What the books say", "",
           f"- **To the people who work here:** pay, payroll taxes and health insurance cost {dollars(wages)}, {100 * wages / sales:.0f} cents of each sales dollar. How an hour becomes pay: `PEOPLE.md`.",
           f"- **To the three farms:** their milk bills came to {dollars(int(milk))}, {100 * milk / sales:.0f} cents of each sales dollar.",
           f"- **To the owners:** the company {'earned' if profit > 0 else 'lost'} {dollars(abs(profit))} with {dollars(b.total(LINES.OWNERS))} of theirs in it.",
           f"- **To whoever runs it:** what we made and wasted cost {dollars(cents)}"
           + (f", more than the whole loss. Waste decides whether this company lives." if cents > -profit > 0 else "."),
           f"- **To the bank:** cash went from {dollars(start)} to {dollars(ends[-1])}, and was never under {dollars(min(ends))} at the end of a month.",
           f"- **Season:** {len(losing)} months lose money ({', '.join(losing)})." if losing else "- **Season:** no month lost money.",
           "", "## Did we make money? (profit and loss)", "", *statements.profit_and_loss(b), "",
           "**Why wages appear twice.** All pay is on the four lines for people. The hours spent on a vat are also part of what each tub costs, so they would count twice",
           f"when the tub is sold. {usd(b.labor_in_builds())} of labor went into vats, and that much is taken back out.", "",
           "## What was wasted?", "", "| What happened | " + " | ".join(SHORT[m] for m in co.MAKES) + " | Cost | Where it is in the books |", "|---|" + "---:|" * (len(co.MAKES) + 1) + "---|"]
    out += [f"| {what} | " + " | ".join(f"{each[m][1]:,}" for m in co.MAKES) + f" | {usd(sum(c for c, _n in each.values()))} | {where} |" for what, each, where in lost]
    out += ["| **Together** | " + " | ".join(f"**{k[2]:,}**" for k in kinds) + f" | **{usd(cents)}** | |",
            "| Of all we filled | " + " | ".join(f"{100 * k[3]:.1f}%" for k in kinds) + " | | |", "",
            "Tubs of 32 ounces, cups of 6, and wheels of 2 pounds. A tub we lose costs us what it took to make. A tub that expires in a store costs more: we had already sent it, and give back its price.",
            "The first three lines are tubs at their planned cost. Some of that is wages, which are paid whether a tub is wasted or not.", "",
            "## What pays the rent?", "", "| | Made | Sales | Cost of what was sold | Wasted | Left for pay, rent and the rest | Left from each sales dollar |", "|---|---:|---:|---:|---:|---:|---:|",
            *(f"| {SHORT[part]} | {filled:,} | {dollars(sales)} | {dollars(made)} | {dollars(cost)} | {dollars(left) if left >= 0 else "loses " + dollars(-left)} | {max(0, 100 * left / sales):.0f} cents |"
              for part, filled, _n, _share, sales, made, cost, left in kinds), "",
            "The cost is milk, packing and the hours on the vat, as planned.",
            f"{SHORT[worst[0]]} is wasted most, {100 * worst[3]:.1f}% of what was filled, against {100 * best[3]:.1f}% for {SHORT[best[0]].lower()}. A whole vat is made at once, however few the stores want, and it must leave us within {co.KEEPS[worst[0]]} days.",
            f"Cheese is made only from milk the yogurt does not need, and may be sold after {co.AGES[co.CHEESE]} days. On December 31 there were {aging:,.0f} wheels on the shelves, {dollars(int(tied_up))} spent and not earned back yet.", "",
            "## What does whey cost?", "", f"A vat of cheese costs ${vat:,.0f} in milk, packing and hours, and gives {wheels} wheels and {pounds:,.0f} pounds of whey. How much of that did the whey cost? Nobody can measure it. Somebody has to decide, and here are three ways:", "",
            "| The whey carries | Of the vat's cost | So a wheel costs | The cheese | The whey | The vat |", "|---|---:|---:|---|---|---|", *ways, "",
            f"The last column never changes. By weight the whey looks like a disaster and the cheese like a gold mine, and it is the same vat. We use the first way, which is usual for something small that comes out beside the main thing.",
            f"All the whey of the year, from cheese and strained yogurt, brought in {dollars(int(whey))}.", "",
            "## What do we own, and whose is it? (balance sheet)", "", *statements.balance_sheet(b), "",
            "What we own equals what we owe plus the owners' share, on both days.", "",
            "**Not in these books yet:** money set aside on December 31 for tubs that stores will ask credit for in January.", "",
            "## Where did the cash go? (cash by month)", "", *statements.cash_by_month(b), "",
            "Whole dollars, so a column can be off by one or two. Oregon's business tax is not here because it is paid the next spring.", "",
            "### From profit to cash", "", *statements.profit_to_cash(b), "",
            "## Every account (trial balance)", "", "Plus is a debit, brackets a credit. The column adds up to zero.", "", *statements.every_account(b), "",
            "Statements and wording: Claude (Anthropic).", ""]
    return "\n".join(out)


def main() -> int:
    return statements.main(lambda path: Books(path, LINES), page, OUT, DB, co.LABOR_RATE, "ltc_books.py", "ltc_x64base.py or generate_ltc.py")


if __name__ == "__main__":
    raise SystemExit(main())
