#!/usr/bin/env python3
"""SQLSEL over the Oregon Rain Forest x64 tables against SQLite over the source file.

    .venv312\\Scripts\\python.exe -I dottalkpp\\data\\systems\\oregon_rain_forest\\scripts\\orf_oracle.py

Runs the bicycle version's oracle (s4style_oracle.py) on this bundle: its questions, then the
boat builder's own. Seven of its questions are about
production, parts and stock, and buying, and are asked here in our own names. --engine <path> runs a given dottalkpp binary instead of datarun.ps1.
"""
from __future__ import annotations

import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[1] / "s4style_erp" / "scripts"))
import s4style_oracle  # noqa: E402

# the bicycle's questions about production, parts and stock, and buying, in our own names
REPLACED = {
    "Q06": "SELECT COUNT(*) FROM PURCH_LINES AS p WHERE EXISTS (SELECT m.MOVE FROM MOVES AS m WHERE m.PURCHASE = p.PURCHASE AND m.PURCH_LINE = p.LINE) "
           "AND NOT EXISTS (SELECT b.BILL FROM BILL_LINES AS b WHERE b.PURCHASE = p.PURCHASE AND b.PURCH_LINE = p.LINE)",
    "Q07": "SELECT p.KIND, SUM(1.0 * s.ON_HAND * s.COST / s.COST_PER) FROM STOCK AS s JOIN PARTS AS p ON p.PART = s.PART GROUP BY p.KIND",
    "Q08": "SELECT KIND, COUNT(*), SUM(QTY), SUM(VALUE) FROM MOVES GROUP BY KIND",
    "Q09": "SELECT b.PLANT, COUNT(*), SUM(r.QTY) FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM GROUP BY b.PLANT",
    "Q10": "SELECT b.PART, COUNT(*) FROM BOMS AS b JOIN BOM_LINES AS p ON p.BOM = b.BOM WHERE b.PLANT = '1000' GROUP BY b.PART",
    "Q17": "SELECT COUNT(*) FROM PURCH_LINES AS p JOIN MOVES AS g ON g.PURCHASE = p.PURCHASE AND g.PURCH_LINE = p.LINE "
           "LEFT JOIN BILL_LINES AS i ON i.PURCHASE = p.PURCHASE AND i.PURCH_LINE = p.LINE WHERE i.BILL IS NULL",
    "Q18": "SELECT b.ERG, COUNT(*), SUM(s.MINUTES) FROM RUN_STEPS AS s JOIN RUNS AS r ON r.RUN = s.RUN JOIN BOM_STEPS AS b "
           "ON b.BOM = r.BOM AND b.STEP = s.STEP WHERE s.REPORT IS NOT NULL GROUP BY b.ERG",
}

