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
import sqlite3
import sys
from decimal import Decimal
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402

BUNDLE = Path(__file__).resolve().parents[1]
OUT = BUNDLE / "BOOKS.md"
DB = BUNDLE / "y2025" / "sqlite" / "s4style_erp.sqlite"

# The one place that knows the journal's table and field names. If they change, change these views and nothing else.
VIEWS = """
CREATE TEMP VIEW ledger AS
  SELECT l.ENTRY AS entry, l.LINE AS line, e.DAY AS day, CAST(SUBSTR(e.DAY, 6, 2) AS INTEGER) AS month, l.ACCOUNT AS account,
         CAST(ROUND(l.AMOUNT * 100) AS INTEGER) AS cents, l.RUN AS run, l.PART AS part, l.SALESORDER AS sales_order, o.CUSTOMER AS customer,
         COALESCE(b.SUPPLIER, p.SUPPLIER) AS supplier, l.SETTLED_BY AS settled_by
  FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY LEFT JOIN ORDERS o ON o.SALESORDER = l.SALESORDER
  LEFT JOIN BILLS b ON b.BILL = l.BILL LEFT JOIN PURCHASES p ON p.PURCHASE = l.PURCHASE;
"""
# What the other departments' documents say, to compare with the journal. In cents, except where noted.
DOCUMENTS = {
    "invoiced": "SELECT ROUND(SUM(S) * 100) FROM (SELECT SUM(l.QTY * l.PRICE) + o.SHIPPING S FROM INVOICES i JOIN ORDERS o USING (SALESORDER) "
                "JOIN ORDER_LINES l USING (SALESORDER) GROUP BY i.INVOICE)",
    "sales tax charged": "SELECT ROUND(SUM(TAX) * 100) FROM INVOICES",
    "supplier invoices": "SELECT ROUND(SUM(AMOUNT) * 100) FROM BILL_LINES",
    "received": "SELECT SUM(ROUND(100.0 * m.QTY * l.PRICE / l.PRICE_PER + 0.0001)) FROM MOVES m JOIN PURCH_LINES l "
                "ON l.PURCHASE = m.PURCHASE AND l.LINE = m.PURCH_LINE",
    "received and invoiced": "SELECT ROUND(SUM(AMOUNT) * 100) FROM BILL_LINES",
}
# the stock accounts, each with the stock on the shelf that belongs in it
SHELF = """SELECT CASE p.KIND WHEN 'PART' THEN '140000' WHEN 'MADEPART' THEN '141000' WHEN 'PRODUCT' THEN '142000' ELSE '143000' END,
    CAST(SUM(ROUND(100.0 * s.ON_HAND * s.COST / s.COST_PER)) AS INTEGER) FROM STOCK s JOIN PARTS p USING (PART) GROUP BY 1"""
# runs whose labor in the journal differs from the hours reported, by more than a cent of rounding for each step
LABOR_OFF = f"""SELECT COUNT(*) FROM (SELECT RUN, SUM(MINUTES) / 60.0 * {co.LABOR_RATE} * 100 AS want, COUNT(*) AS steps
    FROM RUN_STEPS WHERE DONE_DAY IS NOT NULL GROUP BY RUN) r LEFT JOIN (SELECT run, SUM(cents) AS got FROM ledger
    WHERE account = '940000' AND run IS NOT NULL GROUP BY run) e ON e.run = r.RUN WHERE ABS(COALESCE(got, 0) - want) > steps"""
SALES_BY_GROUP = """SELECT p.FAMILY, SUM(CASE WHEN e.account = '400000' THEN -e.cents ELSE 0 END),
    SUM(CASE WHEN e.account = '500000' THEN e.cents ELSE 0 END)
    FROM ledger e JOIN PARTS p ON p.PART = e.part WHERE e.account IN ('400000', '500000') GROUP BY 1 ORDER BY 2 DESC"""
