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
from company_kit.app_lists import DAY, MONEY, NAME, ORDER, PART, QTY, STEP_COLS, STEPS, TODAY, WHOLE, Lists, no, shared, statements, words

DEPOSITS, OWED_TO_US = "212000", "121000"
PLANT = ("PLANT", "C4", "Plant", "1000 Medford, 1100 Portland")

RUN = ("RUN", "I", "Traveler", "The paper that goes through the shop with one job")
kit = Lists(RUN, {"BILL": "Supplier bill", "UNFINISHED": "Unfinished boats"}, PLANT[3], "Empty for the Bend office")
add, LISTS = kit.add, kit.lists


PARTLY = {
    # ---- the shop
    **shared("Q_STEPS", "Q_RUNS"),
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
    **shared("Q_USED", "Q_OPEN", "Q_PROMISED", "Q_CAME", "Q_COMING"),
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
    **shared("Q_COST", "Q_BILLED", "Q_BILLS", "Q_BUYS", "Q_OWING"),
    # the forecast each month was worked by: the last one that covers it, for a forecast only looks ahead
    "Q_IN_FORCE": "SELECT l.FOR_MONTH AS FOR_MONTH, MAX(f.FIRST_DAY) AS FIRST_DAY FROM FORECAST_LINES l JOIN FORECASTS f ON f.FORECAST = l.FORECAST GROUP BY l.FOR_MONTH",
    "Q_HULLS_WANTED": "SELECT h.PART AS PART, YEAR(o.WANTED) AS YEAR, MONTH(o.WANTED) AS MONTH, SUM(x.QTY) AS QTY FROM BOM_LINES h JOIN BOMS b ON b.BOM = h.BOM "
                      "JOIN ORDER_LINES x ON x.PART = b.PART JOIN ORDERS o ON o.SALESORDER = x.SALESORDER WHERE h.PART IN (SELECT PART FROM FORECAST_LINES) "
                      "GROUP BY h.PART, YEAR(o.WANTED), MONTH(o.WANTED)",
    # ---- the books
    **shared("Q_YEARS"),
}


PARTLY.update(statements(books.LINES))

SOURCE_WORDS = words("SOURCE", (("BUY", "We buy it"), ("ORDER", "Bought for one order"), ("MAKE", "We make it"), ("TRUCK", "By truck from Medford")), "SOURCE")
MOVE_WORDS = words("m.KIND", (("OPENING", "There on day one"), ("BOUGHT", "Bought"), ("BUILT", "Built"), ("USED", "Used up"), ("SHIPPED", "Sent to a customer"),
                              ("TRUCKED", "On the truck")), "m.KIND")

ORDER_COLS = [ORDER, ("DAY", DAY, "Ordered", "Day it came in"), ("WHAT", "C40", "What", "The boat, or the first thing on the order"),
              ("NAME", "C40", "Customer", "Who ordered it"), ("NEXT", "C20", "What is next", "The next thing to do for it"),
              ("WANTED", DAY, "Wanted by", "Day the customer wants it"), ("NET", MONEY, "Price", "The whole order, before sales tax"),
              ("TO_PAY", MONEY, "Still to pay", "What the customer has not paid; before the invoice, without sales tax")]
OUTLET = ("OUTLET", "C40", "Taken at", "Where the order was taken")


def order_list(first, where, by):
    cols = first + ORDER_COLS + [OUTLET]
    return cols, "SELECT " + ", ".join(no("SALESORDER", "SALESORDER") if c[0] == "SALESORDER" else c[0] for c in cols) + f" FROM Q_NEXT{where} ORDER BY {by}"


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
    f"SELECT {no('l.SALESORDER', 'SALESORDER')}, e.DAY AS DAY, {kit.kind} AS KIND, a.NAME AS NAME, "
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
kit.run_steps()
add("V_RUN_PARTS", "The parts of a traveler", [RUN, *PART_COLS], f"SELECT {no('r.RUN', 'RUN')}, {TAKES} ORDER BY RUN, STEP, NAME")
kit.recipes()
add("V_HULLS", "Every boat we built, by its hull number, the newest first", [
    ("HULL", "C14", "Hull number", "The number on the transom"), ("NAME", "C40", "Boat", "Boat"), ("BUILT", DAY, "Finished", "Day it was finished"),
    ("CUSTOMER", "C40", "Built for", "Its customer; empty when it was made for the shelf"), ("SALESORDER", "I", "Order", "Its order"), RUN],
    f"SELECT h.HULL AS HULL, p.NAME AS NAME, m.DAY AS BUILT, c.NAME AS CUSTOMER, {no('r.SALESORDER', 'SALESORDER')}, {no('h.RUN', 'RUN')} FROM HULLS h JOIN RUNS r ON r.RUN = h.RUN "
    "JOIN BOMS b ON b.BOM = r.BOM JOIN PARTS p ON p.PART = b.PART JOIN MOVES m ON m.RUN = h.RUN AND m.KIND = 'BUILT' LEFT JOIN ORDERS o ON o.SALESORDER = r.SALESORDER "
    "LEFT JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER ORDER BY BUILT DESC, HULL DESC")