OWN = [
    ("R01 boats built per sales order item",
     "SELECT p.VBELN, p.KWMENG, COUNT(*) FROM VBAP AS p JOIN RUNS AS r ON r.SALESORDER = p.VBELN AND r.ORDERLINE = p.POSNR "
     "GROUP BY p.VBELN, p.KWMENG"),
    ("R02 runs for stock (NULL sales order) by material",
     "SELECT b.PART, COUNT(*), SUM(r.QTY) FROM RUNS AS r JOIN BOMS AS b ON b.BOM = r.BOM WHERE r.SALESORDER IS NULL GROUP BY b.PART"),
    ("R03 planned offcuts by component",
     "SELECT PART, SUM(QTY), SUM(QTY * OFFCUT * 0.01) FROM BOM_LINES WHERE OFFCUT > 0 GROUP BY PART"),
    ("R04 parts issued by material and unit",
     "SELECT m.PART, p.UNIT, SUM(m.QTY) FROM MOVES AS m JOIN PARTS AS p ON p.PART = m.PART WHERE m.KIND = 'USED' GROUP BY m.PART, p.UNIT"),
    ("R05 purchases by price unit", "SELECT PRICE_PER, COUNT(*), SUM(1.0 * QTY * PRICE / PRICE_PER) FROM PURCH_LINES GROUP BY PRICE_PER"),
    ("R06 sales by material group: boats, options, trailers, gear",
     "SELECT p.FAMILY, SUM(r.FKIMG), SUM(r.NETWR) FROM VBRP AS r JOIN PARTS AS p ON p.PART = r.MATNR GROUP BY p.FAMILY"),
    ("R07 sales tax by the customer's state",
     "SELECT k.REGIO, COUNT(*), SUM(v.MWSBK) FROM VBRK AS v JOIN KNA1 AS k ON k.KUNNR = v.KUNRG GROUP BY k.REGIO"),
    ("R08 labor charged by cost center",
     "SELECT RCNTR, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000940000' AND RCNTR IS NOT NULL GROUP BY RCNTR"),
    ("R09 orders by channel and sales office",
     "SELECT k.VTWEG, t.BEZEI, COUNT(*), SUM(k.NETWR) FROM VBAK AS k JOIN TVKBT AS t ON t.VKBUR = k.VKBUR "
     "GROUP BY k.VTWEG, t.BEZEI"),
    ("R10 deposits still owed, by sales order",
     "SELECT KDAUF, SUM(HSL) FROM ACDOCA WHERE RACCT = '0000212000' AND AUGBL IS NULL GROUP BY KDAUF"),
    ("R11 options sold under a boat (UEPOS)",
     "SELECT o.MATNR, COUNT(*), SUM(o.NETWR) FROM VBAP AS o JOIN VBAP AS b ON b.VBELN = o.VBELN AND b.POSNR = o.UEPOS "
     "GROUP BY o.MATNR"),
    ("R12 hull numbers with the customer who has the boat",
     "SELECT j.SERNR, c.NAME1, s.DATUM FROM OBJK AS j JOIN SER01 AS s ON s.OBKNR = j.OBKNR "
     "JOIN KNA1 AS c ON c.KUNNR = s.KUNDE"),
    ("R13 sent by truck from Medford to Portland, by day",
     "SELECT DAY, PART, PLANT, SUM(QTY), SUM(VALUE) FROM MOVES WHERE KIND = 'TRUCKED' GROUP BY DAY, PART, PLANT"),
    ("R14 wholesale orders by buyer and credit status, beside the credit limit",
     "SELECT c.NAME1, l.CREDIT_LIMIT, k.CMGST, COUNT(*), SUM(k.NETWR) FROM VBAK AS k JOIN KNA1 AS c ON c.KUNNR = k.KUNNR "
     "JOIN UKMBP_CMS_SGM AS l ON l.PARTNER = k.KUNNR WHERE k.VTWEG = '30' GROUP BY c.NAME1, l.CREDIT_LIMIT, k.CMGST"),
    ("R15 parts of the two bay skiff builds",
     "SELECT p.PART, b.PART, p.QTY FROM BOM_LINES AS p JOIN BOMS AS b ON b.BOM = p.BOM "
     "WHERE b.PART = 'FG-BS17-F' OR b.PART = 'FG-BS17-S'"),
    ("R16 orders by plant and material group",
     "SELECT p.WERKS, m.FAMILY, SUM(p.KWMENG), SUM(p.NETWR) FROM VBAP AS p JOIN PARTS AS m ON m.PART = p.MATNR "
     "GROUP BY p.WERKS, m.FAMILY"),
    ("R17 what wholesale buyers owe at year end",
     "SELECT a.KUNNR, SUM(a.HSL) FROM ACDOCA AS a JOIN UKMBP_CMS_SGM AS l ON l.PARTNER = a.KUNNR "
     "WHERE a.RACCT = '0000121000' AND a.AUGBL IS NULL GROUP BY a.KUNNR"),
    ("R18 the Ergs, with who pays for them",
     "SELECT e.ERG, e.KIND, e.SPOTS, e.HOURS, e.SKILL, e.TOOLS, c.KTEXT FROM ERGS AS e JOIN CSKS AS c ON c.KOSTL = e.COSTCENTER"),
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
    ("R29 what people cost in the books, by account and month",
     "SELECT RACCT, POPER, SUM(HSL) FROM ACDOCA WHERE RACCT >= '0000620000' AND RACCT <= '0000623000' GROUP BY RACCT, POPER"),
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
]

if __name__ == "__main__":
    s4style_oracle.BUNDLE = HERE.parent
    if missing := set(REPLACED) - {q.split()[0] for q, _s in s4style_oracle.PAIRS}:
        raise SystemExit(f"STOP: the bicycle questions were renumbered: {missing}")
    s4style_oracle.PAIRS = [(q, REPLACED.get(q.split()[0], s)) for q, s in s4style_oracle.PAIRS] + OWN
    if "--sf" not in sys.argv:
        sys.argv += ["--sf", "y2025"]
    raise SystemExit(s4style_oracle.main())