GROUP_NAMES = {"BOATS": "Boats we build", "MOTORS": "Motors, resold", "TRAILERS": "Trailers, resold",
               "GEAR": "Gear, resold", "OPTIONS": "Boat options"}

# statement line: (accounts, sign that makes it read plainly)
PROFIT = {
    "Sales": (["400000"], -1),
    "Shipping paid by customers": (["401000"], -1),
    "Cost of what we sold": (["500000"], 1),
    "Paid above or below the planned part price": (["530000"], 1),
    "Built above or below the planned cost": (["540000"], 1),
    "Pay for hours worked": (["620000"], 1),
    "Paid days off": (["623000"], 1),
    "Payroll taxes and required insurance": (["621000"], 1),
    "Health insurance": (["622000"], 1),
    "Wages already counted in the boats": (["510000", "520000", "545000"], 1),
    "Rent, power, insurance": (["610000"], 1),
    "Parcel carrier": (["630000"], 1),
    "Wear on equipment": (["640000"], 1),
    "Set aside for warranty repairs": (["670000"], 1),
    "ERP service (PSAP)": (["680000"], 1),
    "Interest on the bank loan": (["650000"], 1),
    "Oregon business tax": (["660000"], 1),
}
INCOME = ["Sales", "Shipping paid by customers"]
PEOPLE = ["Pay for hours worked", "Paid days off", "Payroll taxes and required insurance", "Health insurance"]
OWN = {
    "Cash in the bank": (["110000"], 1),
    "Customers owe us": (["121000"], 1),
    "Parts to build with": (["140000"], 1),
    "Hulls, seats and kits": (["141000"], 1),
    "Unfinished boats": (["144000"], 1),
    "Finished boats and options": (["142000"], 1),
    "Goods to resell": (["143000"], 1),
    "Equipment, less its wear": (["160000", "161000"], 1),
}
OWE = {
    "Owed to suppliers": (["211000"], -1),
    "Received, supplier's invoice not in yet": (["219000"], -1),
    "Customer deposits on boats not delivered": (["212000"], -1),
    "Sales tax collected, not yet paid over": (["220000"], -1),
    "Payroll taxes and benefits owed": (["221000"], -1),
    "Oregon business tax, due in April": (["222000"], -1),
    "Warranty repairs we may have to do": (["213000"], -1),
    "Bank loan": (["230000"], -1),
}
OWNERS = {
    "What the owners put in": (["300000"], -1),
    "Profit kept from earlier years": (["301000"], -1),
}
MOVES_ONLY = {"Shop hours moved from Ergs to runs (always zero)": (["940000"], 1)}     # not in any statement
ALL_LINES = {**PROFIT, **OWN, **OWE, **OWNERS, **MOVES_ONLY}
# where cash came from or went, by the account on the other side of the bank line
CASH = {"From customers, deposits and online orders": ["212000"], "From customers, invoices": ["121000"],
        "To suppliers": ["211000"], "People: pay, taxes and benefits": ["620000", "621000", "622000", "623000", "221000"], "Rent, power, insurance": ["610000"],
        "Parcel carrier": ["630000"], "Sales tax to the states": ["220000"],
        "ERP service (PSAP)": ["680000"], "Bank loan: interest and paying it back": ["650000", "230000"]}


def usd(cents, brackets=True):
    text = f"{abs(cents) // 100:,}.{abs(cents) % 100:02d}"
    return f"({text})" if cents < 0 and brackets else text


def dollars(cents):
    return f"${Decimal(cents) / 100:,.0f}".replace("$-", "-$")


