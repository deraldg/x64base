#!/usr/bin/env python3
"""SQLSEL over the Oregon Rain Forest x64 tables against SQLite over the source file.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\oregon_rain_forest\\scripts\\orf_oracle.py

Runs the bicycle version's oracle (s4style_oracle.py) on this bundle: its questions, then the
boat builder's own. Fourteen of its questions are about
production, parts and stock, buying, and customers and sales, and are asked here in our own names. --engine <path> runs a given dottalkpp binary instead of datarun.ps1.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "s4style_erp" / "scripts"))
import s4style_oracle  # noqa: E402

# what the bicycle's questions ask, in our own words
PLAIN = {
    "Q01": "every account and what is in it", "Q02": "sales by day", "Q03": "from order to delivery to invoice, line by line",
    "Q04": "orders by the customer's state", "Q05": "what customers still owe", "Q06": "came in, and the supplier's bill has not",
    "Q07": "stock value by kind of part", "Q08": "moves on and off the shelves, by kind", "Q09": "runs by plant",
    "Q10": "how many parts each Medford BOM has", "Q11": "customers who are people, not businesses", "Q12": "costs by cost center",
    "Q13": "the first orders (a date and a number with zeros in front)", "Q14": "customers without an order", "Q15": "all the books added up",
    "Q17": "came in without a bill, asked another way", "Q18": "minutes reported by Erg", "Q19": "the price list: how many prices, and their sum",
    "Q16": "invoices by customer",
}
# the bicycle's questions about production, parts and stock, buying, and customers and sales, in our own names
REPLACED = {
    "Q01": "SELECT a.ACCOUNT, a.NAME, a.KIND, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ACCOUNTS AS a ON a.ACCOUNT = l.ACCOUNT GROUP BY a.ACCOUNT, a.NAME, a.KIND",
    "Q02": "SELECT e.DAY, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY WHERE l.ACCOUNT = '400000' GROUP BY e.DAY",
    "Q03": "SELECT COUNT(*) FROM ORDER_LINES AS l JOIN MOVES AS m ON m.SALESORDER = l.SALESORDER AND m.ORDERLINE = l.LINE "
           "JOIN INVOICES AS i ON i.SALESORDER = l.SALESORDER",
    "Q04": "SELECT c.STATE, SUM(l.QTY * l.PRICE) FROM ORDER_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER "
           "JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER GROUP BY c.STATE",
    "Q05": "SELECT o.CUSTOMER, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER "
           "WHERE l.ACCOUNT = '121000' AND l.SETTLED_BY IS NULL GROUP BY o.CUSTOMER",
    "Q06": "SELECT COUNT(*) FROM PURCH_LINES AS p WHERE EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = p.PURCHASE AND m.PURCH_LINE = p.LINE) "
           "AND NOT EXISTS (SELECT b.BILL FROM BILL_LINES AS b WHERE b.PURCHASE = p.PURCHASE AND b.PURCH_LINE = p.LINE)",
    "Q07": "SELECT p.KIND, SUM(1.0 * s.ON_HAND * s.COST / s.COST_PER) FROM STOCK AS s JOIN PARTS AS p ON p.PART = s.PART GROUP BY p.KIND",
    "Q08": "SELECT KIND, COUNT(*), SUM(QTY), SUM(VALUE) FROM MOVES GROUP BY KIND",
    "Q09": "SELECT b.PLANT, COUNT(*), SUM(r.QTY) FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM GROUP BY b.PLANT",
    "Q10": "SELECT b.PART, COUNT(*) FROM BOMS AS b JOIN BOM_LINES AS p ON p.BOM = b.BOM WHERE b.PLANT = '1000' GROUP BY b.PART",
    "Q11": "SELECT COUNT(*) FROM CUSTOMERS WHERE CREDITLIMIT IS NULL",
    "Q12": "SELECT c.NAME, c.LEAD, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN COSTCENTERS AS c ON c.COSTCENTER = l.COSTCENTER GROUP BY c.NAME, c.LEAD",
    "Q13": "SELECT SALESORDER, DAY, WANTED, SHIPPING FROM ORDERS WHERE SALESORDER <= '0000000005'",
    "Q14": "SELECT COUNT(*) FROM CUSTOMERS AS c WHERE NOT EXISTS (SELECT o.SALESORDER FROM ORDERS AS o WHERE o.CUSTOMER = c.CUSTOMER)",
    "Q15": "SELECT COUNT(*), SUM(AMOUNT), SUM(QTY) FROM ENTRY_LINES",
    "Q16": "SELECT o.CUSTOMER, COUNT(*), SUM(o.SHIPPING), SUM(i.TAX) FROM INVOICES AS i JOIN ORDERS AS o ON o.SALESORDER = i.SALESORDER GROUP BY o.CUSTOMER",
    "Q17": "SELECT COUNT(*) FROM PURCH_LINES AS p JOIN MOVES AS g ON g.PURCHASE = p.PURCHASE AND g.PURCH_LINE = p.LINE "
           "LEFT JOIN BILL_LINES AS i ON i.PURCHASE = p.PURCHASE AND i.PURCH_LINE = p.LINE WHERE i.BILL IS NULL",
    "Q18": "SELECT b.ERG, COUNT(*), SUM(s.MINUTES) FROM RUN_STEPS AS s JOIN RUNS AS r ON r.RUN = s.RUN JOIN BOM_STEPS AS b "
           "ON b.BOM = r.BOM AND b.STEP = s.STEP WHERE s.REPORT IS NOT NULL GROUP BY b.ERG",
    "Q19": "SELECT CHANNEL, COUNT(*), SUM(PRICE) FROM PRICES GROUP BY CHANNEL",
}

OWN = [
    ("R01 boats built per sales order item",
     "SELECT l.SALESORDER, l.QTY, COUNT(*) FROM ORDER_LINES AS l JOIN RUNS AS r ON r.SALESORDER = l.SALESORDER AND r.ORDERLINE = l.LINE "
     "GROUP BY l.SALESORDER, l.QTY"),
    ("R02 runs for the shelf, with no customer order, by part",
     "SELECT b.PART, COUNT(*), SUM(r.QTY) FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM WHERE r.SALESORDER IS NULL GROUP BY b.PART"),
    ("R03 planned offcuts by part",
     "SELECT PART, SUM(QTY), SUM(QTY * OFFCUT * 0.01) FROM BOM_LINES WHERE OFFCUT > 0 GROUP BY PART"),
    ("R04 parts used by part and unit",
     "SELECT m.PART, p.UNIT, SUM(m.QTY) FROM MOVES AS m JOIN PARTS AS p ON p.PART = m.PART WHERE m.KIND = 'USED' GROUP BY m.PART, p.UNIT"),
    ("R05 purchases by price unit", "SELECT PRICE_PER, COUNT(*), SUM(1.0 * QTY * PRICE / PRICE_PER) FROM PURCH_LINES GROUP BY PRICE_PER"),
    ("R06 sales by family: boats, options, trailers, gear",
     "SELECT p.FAMILY, SUM(l.QTY), SUM(l.QTY * l.PRICE) FROM INVOICES AS i JOIN ORDER_LINES AS l ON l.SALESORDER = i.SALESORDER "
     "JOIN PARTS AS p ON p.PART = l.PART GROUP BY p.FAMILY"),
    ("R07 sales tax by the customer's state",
     "SELECT c.STATE, t.PERCENT, COUNT(*), SUM(i.TAX) FROM INVOICES AS i JOIN ORDERS AS o ON o.SALESORDER = i.SALESORDER "
     "JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER JOIN SALESTAX AS t ON t.STATE = c.STATE GROUP BY c.STATE, t.PERCENT"),
    ("R08 labor charged by cost center",
     "SELECT COSTCENTER, SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '940000' AND COSTCENTER IS NOT NULL GROUP BY COSTCENTER"),
    ("R09 orders by channel and outlet",
     "SELECT h.NAME, t.NAME, COUNT(*), SUM(o.SHIPPING) FROM ORDERS AS o JOIN OUTLETS AS t ON t.OUTLET = o.OUTLET "
     "JOIN CHANNELS AS h ON h.CHANNEL = t.CHANNEL GROUP BY h.NAME, t.NAME"),
    ("R10 deposits still owed, by sales order",
     "SELECT SALESORDER, SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '212000' AND SETTLED_BY IS NULL GROUP BY SALESORDER"),
    ("R11 options sold with a boat, and the boat",
     "SELECT a.PART, b.PART, COUNT(*), SUM(a.QTY * a.PRICE) FROM ORDER_LINES AS a JOIN ORDER_LINES AS b ON b.SALESORDER = a.SALESORDER "
     "AND b.LINE = a.FOR_LINE GROUP BY a.PART, b.PART"),
    ("R12 who has each hull number, and since when",
     "SELECT h.HULL, c.NAME, m.DAY FROM HULLS AS h JOIN RUNS AS r ON r.RUN = h.RUN JOIN MOVES AS m ON m.SALESORDER = r.SALESORDER "
     "AND m.ORDERLINE = r.ORDERLINE JOIN ORDERS AS o ON o.SALESORDER = r.SALESORDER JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER"),
    ("R13 sent by truck from Medford to Portland, by day",
     "SELECT DAY, PART, PLANT, SUM(QTY), SUM(VALUE) FROM MOVES WHERE KIND = 'TRUCKED' GROUP BY DAY, PART, PLANT"),
    ("R14 wholesale orders by buyer and credit status, beside the credit limit",
     "SELECT c.NAME, c.CREDITLIMIT, o.CREDIT, COUNT(*) FROM ORDERS AS o JOIN CUSTOMERS AS c ON c.CUSTOMER = o.CUSTOMER "
     "WHERE o.CREDIT IS NOT NULL GROUP BY c.NAME, c.CREDITLIMIT, o.CREDIT"),
    ("R15 parts of the two bay skiff builds",
     "SELECT p.PART, b.PART, p.QTY FROM BOM_LINES AS p JOIN BOMS AS b ON b.BOM = p.BOM "
     "WHERE b.PART = 'FG-BS17-F' OR b.PART = 'FG-BS17-S'"),
    ("R16 orders by plant and family",
     "SELECT o.PLANT, p.FAMILY, SUM(l.QTY), SUM(l.QTY * l.PRICE) FROM ORDER_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER "
     "JOIN PARTS AS p ON p.PART = l.PART GROUP BY o.PLANT, p.FAMILY"),
    ("R17 what wholesale buyers owe at year end",
     "SELECT c.NAME, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ORDERS AS o ON o.SALESORDER = l.SALESORDER JOIN CUSTOMERS AS c "
     "ON c.CUSTOMER = o.CUSTOMER WHERE c.PAY_DAYS IS NOT NULL AND l.ACCOUNT = '121000' AND l.SETTLED_BY IS NULL GROUP BY c.NAME"),
    ("R18 the Ergs, with who pays for them",
     "SELECT e.ERG, e.KIND, e.SPOTS, e.HOURS, e.SKILL, e.TOOLS, c.NAME, c.LEAD FROM ERGS AS e JOIN COSTCENTERS AS c ON c.COSTCENTER = e.COSTCENTER"),
    ("R19 from Erg to Erg: what each one hands to the next",
     "SELECT a.BOM, a.ERG, a.MAKES, z.ERG FROM BOM_STEPS AS a JOIN BOM_STEPS AS z ON z.BOM = a.BOM AND z.STEP = a.STEP + 1"),
    ("R20 parts each Erg takes in",
     "SELECT s.ERG, p.PART, SUM(p.QTY) FROM RUN_PARTS AS p JOIN RUNS AS r ON r.RUN = p.RUN JOIN BOM_STEPS AS s "
     "ON s.BOM = r.BOM AND s.STEP = p.STEP GROUP BY s.ERG, p.PART"),
    ("R21 steps not reported yet at year end, by BOM",
     "SELECT r.BOM, COUNT(*) FROM RUN_STEPS AS s JOIN RUNS AS r ON r.RUN = s.RUN WHERE s.REPORT IS NULL GROUP BY r.BOM"),
    ("R22 everything that aluminum plate goes into",
     "SELECT x.NAME, b.PLANT, l.QTY, l.OFFCUT FROM BOM_LINES AS l JOIN BOMS AS b ON b.BOM = l.BOM JOIN PARTS AS x "
     "ON x.PART = b.PART WHERE l.PART = 'RM-AL-PLATE'"),
    ("R23 hours each person spent on runs, by Erg",
     "SELECT c.PERSON, b.ERG, COUNT(*), SUM(s.MINUTES) FROM RUN_CREW AS c JOIN RUN_STEPS AS s ON s.RUN = c.RUN AND s.STEP = c.STEP "
     "JOIN RUNS AS r ON r.RUN = c.RUN JOIN BOM_STEPS AS b ON b.BOM = r.BOM AND b.STEP = c.STEP GROUP BY c.PERSON, b.ERG"),
    ("R24 time cards by person and kind of time",
     "SELECT PERSON, KIND, COUNT(*), SUM(HOURS) FROM TIMECARDS GROUP BY PERSON, KIND"),
    ("R25 who reports to whom", "SELECT p.NAME, p.JOB, b.NAME FROM PEOPLE AS p JOIN PEOPLE AS b ON b.PERSON = p.BOSS"),
    ("R26 who can do what", "SELECT p.PLANT, k.KIND, COUNT(*) FROM SKILLS AS k JOIN PEOPLE AS p ON p.PERSON = k.PERSON GROUP BY p.PLANT, k.KIND"),
    ("R27 the year's taxes and insurance, by rule and who pays",
     "SELECT r.NAME, r.PAID_BY, r.RATE, COUNT(*), SUM(l.AMOUNT) FROM PAYLINES AS l JOIN PAYRULES AS r ON r.RULE = l.KIND "
     "GROUP BY r.NAME, r.PAID_BY, r.RATE"),
    ("R28 pay before taxes, by pay run", "SELECT u.PAYRUN, u.PAY_DAY, SUM(l.AMOUNT) FROM PAYRUNS AS u JOIN PAYLINES AS l ON l.PAYRUN = u.PAYRUN "
     "WHERE l.HOURS IS NOT NULL GROUP BY u.PAYRUN, u.PAY_DAY"),
    ("R29 what people cost in the books, by account and pay run",
     "SELECT l.ACCOUNT, e.SOURCE, SUM(l.AMOUNT) FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY "
     "WHERE e.KIND = 'PAYRUN' AND l.ACCOUNT >= '620000' AND l.ACCOUNT <= '623000' GROUP BY l.ACCOUNT, e.SOURCE"),
    ("R30 raises: people with more than one rate", "SELECT PERSON, COUNT(*) FROM PAYRATES GROUP BY PERSON HAVING COUNT(*) > 1"),
    ("R31 the shelves: each part, where it is kept, how many and at what cost",
     "SELECT l.NAME, c.NAME, p.NAME, s.ON_HAND, p.UNIT, s.COST, s.COST_PER FROM STOCK AS s JOIN PARTS AS p ON p.PART = s.PART "
     "JOIN PLANTS AS l ON l.PLANT = s.PLANT JOIN PLACES AS c ON c.PLANT = s.PLANT AND c.PLACE = s.PLACE"),
    ("R32 a part's moves add up to what is on the shelf", "SELECT PART, PLANT, SUM(QTY), SUM(VALUE) FROM MOVES GROUP BY PART, PLANT"),
    ("R33 what we make, and what it weighs", "SELECT NAME, KIND, WEIGHT FROM PARTS WHERE KIND = 'PRODUCT' OR KIND = 'MADEPART'"),
    ("R34 who we buy what from, for how much and how soon",
     "SELECT s.NAME, p.NAME, o.PRICE, o.PRICE_PER, p.UNIT, o.DAYS FROM OFFERS AS o JOIN SUPPLIERS AS s ON s.SUPPLIER = o.SUPPLIER "
     "JOIN PARTS AS p ON p.PART = o.PART"),
    ("R35 what each supplier billed in the year", "SELECT s.NAME, COUNT(*), SUM(l.AMOUNT) FROM BILL_LINES AS l JOIN BILLS AS b ON b.BILL = l.BILL "
     "JOIN SUPPLIERS AS s ON s.SUPPLIER = b.SUPPLIER GROUP BY s.NAME"),
    ("R36 ordered and still on the way at year end",
     "SELECT h.PURCHASE, h.DUE, l.PART, l.QTY FROM PURCHASES AS h JOIN PURCH_LINES AS l ON l.PURCHASE = h.PURCHASE WHERE h.ORDERED IS NOT NULL "
     "AND NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = l.PURCHASE AND m.PURCH_LINE = l.LINE)"),
    ("R37 ordered and not sent yet at year end",
     "SELECT o.SALESORDER, o.WANTED, o.CREDIT, l.PART, l.QTY FROM ORDERS AS o JOIN ORDER_LINES AS l ON l.SALESORDER = o.SALESORDER "
     "WHERE NOT EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.SALESORDER = l.SALESORDER AND m.ORDERLINE = l.LINE)"),
    ("R38 the price list, by channel",
     "SELECT h.NAME, p.NAME, r.PRICE, r.FROM_DAY FROM PRICES AS r JOIN CHANNELS AS h ON h.CHANNEL = r.CHANNEL JOIN PARTS AS p ON p.PART = r.PART"),
    ("R39 customers by kind and state, with their days to pay",
     "SELECT KIND, STATE, PAY_DAYS, COUNT(*) FROM CUSTOMERS GROUP BY KIND, STATE, PAY_DAYS"),
    ("R40 what happened in the books: entries by kind", "SELECT KIND, COUNT(*) FROM ENTRIES GROUP BY KIND"),
    ("R41 bills not paid yet at year end, by supplier",
     "SELECT s.NAME, b.BILL, b.DAY, l.AMOUNT FROM ENTRY_LINES AS l JOIN BILLS AS b ON b.BILL = l.BILL JOIN SUPPLIERS AS s ON s.SUPPLIER = b.SUPPLIER "
     "WHERE l.SETTLED_BY IS NULL"),
    ("R43 the company, and how its hull numbers start", "SELECT NAME, CITY, STATE, MONEY, HULLCODE FROM COMPANY"),
    ("R42 what settled each invoice, and when",
     "SELECT i.INVOICE, l.AMOUNT, e.KIND, e.DAY FROM INVOICES AS i JOIN ENTRY_LINES AS l ON l.ENTRY = i.INVOICE JOIN ENTRIES AS e ON e.ENTRY = l.SETTLED_BY"),
    ("R44 the forecasts, and what each expected and planned to weld",
     "SELECT f.FORECAST, f.MADE_ON, f.BASIS, l.PART, COUNT(*), SUM(l.WANTED), SUM(l.TO_MAKE) FROM FORECASTS AS f JOIN FORECAST_LINES AS l "
     "ON l.FORECAST = f.FORECAST GROUP BY f.FORECAST, f.MADE_ON, f.BASIS, l.PART"),
    ("R45 June in the first forecast, beside the boats customers wanted in June from each hull",
     "SELECT l.PART, l.WANTED, SUM(x.QTY) FROM FORECAST_LINES AS l JOIN BOM_LINES AS h ON h.PART = l.PART JOIN BOMS AS b ON b.BOM = h.BOM "
     "JOIN ORDER_LINES AS x ON x.PART = b.PART JOIN ORDERS AS o ON o.SALESORDER = x.SALESORDER WHERE l.FORECAST = '000001' "
     "AND l.FOR_MONTH = '2025-06-01' AND o.WANTED >= '2025-06-01' AND o.WANTED < '2025-07-01' GROUP BY l.PART, l.WANTED"),
]

if __name__ == "__main__":
    s4style_oracle.BUNDLE = HERE.parent
    if missing := (set(REPLACED) | set(PLAIN)) ^ {q.split()[0] for q, _s in s4style_oracle.PAIRS}:
        raise SystemExit(f"STOP: the bicycle questions were renumbered: {missing}")
    s4style_oracle.PAIRS = [(f"{(n := q.split()[0])} {PLAIN[n]}", REPLACED.get(n, s)) for q, s in s4style_oracle.PAIRS] + OWN
    if "--sf" not in sys.argv:
        sys.argv += ["--sf", "y2025"]
    raise SystemExit(s4style_oracle.main())
