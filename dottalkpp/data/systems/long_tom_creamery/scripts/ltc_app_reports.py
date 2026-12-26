#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: metadata
# owns: every list of the creamery's app that is a question: its SELECT and the captions of its columns
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The app's lists. Three kinds, all plain SELECTs that run in the engine and in SQLite alike:

    PARTLY   questions the others are built from. Their names start with Q_; no screen shows one
    LISTS    what a screen or a report shows: V_ on a screen, R_ a report. Each has captions
    CHOICES  what a box on an input form offers: C_. The first column is what the step gets, the others are shown

The lists any company can show (its books, its people, its recipes, what it buys) are the kit's, in company_kit/app_lists.py. What is here is the
creamery's: its batches, its lab, its cold room, its standing orders. A list reads the tables each time it is shown, so a step done on an input form
shows at once. An order, a run, a batch and an invoice are shown as plain numbers (926, not 0000000926), which the steps take too.

gui/uidef/ltc_app_test.py compares every one of these with SQLite.
"""
from __future__ import annotations

import ltc_company as co
from ltc_schema import LINES  # also puts the kit on the path
from company_kit.app_lists import DAY, MONEY, NAME, ORDER, PART, QTY, THIS_YEAR, TODAY, WHOLE, Lists, names, no, shared, statements, words

OWED_TO_US = "121000"
RUN = ("RUN", "I", "Vat sheet", "The paper that goes with one vat")
BATCH = ("BATCH", "I", "Batch", "The number printed on every tub of it")
kit = Lists(RUN, {"CREDIT": "Credit to a store", "UNFINISHED": "Unfinished vats", "HOURS": "Hours at an Erg", "MOVE": "Goods moved"}, "1000 Veneta")
add, LISTS = kit.add, kit.lists
MADE_HERE = ", ".join(f"'{p}'" for p in co.MAKES)
TOO_YOUNG = " ".join(f"WHEN b.PART = '{part}' AND b.MADE + {days} > {TODAY} THEN 'Too young'" for part, days in co.AGES.items())


def moved(kind):
    return f"SUM(CASE WHEN KIND = '{kind}' THEN 0 - QTY ELSE 0 END)"


PARTLY = {
    # ---- vats
    **shared("Q_STEPS", "Q_RUNS", "Q_USED", "Q_OPEN", "Q_PROMISED"),
    # ---- batches: where each one is now
    "Q_BATCH_MOVES": f"SELECT BATCH, SUM(CASE WHEN QTY > 0 THEN QTY ELSE 0 END) AS CAME, {moved('USED')} AS USED, {moved('SHIPPED')} AS SENT, {moved('THROWN')} AS THROWN, "
                     "SUM(QTY) AS HERE FROM MOVES WHERE BATCH IS NOT NULL GROUP BY BATCH",
    "Q_BATCHES": "SELECT b.BATCH AS BATCH, b.PART AS PART, p.NAME AS NAME, p.KIND AS KIND, p.UNIT AS UNIT, b.MADE AS MADE, b.USE_BY AS USE_BY, t.TAKEN AS TAKEN, t.ANSWERED AS ANSWERED, "
                 "COALESCE(t.RESULT, '') AS RESULT, m.CAME AS CAME, m.USED AS USED, m.SENT AS SENT, m.THROWN AS THROWN, m.HERE AS HERE, "
                 "CASE WHEN m.HERE < 0.001 THEN 'All gone' WHEN t.TAKEN IS NOT NULL AND t.RESULT IS NULL THEN 'Waits for the lab' "
                 f"WHEN b.USE_BY < {TODAY} THEN 'Past its day' {TOO_YOUNG} ELSE 'Good' END AS STATE "
                 "FROM BATCHES b JOIN PARTS p ON p.PART = b.PART JOIN Q_BATCH_MOVES m ON m.BATCH = b.BATCH LEFT JOIN TESTS t ON t.BATCH = b.BATCH",
    # ---- an order: what was asked, what was sent, what is owed
    "Q_SENT": "SELECT SALESORDER, MIN(DAY) AS SENT FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY SALESORDER",
    "Q_SENT_LINES": "SELECT SALESORDER, ORDERLINE, 0 - SUM(QTY) AS SENT FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY SALESORDER, ORDERLINE",
    "Q_WORTH": "SELECT l.SALESORDER AS SALESORDER, SUM(ROUND(l.QTY * l.PRICE, 2)) AS ASKED, SUM(ROUND(COALESCE(s.SENT, 0) * l.PRICE, 2)) AS WORTH, "
               "SUM(CASE WHEN COALESCE(s.SENT, 0) < l.QTY THEN 1 ELSE 0 END) AS SHORT FROM ORDER_LINES l "
               "LEFT JOIN Q_SENT_LINES s ON s.SALESORDER = l.SALESORDER AND s.ORDERLINE = l.LINE GROUP BY l.SALESORDER",
    "Q_OWED": f"SELECT SALESORDER, SUM(AMOUNT) AS OWED FROM ENTRY_LINES WHERE ACCOUNT = '{OWED_TO_US}' AND SALESORDER IS NOT NULL GROUP BY SALESORDER",
    # what is next, in the order a creamery does it. The words are the forms' own titles
    "Q_ORDERS": "SELECT o.SALESORDER AS SALESORDER, o.CUSTOMER AS CUSTOMER, c.NAME AS NAME, c.PAY_DAYS AS PAY_DAYS, o.DAY AS DAY, o.WANTED AS WANTED, o.THEIR_NO AS THEIR_NO, o.CREDIT AS CREDIT, "
                "s.SENT AS SENT, w.ASKED AS ASKED, w.WORTH AS WORTH, w.SHORT AS SHORT, i.INVOICE AS INVOICE, i.DAY AS INVOICED, "
                "CASE WHEN i.INVOICE IS NULL THEN 0 ELSE ROUND(COALESCE(m.OWED, 0), 2) END AS TO_PAY, "
                "CASE WHEN i.INVOICE IS NOT NULL AND ROUND(COALESCE(m.OWED, 0), 2) = 0 THEN 'Paid' WHEN i.INVOICE IS NOT NULL THEN 'Waits for the money' "
                f"WHEN s.SENT IS NOT NULL THEN 'Send the invoice' WHEN o.WANTED < '{THIS_YEAR}' THEN 'Never sent' WHEN o.CREDIT = 'BLOCKED' THEN 'Over their limit' "
                "ELSE 'Load the truck' END AS NEXT FROM ORDERS o JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER JOIN Q_WORTH w ON w.SALESORDER = o.SALESORDER "
                "LEFT JOIN Q_SENT s ON s.SALESORDER = o.SALESORDER LEFT JOIN INVOICES i ON i.SALESORDER = o.SALESORDER LEFT JOIN Q_OWED m ON m.SALESORDER = o.SALESORDER",
    # ---- buying
    **shared("Q_CAME", "Q_COMING", "Q_COST", "Q_BILLED", "Q_BILLS", "Q_BUYS", "Q_OWING"),
    # ---- what runs out first
    "Q_WEEK": "SELECT PART, SUM(QTY) AS A_WEEK FROM STANDING_LINES GROUP BY PART",
    "Q_IN_VATS": "SELECT PART, SUM(QTY) AS IN_VATS FROM Q_RUNS WHERE DONE < STEPS GROUP BY PART",
    "Q_READY": "SELECT PART, SUM(CASE WHEN STATE = 'Good' THEN HERE ELSE 0 END) AS READY, SUM(CASE WHEN STATE = 'Waits for the lab' THEN HERE ELSE 0 END) AS AT_LAB, "
               "SUM(CASE WHEN STATE = 'Too young' THEN HERE ELSE 0 END) AS YOUNG, SUM(HERE) AS HERE FROM Q_BATCHES WHERE KIND = 'PRODUCT' GROUP BY PART",
    "Q_COVER": "SELECT p.PART AS PART, p.NAME AS NAME, COALESCE(r.READY, 0) AS READY, COALESCE(r.AT_LAB, 0) AS AT_LAB, COALESCE(r.YOUNG, 0) AS YOUNG, COALESCE(v.IN_VATS, 0) AS IN_VATS, "
               "w.A_WEEK AS A_WEEK, ROUND(1.0 * (COALESCE(r.HERE, 0) + COALESCE(v.IN_VATS, 0)) / w.A_WEEK, 1) AS WEEKS "
               "FROM Q_WEEK w JOIN PARTS p ON p.PART = w.PART LEFT JOIN Q_READY r ON r.PART = w.PART LEFT JOIN Q_IN_VATS v ON v.PART = w.PART",
    # ---- everything somebody has to do. When: the day it is due
    "Q_TODO": " UNION ALL ".join([
        "SELECT 1 AS SORT, USE_BY AS DAY, 'Throw it out' AS DO_THIS, NAME AS WHAT, 'Past its last good day' AS WHO, CAST(BATCH AS INT) || '' AS NO, '' AS SUPPLIER FROM Q_BATCHES WHERE STATE = 'Past its day'",
        "SELECT 2 AS SORT, TAKEN AS DAY, 'Write the lab answer' AS DO_THIS, NAME AS WHAT, 'The lab' AS WHO, CAST(BATCH AS INT) || '' AS NO, '' AS SUPPLIER FROM Q_BATCHES WHERE STATE = 'Waits for the lab'",
        "SELECT 3 AS SORT, h.DUE AS DAY, 'Take the milk in' AS DO_THIS, p.NAME AS WHAT, s.NAME AS WHO, h.PURCHASE AS NO, s.SUPPLIER AS SUPPLIER FROM PURCHASES h JOIN PURCH_LINES l ON l.PURCHASE = h.PURCHASE "
        f"JOIN PARTS p ON p.PART = l.PART JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER LEFT JOIN Q_CAME c ON c.PURCHASE = h.PURCHASE WHERE l.PART = '{co.MILK}' AND c.CAME IS NULL",
        "SELECT 4 AS SORT, OPENED AS DAY, 'Do the next step' AS DO_THIS, NAME AS WHAT, WORK AS WHO, CAST(RUN AS INT) || '' AS NO, '' AS SUPPLIER FROM Q_RUNS WHERE DONE < STEPS",
        "SELECT 5 AS SORT, WANTED AS DAY, NEXT AS DO_THIS, 'Order of ' || NAME AS WHAT, CASE WHEN NEXT = 'Over their limit' THEN 'They have to pay something first' ELSE 'The driver' END AS WHO, "
        "CAST(SALESORDER AS INT) || '' AS NO, '' AS SUPPLIER FROM Q_ORDERS WHERE NEXT = 'Load the truck' OR NEXT = 'Over their limit'",
        "SELECT 6 AS SORT, SENT AS DAY, 'Send the invoice' AS DO_THIS, 'Order of ' || NAME AS WHAT, 'The office' AS WHO, CAST(SALESORDER AS INT) || '' AS NO, '' AS SUPPLIER FROM Q_ORDERS WHERE NEXT = 'Send the invoice'",
        "SELECT 7 AS SORT, h.DUE AS DAY, 'Goods should come' AS DO_THIS, p.NAME AS WHAT, s.NAME AS WHO, h.PURCHASE AS NO, s.SUPPLIER AS SUPPLIER FROM PURCHASES h JOIN PURCH_LINES l ON l.PURCHASE = h.PURCHASE "
        f"JOIN PARTS p ON p.PART = l.PART JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER LEFT JOIN Q_CAME c ON c.PURCHASE = h.PURCHASE WHERE l.PART <> '{co.MILK}' AND c.CAME IS NULL"]),
    # ---- the books
    **shared("Q_YEARS"),
}
PARTLY.update(statements(LINES))

SOURCE_WORDS = words("s.SOURCE", (("BUY", "We buy it"), ("MAKE", "We make it")), "s.SOURCE")
MOVE_WORDS = words("m.KIND", (("OPENING", "There on day one"), ("BOUGHT", "Came in"), ("BUILT", "Made"), ("USED", "Into a vat"), ("SHIPPED", "Sent to a store"), ("THROWN", "Thrown out")), "m.KIND")
CUSTOMER = ("CUSTOMER", "C10", "Customer no.", "Customer number")
STORE = ("NAME", "C40", "Customer", "Who ordered it")
MADE_COLS = [("NAME", "C40", "What", "What it is"), ("MADE", DAY, "Made", "Day it was made or came in"), ("USE_BY", DAY, "Good until", "Last day we may use or send it")]

# ------------------------------------------------------------------ Today
add("V_TODO", "Everything that waits for somebody, the oldest first. Pick a line, then press the button for it", [
    ("DAY", DAY, "Since or due", "The day it began to wait, or is due"), ("DO_THIS", "C24", "What to do", "The form that does it"), ("WHAT", "C48", "What", "Milk, a vat, a batch or an order"),
    ("WHO", "C40", "Who or how", "Who it waits for, or what the step is"), ("NO", "C12", "Its number", "Batch, vat sheet, order or purchase"),
    # not shown: what a form that is opened from a line starts with
    ("BATCH", "C10", "Batch", "Batch"), ("RUN", "C10", "Vat sheet", "Vat sheet"), ("SALESORDER", "C10", "Order", "Order"), ("PURCHASE", "C10", "Purchase", "Purchase"), ("SUPPLIER", "C10", "Farm", "Farm")],
    "SELECT DAY, DO_THIS, WHAT, WHO, NO, CASE WHEN SORT = 1 OR SORT = 2 THEN NO ELSE '' END AS BATCH, CASE WHEN SORT = 4 THEN NO ELSE '' END AS RUN, "
    "CASE WHEN SORT = 5 OR SORT = 6 THEN NO ELSE '' END AS SALESORDER, CASE WHEN SORT = 7 THEN NO ELSE '' END AS PURCHASE, SUPPLIER FROM Q_TODO ORDER BY DAY, SORT, NO")

# ------------------------------------------------------------------ Milk and vats
add("V_COVER", "What we sell, the one that runs out first at the top. Start its vat next", [
    PART, ("NAME", "C40", "What", "What we sell"), ("WEEKS", QTY, "Weeks it lasts", "All of it, with what is in the vats, against a usual week"), ("READY", WHOLE, "May leave now", "Tested, old enough and still good"),
    ("AT_LAB", WHOLE, "Waits for the lab", "Nothing leaves before the answer"), ("YOUNG", WHOLE, "Too young", f"Cheese we sell after {co.AGES[co.CHEESE]} days"),
    ("IN_VATS", WHOLE, "In the vats", "On open vat sheets"), ("A_WEEK", WHOLE, "Wanted a week", "All standing orders together, in a usual week")],
    "SELECT PART, NAME, WEEKS, CAST(READY AS INT) AS READY, CAST(AT_LAB AS INT) AS AT_LAB, CAST(YOUNG AS INT) AS YOUNG, CAST(IN_VATS AS INT) AS IN_VATS, CAST(A_WEEK AS INT) AS A_WEEK "
    f"FROM Q_COVER WHERE PART IN ({MADE_HERE}) ORDER BY WEEKS, NAME")
add("V_PART_BATCHES", "The batches of it that are here, the one to use first at the top", [
    PART, BATCH, *MADE_COLS[1:], ("HERE", QTY, "Here now", "What is left of it"), ("UNIT", "C3", "Unit", "Unit"), ("STATE", "C20", "May it leave?", "Good, waits for the lab, too young, or past its day")],
    f"SELECT PART, {no('BATCH', 'BATCH')}, MADE, USE_BY, HERE, UNIT, STATE FROM Q_BATCHES WHERE STATE <> 'All gone' ORDER BY PART, USE_BY, BATCH")
add("V_MILK", "Every pickup of milk, the newest first. Each is a batch of its own", [
    BATCH, ("DAY", DAY, "Came", "Day it was picked up"), ("FARM", "C40", "Farm", "Whose cows; empty for the milk of day one"), ("CAME", QTY, "Pounds", "What the scale said"), ("USED", QTY, "Into vats", "Pounds"),
    ("THROWN", QTY, "Thrown out", "Pounds that got too old"), ("HERE", QTY, "In the tank", "Pounds left"), ("USE_BY", DAY, "Good until", f"Raw milk keeps {co.KEEPS[co.MILK]} days")],
    f"SELECT {no('b.BATCH', 'BATCH')}, b.MADE AS DAY, s.NAME AS FARM, b.CAME AS CAME, b.USED AS USED, b.THROWN AS THROWN, b.HERE AS HERE, b.USE_BY AS USE_BY FROM Q_BATCHES b "
    "JOIN MOVES m ON m.BATCH = b.BATCH AND m.QTY > 0 LEFT JOIN PURCHASES h ON h.PURCHASE = m.PURCHASE LEFT JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER "
    f"WHERE b.PART = '{co.MILK}' ORDER BY DAY DESC, BATCH DESC")
add("V_MILK_INTO", "The vats a batch of milk went into", [
    BATCH, RUN, ("DAY", DAY, "Day", "Day it went in"), ("NAME", "C40", "Became", "What was made of it"), ("QTY", QTY, "Pounds", "Pounds of this milk")],
    f"SELECT {no('m.BATCH', 'BATCH')}, {no('m.RUN', 'RUN')}, m.DAY AS DAY, r.NAME AS NAME, 0 - m.QTY AS QTY FROM MOVES m JOIN Q_RUNS r ON r.RUN = m.RUN "
    f"WHERE m.KIND = 'USED' AND m.PART = '{co.MILK}' ORDER BY BATCH, DAY, RUN")
add("V_RUNS", "Every vat, the unfinished ones first", [
    RUN, ("NAME", "C40", "Making", "What is in the vat"), ("QTY", WHOLE, "How many", "Tubs, cups or wheels planned"), ("OPENED", DAY, "Started", "Day it was started"),
    ("ERG_NAME", "C40", "Now at", "Erg of the next step; empty when it is finished"), ("WORK", "C40", "Next work", "What is done next"),
    ("DONE", "I", "Steps done", "Steps done"), ("STEPS", "I", "of", "Steps it has")],
    f"SELECT {no('RUN', 'RUN')}, NAME, CAST(QTY AS INT) AS QTY, OPENED, ERG_NAME, WORK, DONE, STEPS FROM Q_RUNS ORDER BY CASE WHEN DONE < STEPS THEN 0 ELSE 1 END, RUN DESC")
kit.run_steps()
add("V_RUN_PARTS", "What a vat takes", [
    RUN, ("NAME", "C40", "What", "Milk, culture, fruit or packing"), ("NEEDED", QTY, "Needed", "For the whole vat"), ("TAKEN", QTY, "Taken", "Off the shelf for it already"), ("UNIT", "C3", "Unit", "Unit"),
    ("STEP", "I", "At step", "Step that takes it in")],
    f"SELECT {no('p.RUN', 'RUN')}, n.NAME AS NAME, p.QTY AS NEEDED, COALESCE(u.USED, 0) AS TAKEN, n.UNIT AS UNIT, p.STEP AS STEP FROM RUN_PARTS p JOIN PARTS n ON n.PART = p.PART "
    "LEFT JOIN Q_USED u ON u.RUN = p.RUN AND u.PART = p.PART ORDER BY RUN, STEP, NAME")
add("V_RUN_BATCHES", "Which batches went into a vat, and which came out", [
    RUN, ("WAY", "C10", "In or out", "Into the vat, or out of it"), BATCH, *MADE_COLS, ("QTY", QTY, "How many", "In its unit"), ("UNIT", "C3", "Unit", "Unit")],
    f"SELECT {no('m.RUN', 'RUN')}, CASE WHEN m.QTY < 0 THEN 'In' ELSE 'Out' END AS WAY, {no('m.BATCH', 'BATCH')}, p.NAME AS NAME, b.MADE AS MADE, b.USE_BY AS USE_BY, "
    "ABS(m.QTY) AS QTY, p.UNIT AS UNIT FROM MOVES m JOIN BATCHES b ON b.BATCH = m.BATCH JOIN PARTS p ON p.PART = m.PART WHERE m.RUN IS NOT NULL ORDER BY RUN, WAY, BATCH")
kit.recipes()

# ------------------------------------------------------------------ The cold room
add("V_BATCHES", "Every batch we made, the newest first. Its number is on each tub", [
    BATCH, *MADE_COLS, ("STATE", "C20", "May it leave?", "Good, waits for the lab, too young, past its day, or all gone"), ("RESULT", "C6", "Lab", "What the lab said"),
    ("CAME", WHOLE, "Made", "The good ones out of the vat"), ("SENT", WHOLE, "Sent", "To stores"), ("THROWN", WHOLE, "Thrown out", "Failed at the lab, or got too old"), ("HERE", WHOLE, "Here now", "What is left")],
    f"SELECT {no('BATCH', 'BATCH')}, NAME, MADE, USE_BY, STATE, RESULT, CAST(CAME AS INT) AS CAME, CAST(SENT AS INT) AS SENT, CAST(THROWN AS INT) AS THROWN, CAST(HERE AS INT) AS HERE "
    "FROM Q_BATCHES WHERE KIND = 'PRODUCT' ORDER BY BATCH DESC")
add("V_WENT_TO", "Which stores got some of a batch", [
    BATCH, ("DAY", DAY, "Sent", "Day it left"), ("NAME", "C40", "Store", "Who got it"), ("CITY", "C25", "City", "City"), ("QTY", WHOLE, "How many", "How many they got"), ORDER],
    f"SELECT {no('m.BATCH', 'BATCH')}, m.DAY AS DAY, c.NAME AS NAME, c.CITY AS CITY, CAST(0 - m.QTY AS INT) AS QTY, {no('m.SALESORDER', 'SALESORDER')} FROM MOVES m "
    "JOIN ORDERS o ON o.SALESORDER = m.SALESORDER JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER WHERE m.KIND = 'SHIPPED' ORDER BY BATCH, DAY, NAME")
add("V_MADE_OF", "Whose milk is in a batch", [
    BATCH, ("MILK", "I", "Milk batch", "The pickup it came with"), ("DAY", DAY, "Picked up", "Day of the pickup"), ("FARM", "C40", "Farm", "Whose cows; empty for the milk of day one"), ("QTY", QTY, "Pounds", "Pounds of it in this vat")],
    f"SELECT {no('m.BATCH', 'BATCH')}, {no('u.BATCH', 'MILK')}, k.MADE AS DAY, s.NAME AS FARM, 0 - u.QTY AS QTY FROM MOVES m JOIN MOVES u ON u.RUN = m.RUN AND u.KIND = 'USED' "
    "JOIN BATCHES k ON k.BATCH = u.BATCH JOIN MOVES g ON g.BATCH = u.BATCH AND g.QTY > 0 LEFT JOIN PURCHASES h ON h.PURCHASE = g.PURCHASE LEFT JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER "
    f"WHERE m.KIND = 'BUILT' AND u.PART = '{co.MILK}' ORDER BY BATCH, MILK")
add("V_SHELF", "What is in the tank, the stores and the cold room", [
    PART, NAME, ("ON_HAND", QTY, "Here", "How many are there"), ("PROMISED", QTY, "For open vats", "What open vat sheets will still take"), ("COMING", QTY, "On its way", "Bought, not here yet"),
    ("KEEP_MIN", QTY, "Keep at least", "Buy more below this; 0 when it is planned another way"), ("UNIT", "C3", "Unit", "Unit it is counted in"), ("WORTH", MONEY, "Worth", "At planned cost"), ("COMES", "C24", "Comes from", "How we get it")],
    "SELECT s.PART AS PART, p.NAME AS NAME, s.ON_HAND AS ON_HAND, COALESCE(m.PROMISED, 0) AS PROMISED, COALESCE(c.COMING, 0) AS COMING, COALESCE(s.KEEP_MIN, 0) AS KEEP_MIN, p.UNIT AS UNIT, "
    f"ROUND(1.0 * s.ON_HAND * s.COST / s.COST_PER, 2) AS WORTH, {SOURCE_WORDS} AS COMES FROM STOCK s JOIN PARTS p ON p.PART = s.PART "
    "LEFT JOIN Q_PROMISED m ON m.PART = s.PART AND m.PLANT = s.PLANT LEFT JOIN Q_COMING c ON c.PART = s.PART AND c.PLANT = s.PLANT ORDER BY NAME")
add("V_MOVES", "What came in and what left, the newest first", [
    PART, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), BATCH, ("QTY", QTY, "How many", "Plus came in, minus left"), ("VALUE", MONEY, "Worth", "At planned cost"), RUN, ORDER],
    f"SELECT m.PART AS PART, m.DAY AS DAY, {MOVE_WORDS} AS KIND, {no('m.BATCH', 'BATCH')}, m.QTY AS QTY, m.VALUE AS VALUE, {no('m.RUN', 'RUN')}, {no('m.SALESORDER', 'SALESORDER')} "
    "FROM MOVES m ORDER BY DAY DESC, m.MOVE DESC, m.LINE DESC")
kit.offers()

# ------------------------------------------------------------------ Stores
ORDER_COLS = [ORDER, STORE, ("NEXT", "C20", "What is next", "The next thing to do for it"), ("WANTED", DAY, "Wanted on", "Day of the truck"), ("ASKED", MONEY, "Asked for", "What they ordered, in dollars"),
              ("WORTH", MONEY, "Sent", "What they got of it"), ("SHORT", "I", "Lines short", "Lines of the order that did not go out in full"), ("TO_PAY", MONEY, "Still to pay", "What the store has not paid")]
_orders = f"{no('SALESORDER', 'SALESORDER')}, NAME, NEXT, WANTED, ASKED, WORTH, CAST(SHORT AS INT) AS SHORT, TO_PAY FROM Q_ORDERS"
add("V_ORDERS", "Every order, the newest first", ORDER_COLS, f"SELECT {_orders} ORDER BY SALESORDER DESC")
add("V_THEIR_ORDERS", "A store's orders, the newest first", [CUSTOMER, *ORDER_COLS], f"SELECT CUSTOMER, {_orders} ORDER BY SALESORDER DESC")
add("V_ORDER_LINES", "What was asked, and what was sent", [
    ORDER, ("LINE", "I", "Line", "Line of the order"), ("NAME", "C40", "What", "Yogurt, cheese or whey"), ("ASKED", WHOLE, "Asked for", "How many they ordered"), ("SENT", WHOLE, "Sent", "How many they got"),
    ("PRICE", MONEY, "Price of one", "Price agreed"), ("NET", MONEY, "Together", "For what was sent")],
    f"SELECT {no('l.SALESORDER', 'SALESORDER')}, l.LINE AS LINE, p.NAME AS NAME, CAST(l.QTY AS INT) AS ASKED, CAST(COALESCE(s.SENT, 0) AS INT) AS SENT, l.PRICE AS PRICE, "
    "ROUND(COALESCE(s.SENT, 0) * l.PRICE, 2) AS NET FROM ORDER_LINES l JOIN PARTS p ON p.PART = l.PART LEFT JOIN Q_SENT_LINES s ON s.SALESORDER = l.SALESORDER AND s.ORDERLINE = l.LINE "
    "ORDER BY SALESORDER, LINE")
add("V_ORDER_BATCHES", "Which batches were on the truck", [
    ORDER, BATCH, *MADE_COLS, ("QTY", WHOLE, "How many", "How many of it")],
    f"SELECT {no('m.SALESORDER', 'SALESORDER')}, {no('m.BATCH', 'BATCH')}, p.NAME AS NAME, b.MADE AS MADE, b.USE_BY AS USE_BY, CAST(0 - m.QTY AS INT) AS QTY FROM MOVES m "
    "JOIN BATCHES b ON b.BATCH = m.BATCH JOIN PARTS p ON p.PART = m.PART WHERE m.KIND = 'SHIPPED' ORDER BY SALESORDER, BATCH")
add("V_ORDER_BOOKS", "Every line in the books about an order", [
    ORDER, ("DAY", DAY, "Day", "Day"), ("KIND", "C24", "What happened", "What happened"), ("NAME", "C40", "Account", "Account"),
    ("AMOUNT", MONEY, "Dollars", "Plus is a debit, minus a credit"), ("ENTRY", "C10", "Entry", "Entry in the books")],
    f"SELECT {no('l.SALESORDER', 'SALESORDER')}, e.DAY AS DAY, {kit.kind} AS KIND, a.NAME AS NAME, l.AMOUNT AS AMOUNT, l.ENTRY AS ENTRY FROM ENTRY_LINES l "
    "JOIN ENTRIES e ON e.ENTRY = l.ENTRY JOIN ACCOUNTS a ON a.ACCOUNT = l.ACCOUNT WHERE l.SALESORDER IS NOT NULL ORDER BY SALESORDER, DAY, ENTRY")
add("V_STANDING", "What a store gets every week", [
    CUSTOMER, ("WEEKDAY", "C10", "Truck on", "Day of the week"), ("NAME", "C40", "What", "What they get"), ("QTY", WHOLE, "In a usual week", "Less in summer, more in winter"), ("FROM_DAY", DAY, "Since", "First day it was on the standing order")],
    "SELECT o.CUSTOMER AS CUSTOMER, " + words("o.WEEKDAY", ((1, "Monday"), (2, "Tuesday"), (3, "Wednesday"), (4, "Thursday"), (5, "Friday")), "''").replace("'1'", "1").replace("'2'", "2").replace("'3'", "3").replace("'4'", "4").replace("'5'", "5")
    + " AS WEEKDAY, p.NAME AS NAME, CAST(l.QTY AS INT) AS QTY, l.FROM_DAY AS FROM_DAY FROM STANDING_LINES l "
    "JOIN STANDING_ORDERS o ON o.STANDING = l.STANDING JOIN PARTS p ON p.PART = l.PART ORDER BY CUSTOMER, l.LINE")
INVOICE_COLS = [("INVOICE", "I", "Invoice", "Invoice number, and its number in the books"), ORDER, ("INVOICED", DAY, "Sent on", "Day it was sent"), STORE,
                ("WORTH", MONEY, "Asks for", "For what was sent"), ("PAY_BY", DAY, "Pay by", "Last day to pay it"), ("TO_PAY", MONEY, "Still to pay", "What has not been paid, less credits")]
_invoices = f"SELECT {no('i.INVOICE', 'INVOICE')}, {no('i.SALESORDER', 'SALESORDER')}, i.INVOICED AS INVOICED, i.NAME AS NAME, i.WORTH AS WORTH, i.INVOICED + i.PAY_DAYS AS PAY_BY, i.TO_PAY AS TO_PAY FROM Q_ORDERS i "
add("V_INVOICES", "Every invoice, the newest first", INVOICE_COLS, _invoices + "WHERE i.INVOICE IS NOT NULL ORDER BY INVOICE DESC")
add("V_CREDITS", "Money off for tubs that expired on a store's shelf, the newest first", [
    ("CREDIT", "I", "Credit", "Credit number"), ("DAY", DAY, "Day", "Day we gave it"), STORE, ("WHAT", "C40", "What", "What expired"), BATCH, ("QTY", WHOLE, "How many", "Tubs or cups"),
    ("AMOUNT", MONEY, "Dollars", "At the price they paid"), ORDER, ("INVOICE", "I", "Off invoice", "The unpaid invoice it was taken off")],
    f"SELECT {no('k.CREDIT', 'CREDIT')}, k.DAY AS DAY, c.NAME AS NAME, p.NAME AS WHAT, {no('l.BATCH', 'BATCH')}, CAST(l.QTY AS INT) AS QTY, ROUND(l.QTY * x.PRICE, 2) AS AMOUNT, "
    f"{no('k.SALESORDER', 'SALESORDER')}, {no('k.OFF_INVOICE', 'INVOICE')} FROM CREDITS k JOIN CREDIT_LINES l ON l.CREDIT = k.CREDIT JOIN ORDERS o ON o.SALESORDER = k.SALESORDER "
    "JOIN CUSTOMERS c ON c.CUSTOMER = o.CUSTOMER JOIN ORDER_LINES x ON x.SALESORDER = k.SALESORDER AND x.LINE = l.ORDERLINE JOIN PARTS p ON p.PART = x.PART ORDER BY CREDIT DESC")
add("V_PRICES", "What we ask for each thing we sell", [
    PART, NAME, ("SHELF", MONEY, "In the store", "What we expect a shopper to pay"), ("PRICE", MONEY, "To a store", "What a store pays us"), ("COST", MONEY, "Costs us", "Planned cost to make one, without rent and the office")],
    "SELECT p.PART AS PART, p.NAME AS NAME, MAX(CASE WHEN r.CHANNEL = 'DIRECT' THEN r.PRICE ELSE 0 END) AS SHELF, MAX(CASE WHEN r.CHANNEL = 'WHOLESALE' THEN r.PRICE ELSE 0 END) AS PRICE, "
    "ROUND(MAX(1.0 * s.COST / s.COST_PER), 2) AS COST FROM PRICES r JOIN PARTS p ON p.PART = r.PART JOIN STOCK s ON s.PART = r.PART GROUP BY p.PART, p.NAME ORDER BY NAME")

# ------------------------------------------------------------------ Buying, the books, people
kit.purchases()
kit.of_a_supplier()
kit.books()
kit.people()

# ------------------------------------------------------------------ Reports
add("R_SALES", "Sales by product: what each brought in, and what it cost to make", [
    ("NAME", "C40", "What", "Product"), ("SOLD", WHOLE, "Sold", "Tubs, cups, wheels or pounds invoiced"), ("SALES", MONEY, "Sales", "What stores were asked for"), ("CREDITS", MONEY, "Credits", "Given for expired tubs"),
    ("COST", MONEY, "Cost to make", "At planned cost: milk, packing and labor"), ("LEFT_OVER", MONEY, "Left over", "Rent, the truck, the office and the rest still come out of it")],
    "SELECT p.NAME AS NAME, CAST(SUM(CASE WHEN l.ACCOUNT = '400000' THEN 0 - l.QTY ELSE 0 END) AS INT) AS SOLD, SUM(CASE WHEN l.ACCOUNT = '400000' THEN 0 - l.AMOUNT ELSE 0 END) AS SALES, "
    "SUM(CASE WHEN l.ACCOUNT = '410000' THEN l.AMOUNT ELSE 0 END) AS CREDITS, SUM(CASE WHEN l.ACCOUNT = '500000' THEN l.AMOUNT ELSE 0 END) AS COST, 0 - SUM(l.AMOUNT) AS LEFT_OVER "
    "FROM ENTRY_LINES l JOIN PARTS p ON p.PART = l.PART WHERE l.ACCOUNT IN ('400000', '410000', '500000') GROUP BY p.NAME ORDER BY LEFT_OVER DESC")
kit.profit("What waits in a vat counts as a cost until it is finished", only_used=True)
kit.cash()
add("R_MILK", "Milk, month by month: what came, what went into vats, what was thrown out", [
    ("YEAR", "I", "Year", "Year"), ("MONTH", "I", "Month", "Month"), ("CAME", QTY, "Pounds came", "From the three farms"), ("USED", QTY, "Into vats", "Pounds"), ("THROWN", QTY, "Thrown out", "Pounds that got too old")],
    f"SELECT YEAR(DAY) AS YEAR, MONTH(DAY) AS MONTH, SUM(CASE WHEN KIND = 'BOUGHT' THEN QTY ELSE 0 END) AS CAME, {moved('USED')} AS USED, {moved('THROWN')} AS THROWN "
    f"FROM MOVES WHERE PART = '{co.MILK}' GROUP BY YEAR(DAY), MONTH(DAY) ORDER BY YEAR, MONTH")
add("R_FARMS", "The farms: what each brought and what we owe for it", [
    ("NAME", "C40", "Farm", "Farm"), ("CITY", "C25", "Near", "Town"), ("PICKUPS", "I", "Pickups", "How often"), ("POUNDS", QTY, "Pounds", "All of it"), ("AMOUNT", MONEY, "Dollars", "At the price agreed")],
    "SELECT s.NAME AS NAME, s.CITY AS CITY, COUNT(*) AS PICKUPS, SUM(m.QTY) AS POUNDS, SUM(ROUND(m.QTY * l.PRICE / l.PRICE_PER, 2)) AS AMOUNT FROM MOVES m JOIN PURCHASES h ON h.PURCHASE = m.PURCHASE "
    f"JOIN PURCH_LINES l ON l.PURCHASE = m.PURCHASE AND l.LINE = m.PURCH_LINE JOIN SUPPLIERS s ON s.SUPPLIER = h.SUPPLIER WHERE m.PART = '{co.MILK}' AND m.KIND = 'BOUGHT' "
    "GROUP BY s.NAME, s.CITY ORDER BY POUNDS DESC")
add("R_THROWN", "What was thrown out: too old, or failed at the lab", [
    ("NAME", "C40", "What", "What"), ("CAME", QTY, "Came or made", "All batches together"), ("THROWN", QTY, "Thrown out", "In its unit"), ("PERCENT", "N5.2", "Percent", "Of what came or was made"), ("UNIT", "C3", "Unit", "Unit"),
    ("WORTH", MONEY, "Cost us", "At planned cost")],
    f"SELECT p.NAME AS NAME, SUM(CASE WHEN m.QTY > 0 THEN m.QTY ELSE 0 END) AS CAME, {moved('THROWN').replace('KIND', 'm.KIND').replace('QTY', 'm.QTY')} AS THROWN, "
    f"ROUND(100.0 * {moved('THROWN').replace('KIND', 'm.KIND').replace('QTY', 'm.QTY')} / SUM(CASE WHEN m.QTY > 0 THEN m.QTY ELSE 0 END), 2) AS PERCENT, p.UNIT AS UNIT, "
    "SUM(CASE WHEN m.KIND = 'THROWN' THEN 0 - m.VALUE ELSE 0 END) AS WORTH FROM MOVES m JOIN PARTS p ON p.PART = m.PART WHERE m.BATCH IS NOT NULL GROUP BY p.NAME, p.UNIT ORDER BY WORTH DESC, NAME")
add("R_LAB", "What the lab said about each product", [
    ("NAME", "C40", "What", "Product"), ("TESTED", "I", "Batches tested", "One sample of each"), ("PASSED", "I", "Passed", "Could leave"), ("FAILED", "I", "Failed", "Thrown out whole"), ("WAITS", "I", "No answer yet", "Wait in the cold room")],
    "SELECT p.NAME AS NAME, COUNT(*) AS TESTED, SUM(CASE WHEN t.RESULT = 'PASSED' THEN 1 ELSE 0 END) AS PASSED, SUM(CASE WHEN t.RESULT = 'FAILED' THEN 1 ELSE 0 END) AS FAILED, "
    "SUM(CASE WHEN t.RESULT IS NULL THEN 1 ELSE 0 END) AS WAITS FROM TESTS t JOIN BATCHES b ON b.BATCH = t.BATCH JOIN PARTS p ON p.PART = b.PART GROUP BY p.NAME ORDER BY NAME")
add("R_SHORT", "Stores that got less than they asked for", [
    ("NAME", "C40", "Store", "Store"), ("ORDERS", "I", "Orders sent", "How many"), ("SHORT", "I", "of them short", "At least one line not in full"), ("ASKED", MONEY, "Asked for", "In dollars"), ("WORTH", MONEY, "Got", "In dollars"),
    ("MISSED", MONEY, "Missed", "Sales we could have had")],
    "SELECT NAME, COUNT(*) AS ORDERS, SUM(CASE WHEN SHORT > 0 THEN 1 ELSE 0 END) AS SHORT, SUM(ASKED) AS ASKED, SUM(WORTH) AS WORTH, SUM(ASKED) - SUM(WORTH) AS MISSED "
    "FROM Q_ORDERS WHERE SENT IS NOT NULL GROUP BY NAME ORDER BY MISSED DESC, NAME")
add("R_THEY_OWE", "Stores that owe us, the one to pay first at the top", INVOICE_COLS, _invoices + "WHERE i.INVOICE IS NOT NULL AND i.TO_PAY > 0 ORDER BY PAY_BY, INVOICE")
kit.we_owe()
kit.hours_by_erg()

# ------------------------------------------------------------------ what the boxes on the input forms offer
_order = "SELECT " + no("SALESORDER", "SALESORDER") + ", CAST(SALESORDER AS INT) || ' ' || NAME AS WHAT, "
CHOICES = {
    "C_FARMS": f"SELECT s.SUPPLIER AS SUPPLIER, s.NAME AS NAME, s.CITY AS CITY FROM OFFERS o JOIN SUPPLIERS s ON s.SUPPLIER = o.SUPPLIER WHERE o.PART = '{co.MILK}' ORDER BY NAME",
    "C_PRODUCTS": f"SELECT PART, NAME, WEEKS FROM Q_COVER WHERE PART IN ({MADE_HERE}) ORDER BY WEEKS, NAME",
    "C_RUNS": f"SELECT {no('RUN', 'RUN')}, CAST(RUN AS INT) || ' ' || NAME AS WHAT, ERG_NAME, WORK FROM Q_RUNS WHERE DONE < STEPS ORDER BY RUN",
    "C_SHEETS": f"SELECT {no('RUN', 'RUN')}, CAST(RUN AS INT) || ' ' || NAME AS WHAT, OPENED FROM Q_RUNS ORDER BY CASE WHEN DONE < STEPS THEN 0 ELSE 1 END, RUN DESC",
    "C_CREW": "SELECT PERSON, NAME, JOB FROM PEOPLE WHERE TEAM = 'FLOOR' AND LAST_DAY IS NULL ORDER BY NAME",
    "C_SAMPLES": f"SELECT {no('BATCH', 'BATCH')}, CAST(BATCH AS INT) || ' ' || NAME AS WHAT, TAKEN FROM Q_BATCHES WHERE STATE = 'Waits for the lab' ORDER BY TAKEN, BATCH",
    "C_BATCHES": f"SELECT {no('BATCH', 'BATCH')}, CAST(BATCH AS INT) || ' ' || NAME AS WHAT, USE_BY FROM Q_BATCHES WHERE PART IN ({MADE_HERE}) ORDER BY BATCH DESC",
    "C_STORES": "SELECT CUSTOMER, NAME, CITY FROM CUSTOMERS ORDER BY NAME",
    "C_GOODS": "SELECT p.PART AS PART, p.NAME AS NAME, r.PRICE AS PRICE FROM PRICES r JOIN PARTS p ON p.PART = r.PART WHERE r.CHANNEL = 'WHOLESALE' ORDER BY NAME",
    "C_LOAD": _order + "WANTED, NEXT FROM Q_ORDERS WHERE NEXT = 'Load the truck' OR NEXT = 'Over their limit' ORDER BY WANTED, SALESORDER",
    "C_INVOICE": _order + "WORTH FROM Q_ORDERS WHERE NEXT = 'Send the invoice' ORDER BY SALESORDER",
    "C_COLLECT": _order + "TO_PAY FROM Q_ORDERS WHERE NEXT = 'Waits for the money' ORDER BY SALESORDER",
    # what a store has had for four weeks, and not for ten
    "C_OLD": f"SELECT {no('x.SALESORDER', 'SALESORDER')}, CAST(x.SALESORDER AS INT) || ' ' || x.NAME AS WHAT, x.SENT AS SENT FROM "
             "(SELECT o.SALESORDER AS SALESORDER, o.NAME AS NAME, o.SENT AS SENT, o.SENT + 28 AS ASK_FROM, o.SENT + 70 AS ASK_UNTIL FROM Q_ORDERS o WHERE o.SENT IS NOT NULL) x "
             f"WHERE x.ASK_FROM <= {TODAY} AND x.ASK_UNTIL > {TODAY} ORDER BY SALESORDER DESC",
    "C_YOGURTS": f"SELECT PART, NAME FROM PARTS WHERE PART IN ({', '.join(repr(p) for p in co.YOGURTS)}) ORDER BY NAME",
    "C_BUYABLE": f"SELECT p.PART AS PART, p.NAME AS NAME, p.UNIT AS UNIT, s.NAME AS SUPPLIER FROM OFFERS o JOIN PARTS p ON p.PART = o.PART JOIN SUPPLIERS s ON s.SUPPLIER = o.SUPPLIER WHERE p.PART <> '{co.MILK}' ORDER BY NAME",
    "C_ARRIVE": "SELECT b.PURCHASE AS PURCHASE, b.PURCHASE || ' ' || b.SUPPLIER AS WHAT, b.STATE AS STATE, b.DUE AS DUE FROM Q_BUYS b WHERE b.CAME IS NULL AND b.ORDERED IS NOT NULL "
                f"AND b.SUPPLIER_NO NOT IN (SELECT SUPPLIER FROM OFFERS WHERE PART = '{co.MILK}') ORDER BY DUE, PURCHASE",
    "C_BILL": "SELECT PURCHASE, PURCHASE || ' ' || SUPPLIER AS WHAT, AMOUNT FROM Q_BUYS WHERE STATE = 'Here, no bill yet' ORDER BY PURCHASE",
    "C_PAY": "SELECT BILL, BILL || ' ' || SUPPLIER AS WHAT, TO_PAY, PAY_BY FROM Q_OWING WHERE TO_PAY > 0 ORDER BY PAY_BY, BILL",
    "C_PAPER": f"SELECT {no('INVOICE', 'INVOICE')}, CAST(INVOICE AS INT) || ' ' || NAME AS WHAT, INVOICED FROM Q_ORDERS WHERE INVOICE IS NOT NULL ORDER BY INVOICE DESC",
}