class Books:
    def __init__(self, path):
        self.conn = sqlite3.connect(Path(path).resolve().as_uri() + "?mode=ro", uri=True)
        self.conn.executescript(VIEWS)
        self.names = dict(self.conn.execute("SELECT ACCOUNT, NAME FROM ACCOUNTS"))
        self.balance = {a: 0 for a in self.names}
        self.balance.update(self.conn.execute("SELECT account, SUM(cents) FROM ledger GROUP BY account"))
        placed = [a for accounts, _s in ALL_LINES.values() for a in accounts]
        if odd := {a for a in placed if placed.count(a) > 1} | set(self.balance) ^ set(placed):
            raise SystemExit(f"STOP: accounts without exactly one statement line: {sorted(odd)}")
        self.first = self.one("SELECT MIN(day) FROM ledger")
        self.year = self.first[:4]
        # the opening entries: those of January 1, before the shop opens
        self.opening = {a: 0 for a in self.names}
        self.opening.update(self.conn.execute(
            "SELECT account, SUM(cents) FROM ledger WHERE day = ? GROUP BY account", [self.first]))

    def one(self, sql, args=()):
        return self.conn.execute(sql, args).fetchone()[0] or 0

    def value(self, line, balance=None):
        accounts, sign = ALL_LINES[line]
        return sign * sum((balance or self.balance)[a] for a in accounts)

    def total(self, lines, balance=None):
        return sum(self.value(x, balance) for x in lines)

    @property
    def profit(self):
        return 2 * self.total(INCOME) - self.total(PROFIT)      # income, less every other line

    def unfinished(self):
        """Parts and hours put into runs that had not made anything yet by the last day."""
        return self.one("SELECT SUM(cents) FROM ledger WHERE account IN ('510000', '940000') AND run NOT IN "
                        "(SELECT run FROM ledger WHERE account = '520000' AND run IS NOT NULL)")

    def labor_in_boats(self):
        return self.one("SELECT SUM(cents) FROM ledger WHERE account = '940000' AND run IS NOT NULL")

    def cash(self):
        """{line: [January .. December]} from the entries that touch the bank, after the opening."""
        got = {(m, a): -c for m, a, c in self.conn.execute(
            "SELECT month, account, SUM(cents) FROM ledger WHERE account <> '110000' AND day > ? AND entry IN "
            "(SELECT entry FROM ledger WHERE account = '110000') GROUP BY month, account", [self.first])}
        if odd := {a for _m, a in got} - {a for accounts in CASH.values() for a in accounts}:
            raise SystemExit(f"STOP: cash moved against accounts with no cash line: {sorted(odd)}")
        return {line: [sum(got.get((m, a), 0) for a in accounts) for m in range(1, 13)] for line, accounts in CASH.items()}

    def cash_at_month_ends(self):
        start = self.opening["110000"]
        moved = dict(self.conn.execute("SELECT month, SUM(cents) FROM ledger WHERE account = '110000' AND day > ? "
                                       "GROUP BY month", [self.first]))
        ends = []
        for m in range(1, 13):
            start += moved.get(m, 0)
            ends.append(start)
        return ends

    def profit_by_month(self):
        accounts = [a for x in PROFIT for a in PROFIT[x][0]]
        got = dict(self.conn.execute(f"SELECT month, -SUM(cents) FROM ledger WHERE account IN "
                                     f"({', '.join('?' * len(accounts))}) GROUP BY month", accounts))
        return [got.get(m, 0) for m in range(1, 13)]

    def bridge(self):
        """From profit to the change in cash: what each thing we own or owe did over the year."""
        rows = [("Profit", self.profit)]
        for lines, sign in ((list(OWN)[1:], -1), (OWE, 1)):
            rows += [(x, sign * (self.value(x) - self.value(x, self.opening))) for x in lines]
        return rows


