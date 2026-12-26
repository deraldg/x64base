"""A company's books: profit and loss, balance sheet and cash by month, read from the entries, and the checks on them.

It only reads. Every statement line is a list of accounts, and every account belongs to exactly one line, so a
new account stops the script until someone decides where it goes. In the entries a plus is a debit (what we own,
what we spend) and a minus is a credit (what we owe, what we earn); the statements turn the signs so they read plainly.
"""
from __future__ import annotations

import sqlite3
from decimal import Decimal
from pathlib import Path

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
    "invoiced": "SELECT ROUND(SUM(S) * 100) FROM (SELECT SUM(-m.QTY * l.PRICE) + o.SHIPPING S FROM INVOICES i JOIN ORDERS o USING (SALESORDER) "
                "JOIN MOVES m ON m.SALESORDER = i.SALESORDER AND m.KIND = 'SHIPPED' JOIN ORDER_LINES l ON l.SALESORDER = m.SALESORDER AND l.LINE = m.ORDERLINE "
                "GROUP BY i.INVOICE)",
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
LABOR_OFF = """SELECT COUNT(*) FROM (SELECT RUN, SUM(MINUTES) / 60.0 * {rate} * 100 AS want, COUNT(*) AS steps
    FROM RUN_STEPS WHERE DONE_DAY IS NOT NULL GROUP BY RUN) r LEFT JOIN (SELECT run, SUM(cents) AS got FROM ledger
    WHERE account = '940000' AND run IS NOT NULL GROUP BY run) e ON e.run = r.RUN WHERE ABS(COALESCE(got, 0) - want) > steps"""
SALES_BY_GROUP = """SELECT p.FAMILY, SUM(CASE WHEN e.account = '400000' THEN -e.cents ELSE 0 END),
    SUM(CASE WHEN e.account = '500000' THEN e.cents ELSE 0 END)
    FROM ledger e JOIN PARTS p ON p.PART = e.part WHERE e.account IN ('400000', '500000') GROUP BY 1 ORDER BY 2 DESC"""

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
    "Wages already counted in the products": (["510000", "520000", "545000"], 1),
    "Rent, power, insurance": (["610000"], 1),
    "Parcel carrier": (["630000"], 1),
    "Wear on equipment": (["640000"], 1),
    "Set aside for warranty repairs": (["670000"], 1),
    "ERP service (PSAP)": (["680000"], 1),
    "Interest on the bank loan": (["650000"], 1),
    "Business tax": (["660000"], 1),
}
THROWN_OUT = {"Thrown out past its day": (["550000"], 1)}     # only for a company whose goods spoil
CREDITED = {"Credits for goods gone bad at a customer": (["410000"], 1)}      # only for a company that gives them
INCOME = ["Sales", "Shipping paid by customers"]
PEOPLE = ["Pay for hours worked", "Paid days off", "Payroll taxes and required insurance", "Health insurance"]
OWN = {
    "Cash in the bank": (["110000"], 1),
    "Customers owe us": (["121000"], 1),
    "Parts to build with": (["140000"], 1),
    "Parts we made ourselves": (["141000"], 1),
    "Unfinished work": (["144000"], 1),
    "Finished products and options": (["142000"], 1),
    "Goods to resell": (["143000"], 1),
    "Equipment, less its wear": (["160000", "161000"], 1),
}
OWE = {
    "Owed to suppliers": (["211000"], -1),
    "Received, supplier's invoice not in yet": (["219000"], -1),
    "Customer deposits on orders not delivered": (["212000"], -1),
    "Sales tax collected, not yet paid over": (["220000"], -1),
    "Payroll taxes and benefits owed": (["221000"], -1),
    "Business tax, due next year": (["222000"], -1),
    "Warranty repairs we may have to do": (["213000"], -1),
    "Bank loan": (["230000"], -1),
}
OWNERS = {
    "What the owners put in": (["300000"], -1),
    "Profit kept from earlier years": (["301000"], -1),
}
MOVES_ONLY = {"Shop hours moved from Ergs to runs (always zero)": (["940000"], 1)}     # not in any statement
# where cash came from or went, by the account on the other side of the bank line
CASH = {"From customers, deposits and online orders": ["212000"], "From customers, invoices": ["121000"],
        "To suppliers": ["211000"], "People: pay, taxes and benefits": ["620000", "621000", "622000", "623000", "221000"], "Rent, power, insurance": ["610000"],
        "Parcel carrier": ["630000"], "Sales tax to the states": ["220000"],
        "ERP service (PSAP)": ["680000"], "Bank loan: interest and paying it back": ["650000", "230000"]}


