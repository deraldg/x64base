#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: metadata
# owns: every list of the boat company's app that is a question: its SELECT and the captions of its columns
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The app's lists. Three kinds, all plain SELECTs that run in the engine and in SQLite alike:

    PARTLY   questions the others are built from. Their names start with Q_; no screen shows one
    LISTS    what a screen or a report shows: V_ on a screen, R_ a report. Each has captions
    CHOICES  what a box on an input form offers: C_. The first column is what the step gets, the others are shown

A list reads the tables each time it is shown, so a step done on an input form shows at once.
An order, a run and an invoice are shown as plain numbers (926, not 0000000926), which the steps take too.
Money and stock are never kept twice: what an order still owes and what a shelf is promised are worked out here.

gui/uidef/orf_app_test.py compares every one of these with SQLite, and with the loop's own answers.
"""
from __future__ import annotations

import orf_books as books
import orf_company as co

DEPOSITS, OWED_TO_US, OWED_TO_SUPPLIERS = "212000", "121000", "211000"
THIS_YEAR = "2026-01-01"        # the generated year is before this day, what you do in the app after it
TODAY = "(SELECT MAX(DAY) FROM ENTRIES)"      # the last day in the books

no = lambda column, name: f"CAST({column} AS INT) AS {name}"  # noqa: E731
ORDER = ("SALESORDER", "I", "Order", "Order number")
RUN = ("RUN", "I", "Traveler", "The paper that goes through the shop with one job")
MONEY, QTY, WHOLE, DAY = "N13.2", "N13.3", "I", "D"


PARTLY = {
    # ---- the shop
    "Q_STEPS": "SELECT s.RUN AS RUN, COUNT(*) AS STEPS, COUNT(s.REPORT) AS DONE, MIN(CASE WHEN s.REPORT IS NULL THEN s.STEP ELSE 9999 END) AS NEXT_STEP "
               "FROM RUN_STEPS s GROUP BY s.RUN",
    "Q_RUNS": "SELECT r.RUN AS RUN, r.SALESORDER AS SALESORDER, r.QTY AS QTY, r.OPENED AS OPENED, r.DUE_DAY AS DUE_DAY, b.PART AS PART, b.PLANT AS PLANT, "
              "p.NAME AS NAME, q.STEPS AS STEPS, q.DONE AS DONE, COALESCE(t.ERG, '') AS ERG, COALESCE(e.NAME, '') AS ERG_NAME, COALESCE(t.WORK, '') AS WORK, "
              "COALESCE(t.MINUTES, 0) AS MINUTES FROM RUNS r JOIN Q_STEPS q ON q.RUN = r.RUN JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART "
              "LEFT JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = q.NEXT_STEP LEFT JOIN ERGS e ON e.ERG = t.ERG",
    "Q_BUILDS": "SELECT SALESORDER, COUNT(*) AS RUNS, SUM(STEPS) AS STEPS, SUM(DONE) AS DONE, MIN(CASE WHEN DONE < STEPS THEN ERG_NAME ELSE '~' END) AS ERG_NAME, "
                "MIN(CASE WHEN DONE < STEPS THEN WORK ELSE '~' END) AS WORK, "
                "MIN(CASE WHEN DONE < STEPS THEN RUN ELSE '~' END) AS RUN FROM Q_RUNS WHERE SALESORDER IS NOT NULL GROUP BY SALESORDER",
    # ---- an order's money, and where it stands
    "Q_NET": "SELECT l.SALESORDER AS SALESORDER, SUM(l.QTY * l.PRICE) AS NET, MIN(CASE WHEN p.FAMILY = 'BOATS' THEN p.NAME ELSE '~' END) AS BOAT, "
             "MIN(p.NAME) AS FIRST_THING, COUNT(*) AS LINES FROM ORDER_LINES l JOIN PARTS p ON p.PART = l.PART GROUP BY l.SALESORDER",
    "Q_MONEY": "SELECT SALESORDER, SUM(CASE WHEN ACCOUNT = '" + DEPOSITS + "' AND AMOUNT < 0 THEN 0 - AMOUNT ELSE 0 END) AS DEPOSIT, "
               "SUM(CASE WHEN ACCOUNT = '" + OWED_TO_US + "' THEN AMOUNT ELSE 0 END) AS OWED FROM ENTRY_LINES "
               "WHERE SALESORDER IS NOT NULL AND ACCOUNT IN ('" + DEPOSITS + "', '" + OWED_TO_US + "') GROUP BY SALESORDER",
    "Q_SENT": "SELECT SALESORDER, MIN(DAY) AS SENT FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY SALESORDER",
    "Q_ORDERS": "SELECT o.SALESORDER AS SALESORDER, o.CUSTOMER AS CUSTOMER, o.DAY AS DAY, o.WANTED AS WANTED, o.PLANT AS PLANT, c.NAME AS NAME, u.NAME AS OUTLET, "
                "u.CHANNEL AS CHANNEL, CASE WHEN n.BOAT = '~' THEN '' ELSE n.BOAT END AS BOAT, CASE WHEN n.BOAT = '~' THEN n.FIRST_THING ELSE n.BOAT END AS WHAT, "
                "n.LINES AS LINES, n.NET + o.SHIPPING AS NET, COALESCE(m.DEPOSIT, 0) AS DEPOSIT, i.INVOICE AS INVOICE, s.SENT AS SENT, "
                "CAST(COALESCE(b.RUNS, 0) AS INT) AS RUNS, CAST(COALESCE(b.STEPS, 0) AS INT) AS STEPS, CAST(COALESCE(b.DONE, 0) AS INT) AS DONE, "
                "CASE WHEN b.DONE < b.STEPS THEN b.ERG_NAME ELSE '' END AS ERG_NAME, CASE WHEN b.DONE < b.STEPS THEN b.WORK ELSE '' END AS WORK, "
                "CASE WHEN b.DONE < b.STEPS THEN CAST(b.RUN AS INT) ELSE NULL END AS RUN, "
                "CASE WHEN i.INVOICE IS NULL THEN ROUND(n.NET + o.SHIPPING - COALESCE(m.DEPOSIT, 0), 2) ELSE ROUND(COALESCE(m.OWED, 0), 2) END AS TO_PAY "
                "FROM ORDERS o JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER JOIN OUTLETS u ON u.OUTLET = o.OUTLET JOIN Q_NET n ON n.SALESORDER = o.SALESORDER "
                "LEFT JOIN Q_MONEY m ON m.SALESORDER = o.SALESORDER LEFT JOIN Q_SENT s ON s.SALESORDER = o.SALESORDER "
                "LEFT JOIN INVOICES i ON i.SALESORDER = o.SALESORDER LEFT JOIN Q_BUILDS b ON b.SALESORDER = o.SALESORDER",
    # what is next, in the order the loop does it. ORF: the words are the forms' own titles
    "Q_NEXT": "SELECT x.*, CASE WHEN x.INVOICE IS NOT NULL AND x.TO_PAY = 0 THEN 'Finished' WHEN x.INVOICE IS NOT NULL THEN 'Take the payment' "
              "WHEN x.SENT IS NOT NULL THEN 'Send the invoice' WHEN x.CHANNEL <> 'DIRECT' OR x.BOAT = '' THEN 'Pack and send' "
              "WHEN x.DEPOSIT = 0 THEN 'Take the deposit' WHEN x.RUNS = 0 THEN 'Open the traveler' WHEN x.DONE < x.STEPS THEN 'Do the next step' "
              "ELSE 'Deliver' END AS NEXT FROM Q_ORDERS x",
    "Q_LOOP": "SELECT * FROM Q_NEXT WHERE CHANNEL = 'DIRECT' AND BOAT <> '' AND NEXT <> 'Finished'",      # what the input forms can move on
    # ---- the shelf
    "Q_USED": "SELECT RUN, PART, 0 - SUM(QTY) AS USED FROM MOVES WHERE KIND = 'USED' GROUP BY RUN, PART",
    "Q_OPEN": "SELECT r.RUN AS RUN, r.PLANT AS PLANT FROM Q_RUNS r WHERE r.DONE < r.STEPS",
    "Q_PROMISED": "SELECT p.PART AS PART, o.PLANT AS PLANT, SUM(p.QTY - COALESCE(u.USED, 0)) AS PROMISED FROM Q_OPEN o JOIN RUN_PARTS p ON p.RUN = o.RUN "
                  "LEFT JOIN Q_USED u ON u.RUN = p.RUN AND u.PART = p.PART GROUP BY p.PART, o.PLANT",
    "Q_CAME": "SELECT PURCHASE, MIN(DAY) AS CAME FROM MOVES WHERE KIND = 'BOUGHT' GROUP BY PURCHASE",
    "Q_COMING": "SELECT l.PART AS PART, h.PLANT AS PLANT, SUM(l.QTY) AS COMING FROM PURCH_LINES l JOIN PURCHASES h ON h.PURCHASE = l.PURCHASE "
                "LEFT JOIN Q_CAME c ON c.PURCHASE = l.PURCHASE WHERE c.CAME IS NULL GROUP BY l.PART, h.PLANT",
    "Q_SHELF": "SELECT s.PART AS PART, p.NAME AS NAME, s.PLANT AS PLANT, s.SOURCE AS SOURCE, s.ON_HAND AS ON_HAND, COALESCE(m.PROMISED, 0) AS PROMISED, "
               "COALESCE(c.COMING, 0) AS COMING, s.ON_HAND - COALESCE(m.PROMISED, 0) AS FREE, COALESCE(s.KEEP_MIN, 0) AS KEEP_MIN, p.UNIT AS UNIT, "
               "ROUND(1.0 * s.ON_HAND * s.COST / s.COST_PER, 2) AS WORTH, p.KIND AS KIND, p.FAMILY AS FAMILY FROM STOCK s JOIN PARTS p ON p.PART = s.PART "
               "LEFT JOIN Q_PROMISED m ON m.PART = s.PART AND m.PLANT = s.PLANT LEFT JOIN Q_COMING c ON c.PART = s.PART AND c.PLANT = s.PLANT",
    # what orders still need that no traveler has asked for: the parts of boats not started, and what goes along with a boat
    "Q_ASKED": "SELECT b.PLANT AS PLANT, m.PART AS PART, SUM(l.QTY * ROUND(m.QTY * (1 + m.OFFCUT / 100.0), 3)) AS QTY FROM Q_LOOP o JOIN ORDER_LINES l ON l.SALESORDER = o.SALESORDER "
               "JOIN BOMS b ON b.PART = l.PART AND b.PLANT = o.PLANT JOIN BOM_LINES m ON m.BOM = b.BOM JOIN PARTS p ON p.PART = l.PART "
               "WHERE o.RUNS = 0 AND p.FAMILY = 'BOATS' GROUP BY b.PLANT, m.PART",
    "Q_ALONG": "SELECT o.PLANT AS PLANT, l.PART AS PART, SUM(l.QTY) AS QTY FROM Q_NEXT o JOIN ORDER_LINES l ON l.SALESORDER = o.SALESORDER JOIN PARTS p ON p.PART = l.PART "
               "WHERE o.SENT IS NULL AND p.FAMILY <> 'BOATS' GROUP BY o.PLANT, l.PART",
    # ---- buying
    "Q_COST": "SELECT PURCHASE, SUM(ROUND(QTY * PRICE / PRICE_PER, 2)) AS AMOUNT FROM PURCH_LINES GROUP BY PURCHASE",
    "Q_BILLED": "SELECT l.PURCHASE AS PURCHASE, MIN(l.BILL) AS BILL FROM BILL_LINES l GROUP BY l.PURCHASE",
    "Q_BILLS": "SELECT BILL, SUM(CASE WHEN SETTLED_BY IS NULL THEN 0 - AMOUNT ELSE 0 END) AS TO_PAY, SUM(CASE WHEN AMOUNT < 0 THEN 0 - AMOUNT ELSE 0 END) AS AMOUNT "
               "FROM ENTRY_LINES WHERE ACCOUNT = '" + OWED_TO_SUPPLIERS + "' AND BILL IS NOT NULL GROUP BY BILL",
    "Q_BUYS": "SELECT h.PURCHASE AS PURCHASE, s.NAME AS SUPPLIER, h.SUPPLIER AS SUPPLIER_NO, h.PLANT AS PLANT, h.ORDERED AS ORDERED, h.DUE AS DUE, c.CAME AS CAME, k.AMOUNT AS AMOUNT, "
              "CASE WHEN h.ORDERED IS NULL THEN 'Asked for' WHEN c.CAME IS NULL AND h.DUE < " + TODAY + " THEN 'Late' WHEN c.CAME IS NULL THEN 'On its way' "
              "WHEN b.BILL IS NULL THEN 'Here, no bill yet' WHEN w.TO_PAY > 0 THEN 'Bill to pay' ELSE 'Paid' END AS STATE FROM PURCHASES h "
              "JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER JOIN Q_COST k ON k.PURCHASE = h.PURCHASE LEFT JOIN Q_CAME c ON c.PURCHASE = h.PURCHASE "
              "LEFT JOIN Q_BILLED b ON b.PURCHASE = h.PURCHASE LEFT JOIN Q_BILLS w ON w.BILL = b.BILL",
    "Q_OWING": "SELECT b.BILL AS BILL, s.NAME AS SUPPLIER, b.SUPPLIER AS SUPPLIER_NO, b.DAY AS DAY, b.DAY + s.PAY_DAYS AS PAY_BY, w.AMOUNT AS AMOUNT, w.TO_PAY AS TO_PAY "
               "FROM BILLS b JOIN SUPPLIERS s ON s.SUPPLIER = b.SUPPLIER JOIN Q_BILLS w ON w.BILL = b.BILL",
    # the forecast each month was worked by: the last one that covers it, for a forecast only looks ahead
    "Q_IN_FORCE": "SELECT l.FOR_MONTH AS FOR_MONTH, MAX(f.FIRST_DAY) AS FIRST_DAY FROM FORECAST_LINES l JOIN FORECASTS f ON f.FORECAST = l.FORECAST GROUP BY l.FOR_MONTH",
    "Q_HULLS_WANTED": "SELECT h.PART AS PART, YEAR(o.WANTED) AS YEAR, MONTH(o.WANTED) AS MONTH, SUM(x.QTY) AS QTY FROM BOM_LINES h JOIN BOMS b ON b.BOM = h.BOM "
                      "JOIN ORDER_LINES x ON x.PART = b.PART JOIN ORDERS o ON o.SALESORDER = x.SALESORDER WHERE h.PART IN (SELECT PART FROM FORECAST_LINES) "
                      "GROUP BY h.PART, YEAR(o.WANTED), MONTH(o.WANTED)",
    # ---- the books
    "Q_YEARS": "SELECT l.ACCOUNT AS ACCOUNT, SUM(CASE WHEN e.DAY < '" + THIS_YEAR + "' THEN l.AMOUNT ELSE 0 END) AS BEFORE, "
               "SUM(CASE WHEN e.DAY < '" + THIS_YEAR + "' THEN 0 ELSE l.AMOUNT END) AS SINCE, SUM(l.AMOUNT) AS BALANCE, COUNT(*) AS LINES "
               "FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY GROUP BY l.ACCOUNT",
}


def words(column, pairs, other):
    return f"CASE {column} " + " ".join(f"WHEN '{k}' THEN '{v}'" for k, v in pairs) + f" ELSE {other} END"


def quoted(items):
    return ", ".join("'" + x + "'" for x in items)


def amounts(plus, sign):
    """The two columns of a statement, summed: 2025 and since. sign turns a credit into a plus."""
    return ", ".join(f"{sign}SUM(CASE WHEN ACCOUNT IN ({quoted(plus)}) THEN {c} ELSE 0 END) AS {c}" for c in ("BEFORE", "SINCE"))


def of(lines):
    return [a for accounts, _s in (books.ALL_LINES[x] for x in lines) for a in accounts]


def lines_of(sections):
    """One row for each line of a statement, in one pass over the accounts: sections is [(its name, orf_books' lines)]."""
    number, title, place, sign, inside, n = [], [], [], [], [], 0
    for section, lines in sections:
        for line in lines:
            n += 10
            accounts, way = books.ALL_LINES[line]
            inside += accounts
            number.append(f"WHEN ACCOUNT IN ({quoted(accounts)}) THEN {n}")
            title.append((n, line.replace("'", "''")))
            place.append((n, section))
            if way < 0:
                sign.append(n)
    amount = lambda c: f"ROUND(CASE WHEN g.NO IN ({', '.join(map(str, sign)) or '0'}) THEN 0 - g.{c} ELSE g.{c} END, 2) AS {c}"  # noqa: E731
    grouped = (f"SELECT CASE {' '.join(number)} END AS NO, SUM(BEFORE) AS BEFORE, SUM(SINCE) AS SINCE FROM Q_YEARS WHERE ACCOUNT IN ({quoted(inside)}) "
               f"GROUP BY CASE {' '.join(number)} END")
    return (f"SELECT g.NO AS NO, CASE {' '.join(f'WHEN g.NO = {k} THEN {chr(39)}{v}{chr(39)}' for k, v in place)} END AS SECTION, "
            f"CASE {' '.join(f'WHEN g.NO = {k} THEN {chr(39)}{v}{chr(39)}' for k, v in title)} END AS LINE, {amount('BEFORE')}, {amount('SINCE')} FROM ({grouped}) g")


def sum_row(at, section, text, lines, sign="0 - "):
    return f"SELECT {at} AS NO, '{section}' AS SECTION, '{text}' AS LINE, {amounts(of(lines), sign)} FROM Q_YEARS"


COSTS = [x for x in books.PROFIT if x not in books.INCOME]
_i, _n = len(books.INCOME) * 10 + 5, len(books.OWN) * 10 + 5
_m = _n + len(books.OWE) * 10
PARTLY["Q_PROFIT"] = " UNION ALL ".join([
    lines_of([("What came in", books.INCOME), ("What it cost", COSTS)]),
    sum_row(_i, "What came in", "EVERYTHING THAT CAME IN", books.INCOME),
    sum_row(900, "What it cost", "EVERYTHING IT COST", COSTS, ""),
    sum_row(910, "What is left", "PROFIT", books.PROFIT)])
PARTLY["Q_OWNS"] = " UNION ALL ".join([
    lines_of([("We own", books.OWN), ("We owe", books.OWE), ("The owners put in", books.OWNERS)]),
    sum_row(_n, "We own", "EVERYTHING WE OWN", books.OWN, ""),
    sum_row(_m, "We owe", "EVERYTHING WE OWE", books.OWE),
    sum_row(900, "The owners'' share", "Profit since the first day", books.PROFIT),
    sum_row(910, "The owners'' share", "WHAT IS LEFT FOR THE OWNERS", [*books.OWNERS, *books.PROFIT])])

SOURCE_WORDS = words("SOURCE", (("BUY", "We buy it"), ("ORDER", "Bought for one order"), ("MAKE", "We make it"), ("TRUCK", "By truck from Medford")), "SOURCE")
KIND_WORDS = words("KIND", (
    ("APPLIED", "Deposit used"), ("BILL", "Supplier bill"), ("COSTS", "Costs of the month"), ("HOURS", "Hours at an Erg"), ("INVOICE", "Invoice"),
    ("LOAN", "Bank loan"), ("MOVE", "Goods moved"), ("OFFPLAN", "Off the planned cost"), ("OPENING", "Opening balance"), ("OURTAX", "Business tax"),
    ("PAID", "We paid"), ("PAYRUN", "Pay day"), ("PAYTAX", "Payroll taxes paid"), ("RECEIVED", "Money came in"), ("SALESTAX", "Sales tax paid"),
    ("UNFINISHED", "Unfinished boats"), ("WARRANTY", "Set aside for warranty"), ("WEAR", "Wear on equipment")), "KIND")
MOVE_WORDS = words("m.KIND", (("OPENING", "There on day one"), ("BOUGHT", "Bought"), ("BUILT", "Built"), ("USED", "Used up"), ("SHIPPED", "Sent to a customer"),
                              ("TRUCKED", "On the truck")), "m.KIND")
FAMILY = "Kind of time"

ORDER_COLS = [ORDER, ("DAY", DAY, "Ordered", "Day it came in"), ("WHAT", "C40", "What", "The boat, or the first thing on the order"),
              ("NAME", "C40", "Customer", "Who ordered it"), ("NEXT", "C20", "What is next", "The next thing to do for it"),
              ("WANTED", DAY, "Wanted by", "Day the customer wants it"), ("NET", MONEY, "Price", "The whole order, before sales tax"),
              ("TO_PAY", MONEY, "Still to pay", "What the customer has not paid; before the invoice, without sales tax")]
OUTLET = ("OUTLET", "C40", "Taken at", "Where the order was taken")


def names(cols):
    return ", ".join(c[0] for c in cols)


def order_list(first, where, by):
    cols = first + ORDER_COLS + [OUTLET]
    return cols, "SELECT " + ", ".join(no("SALESORDER", "SALESORDER") if c[0] == "SALESORDER" else c[0] for c in cols) + f" FROM Q_NEXT{where} ORDER BY {by}"


LISTS = []


def add(name, desc, cols, sql):
    LISTS.append(dict(name=name, desc=desc, cols=cols, sql=sql))


# ------------------------------------------------------------------ Today
add("V_TODO", "Boats sold direct that are not finished and paid for, the one wanted first at the top", [
    ORDER, ("NEXT", "C20", "What is next", "The next thing to do for it"), ("WHAT", "C40", "Boat", "The boat on the order"), ("NAME", "C40", "Customer", "Who ordered it"),
    ("WANTED", DAY, "Wanted by", "Day the customer wants it"), ("ERG_NAME", "C40", "At which Erg", "Where the next step is done"), ("DONE", WHOLE, "Steps done", "Steps of its traveler that are done"),
    ("STEPS", WHOLE, "of", "Steps its traveler has"), ("TO_PAY", MONEY, "Still to pay", "What the customer has not paid; before the invoice, without sales tax"),
    ("WORK", "C40", "Work", "What is done at that Erg"), RUN],
    f"SELECT {no('SALESORDER', 'SALESORDER')}, NEXT, WHAT, NAME, WANTED, ERG_NAME, DONE, STEPS, TO_PAY, WORK, RUN FROM Q_LOOP ORDER BY WANTED, SALESORDER")
add("V_ORDER_LINES", "What is on an order", [
    ORDER, ("LINE", "I", "Line", "Line of the order"), ("NAME", "C40", "What", "Boat, option, trailer, motor or gear"), ("QTY", WHOLE, "How many", "How many"),
    ("PRICE", MONEY, "Price of one", "Price agreed"), ("NET", MONEY, "Together", "Before sales tax")],
    f"SELECT {no('l.SALESORDER', 'SALESORDER')}, l.LINE AS LINE, p.NAME AS NAME, CAST(l.QTY AS INT) AS QTY, l.PRICE AS PRICE, ROUND(l.QTY * l.PRICE, 2) AS NET FROM ORDER_LINES l "
    "JOIN PARTS p ON p.PART = l.PART ORDER BY SALESORDER, LINE")
STEP_COLS = [("STEP", "I", "Step", "Step of the recipe"), ("ERG_NAME", "C40", "Erg", "Where it is done"), ("WORK", "C40", "Work", "What is done"),
             ("MAKES", "C40", "Hands on", "What it hands to the next step"), ("PLANNED", QTY, "Planned minutes", "Labor minutes the recipe gives it"),
             ("MINUTES", QTY, "Minutes it took", "Labor minutes reported"), ("NAME", "C40", "Done by", "Who did it"), ("DONE_DAY", DAY, "Done on", "Day it was done")]
STEPS = ("s.STEP AS STEP, e.NAME AS ERG_NAME, t.WORK AS WORK, t.MAKES AS MAKES, t.MINUTES * r.QTY AS PLANNED, s.MINUTES AS MINUTES, w.NAME AS NAME, s.DONE_DAY AS DONE_DAY "
         "FROM RUN_STEPS s JOIN RUNS r ON r.RUN = s.RUN JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP JOIN ERGS e ON e.ERG = t.ERG "
         "LEFT JOIN RUN_CREW c ON c.RUN = s.RUN AND c.STEP = s.STEP LEFT JOIN PEOPLE w ON w.PERSON = c.PERSON")
add("V_ORDER_STEPS", "The steps of an order's boat, from Erg to Erg", [ORDER, RUN, *STEP_COLS],
    f"SELECT {no('r.SALESORDER', 'SALESORDER')}, {no('r.RUN', 'RUN')}, {STEPS} WHERE r.SALESORDER IS NOT NULL ORDER BY SALESORDER, RUN, STEP")
PART_COLS = [("NAME", "C40", "Part", "Part"), ("NEEDED", QTY, "Needed", "For the whole job, with offcuts"), ("TAKEN", QTY, "Taken", "Off the shelf for this job already"),
             ("ON_HAND", QTY, "On the shelf", "How many are there now"), ("UNIT", "C3", "Unit", "Unit it is counted in"), ("STEP", "I", "At step", "Step that takes it in")]
TAKES = ("n.NAME AS NAME, p.QTY AS NEEDED, COALESCE(u.USED, 0) AS TAKEN, k.ON_HAND AS ON_HAND, n.UNIT AS UNIT, p.STEP AS STEP FROM RUN_PARTS p JOIN RUNS r ON r.RUN = p.RUN "
         "JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS n ON n.PART = p.PART JOIN STOCK k ON k.PART = p.PART AND k.PLANT = b.PLANT LEFT JOIN Q_USED u ON u.RUN = p.RUN AND u.PART = p.PART")
add("V_ORDER_PARTS", "The parts an order's boat takes", [ORDER, *PART_COLS],
    f"SELECT {no('r.SALESORDER', 'SALESORDER')}, {TAKES} WHERE r.SALESORDER IS NOT NULL ORDER BY SALESORDER, STEP, NAME")
add("V_ORDER_BOOKS", "Every line in the books about an order", [
    ORDER, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("NAME", "C40", "Account", "Account"),
    ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"), ("ENTRY", "C10", "Entry", "Entry in the books")],
    f"SELECT {no('l.SALESORDER', 'SALESORDER')}, e.DAY AS DAY, {KIND_WORDS.replace('CASE KIND', 'CASE e.KIND').replace('ELSE KIND', 'ELSE e.KIND')} AS KIND, a.NAME AS NAME, "
    "l.AMOUNT AS AMOUNT, l.ENTRY AS ENTRY FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT "
    "WHERE l.SALESORDER IS NOT NULL ORDER BY SALESORDER, DAY, ENTRY")

# ------------------------------------------------------------------ Selling
CUSTOMER = ("CUSTOMER", "C10", "Customer no.", "Customer number")
_cols, _sql = order_list([], "", "DAY DESC, SALESORDER DESC")
add("V_ORDERS", "Every order, the newest first", _cols, _sql)
_cols, _sql = order_list([CUSTOMER], "", "DAY DESC, SALESORDER DESC")
add("V_THEIR_ORDERS", "A customer's orders", _cols, _sql)
INVOICE_COLS = [("INVOICE", "I", "Invoice", "Invoice number, and its number in the books"), ORDER, ("DAY", DAY, "Sent on", "Day it was sent"),
                ("NAME", "C40", "Customer", "Who it is for"), ("NET", MONEY, "Before tax", "The order"), ("TAX", MONEY, "Sales tax", "Sales tax charged"),
                ("TOTAL", MONEY, "Together", "What the invoice asks for"), ("TO_PAY", MONEY, "Still to pay", "What has not been paid")]
INVOICES = (f"SELECT {no('i.INVOICE', 'INVOICE')}, {no('i.SALESORDER', 'SALESORDER')}, i.DAY AS DAY, o.NAME AS NAME, o.NET AS NET, i.TAX AS TAX, o.NET + i.TAX AS TOTAL, "
            "o.TO_PAY AS TO_PAY FROM INVOICES i JOIN Q_ORDERS o ON o.SALESORDER = i.SALESORDER")
add("V_INVOICES", "Every invoice, the newest first", INVOICE_COLS, INVOICES + " ORDER BY INVOICE DESC")
add("V_PRICES", "What we ask for each thing we sell", [
    ("PART", "C40", "Part no.", "Part number"), ("NAME", "C40", "What", "What we sell"), ("FAMILY", "C9", "Goes with", "BOATS, MOTORS, TRAILERS, GEAR or OPTIONS"),
    ("DIRECT", MONEY, "Direct", "At our counters and boat shows; 0 when not sold there"), ("ONLINE", MONEY, "Web shop", "In the web shop; 0 when not sold there"),
    ("WHOLESALE", MONEY, "Wholesale", "To shops, guides and camps; 0 when not sold there")],
    "SELECT p.PART AS PART, p.NAME AS NAME, p.FAMILY AS FAMILY, " + ", ".join(f"MAX(CASE WHEN r.CHANNEL = '{c}' THEN r.PRICE ELSE 0 END) AS {c}" for c in ("DIRECT", "ONLINE", "WHOLESALE")) +
    " FROM PRICES r JOIN PARTS p ON p.PART = r.PART GROUP BY p.PART, p.NAME, p.FAMILY ORDER BY FAMILY, NAME")

# ------------------------------------------------------------------ The shop
add("V_QUEUE", "Travelers whose next step is at each Erg, the busiest first", [
    ("ERG", "C12", "Erg", "Erg"), ("NAME", "C40", "Name", "Its name"), ("PLANT", "C4", "Plant", "1000 Medford, 1100 Portland"), ("SPOTS", "I", "Spots", "Jobs it can hold at once"),
    ("WAITING", "I", "Jobs waiting", "Travelers whose next step is here"), ("HOURS", QTY, "Hours of work", "Planned labor hours of those steps"),
    ("SKILL", "C40", "Skill", "What the crew must be signed off for"), ("TOOLS", "C40", "Tools", "Main tools")],
    "SELECT e.ERG AS ERG, e.NAME AS NAME, e.PLANT AS PLANT, e.SPOTS AS SPOTS, COUNT(r.RUN) AS WAITING, ROUND(SUM(COALESCE(r.MINUTES, 0) * COALESCE(r.QTY, 0)) / 60.0, 1) AS HOURS, "
    "e.SKILL AS SKILL, e.TOOLS AS TOOLS FROM ERGS e LEFT JOIN Q_RUNS r ON r.ERG = e.ERG GROUP BY e.ERG, e.NAME, e.PLANT, e.SPOTS, e.SKILL, e.TOOLS ORDER BY WAITING DESC, ERG")
WAITS = [("NAME", "C40", "Making", "What it makes"), ("QTY", WHOLE, "How many", "How many"), ("WORK", "C40", "Next work", "What is done next"),
         ("DONE", "I", "Steps done", "Steps done"), ("STEPS", "I", "of", "Steps it has"), ("DUE_DAY", DAY, "Due", "Planned finish"),
         ("SALESORDER", "I", "For order", "Empty when it is made for the shelf")]
add("V_WAITING", "Travelers whose next step is at an Erg", [("ERG", "C12", "Erg", "Erg"), RUN, *WAITS],
    f"SELECT ERG, {no('RUN', 'RUN')}, NAME, CAST(QTY AS INT) AS QTY, WORK, DONE, STEPS, DUE_DAY, {no('SALESORDER', 'SALESORDER')} FROM Q_RUNS WHERE DONE < STEPS ORDER BY DUE_DAY, RUN")
add("V_RUNS", "Every traveler, the unfinished ones first", [RUN, WAITS[0], WAITS[1], ("PLANT", "C4", "Plant", "1000 Medford, 1100 Portland"),
                                                         ("ERG_NAME", "C40", "Now at", "Erg of the next step; empty when it is finished"), *WAITS[2:]],
    f"SELECT {no('RUN', 'RUN')}, NAME, CAST(QTY AS INT) AS QTY, PLANT, ERG_NAME, WORK, DONE, STEPS, DUE_DAY, {no('SALESORDER', 'SALESORDER')} FROM Q_RUNS "
    "ORDER BY CASE WHEN DONE < STEPS THEN 0 ELSE 1 END, RUN DESC")
add("V_RUN_STEPS", "The steps of a traveler", [RUN, *STEP_COLS], f"SELECT {no('r.RUN', 'RUN')}, {STEPS} ORDER BY RUN, STEP")
add("V_RUN_PARTS", "The parts of a traveler", [RUN, *PART_COLS], f"SELECT {no('r.RUN', 'RUN')}, {TAKES} ORDER BY RUN, STEP, NAME")
BOM = ("BOM", "C8", "Recipe", "Recipe number")
add("V_COOKBOOK", "The recipes: how each thing is made", [
    BOM, ("NAME", "C40", "Makes", "What it makes"), ("PLANT", "C4", "Plant", "1000 Medford, 1100 Portland"), ("VERSION", "I", "Version", "1 for the first"),
    ("STEPS", "I", "Steps", "How many steps"), ("HOURS", QTY, "Labor hours", "For one"), ("FROM_DAY", DAY, "Used from", "First day a traveler may use it")],
    "SELECT b.BOM AS BOM, p.NAME AS NAME, b.PLANT AS PLANT, b.VERSION AS VERSION, COUNT(*) AS STEPS, ROUND(SUM(s.MINUTES) / 60.0, 1) AS HOURS, b.FROM_DAY AS FROM_DAY "
    "FROM BOMS b JOIN PARTS p ON p.PART = b.PART JOIN BOM_STEPS s ON s.BOM = b.BOM GROUP BY b.BOM, p.NAME, b.PLANT, b.VERSION, b.FROM_DAY ORDER BY BOM")
add("V_BOM_STEPS", "A recipe's steps", [BOM, STEP_COLS[0], STEP_COLS[1], STEP_COLS[2], ("MINUTES", QTY, "Minutes", "Labor minutes for one"), STEP_COLS[3]],
    "SELECT s.BOM AS BOM, s.STEP AS STEP, e.NAME AS ERG_NAME, s.WORK AS WORK, s.MINUTES AS MINUTES, s.MAKES AS MAKES FROM BOM_STEPS s JOIN ERGS e ON e.ERG = s.ERG ORDER BY BOM, STEP")
add("V_BOM_PARTS", "A recipe's parts", [BOM, ("STEP", "I", "At step", "Step that takes it in"), ("NAME", "C40", "Part", "Part"), ("QTY", QTY, "For one", "Quantity for one"),
                                       ("UNIT", "C3", "Unit", "Unit it is counted in"), ("OFFCUT", "N5.2", "Offcuts %", "Planned offcuts, percent")],
    "SELECT l.BOM AS BOM, l.STEP AS STEP, p.NAME AS NAME, l.QTY AS QTY, p.UNIT AS UNIT, l.OFFCUT AS OFFCUT FROM BOM_LINES l JOIN PARTS p ON p.PART = l.PART ORDER BY BOM, STEP, NAME")
add("V_HULLS", "Every boat we built, by its hull number, the newest first", [
    ("HULL", "C14", "Hull number", "The number on the transom"), ("NAME", "C40", "Boat", "Boat"), ("BUILT", DAY, "Finished", "Day it was finished"),
    ("CUSTOMER", "C40", "Built for", "Its customer; empty when it was made for the shelf"), ("SALESORDER", "I", "Order", "Its order"), RUN],
    f"SELECT h.HULL AS HULL, p.NAME AS NAME, m.DAY AS BUILT, c.NAME AS CUSTOMER, {no('r.SALESORDER', 'SALESORDER')}, {no('h.RUN', 'RUN')} FROM HULLS h JOIN RUNS r ON r.RUN = h.RUN "
    "JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART JOIN MOVES m ON m.RUN = h.RUN AND m.KIND = 'BUILT' LEFT JOIN ORDERS o ON o.SALESORDER = r.SALESORDER "
    "LEFT JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER ORDER BY BUILT DESC, HULL DESC")

# ------------------------------------------------------------------ Parts
PART = ("PART", "C40", "Part no.", "Part number")
NAME = ("NAME", "C40", "What", "What it is")
PLANT = ("PLANT", "C4", "Plant", "1000 Medford, 1100 Portland")
SHELF_COLS = [PART, NAME, PLANT, ("ON_HAND", QTY, "On the shelf", "How many are there"), ("PROMISED", QTY, "Promised", "What open travelers will still take"),
              ("FREE", QTY, "Free", "On the shelf, less what is promised"), ("COMING", QTY, "On its way", "Bought, not here yet"),
              ("KEEP_MIN", QTY, "Keep at least", "Make or buy more below this; 0 when it is planned another way"), ("UNIT", "C3", "Unit", "Unit it is counted in"),
              ("WORTH", MONEY, "Worth", "At planned cost"), ("COMES", "C24", "Comes from", "How we get it")]
add("V_SHELF", "What is on the shelf in each plant", SHELF_COLS,
    f"SELECT PART, NAME, PLANT, ON_HAND, PROMISED, FREE, COMING, KEEP_MIN, UNIT, WORTH, {SOURCE_WORDS} AS COMES FROM Q_SHELF ORDER BY NAME, PLANT")
add("V_MOVES", "What came onto the shelf and what left it, the newest first", [
    PART, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), PLANT, ("QTY", QTY, "How many", "Plus onto the shelf, minus off it"),
    ("VALUE", MONEY, "Worth", "At planned cost"), ("PURCHASE", "C10", "Purchase", "Purchase it came on"), RUN, ORDER],
    f"SELECT m.PART AS PART, m.DAY AS DAY, {MOVE_WORDS} AS KIND, m.PLANT AS PLANT, m.QTY AS QTY, m.VALUE AS VALUE, m.PURCHASE AS PURCHASE, {no('m.RUN', 'RUN')}, "
    f"{no('m.SALESORDER', 'SALESORDER')} FROM MOVES m ORDER BY DAY DESC, m.MOVE DESC")
add("V_OFFERS", "Who sells it to us", [
    PART, ("SUPPLIER", "C40", "Supplier", "Who sells it"), ("PRICE", MONEY, "Price", "Price"), ("PRICE_PER", "I", "for", "this many"), ("UNIT", "C3", "Unit", "Unit"),
    ("DAYS", "I", "Days", "Days from order to arrival")],
    "SELECT o.PART AS PART, s.NAME AS SUPPLIER, o.PRICE AS PRICE, o.PRICE_PER AS PRICE_PER, p.UNIT AS UNIT, o.DAYS AS DAYS FROM OFFERS o JOIN SUPPLIERS s ON s.SUPPLIER = o.SUPPLIER "
    "JOIN PARTS p ON p.PART = o.PART ORDER BY PART")
PURCHASE = ("PURCHASE", "C10", "Purchase", "Purchase number")
BUY_COLS = [PURCHASE, ("STATE", "C20", "Where it stands", "On its way, here, or paid"), ("SUPPLIER", "C40", "Supplier", "Who sells it"), PLANT,
            ("ORDERED", DAY, "Ordered", "Day it was ordered"), ("DUE", DAY, "Due", "Day it should arrive"), ("CAME", DAY, "Came", "Day it arrived"),
            ("AMOUNT", MONEY, "Price", "Price agreed for all of it")]
add("V_PURCHASES", "What we ordered from suppliers, the newest first", BUY_COLS, f"SELECT {names(BUY_COLS)} FROM Q_BUYS ORDER BY PURCHASE DESC")
add("V_PURCHASE_LINES", "What is on a purchase", [PURCHASE, ("LINE", "I", "Line", "Line"), NAME, ("QTY", QTY, "How many", "How many"), ("UNIT", "C3", "Unit", "Unit"),
                                                 ("PRICE", MONEY, "Price", "Price agreed"), ("PRICE_PER", "I", "for", "this many"), ("AMOUNT", MONEY, "Together", "For the line")],
    "SELECT l.PURCHASE AS PURCHASE, l.LINE AS LINE, p.NAME AS NAME, l.QTY AS QTY, p.UNIT AS UNIT, l.PRICE AS PRICE, l.PRICE_PER AS PRICE_PER, "
    "ROUND(l.QTY * l.PRICE / l.PRICE_PER, 2) AS AMOUNT FROM PURCH_LINES l JOIN PARTS p ON p.PART = l.PART ORDER BY PURCHASE, LINE")
BILL_COLS = [("BILL", "C10", "Bill", "Bill number"), ("SUPPLIER", "C40", "Supplier", "Who sent it"), ("DAY", DAY, "Came on", "Day it came"), ("PAY_BY", DAY, "Pay by", "Last day to pay it"),
             ("AMOUNT", MONEY, "Asks for", "What it asks for"), ("TO_PAY", MONEY, "Still to pay", "What we have not paid")]
add("V_BILLS", "Suppliers' bills, the newest first", BILL_COLS, f"SELECT {names(BILL_COLS)} FROM Q_OWING ORDER BY BILL DESC")
_s = [("SUPPLIER", "C10", "Supplier no.", "Supplier number")]
add("V_THEIR_PURCHASES", "What we ordered from a supplier", _s + BUY_COLS[:2] + BUY_COLS[3:],
    f"SELECT SUPPLIER_NO AS SUPPLIER, {names(BUY_COLS[:2] + BUY_COLS[3:])} FROM Q_BUYS ORDER BY PURCHASE DESC")
add("V_THEY_SELL", "What a supplier sells us", _s + [PART, NAME, ("PRICE", MONEY, "Price", "Price"), ("PRICE_PER", "I", "for", "this many"), ("UNIT", "C3", "Unit", "Unit"),
                                                      ("DAYS", "I", "Days", "Days from order to arrival")],
    "SELECT o.SUPPLIER AS SUPPLIER, o.PART AS PART, p.NAME AS NAME, o.PRICE AS PRICE, o.PRICE_PER AS PRICE_PER, p.UNIT AS UNIT, o.DAYS AS DAYS FROM OFFERS o "
    "JOIN PARTS p ON p.PART = o.PART ORDER BY SUPPLIER, NAME")

# ------------------------------------------------------------------ The books
ENTRY = ("ENTRY", "C10", "Entry", "Entry number; an invoice's entry has the invoice's number")
add("V_ENTRIES", "What happened, in dollars, the newest first", [
    ENTRY, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("SOURCE", "C12", "From", "The paper it came from"),
    ("AMOUNT", MONEY, "Dollars", "All its debits together, which are its credits too"), ("LINES", "I", "Lines", "How many lines")],
    f"SELECT e.ENTRY AS ENTRY, e.DAY AS DAY, {KIND_WORDS.replace('CASE KIND', 'CASE e.KIND').replace('ELSE KIND', 'ELSE e.KIND')} AS KIND, e.SOURCE AS SOURCE, "
    "SUM(CASE WHEN l.AMOUNT > 0 THEN l.AMOUNT ELSE 0 END) AS AMOUNT, COUNT(*) AS LINES FROM ENTRIES e JOIN ENTRY_LINES l ON l.ENTRY = e.ENTRY "
    "GROUP BY e.ENTRY, e.DAY, e.KIND, e.SOURCE ORDER BY DAY DESC, ENTRY DESC LIMIT 200")
add("V_ENTRY_LINES", "The lines of an entry: they add up to zero", [
    ENTRY, ("LINE", "I", "Line", "Line"), ("ACCOUNT", "C6", "Account", "Account"), ("NAME", "C40", "Its name", "The account's name"), ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"),
    ("PART", "C40", "Part no.", "Part it is about"), RUN, ORDER],
    f"SELECT l.ENTRY AS ENTRY, l.LINE AS LINE, l.ACCOUNT AS ACCOUNT, a.NAME AS NAME, l.AMOUNT AS AMOUNT, l.PART AS PART, {no('l.RUN', 'RUN')}, {no('l.SALESORDER', 'SALESORDER')} "
    "FROM ENTRY_LINES l JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT ORDER BY ENTRY, LINE")
ACCOUNT = ("ACCOUNT", "C6", "Account", "Account number")
add("V_ACCOUNTS", "Every account and what is in it", [
    ACCOUNT, ("NAME", "C40", "Name", "Its name"), ("KIND", "C24", "Kind", "What it tells"), ("BEFORE", MONEY, "At the end of 2025", "Plus is a debit, minus a credit"),
    ("SINCE", MONEY, "Since then", "What the steps in this app changed"), ("BALANCE", MONEY, "Now", "Both together"), ("LINES", "I", "Lines", "Lines in the books")],
    "SELECT a.ACCOUNT AS ACCOUNT, a.NAME AS NAME, " + words("a.KIND", (("OWN", "We own"), ("OWE", "We owe"), ("OWNERS", "The owners put in"), ("INCOME", "Came in"), ("COST", "Cost"),
                                                                          ("INSIDE", "Between Ergs and runs")), "a.KIND") +
    " AS KIND, y.BEFORE AS BEFORE, y.SINCE AS SINCE, y.BALANCE AS BALANCE, y.LINES AS LINES FROM ACCOUNTS a JOIN Q_YEARS y ON y.ACCOUNT = a.ACCOUNT ORDER BY ACCOUNT")
add("V_ACCOUNT_LINES", "What went into an account, the newest first", [
    ACCOUNT, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"),
    ("ENTRY", "C10", "Entry", "Entry in the books"), ORDER, RUN],
    f"SELECT l.ACCOUNT AS ACCOUNT, e.DAY AS DAY, {KIND_WORDS.replace('CASE KIND', 'CASE e.KIND').replace('ELSE KIND', 'ELSE e.KIND')} AS KIND, l.AMOUNT AS AMOUNT, l.ENTRY AS ENTRY, "
    f"{no('l.SALESORDER', 'SALESORDER')}, {no('l.RUN', 'RUN')} FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY ORDER BY DAY DESC, ENTRY DESC")
add("V_EQUIPMENT", "What the shop owns to work with", [
    ("ITEM", "C10", "Item", "Item"), ("NAME", "C40", "What it is", "What it is"), ("CENTER", "C40", "Used by", "Cost center that uses it"), ("FROM_DAY", DAY, "On the books from", "First day"),
    ("WORTH", MONEY, "Worth that day", "What it was worth that day"), ("YEARS", "I", "Years left", "From that day")],
    "SELECT q.ITEM AS ITEM, q.NAME AS NAME, c.NAME AS CENTER, q.FROM_DAY AS FROM_DAY, q.WORTH AS WORTH, q.YEARS AS YEARS FROM EQUIPMENT q "
    "JOIN COSTCENTERS c ON c.COSTCENTER = q.COSTCENTER ORDER BY ITEM")

# ------------------------------------------------------------------ People. No pay: PAYRATES and PAYLINES are not in the app at all
PERSON = ("PERSON", "C6", "Number", "Person number")
add("V_PEOPLE", "Who works here. What they are paid is not in this app", [
    PERSON, ("NAME", "C40", "Name", "Name"), ("JOB", "C40", "Job", "Job"), ("TEAM", "C6", "Team", "OFFICE or FLOOR"), ("PLANT", "C4", "Plant", "Empty for the Bend office"),
    ("BOSS", "C40", "Reports to", "Who they report to"), ("FIRST_DAY", DAY, "First day", "First day"), ("LAST_DAY", DAY, "Last day", "Empty for people who stay")],
    "SELECT p.PERSON AS PERSON, p.NAME AS NAME, p.JOB AS JOB, p.TEAM AS TEAM, p.PLANT AS PLANT, b.NAME AS BOSS, p.FIRST_DAY AS FIRST_DAY, p.LAST_DAY AS LAST_DAY "
    "FROM PEOPLE p LEFT JOIN PEOPLE b ON b.PERSON = p.BOSS ORDER BY PERSON")
add("V_SKILLS", "What a person is signed off for", [PERSON, ("KIND", "C8", "Kind of work", "As at the Ergs"), ("SIGNED_OFF", DAY, "Signed off", "Day they were signed off")],
    "SELECT PERSON, KIND, SIGNED_OFF FROM SKILLS ORDER BY PERSON, KIND")
add("V_THEIR_WORK", "The steps a person did, the newest first", [
    PERSON, ("DONE_DAY", DAY, "Day", "Day"), ("ERG_NAME", "C40", "Erg", "Where"), ("WORK", "C40", "Work", "What they did"), ("NAME", "C40", "For", "What was being made"),
    ("MINUTES", QTY, "Minutes", "Labor minutes"), RUN],
    f"SELECT c.PERSON AS PERSON, s.DONE_DAY AS DONE_DAY, e.NAME AS ERG_NAME, t.WORK AS WORK, p.NAME AS NAME, s.MINUTES AS MINUTES, {no('s.RUN', 'RUN')} FROM RUN_CREW c "
    "JOIN RUN_STEPS s ON s.RUN = c.RUN AND s.STEP = c.STEP JOIN RUNS r ON r.RUN = s.RUN JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART "
    "JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP JOIN ERGS e ON e.ERG = t.ERG ORDER BY DONE_DAY DESC, RUN DESC")
add("V_TIME", "A person's hours in the generated year", [PERSON, ("KIND", "C24", FAMILY, "Kind of time"), ("HOURS", QTY, "Hours", "Hours"), ("DAYS", "I", "Days", "On how many days")],
    "SELECT PERSON, " + words("KIND", (("WORK", "Work"), ("EXTRA", "Overtime"), ("HOLIDAY", "Holiday"), ("VACATION", "Vacation"), ("SICK", "Sick")), "KIND") +
    " AS KIND, SUM(HOURS) AS HOURS, COUNT(*) AS DAYS FROM TIMECARDS GROUP BY PERSON, KIND ORDER BY PERSON, HOURS DESC")

# ------------------------------------------------------------------ Reports
add("R_BOATS", "Sales by boat: what each brought in and what it cost to build", [
    ("NAME", "C40", "Boat", "Boat"), ("SOLD", "I", "Sold", "Boats invoiced"), ("SALES", MONEY, "Sales", "Before sales tax"), ("COST", MONEY, "Cost to build", "At planned cost"),
    ("LEFT_OVER", MONEY, "Left over", "Sales less that cost. Rent, the office and the rest still come out of it"), ("EACH", MONEY, "Left over on each", "For one boat")],
    "SELECT p.NAME AS NAME, CAST(SUM(l.QTY) AS INT) AS SOLD, SUM(l.QTY * l.PRICE) AS SALES, SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2)) AS COST, "
    "SUM(l.QTY * l.PRICE) - SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2)) AS LEFT_OVER, ROUND((SUM(l.QTY * l.PRICE) - SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2))) / SUM(l.QTY), 2) AS EACH "
    "FROM INVOICES i JOIN ORDERS o ON o.SALESORDER = i.SALESORDER JOIN ORDER_LINES l ON l.SALESORDER = i.SALESORDER JOIN PARTS p ON p.PART = l.PART "
    "JOIN STOCK k ON k.PART = l.PART AND k.PLANT = o.PLANT WHERE p.FAMILY = 'BOATS' GROUP BY p.NAME ORDER BY LEFT_OVER DESC")
TWO_YEARS = [("SECTION", "C24", "Part", "Part of the statement"), ("LINE", "C48", "Line", "Line"), ("BEFORE", MONEY, "2025", "The generated year"),
             ("SINCE", MONEY, "2026 so far", "What the steps in this app added"), ("NOW", MONEY, "Together", "Both")]
add("R_PROFIT", "Profit and loss: what came in, what it cost, and what is left. The parts in a boat count as a cost until it is finished", TWO_YEARS, "SELECT SECTION, LINE, BEFORE, SINCE, BEFORE + SINCE AS NOW FROM Q_PROFIT ORDER BY NO")
add("R_OWNS", "What we own and what we owe", [*TWO_YEARS[:2], ("BEFORE", MONEY, "At the end of 2025", "The generated year"), ("SINCE", MONEY, "Change since then", "What the steps in this app changed"),
                                             ("NOW", MONEY, "Now", "Both")], "SELECT SECTION, LINE, BEFORE, SINCE, BEFORE + SINCE AS NOW FROM Q_OWNS ORDER BY NO")
add("R_THEY_OWE", "Customers who owe us", INVOICE_COLS, INVOICES + " WHERE o.TO_PAY > 0 ORDER BY DAY, INVOICE")
add("R_WE_OWE", "Suppliers' bills we have not paid", BILL_COLS, f"SELECT {names(BILL_COLS)} FROM Q_OWING WHERE TO_PAY > 0 ORDER BY PAY_BY, BILL")
add("R_TO_BUY", "What to buy or make: what is free or coming is less than orders need and we keep", [*SHELF_COLS[:7], ("ASKED", QTY, "Orders need", "Orders with no traveler yet, and what goes along with a boat"), SHELF_COLS[7], ("SHORT", QTY, "Short by", "What brings it back to what we keep"), *SHELF_COLS[8:]],
    "SELECT x.* FROM (SELECT s.PART AS PART, s.NAME AS NAME, s.PLANT AS PLANT, s.ON_HAND AS ON_HAND, s.PROMISED AS PROMISED, s.FREE AS FREE, s.COMING AS COMING, "
    "COALESCE(a.QTY, 0) + COALESCE(g.QTY, 0) AS ASKED, s.KEEP_MIN AS KEEP_MIN, s.KEEP_MIN + COALESCE(a.QTY, 0) + COALESCE(g.QTY, 0) - s.FREE - s.COMING AS SHORT, s.UNIT AS UNIT, "
    f"s.WORTH AS WORTH, {SOURCE_WORDS.replace('SOURCE', 's.SOURCE')} AS COMES FROM Q_SHELF s LEFT JOIN Q_ASKED a ON a.PART = s.PART AND a.PLANT = s.PLANT "
    "LEFT JOIN Q_ALONG g ON g.PART = s.PART AND g.PLANT = s.PLANT) x WHERE x.SHORT > 0 ORDER BY COMES, NAME")
add("R_COMING", "Parts on their way to us", BUY_COLS, f"SELECT {names(BUY_COLS)} FROM Q_BUYS WHERE CAME IS NULL ORDER BY DUE, PURCHASE")
add("R_LATE", "Boats that reached their customer after the day they were wanted, or are late now", [
    ORDER, ("WHAT", "C40", "Boat", "Boat"), ("NAME", "C40", "Customer", "Who ordered it"), ("DAY", DAY, "Ordered", "Day it came in"), ("WANTED", DAY, "Wanted by", "Day the customer wanted it"),
    ("SENT", DAY, "Sent on", "Empty when it is still here"), ("NEXT", "C20", "What is next", "The next thing to do for it")],
    f"SELECT {no('SALESORDER', 'SALESORDER')}, WHAT, NAME, DAY, WANTED, SENT, NEXT FROM Q_NEXT WHERE BOAT <> '' AND (SENT > WANTED OR (SENT IS NULL AND WANTED < {TODAY})) ORDER BY WANTED DESC, SALESORDER")
add("R_GUESS", "The forecast of each month in 2025, beside what customers wanted. No forecast is made in the app for 2026 yet", [
    ("PART", "C40", "Hull", "What we weld before the orders come"), ("FOR_MONTH", DAY, "Month", "First day of the month"), ("WANTED", WHOLE, "Boats guessed", "By the forecast in force that month"),
    ("ASKED", WHOLE, "Boats ordered", "Wanted by customers that month"), ("OFF", WHOLE, "Guess was over by", "Minus is too few"), ("TO_MAKE", WHOLE, "Hulls to weld", "What the forecast told the welders to start")],
    "SELECT l.PART AS PART, l.FOR_MONTH AS FOR_MONTH, l.WANTED AS WANTED, CAST(COALESCE(q.QTY, 0) AS INT) AS ASKED, CAST(l.WANTED - COALESCE(q.QTY, 0) AS INT) AS OFF, l.TO_MAKE AS TO_MAKE "
    "FROM FORECAST_LINES l JOIN FORECASTS f ON f.FORECAST = l.FORECAST JOIN Q_IN_FORCE i ON i.FOR_MONTH = l.FOR_MONTH AND i.FIRST_DAY = f.FIRST_DAY LEFT JOIN Q_HULLS_WANTED q ON q.PART = l.PART AND q.YEAR = YEAR(l.FOR_MONTH) AND q.MONTH = MONTH(l.FOR_MONTH) "
    "ORDER BY FOR_MONTH, PART")
add("R_ERGS", "Hours at each Erg: planned and reported", [
    ("ERG", "C12", "Erg", "Erg"), ("NAME", "C40", "Name", "Its name"), ("STEPS", "I", "Steps done", "Steps reported there"), ("PLANNED", QTY, "Planned hours", "By the recipes"),
    ("HOURS", QTY, "Hours it took", "Reported"), ("OVER", QTY, "Over the plan", "Minus is faster than planned")],
    "SELECT e.ERG AS ERG, e.NAME AS NAME, COUNT(*) AS STEPS, ROUND(SUM(t.MINUTES * r.QTY) / 60, 1) AS PLANNED, ROUND(SUM(s.MINUTES) / 60, 1) AS HOURS, "
    "ROUND((SUM(s.MINUTES) - SUM(t.MINUTES * r.QTY)) / 60, 1) AS OVER FROM RUN_STEPS s JOIN RUNS r ON r.RUN = s.RUN JOIN BOM_STEPS t ON t.BOM = r.BOM AND t.STEP = s.STEP "
    "JOIN ERGS e ON e.ERG = t.ERG WHERE s.REPORT IS NOT NULL GROUP BY e.ERG, e.NAME ORDER BY ERG")
add("R_CASH", "Money in the bank, month by month", [
    ("YEAR", "I", "Year", "Year"), ("MONTH", "I", "Month", "Month"), ("CAME_IN", MONEY, "Came in", "Into the bank"), ("WENT_OUT", MONEY, "Went out", "Out of the bank"),
    ("CHANGE", MONEY, "Change", "One less the other")],
    "SELECT YEAR(e.DAY) AS YEAR, MONTH(e.DAY) AS MONTH, SUM(CASE WHEN l.AMOUNT > 0 THEN l.AMOUNT ELSE 0 END) AS CAME_IN, SUM(CASE WHEN l.AMOUNT < 0 THEN 0 - l.AMOUNT ELSE 0 END) AS WENT_OUT, "
    "SUM(l.AMOUNT) AS CHANGE FROM ENTRY_LINES l JOIN ENTRIES e ON e.ENTRY = l.ENTRY WHERE l.ACCOUNT = '110000' GROUP BY YEAR(e.DAY), MONTH(e.DAY) ORDER BY YEAR, MONTH")

# ------------------------------------------------------------------ what the boxes on the input forms offer
_who = "SELECT " + no("SALESORDER", "SALESORDER") + ", CAST(SALESORDER AS INT) || ' ' || WHAT AS WHAT, NAME FROM Q_LOOP"
CHOICES = {
    "C_BOATS": "SELECT p.PART AS PART, p.NAME AS NAME, r.PRICE AS PRICE FROM BOMS b JOIN PARTS p ON p.PART = b.PART JOIN PRICES r ON r.PART = p.PART AND r.CHANNEL = 'DIRECT' "
               "WHERE p.FAMILY = 'BOATS' GROUP BY p.PART, p.NAME, r.PRICE ORDER BY NAME",
    "C_CUSTOMERS": "SELECT CUSTOMER, NAME, CITY, CAST(CUSTOMER AS INT) AS NO FROM CUSTOMERS WHERE KIND IN ('FAMILY', 'GUIDE') ORDER BY NAME, CUSTOMER",
    "C_OUTLETS": "SELECT OUTLET, NAME FROM OUTLETS WHERE CHANNEL = 'DIRECT' ORDER BY NAME",
    "C_STATES": "SELECT STATE FROM SALESTAX GROUP BY STATE ORDER BY STATE",
    "C_OPTIONS": "SELECT p.PART AS PART, p.NAME AS NAME, r.PRICE AS PRICE FROM PARTS p JOIN PRICES r ON r.PART = p.PART AND r.CHANNEL = 'DIRECT' WHERE p.PART IN ("
                 + ", ".join(repr(p) for p in co.OPTIONS) + ") ORDER BY NAME",
    "C_GEAR": "SELECT p.PART AS PART, p.NAME AS NAME, r.PRICE AS PRICE FROM PARTS p JOIN PRICES r ON r.PART = p.PART AND r.CHANNEL = 'DIRECT' WHERE p.FAMILY = 'GEAR' ORDER BY NAME",
    "C_DEPOSIT": _who + " WHERE NEXT = 'Take the deposit' ORDER BY WANTED, SALESORDER",
    "C_UNSENT": _who + " WHERE SENT IS NULL ORDER BY WANTED, SALESORDER",
    "C_OPEN": _who + " WHERE NEXT = 'Open the traveler' ORDER BY WANTED, SALESORDER",
    "C_DELIVER": _who + " WHERE NEXT = 'Deliver' ORDER BY WANTED, SALESORDER",
    "C_INVOICE": _who + " WHERE NEXT = 'Send the invoice' ORDER BY WANTED, SALESORDER",
    "C_COLLECT": _who + " WHERE NEXT = 'Take the payment' ORDER BY WANTED, SALESORDER",
    "C_PAPER": f"SELECT {no('i.INVOICE', 'INVOICE')}, CAST(i.INVOICE AS INT) || ' ' || c.NAME AS WHAT, i.DAY AS DAY FROM INVOICES i JOIN ORDERS o ON o.SALESORDER = i.SALESORDER "
               "JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER ORDER BY INVOICE DESC",
    "C_RUNS": f"SELECT {no('RUN', 'RUN')}, CAST(RUN AS INT) || ' ' || NAME AS WHAT, ERG_NAME, WORK FROM Q_RUNS WHERE DONE < STEPS ORDER BY DUE_DAY, RUN",
    "C_CREW": "SELECT p.PERSON AS PERSON, p.NAME AS NAME, p.JOB AS JOB, l.CITY AS CITY FROM PEOPLE p JOIN PLANTS l ON l.PLANT = p.PLANT WHERE p.TEAM = 'FLOOR' AND p.LAST_DAY IS NULL ORDER BY NAME",
    "C_PLANTS": "SELECT PLANT, NAME FROM PLANTS ORDER BY PLANT",
    "C_BUYABLE": "SELECT p.PART AS PART, p.NAME AS NAME, p.UNIT AS UNIT, s.NAME AS SUPPLIER FROM OFFERS o JOIN PARTS p ON p.PART = o.PART JOIN SUPPLIERS s ON s.SUPPLIER = o.SUPPLIER ORDER BY NAME",
    "C_ARRIVE": "SELECT PURCHASE, PURCHASE || ' ' || SUPPLIER AS WHAT, STATE, DUE FROM Q_BUYS WHERE CAME IS NULL AND ORDERED IS NOT NULL ORDER BY DUE, PURCHASE",
    "C_BILL": "SELECT PURCHASE, PURCHASE || ' ' || SUPPLIER AS WHAT, AMOUNT FROM Q_BUYS WHERE STATE = 'Here, no bill yet' ORDER BY PURCHASE",
    "C_PAY": "SELECT BILL, BILL || ' ' || SUPPLIER AS WHAT, TO_PAY, PAY_BY FROM Q_OWING WHERE TO_PAY > 0 ORDER BY PAY_BY, BILL",
    "C_MAKE": "SELECT b.BOM AS BOM, p.NAME AS NAME, l.CITY AS CITY FROM BOMS b JOIN PARTS p ON p.PART = b.PART JOIN PLANTS l ON l.PLANT = b.PLANT WHERE p.FAMILY <> 'BOATS' OR p.KIND <> 'PRODUCT' "
              "ORDER BY NAME, CITY",
    "C_TRUCK": "SELECT p.PART AS PART, p.NAME AS NAME, s.ON_HAND AS ON_HAND FROM STOCK s JOIN PARTS p ON p.PART = s.PART WHERE s.PLANT = '" + co.MEDFORD + "' AND s.PART IN ("
               + ", ".join(repr(p) for p in co.SENT_TO_PORTLAND) + ") ORDER BY NAME",
}