def checks(b):
    doc = {k: int(b.one(sql)) for k, sql in DOCUMENTS.items()}
    cash, ends = b.cash(), b.cash_at_month_ends()
    paid_suppliers = -sum(cash["To suppliers"])
    owners = b.total(OWNERS)
    return [
        ("every entry balances", b.one("SELECT COUNT(*) FROM (SELECT entry FROM ledger GROUP BY entry HAVING SUM(cents) <> 0)")),
        ("all accounts together add up to zero", sum(b.balance.values())),
        ("what we own = what we owe + the owners' share", b.total(OWN) - b.total(OWE) - owners - b.profit),
        ("the opening day balances the same way", b.total(OWN, b.opening) - b.total(OWE, b.opening) - b.total(OWNERS, b.opening)),
        ("nothing was earned or spent on the opening day", sum(abs(b.opening[a]) for x in PROFIT for a in PROFIT[x][0])),
        ("the owners' money from before the year did not move in it", owners - b.total(OWNERS, b.opening)),
        ("cash by month ends at the bank account", ends[-1] - b.balance["110000"]),
        ("each month's cash lines add up to the bank's move", sum(
            abs(sum(v[m] for v in cash.values()) - (ends[m] - (ends[m - 1] if m else b.opening["110000"]))) for m in range(12))),
        ("the twelve months' profit adds up to the year's", sum(b.profit_by_month()) - b.profit),
        ("profit leads to the change in cash", sum(v for _n, v in b.bridge()) - (b.balance["110000"] - b.opening["110000"])),
        ("wages counted in the boats = labor on runs", b.value("Wages already counted in the boats") + b.labor_in_boats()),
        ("unfinished boats = the parts and hours in open runs", b.value("Unfinished boats") - b.unfinished()),
        ("shop hours moved from Ergs to runs leave nothing behind", b.balance["940000"]),
        ("sales and shipping = the invoices sent", b.total(INCOME) - doc["invoiced"]),
        ("sales tax owed = tax on the invoices, less what the states got", b.value("Sales tax collected, not yet paid over")
         - doc["sales tax charged"] - sum(cash["Sales tax to the states"])),
        ("what customers owe = their items not settled yet", b.value("Customers owe us") - b.one(
            "SELECT SUM(cents) FROM ledger WHERE account = '121000' AND settled_by IS NULL")),
        ("each stock account = its stock on the shelf at planned cost", sum(
            abs(b.balance[account] - cents) for account, cents in b.conn.execute(SHELF))),
        ("owed to suppliers = their invoices less what we paid", b.value("Owed to suppliers") - (doc["supplier invoices"] - paid_suppliers)),
        ("received without an invoice = receipts less invoices", b.value("Received, supplier's invoice not in yet")
         - (doc["received"] - doc["received and invoiced"])),
        ("labor in each run = its hours reported x the labor rate", b.one(LABOR_OFF)),
    ]


def page(b):
    wages, profit, sales = b.total(PEOPLE), b.profit, b.total(INCOME)
    start, ends, cash = b.opening["110000"], b.cash_at_month_ends(), b.cash()
    owners = b.total(OWNERS)
    added = wages + profit
    unfinished, labor = b.unfinished(), b.labor_in_boats()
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


def show_line(b, name):
    match = [x for x in ALL_LINES if x.lower() == name.lower()] or [x for x in ALL_LINES if name.lower() in x.lower()]
    if len(match) != 1:
        raise SystemExit("Pick one line:\n  " + "\n  ".join(match or ALL_LINES))
    accounts, sign = ALL_LINES[match[0]]
    print("entry            line  day         account  amount          run / part / order / customer / supplier")
    total = 0
    for entry, line, day, account, cents, *refs in b.conn.execute(
            f"SELECT entry, line, day, account, cents, run, part, sales_order, customer, supplier FROM ledger "
            f"WHERE account IN ({', '.join('?' * len(accounts))}) ORDER BY day, entry, line", accounts):
        total += sign * cents
        print(f"{entry:<16} {line:<5} {day}  {account:<7} {usd(sign * cents):>14}  {' / '.join(r or '-' for r in refs)}")
    print(f"{match[0]}: {usd(total)}")
    return 0 if total == b.value(match[0]) else 1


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
    results = checks(b)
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
