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
SPILT = "SELECT ROUND(SUM(s.SCRAP) * k.COST * 100), SUM(s.SCRAP) FROM RUN_STEPS s JOIN STOCK k ON k.PART = '{part}'"
CREDITED = "SELECT (SELECT SUM(cents) FROM ledger WHERE account = '410000'), SUM(QTY) FROM CREDIT_LINES"


def waste(b):
    """[(what happened, cents, tubs, where it stands in the books)]"""
    def ask(sql, how=""):
        cents, tubs = b.conn.execute(sql.format(part=co.YOGURT, how=how)).fetchone()
        return int(cents or 0), int(tubs or 0)
    return [("Lost in filling", *ask(SPILT), "in \"Built above or below the planned cost\""),
            ("Failed the lab's test", *ask(THROWN, ""), "in \"Milk and yogurt thrown out\""),
            ("Too old to send", *ask(THROWN, "NOT"), "in \"Milk and yogurt thrown out\""),
            ("Expired in a store, credited", *ask(CREDITED), "\"Credits for tubs that expired in a store\"")]


def page(b):
    wages, profit, sales = b.total(LINES.PEOPLE), b.profit, b.total(LINES.INCOME)
    start, ends = b.opening["110000"], b.cash_at_month_ends()
    monthly = b.profit_by_month()
    losing = [statements.MONTHS[m] for m in range(12) if monthly[m] < 0]
    lost = waste(b)
    cents, tubs = sum(x[1] for x in lost), sum(x[2] for x in lost)
    filled = b.one("SELECT SUM(r.QTY) FROM RUNS r WHERE RUN IN (SELECT RUN FROM MOVES WHERE KIND = 'BUILT')")
    milk = b.one("SELECT ROUND(SUM(l.AMOUNT) * 100) FROM BILL_LINES l JOIN PURCH_LINES p ON p.PURCHASE = l.PURCHASE AND p.LINE = l.PURCH_LINE WHERE p.PART = ?", [co.MILK])
    out = [f"# {co.COMPANY}: the books for {b.year}", "",
           "Written by `scripts/ltc_books.py` from the entries; do not edit by hand. The company is made up. Its prices rest on published figures or are",
           "guesses, and `scripts/ltc_company.py` says which. Not affiliated with or endorsed by SAP SE, or by any real creamery.", "",
           "**To see the entries behind any line:** `python -I scripts/ltc_books.py --line \"Sales\"`, with the line's name. Dollars and cents. Brackets mean minus.", "",
           "## What the books say", "",
           f"- **To the people who work here:** pay, payroll taxes and health insurance cost {dollars(wages)}, {100 * wages / sales:.0f} cents of each sales dollar. How an hour becomes pay: `PEOPLE.md`.",
           f"- **To the three farms:** their milk bills came to {dollars(int(milk))}, {100 * milk / sales:.0f} cents of each sales dollar.",
           f"- **To the owners:** the company {'earned' if profit > 0 else 'lost'} {dollars(abs(profit))} with {dollars(b.total(LINES.OWNERS))} of theirs in it.",
           f"- **To whoever runs it:** {tubs:,} tubs were paid for and earned nothing. They cost {dollars(cents)}"
           + (f", more than the whole loss. Waste decides whether this company lives." if cents > -profit > 0 else "."),
           f"- **To the bank:** cash went from {dollars(start)} to {dollars(ends[-1])}, and was never under {dollars(min(ends))} at the end of a month.",
           f"- **Season:** {len(losing)} months lose money ({', '.join(losing)})." if losing else "- **Season:** no month lost money.",
           "", "## Did we make money? (profit and loss)", "", *statements.profit_and_loss(b), "",
           "**Why wages appear twice.** All pay is on the four lines for people. The hours spent on a vat are also part of what each tub costs, so they would count twice",
           f"when the tub is sold. {usd(b.labor_in_builds())} of labor went into vats, and that much is taken back out.", "",
           "## What was wasted?", "", "| What happened | Tubs | Of all we filled | Cost | Where it is in the books |", "|---|---:|---:|---:|---|"]
    out += [f"| {what} | {n:,} | {100 * n / filled:.1f}% | {usd(c)} | {where} |" for what, c, n, where in lost]
    out += [f"| **Together** | **{tubs:,}** | **{100 * tubs / filled:.1f}%** | **{usd(cents)}** | |", "",
            "A tub we lose costs us what it took to make. A tub that expires in a store costs more: we had already sent it, and give back its price.",
            "The first three lines are tubs at their planned cost. Some of that is wages, which are paid whether a tub is wasted or not.", "",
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