class Lines:
    """The lines of a company's statements: the ones above, with its own words for some of them. words: {our line: its line}.
    batches: does it have goods that spoil? Then what it threw out has a line too. credits: does it take money off a bill for what
    went bad at a customer? Then that has one."""

    def __init__(self, words, batches=False, credits=False):
        def named(lines):
            return {words.get(x, x): what for x, what in lines.items()}
        profit = {**PROFIT, **(THROWN_OUT if batches else {}), **(CREDITED if credits else {})}
        self.PROFIT, self.OWN, self.OWE, self.OWNERS, self.MOVES_ONLY = map(named, (profit, OWN, OWE, OWNERS, MOVES_ONLY))
        self.INCOME, self.PEOPLE, self.CASH = INCOME, PEOPLE, CASH
        self.ALL = {**self.PROFIT, **self.OWN, **self.OWE, **self.OWNERS, **self.MOVES_ONLY}
        if odd := set(words) - {*profit, *OWN, *OWE, *OWNERS, *MOVES_ONLY}:
            raise SystemExit(f"STOP: no statement has these lines: {sorted(odd)}")


def usd(cents, brackets=True):
    text = f"{abs(cents) // 100:,}.{abs(cents) % 100:02d}"
    return f"({text})" if cents < 0 and brackets else text


def dollars(cents):
    return f"${Decimal(cents) / 100:,.0f}".replace("$-", "-$")


class Books:
    def __init__(self, path, lines):
        self.lines = lines
        self.conn = sqlite3.connect(Path(path).resolve().as_uri() + "?mode=ro", uri=True)
        self.conn.executescript(VIEWS)
        self.names = dict(self.conn.execute("SELECT ACCOUNT, NAME FROM ACCOUNTS"))
        self.balance = {a: 0 for a in self.names}
        self.balance.update(self.conn.execute("SELECT account, SUM(cents) FROM ledger GROUP BY account"))
        placed = [a for accounts, _s in self.lines.ALL.values() for a in accounts]
        if odd := {a for a in placed if placed.count(a) > 1} | set(self.balance) ^ set(placed):
            raise SystemExit(f"STOP: accounts without exactly one statement line: {sorted(odd)}")
        self.first = self.one("SELECT MIN(day) FROM ledger")
        self.year = self.first[:4]
        # the opening entries: those of January 1, before the shop opens
        self.opening = {a: 0 for a in self.names}
        self.opening.update(self.conn.execute(
            "SELECT account, SUM(cents) FROM ledger WHERE day = ? GROUP BY account", [self.first]))

    def close(self):
        """Let go of the file. Windows will not delete or replace a file that is still open."""
        self.conn.close()

    def one(self, sql, args=()):
        return self.conn.execute(sql, args).fetchone()[0] or 0

    def value(self, line, balance=None):
        accounts, sign = self.lines.ALL[line]
        return sign * sum((balance or self.balance)[a] for a in accounts)

    def on(self, account, balance=None):
        """The statement line this account stands in, as it reads there."""
        return self.value(next(x for x, (accounts, _sign) in self.lines.ALL.items() if account in accounts), balance)

    def total(self, lines, balance=None):
        return sum(self.value(x, balance) for x in lines)

    @property
    def profit(self):
        return 2 * self.total(self.lines.INCOME) - self.total(self.lines.PROFIT)      # income, less every other line

    def unfinished(self):
        """Parts and hours put into runs that had not made anything yet by the last day."""
        return self.one("SELECT SUM(cents) FROM ledger WHERE account IN ('510000', '940000') AND run NOT IN "
                        "(SELECT run FROM ledger WHERE account = '520000' AND run IS NOT NULL)")

    def labor_in_builds(self):
        return self.one("SELECT SUM(cents) FROM ledger WHERE account = '940000' AND run IS NOT NULL")

    def cash(self):
        """{line: [January .. December]} from the entries that touch the bank, after the opening."""
        got = {(m, a): -c for m, a, c in self.conn.execute(
            "SELECT month, account, SUM(cents) FROM ledger WHERE account <> '110000' AND day > ? AND entry IN "
            "(SELECT entry FROM ledger WHERE account = '110000') GROUP BY month, account", [self.first])}
        if odd := {a for _m, a in got} - {a for accounts in self.lines.CASH.values() for a in accounts}:
            raise SystemExit(f"STOP: cash moved against accounts with no cash line: {sorted(odd)}")
        return {line: [sum(got.get((m, a), 0) for a in accounts) for m in range(1, 13)] for line, accounts in self.lines.CASH.items()}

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
        accounts = [a for x in self.lines.PROFIT for a in self.lines.PROFIT[x][0]]
        got = dict(self.conn.execute(f"SELECT month, -SUM(cents) FROM ledger WHERE account IN "
                                     f"({', '.join('?' * len(accounts))}) GROUP BY month", accounts))
        return [got.get(m, 0) for m in range(1, 13)]

    def bridge(self):
        """From profit to the change in cash: what each thing we own or owe did over the year."""
        rows = [("Profit", self.profit)]
        for lines, sign in ((list(self.lines.OWN)[1:], -1), (self.lines.OWE, 1)):
            rows += [(x, sign * (self.value(x) - self.value(x, self.opening))) for x in lines]
        return rows