# ------------------------------------------------------------------ Parts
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
kit.offers()
kit.purchases()
kit.of_a_supplier()

# ------------------------------------------------------------------ The books
kit.books()

# ------------------------------------------------------------------ People. No pay: PAYRATES and PAYLINES are not in the app at all
kit.people()

# ------------------------------------------------------------------ Reports
add("R_BOATS", "Sales by boat: what each brought in and what it cost to build", [
    ("NAME", "C40", "Boat", "Boat"), ("SOLD", "I", "Sold", "Boats invoiced"), ("SALES", MONEY, "Sales", "Before sales tax"), ("COST", MONEY, "Cost to build", "At planned cost"),
    ("LEFT_OVER", MONEY, "Left over", "Sales less that cost. Rent, the office and the rest still come out of it"), ("EACH", MONEY, "Left over on each", "For one boat")],
    "SELECT p.NAME AS NAME, CAST(SUM(l.QTY) AS INT) AS SOLD, SUM(l.QTY * l.PRICE) AS SALES, SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2)) AS COST, "
    "SUM(l.QTY * l.PRICE) - SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2)) AS LEFT_OVER, ROUND((SUM(l.QTY * l.PRICE) - SUM(ROUND(l.QTY * k.COST / k.COST_PER, 2))) / SUM(l.QTY), 2) AS EACH "
    "FROM INVOICES i JOIN ORDERS o ON o.SALESORDER = i.SALESORDER JOIN ORDER_LINES l ON l.SALESORDER = i.SALESORDER JOIN PARTS p ON p.PART = l.PART "
    "JOIN STOCK k ON k.PART = l.PART AND k.PLANT = o.PLANT WHERE p.FAMILY = 'BOATS' GROUP BY p.NAME ORDER BY LEFT_OVER DESC")
kit.profit("The parts in a boat count as a cost until it is finished")
add("R_THEY_OWE", "Customers who owe us", INVOICE_COLS, INVOICES + " WHERE o.TO_PAY > 0 ORDER BY DAY, INVOICE")
kit.we_owe()
add("R_TO_BUY", "What to buy or make: what is free or coming is less than orders need and we keep", [*SHELF_COLS[:7], ("ASKED", QTY, "Orders need", "Orders with no traveler yet, and what goes along with a boat"), SHELF_COLS[7], ("SHORT", QTY, "Short by", "What brings it back to what we keep"), *SHELF_COLS[8:]],
    "SELECT x.* FROM (SELECT s.PART AS PART, s.NAME AS NAME, s.PLANT AS PLANT, s.ON_HAND AS ON_HAND, s.PROMISED AS PROMISED, s.FREE AS FREE, s.COMING AS COMING, "
    "COALESCE(a.QTY, 0) + COALESCE(g.QTY, 0) AS ASKED, s.KEEP_MIN AS KEEP_MIN, s.KEEP_MIN + COALESCE(a.QTY, 0) + COALESCE(g.QTY, 0) - s.FREE - s.COMING AS SHORT, s.UNIT AS UNIT, "
    f"s.WORTH AS WORTH, {SOURCE_WORDS.replace('SOURCE', 's.SOURCE')} AS COMES FROM Q_SHELF s LEFT JOIN Q_ASKED a ON a.PART = s.PART AND a.PLANT = s.PLANT "
    "LEFT JOIN Q_ALONG g ON g.PART = s.PART AND g.PLANT = s.PLANT) x WHERE x.SHORT > 0 ORDER BY COMES, NAME")
kit.coming()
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
kit.hours_by_erg()
kit.cash()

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