def checks(b, labor_rate):
    doc = {k: int(b.one(sql)) for k, sql in DOCUMENTS.items()}
    cash, ends = b.cash(), b.cash_at_month_ends()
    paid_suppliers = -sum(cash["To suppliers"])
    owners = b.total(b.lines.OWNERS)
    return [
        ("every entry balances", b.one("SELECT COUNT(*) FROM (SELECT entry FROM ledger GROUP BY entry HAVING SUM(cents) <> 0)")),
        ("all accounts together add up to zero", sum(b.balance.values())),
        ("what we own = what we owe + the owners' share", b.total(b.lines.OWN) - b.total(b.lines.OWE) - owners - b.profit),
        ("the opening day balances the same way", b.total(b.lines.OWN, b.opening) - b.total(b.lines.OWE, b.opening) - b.total(b.lines.OWNERS, b.opening)),
        ("nothing was earned or spent on the opening day", sum(abs(b.opening[a]) for x in b.lines.PROFIT for a in b.lines.PROFIT[x][0])),
        ("the owners' money from before the year did not move in it", owners - b.total(b.lines.OWNERS, b.opening)),
        ("cash by month ends at the bank account", ends[-1] - b.balance["110000"]),
        ("each month's cash lines add up to the bank's move", sum(
            abs(sum(v[m] for v in cash.values()) - (ends[m] - (ends[m - 1] if m else b.opening["110000"]))) for m in range(12))),
        ("the twelve months' profit adds up to the year's", sum(b.profit_by_month()) - b.profit),
        ("profit leads to the change in cash", sum(v for _n, v in b.bridge()) - (b.balance["110000"] - b.opening["110000"])),
        ("wages counted in what we build = labor on runs", b.on("510000") + b.labor_in_builds()),
        ("unfinished work = the parts and hours in open runs", b.on("144000") - b.unfinished()),
        ("shop hours moved from Ergs to runs leave nothing behind", b.balance["940000"]),
        ("sales and shipping = the invoices sent", b.total(b.lines.INCOME) - doc["invoiced"]),
        ("sales tax owed = tax on the invoices, less what the states got", b.on("220000")
         - doc["sales tax charged"] - sum(cash["Sales tax to the states"])),
        ("what customers owe = their items not settled yet", b.on("121000") - b.one(
            "SELECT SUM(cents) FROM ledger WHERE account = '121000' AND settled_by IS NULL")),
        ("each stock account = its stock on the shelf at planned cost", sum(
            abs(b.balance[account] - cents) for account, cents in b.conn.execute(SHELF))),
        ("owed to suppliers = their invoices less what we paid", b.on("211000") - (doc["supplier invoices"] - paid_suppliers)),
        ("received without an invoice = receipts less invoices", b.on("219000")
         - (doc["received"] - doc["received and invoiced"])),
        ("labor in each run = its hours reported x the labor rate", b.one(LABOR_OFF.format(rate=labor_rate))),
    ]


def show_line(b, name):
    match = [x for x in b.lines.ALL if x.lower() == name.lower()] or [x for x in b.lines.ALL if name.lower() in x.lower()]
    if len(match) != 1:
        raise SystemExit("Pick one line:\n  " + "\n  ".join(match or b.lines.ALL))
    accounts, sign = b.lines.ALL[match[0]]
    print("entry            line  day         account  amount          run / part / order / customer / supplier")
    total = 0
    for entry, line, day, account, cents, *refs in b.conn.execute(
            f"SELECT entry, line, day, account, cents, run, part, sales_order, customer, supplier FROM ledger "
            f"WHERE account IN ({', '.join('?' * len(accounts))}) ORDER BY day, entry, line", accounts):
        total += sign * cents
        print(f"{entry:<16} {line:<5} {day}  {account:<7} {usd(sign * cents):>14}  {' / '.join(r or '-' for r in refs)}")
    print(f"{match[0]}: {usd(total)}")
    return 0 if total == b.value(match[0]) else 1
