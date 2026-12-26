#!/usr/bin/env python3
"""Checks on a generated Oregon Rain Forest year (SQLite side).

    python -I orf_checks.py <path>/s4style_erp.sqlite

Runs the bicycle version's bookkeeping checks, then the boat builder's own. Exit 0 when all pass.
Four bicycle checks are replaced: stock value has to use the price unit (dollars per 100 feet), a run
that has not started yet has reserved parts but no issues, a run between two steps has not made its boat yet,
and each sales channel has its own prices.

Everything is stored in our own names. The bicycle checks, and those of ours written before the move, still ask
for SAP's tables; orf_sap_map.py makes those from ours, in memory. So the same checks test the map too.
"""
from __future__ import annotations

import calendar
import datetime as dt
import re
import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_books  # noqa: E402
import orf_company as co  # noqa: E402  (also puts the kit on the path)
from company_kit import checks  # noqa: E402
import orf_people  # noqa: E402
import orf_sap_map  # noqa: E402
import orf_schema  # noqa: E402  (also puts the bicycle scripts on the path)
import s4style_checks  # noqa: E402

# the bicycle's checks, named in our own words
PLAIN = {
    "every journal entry balances": "every entry in the books balances",
    "every BKPF header has lines": "every entry has lines",
    "MARD stock = signed MATDOC sum": "stock on the shelf = everything that came in, less everything that went out",
    "inventory G/L = stock x standard price": "the stock accounts = stock on the shelf x planned cost",
    "billing header = sum of items": "an invoice's total = its lines added up",
    "order header = sum of open items": "an order's total = its lines added up",
    "delivery items reference order items": "what we deliver was ordered",
    "billed qty = delivered qty": "we invoice as many as we delivered",
    "invoice items reference PO items": "what a supplier bills us for was ordered",
    "cleared items come in pairs with a clearing doc": "what is settled names the entry that settled it, on both sides",
    "PO history GR qty = MATDOC 101 qty per PO item": "what a purchase says came = what came onto the shelf",
    "PO history invoice amount = RSEG per PO item": "what a purchase says was billed = the lines of its bills",
    "PO schedule line received qty = PO history GR qty": "what was due and came = what came",
    "component issues (261) = reservation withdrawals": "parts taken off the shelf for a run = parts set aside for it",
    "order receipts = confirmed yield of the last operation": "what a run put on the shelf = what its last step finished",
    "every order item has one price condition (PR00)": "every order line has one price on the price list",
    "every FK value has its parent (sales, purchasing, production)": "every link in sales, buying and building leads somewhere",
}
REPLACED = {
    "inventory G/L = stock x standard price":
        "SELECT COUNT(*) FROM (SELECT CASE m.MTART WHEN 'ROH' THEN '0000140000' WHEN 'HALB' THEN '0000141000' "
        "WHEN 'FERT' THEN '0000142000' ELSE '0000143000' END RACCT, SUM(ROUND(1.0 * d.LABST * b.STPRS / b.PEINH, 2)) VAL "
        "FROM MARD d JOIN MARA m USING (MATNR) JOIN MBEW b ON b.MATNR = d.MATNR AND b.BWKEY = d.WERKS GROUP BY 1) s "
        "LEFT JOIN (SELECT RACCT, SUM(HSL) BAL FROM ACDOCA GROUP BY RACCT) a USING (RACCT) "
        "WHERE ABS(COALESCE(a.BAL, 0) - s.VAL) > 0.004",
    "component issues (261) = reservation withdrawals":
        "SELECT COUNT(*) FROM RESB r LEFT JOIN (SELECT AUFNR, MATNR, SUM(MENGE) Q FROM MATDOC WHERE BWART = '261' "
        "GROUP BY 1, 2) m USING (AUFNR, MATNR) WHERE ABS(r.ENMNG - COALESCE(m.Q, 0)) > 0.0005 "
        "OR r.ENMNG NOT IN (0, r.BDMNG)",
    "order receipts = confirmed yield of the last operation":
        "SELECT COUNT(*) FROM AFPO f WHERE f.WEMNG <> COALESCE((SELECT s.GOOD FROM RUN_STEPS s WHERE s.RUN = f.AUFNR "
        "ORDER BY s.STEP DESC LIMIT 1), 0)",
    "every order item has one price condition (PR00)":
        "SELECT COUNT(*) FROM VBAP p JOIN VBAK k USING (VBELN) WHERE (SELECT COUNT(*) FROM KONH h JOIN KONP c "
        "USING (KNUMH) WHERE h.KSCHL = 'PR00' AND h.VAKEY = k.VKORG || k.VTWEG || p.MATNR AND c.KBETR = p.NETPR) <> 1",
}

# what customers paid ahead of the invoice, per sales order; and what is still owed to them
AHEAD = ("(SELECT KDAUF, -SUM(CASE WHEN HSL < 0 THEN HSL ELSE 0 END) PAID, SUM(HSL) BAL, MIN(BUDAT) DAY FROM ACDOCA "
         "WHERE RACCT = '0000212000' GROUP BY KDAUF)")
WOODEN = ", ".join(map(repr, co.WOODEN))
BOAT_ORDER = "EXISTS (SELECT 1 FROM VBAP p JOIN MARA m USING (MATNR) WHERE p.VBELN = k.VBELN AND m.MATKL = 'BOATS')"

OWN = [
    ("planned cost = parts with offcuts + labor",
     f"SELECT COUNT(*) FROM MBEW h JOIN MAST a ON a.MATNR = h.MATNR AND a.WERKS = h.BWKEY "
     f"JOIN MAPL l ON l.MATNR = h.MATNR AND l.WERKS = h.BWKEY WHERE ABS(h.STPRS - "
     f"(SELECT SUM(ROUND(p.MENGE * (1 + p.AUSCH / 100.0) * c.STPRS / c.PEINH, 2)) FROM STPO p "
     f"JOIN MBEW c ON c.MATNR = p.IDNRK AND c.BWKEY = h.BWKEY WHERE p.STLNR = a.STLNR) - "
     f"(SELECT SUM(o.VGW02) / 60.0 * {co.LABOR_RATE} FROM PLPO o WHERE o.PLNNR = l.PLNNR)) > 0.004"),
    ("parts set aside for a run = its BOM x how many it makes, offcuts added",
     "SELECT COUNT(*) FROM RESB r JOIN AFKO k USING (AUFNR) LEFT JOIN STPO p ON p.STLNR = k.STLNR "
     "AND p.IDNRK = r.MATNR WHERE p.STLNR IS NULL OR ABS(r.BDMNG - k.GAMNG * p.MENGE * (1 + p.AUSCH / 100.0)) > 0.0005"),
    ("one unit per part, everywhere",
     "SELECT COUNT(*) FROM MARA m JOIN (SELECT MATNR, MEINS FROM MATDOC UNION SELECT MATNR, MEINS FROM RESB "
     "UNION SELECT MATNR, MEINS FROM EKPO UNION SELECT IDNRK, MEINS FROM STPO) x USING (MATNR) WHERE x.MEINS <> m.MEINS"),
    ("stock never below zero on any day",
     "SELECT COUNT(*) FROM (SELECT SUM(CASE SHKZG WHEN 'S' THEN MENGE ELSE -MENGE END) OVER "
     "(PARTITION BY MATNR, WERKS, LGORT ORDER BY BUDAT, MBLNR, ZEILE) Q FROM MATDOC) WHERE Q < -0.0005"),
    ("every boat run builds one boat for one order line; other runs are for stock",
     "SELECT COUNT(*) FROM AFPO f JOIN MARA m USING (MATNR) LEFT JOIN VBAP p ON p.VBELN = f.KDAUF AND p.POSNR = f.KDPOS "
     "AND p.MATNR = f.MATNR WHERE (m.MATKL = 'BOATS' AND (p.VBELN IS NULL OR f.PSMNG <> 1)) "
     "OR (m.MATKL <> 'BOATS' AND f.KDAUF IS NOT NULL)"),
    ("delivered boats = finished runs for that order line, finished by the delivery day",
     "SELECT COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) JOIN MARA m USING (MATNR) WHERE m.MATKL = 'BOATS' "
     "AND l.LFIMG <> (SELECT COUNT(*) FROM AFPO f JOIN MATDOC g ON g.AUFNR = f.AUFNR AND g.BWART = '101' "
     "WHERE f.KDAUF = l.VGBEL AND f.KDPOS = l.VGPOS AND g.BUDAT <= k.WADAT_IST)"),
    ("every finished run settles to zero",
     "SELECT COUNT(*) FROM (SELECT a.AUFNR FROM ACDOCA a JOIN AFPO f USING (AUFNR) WHERE f.WEMNG > 0 AND a.RACCT IN "
     "('0000510000', '0000520000', '0000940000') GROUP BY a.AUFNR HAVING ABS(SUM(a.HSL)) > 0.004)"),
    ("unfinished boats = what went into the runs still open at year end, and nothing for finished ones",
     "SELECT COUNT(*) FROM (SELECT a.AUFNR, f.WEMNG, SUM(CASE WHEN a.RACCT = '0000144000' THEN a.HSL ELSE 0 END) KEPT, "
     "SUM(CASE WHEN a.RACCT = '0000545000' THEN a.HSL ELSE 0 END) MOVED, SUM(CASE WHEN a.RACCT IN ('0000510000', '0000940000') "
     "AND a.BUDAT <= (SELECT value || '-12-31' FROM s4style_meta WHERE key = 'year') THEN a.HSL ELSE 0 END) COST "
     "FROM ACDOCA a JOIN AFPO f USING (AUFNR) GROUP BY a.AUFNR) "
     "WHERE ABS(KEPT + MOVED) > 0.004 OR ABS(KEPT - CASE WHEN WEMNG > 0 THEN 0 ELSE COST END) > 0.004"),
    ("equipment: on the books at what it was worth, and worn off evenly since",
     "SELECT (SELECT ABS(SUM(HSL) - (SELECT SUM(WORTH) FROM EQUIPMENT)) > 0.004 FROM ACDOCA WHERE RACCT = '0000160000') "
     "+ (SELECT COUNT(*) FROM (SELECT COSTCENTER, SUM(WORTH / YEARS) W FROM EQUIPMENT GROUP BY 1) e LEFT JOIN (SELECT RCNTR, SUM(HSL) S "
     "FROM ACDOCA WHERE RACCT = '0000640000' GROUP BY 1) a ON a.RCNTR = e.COSTCENTER WHERE ABS(COALESCE(a.S, 0) - e.W) > 0.004) "
     "+ (SELECT ABS(SUM(HSL)) > 0.004 FROM ACDOCA WHERE RACCT IN ('0000161000', '0000640000'))"),
    ("each boat invoice sets the warranty share of its boats aside, and nothing else does",
     f"SELECT COUNT(*) FROM (SELECT v.VBELN, COALESCE(SUM(CASE WHEN m.MATKL = 'BOATS' THEN ROUND(r.NETWR * {co.WARRANTY_PERCENT} / 100, 2) END), 0) W "
     f"FROM VBRK v JOIN VBRP r USING (VBELN) JOIN MARA m USING (MATNR) GROUP BY 1) i LEFT JOIN (SELECT SUBSTR(b.AWKEY, 1, 10) VBELN, "
     f"-SUM(a.HSL) S FROM BKPF b JOIN ACDOCA a USING (BELNR, GJAHR) WHERE a.RACCT = '0000213000' GROUP BY 1) a USING (VBELN) "
     f"WHERE ABS(COALESCE(a.S, 0) - i.W) > 0.0151"),
    ("labor in the books = minutes reported x rate",
     f"SELECT COUNT(*) FROM AFRU c LEFT JOIN BKPF b ON b.AWTYP = 'AFRU' AND b.AWKEY = c.RUECK || b.GJAHR "
     f"LEFT JOIN ACDOCA a ON a.BELNR = b.BELNR AND a.GJAHR = b.GJAHR AND a.AUFNR = c.AUFNR "
     f"WHERE a.HSL IS NULL OR a.RACCT <> '0000940000' OR ABS(a.HSL - c.ISM02 / 60.0 * {co.LABOR_RATE}) > 0.0051"),
    ("goods to resell are bought and sold, never built",
     "SELECT COUNT(*) FROM MARA m WHERE m.MTART = 'HAWA' AND (EXISTS (SELECT 1 FROM MAST a WHERE a.MATNR = m.MATNR) "
     "OR EXISTS (SELECT 1 FROM STPO p WHERE p.IDNRK = m.MATNR) OR NOT EXISTS (SELECT 1 FROM EKPO e WHERE e.MATNR = m.MATNR) "
     "OR NOT EXISTS (SELECT 1 FROM VBAP v WHERE v.MATNR = m.MATNR))"),
    ("sales tax follows the customer's state, none in Oregon, none on wholesale",
     "SELECT COUNT(*) FROM VBRK v JOIN VBRP r ON r.VBELN = v.VBELN AND r.POSNR = '000010' JOIN VBAK k ON k.VBELN = r.AUBEL "
     "JOIN KNA1 c ON c.KUNNR = v.KUNRG LEFT JOIN KONH h ON h.KSCHL = 'MWST' "
     "AND h.VAKEY = c.LAND1 || c.REGIO LEFT JOIN KONP p ON p.KNUMH = h.KNUMH "
     "WHERE p.KBETR IS NULL OR ABS(v.MWSBK - v.NETWR * CASE k.VTWEG WHEN '30' THEN 0 ELSE p.KBETR END / 100.0) > 0.0051 OR (c.REGIO = 'OR' AND v.MWSBK <> 0)"),
    (f"boat deposits = {co.DEPOSIT_PERCENT}% of the order; online orders paid in full; nothing ahead at the counter or from wholesale",
     f"SELECT COUNT(*) FROM VBAK k LEFT JOIN {AHEAD} a ON a.KDAUF = k.VBELN LEFT JOIN VBRP r ON r.AUBEL = k.VBELN AND r.POSNR = '000010' "
     f"LEFT JOIN VBRK v ON v.VBELN = r.VBELN WHERE CASE WHEN k.VTWEG = '10' AND {BOAT_ORDER} "
     f"THEN COALESCE(a.PAID, 0) <> 0 AND ABS(a.PAID - k.NETWR * {co.DEPOSIT_PERCENT} / 100.0) > 0.0051 "
     f"WHEN k.VTWEG = '20' THEN COALESCE(a.PAID, 0) < k.NETWR OR ABS(a.PAID - v.NETWR - v.MWSBK) > 0.004 "
     f"ELSE a.PAID IS NOT NULL END"),
    ("deposits still owed = those of orders not invoiced yet",
     f"SELECT COUNT(*) FROM {AHEAD} a WHERE ABS(a.BAL + CASE WHEN EXISTS (SELECT 1 FROM VBRP r WHERE r.AUBEL = a.KDAUF) "
     f"THEN 0 ELSE a.PAID END) > 0.004"),
    ("no direct boat run opened, and no online order shipped, before the money is in",
     f"SELECT (SELECT COUNT(*) FROM AFPO f JOIN AUFK o USING (AUFNR) JOIN VBAK s ON s.VBELN = f.KDAUF "
     f"LEFT JOIN {AHEAD} a USING (KDAUF) WHERE s.VTWEG = '10' AND (a.DAY IS NULL OR a.DAY > o.ERDAT)) + (SELECT COUNT(*) FROM LIPS l JOIN LIKP d USING (VBELN) "
     f"JOIN VBAK k ON k.VBELN = l.VGBEL LEFT JOIN {AHEAD} a ON a.KDAUF = k.VBELN "
     f"WHERE k.VTWEG = '20' AND (a.DAY IS NULL OR a.DAY > d.WADAT_IST))"),
    ("what customers settled adds up to zero",
     "SELECT COUNT(*) FROM (SELECT AUGBL, RACCT FROM ACDOCA WHERE AUGBL IS NOT NULL AND RACCT IN ('0000121000', '0000212000') "
     "GROUP BY 1, 2 HAVING ABS(SUM(HSL)) > 0.004)"),
    ("options hang under a boat in the same order, one per boat; nothing else does",
     "SELECT COUNT(*) FROM VBAP p JOIN MARA m USING (MATNR) LEFT JOIN VBAP b ON b.VBELN = p.VBELN AND b.POSNR = p.UEPOS "
     "LEFT JOIN MARA n ON n.MATNR = b.MATNR WHERE CASE WHEN m.MATKL = 'OPTIONS' THEN n.MATKL IS NOT 'BOATS' "
     "OR b.KWMENG <> p.KWMENG ELSE p.UEPOS IS NOT NULL END"),
    ("shipping is charged once per online order and nowhere else",
     f"SELECT COUNT(*) FROM (SELECT k.VTWEG, SUM(p.NETWR - p.NETPR * p.KWMENG) S FROM VBAK k JOIN VBAP p USING (VBELN) "
     f"GROUP BY k.VBELN) WHERE ABS(S - CASE VTWEG WHEN '20' THEN {co.SHIPPING} ELSE 0 END) > 0.004"),
    ("every finished boat has one hull number, and none repeats",
     "SELECT COUNT(*) FROM (SELECT f.AUFNR, COUNT(o.SERNR) N FROM AFPO f JOIN MARA m USING (MATNR) LEFT JOIN SER05 s "
     "ON s.PPAUFNR = f.AUFNR LEFT JOIN OBJK o ON o.OBKNR = s.OBKNR AND o.TASER = 'SER05' WHERE m.MATKL = 'BOATS' "
     "AND f.WEMNG > 0 GROUP BY f.AUFNR HAVING N <> 1 UNION ALL SELECT SERNR, COUNT(*) FROM OBJK GROUP BY SERNR, TASER "
     "HAVING COUNT(*) > 1)"),
    ("delivered hull numbers are those built for that order line",
     "SELECT (SELECT COUNT(*) FROM SER01 h JOIN LIPS l ON l.VBELN = h.LIEF_NR AND l.POSNR = h.POSNR JOIN OBJK o USING (OBKNR) "
     "WHERE NOT EXISTS (SELECT 1 FROM OBJK b JOIN SER05 s USING (OBKNR) JOIN AFPO f ON f.AUFNR = s.PPAUFNR "
     "WHERE b.SERNR = o.SERNR AND f.KDAUF = l.VGBEL AND f.KDPOS = l.VGPOS)) + (SELECT COUNT(*) FROM LIPS l JOIN MARA m USING (MATNR) "
     "WHERE m.MATKL = 'BOATS' AND l.LFIMG <> (SELECT COUNT(*) FROM SER01 h JOIN OBJK o USING (OBKNR) "
     "WHERE h.LIEF_NR = l.VBELN AND h.POSNR = l.POSNR))"),
    ("no run has waited more than six weeks for its parts",
     "SELECT COUNT(*) FROM AFKO k JOIN AFPO f USING (AUFNR) WHERE julianday(COALESCE((SELECT MIN(g.BUDAT) FROM MATDOC g "
     "WHERE g.AUFNR = k.AUFNR AND g.BWART = '261'), (SELECT value || '-12-31' FROM s4style_meta WHERE key = 'year'))) "
     "- julianday(k.GSTRP) > 42"),
    ("each boat is built, stored and shipped by its own plant",
     f"SELECT (SELECT COUNT(*) FROM AFPO f JOIN VBAP p ON p.VBELN = f.KDAUF AND p.POSNR = f.KDPOS JOIN AUFK o USING (AUFNR) "
     f"WHERE o.WERKS <> p.WERKS) + (SELECT COUNT(*) FROM VBAP p JOIN LIPS l ON l.VGBEL = p.VBELN AND l.VGPOS = p.POSNR "
     f"WHERE l.WERKS <> p.WERKS) + (SELECT COUNT(*) FROM MATDOC g JOIN MARA m USING (MATNR) WHERE m.MATKL = 'BOATS' "
     f"AND (g.WERKS = '{co.PORTLAND}') <> (g.MATNR IN ({', '.join(repr(m) for m in co.BOATS if co.MADE_AT[m] == [co.PORTLAND])})))"),
    ("stock account = stock on hand, for each part in each plant",
     "SELECT COUNT(*) FROM (SELECT d.MATNR, d.WERKS, SUM(ROUND(1.0 * d.LABST * b.STPRS / b.PEINH, 2)) VAL FROM MARD d "
     "JOIN MBEW b ON b.MATNR = d.MATNR AND b.BWKEY = d.WERKS GROUP BY 1, 2) s LEFT JOIN (SELECT MATNR, WERKS, SUM(HSL) BAL "
     "FROM ACDOCA WHERE RACCT BETWEEN '0000140000' AND '0000143000' GROUP BY 1, 2) a USING (MATNR, WERKS) "
     "WHERE ABS(COALESCE(a.BAL, 0) - s.VAL) > 0.05"),
    ("the truck: what leaves Medford reaches Portland, same move, same value",
     f"SELECT (SELECT COUNT(*) FROM (SELECT MBLNR, MATNR FROM MATDOC WHERE BWART = '301' GROUP BY 1, 2 HAVING COUNT(*) <> 2 "
     f"OR SUM(CASE WHEN SHKZG = 'H' AND WERKS = '{co.MEDFORD}' THEN MENGE WHEN SHKZG = 'S' AND WERKS = '{co.PORTLAND}' THEN -MENGE END) <> 0 "
     f"OR SUM(CASE SHKZG WHEN 'S' THEN DMBTR ELSE -DMBTR END) <> 0)) "
     f"+ (SELECT COUNT(*) FROM MATDOC WHERE BWART = '301' AND MATNR NOT IN ({', '.join(repr(m) for m in co.SENT_TO_PORTLAND)})) "
     f"+ (SELECT COUNT(*) = 0 FROM MATDOC WHERE BWART = '301')"),
    ("the two bay skiff builds differ only in the kit",
     f"SELECT ABS(COUNT(*) - 2) + SUM(MATNR NOT IN ('{co.FRESH_KIT}', '{co.SALT_KIT}')) FROM (SELECT p.IDNRK MATNR FROM STPO p "
     f"JOIN MAST a USING (STLNR) WHERE a.MATNR IN ('{co.SKIFF_FRESH}', '{co.SKIFF_SALT}') GROUP BY p.IDNRK, p.MENGE, p.AUSCH "
     f"HAVING COUNT(*) <> 2)"),
    ("wholesale price = list less the trade discount, and only boats and gear",
     "SELECT COUNT(*) FROM VBAP p JOIN VBAK k USING (VBELN) JOIN MARA m USING (MATNR) LEFT JOIN KONH h ON h.KSCHL = 'PR00' "
     "AND h.VAKEY = k.VKORG || '10' || p.MATNR LEFT JOIN KONP c USING (KNUMH) WHERE k.VTWEG = '30' AND COALESCE(ABS(p.NETPR - c.KBETR * "
     f"(1 - CASE m.MATKL {' '.join(f'WHEN {g!r} THEN {pct}' for g, pct in co.TRADE_DISCOUNT.items())} END / 100.0)), 1) > 0.0051"),
    ("only wholesale orders have a credit check, and all of them do",
     "SELECT COUNT(*) FROM VBAK k LEFT JOIN UKMBP_CMS_SGM c ON c.PARTNER = k.KUNNR WHERE CASE WHEN k.VTWEG = '30' "
     "THEN k.CMGST IS NULL OR k.CMGST NOT IN ('A', 'B', 'D') OR c.CREDIT_LIMIT IS NULL ELSE k.CMGST IS NOT NULL END"),
    ("a blocked order is neither built nor shipped",
     "SELECT COUNT(*) FROM VBAK k WHERE k.CMGST = 'B' AND (EXISTS (SELECT 1 FROM LIPS l WHERE l.VGBEL = k.VBELN) "
     "OR EXISTS (SELECT 1 FROM AFPO f WHERE f.KDAUF = k.VBELN))"),
]


# what only a boat builder has: hull numbers and builder's plates
MADE_HERE = [
    ("every boat run that is finished has a hull number, and no other run has one",
     "SELECT COUNT(*) FROM RUNS r JOIN BOMS b USING (BOM) JOIN PARTS p USING (PART) WHERE (SELECT COUNT(*) FROM HULLS h WHERE h.RUN = r.RUN) <> "
     "(p.FAMILY = 'BOATS' AND EXISTS (SELECT 1 FROM MOVES m WHERE m.RUN = r.RUN AND m.KIND = 'BUILT'))"),
    ("there is one company, and its hull code starts every hull number",
     "SELECT ((SELECT COUNT(*) FROM COMPANY) <> 1) + COUNT(*) FROM HULLS WHERE SUBSTR(HULL, 1, 3) IS NOT (SELECT HULLCODE FROM COMPANY)"),
    ("each wooden boat takes one builder's plate, its steps are reported on different days, and no other boat takes a plate",
     f"SELECT COUNT(*) FROM RUNS r JOIN BOMS b USING (BOM) WHERE COALESCE((SELECT -SUM(m.QTY) FROM MOVES m WHERE m.RUN = r.RUN AND m.PART = '{co.BUILDERS_PLATE}'), 0) "
     f"<> (b.PART IN ({WOODEN}) AND EXISTS (SELECT 1 FROM MOVES m WHERE m.RUN = r.RUN)) OR (b.PART IN ({WOODEN}) "
     f"AND (SELECT COUNT(*) <> COUNT(DISTINCT s.DONE_DAY) FROM RUN_STEPS s WHERE s.RUN = r.RUN "
     "AND s.DONE_DAY <= (SELECT value || '-12-31' FROM s4style_meta WHERE key = 'year')))"),
]


def busiest(conn):
    """How full each Erg is in its busiest month: hours reported against spots x hours open x working days."""
    load = {}
    for erg, spots, hours, month, worked in conn.execute(
            "SELECT e.ERG, e.SPOTS, e.HOURS, SUBSTR(s.DONE_DAY, 1, 7), SUM(s.MINUTES) / 60.0 FROM RUN_STEPS s JOIN RUNS r USING (RUN) "
            "JOIN BOM_STEPS b ON b.BOM = r.BOM AND b.STEP = s.STEP JOIN ERGS e USING (ERG) WHERE s.REPORT IS NOT NULL "
            "GROUP BY 1, 4").fetchall():
        first = dt.date.fromisoformat(month + "-01")
        days = sum((first + dt.timedelta(i)).weekday() < 5 for i in range(31) if (first + dt.timedelta(i)).month == first.month)
        load[erg] = max(load.get(erg, (0, "")), (worked / (spots * hours * days), month))
    return ", ".join(f"{e} {100 * p:.0f}% in {m}" for e, (p, m) in sorted(load.items(), key=lambda x: -x[1][0])[:4])


def forecast_misses(conn):
    """How far the forecast in force was off, for each hull: boats guessed and wanted in the year, and the months' misses added up."""
    out = []
    for line in co.LINES.values():
        if not line["base"]:
            continue
        boats = ", ".join(map(repr, line["builds"]))
        rows = conn.execute(
            f"SELECT l.WANTED, (SELECT COALESCE(SUM(x.QTY), 0) FROM ORDERS o JOIN ORDER_LINES x USING (SALESORDER) WHERE x.PART IN ({boats}) "
            f"AND SUBSTR(o.WANTED, 1, 7) = SUBSTR(l.FOR_MONTH, 1, 7)) FROM FORECAST_LINES l JOIN FORECASTS f USING (FORECAST) "
            f"WHERE l.PART = ? AND f.FIRST_DAY = {checks.IN_FORCE}", (line["base"],)).fetchall()
        out.append(f"{line['base'][3:7]} {sum(g for g, _w in rows)} / {sum(w for _g, w in rows):.0f} / {sum(abs(g - w) for g, w in rows):.0f}")
    return ", ".join(out)


def bad_hull_numbers(conn):
    """Twelve characters: builder, serial without I, O or Q, month letter and year finished, model year."""
    codes = [c for c, in conn.execute("SELECT HULLCODE FROM COMPANY")]
    form = re.compile("(?:" + "|".join(map(re.escape, codes)) + r")[0-9A-HJ-NPR-Z]{5}([A-L])(\d)(\d\d)")
    rows = conn.execute("SELECT o.SERNR, g.BUDAT FROM OBJK o JOIN SER05 s USING (OBKNR) JOIN MATDOC g "
                        "ON g.AUFNR = s.PPAUFNR AND g.BWART = '101'").fetchall()
    bad = 0
    for number, built in rows:
        m = form.fullmatch(number)
        bad += not m or (m[1], m[2], m[3]) != ("ABCDEFGHIJKL"[int(built[5:7]) - 1], built[3], built[2:4])
    return bad + (not rows)


def wholesale_orders(conn):
    """Every wholesale order: buyer, number, day entered, value, status, day invoiced, day paid, and the first
    day it was surely let through: its first boat run opened, or it was invoiced (None = not yet)."""
    return conn.execute(
        "SELECT k.KUNNR, k.VBELN, k.ERDAT, k.NETWR, k.CMGST, c.CREDIT_LIMIT, v.FKDAT, "
        "(SELECT a.AUGDT FROM ACDOCA a WHERE a.RACCT = '0000121000' AND a.KDAUF = k.VBELN AND a.HSL > 0), "
        "COALESCE((SELECT MIN(o.ERDAT) FROM AFPO f JOIN AUFK o USING (AUFNR) WHERE f.KDAUF = k.VBELN), v.FKDAT) "
        "FROM VBAK k JOIN UKMBP_CMS_SGM c ON c.PARTNER = k.KUNNR LEFT JOIN "
        "(SELECT DISTINCT AUBEL, VBELN FROM VBRP) r ON r.AUBEL = k.VBELN LEFT JOIN VBRK v ON v.VBELN = r.VBELN "
        "WHERE k.VTWEG = '30' ORDER BY k.VBELN").fetchall()


def bad_credit_answers(conn):
    """Work the credit check out again from the documents. An order that passed must fit beside what surely counted
    that day, and one that was stopped must not fit beside all that could have counted. The day a stopped order was
    released is not recorded, so the two sums can differ."""
    bad, before = 0, {}
    for buyer, _order, day, value, status, limit, _billed, paid, passed in wholesale_orders(conn):
        earlier = before.setdefault(buyer, [])
        surely = sum(v for v, s, b, p in earlier if (s == "A" or (b and b <= day)) and (p is None or p > day))
        possibly = sum(v for v, s, _b, p in earlier if s != "B" and (p is None or p >= day))
        bad += surely + value > limit + 0.004 if status == "A" else possibly + value <= limit
        earlier.append((value, status, passed, paid))
    return bad


def over_the_limit(conn):
    """Days on which a wholesale buyer's unpaid invoices come to more than the credit limit."""
    bad = 0
    owed, limits = {}, {}
    for buyer, _order, _day, value, _status, limit, billed, paid, _passed in wholesale_orders(conn):
        limits[buyer] = limit
        if billed:
            owed.setdefault(buyer, []).append((billed, value))
            if paid:
                owed[buyer].append((paid, -value))
    for buyer, moves in owed.items():
        total = 0
        for _day, value in sorted(moves):       # a payment comes before an invoice of the same day
            total += value
            bad += total > limits[buyer] + 0.004
    return bad


def bad_payment_days(conn):
    """Wholesale invoices paid before their due date, or later than that buyer ever is."""
    terms = dict(conn.execute("SELECT KUNNR, CAST(SUBSTR(ZTERM, 3) AS INTEGER) FROM KNVV WHERE VTWEG = '30'"))
    late = {name: v[-1] for name, v in co.TRADE_BUYERS.items()}
    names = dict(conn.execute("SELECT KUNNR, NAME1 FROM KNA1"))
    last = conn.execute("SELECT value || '-12-31' FROM s4style_meta WHERE key = 'year'").fetchone()[0]
    bad = 0
    for buyer, _order, _day, _value, _status, _limit, billed, paid, _passed in wholesale_orders(conn):
        if not billed:
            continue
        days = (dt.date.fromisoformat(paid or last) - dt.date.fromisoformat(billed)).days
        latest = terms[buyer] + late.get(names[buyer], co.GUIDE_TRADE[2]) + 5       # to the next workday
        bad += days > latest or (paid is not None and days < terms[buyer])
    return bad


def bad_tax_payments(conn):
    """Sales tax that a state did not get in full, on its due day or the next workday, or got without being owed it."""
    year = int(conn.execute("SELECT value FROM s4style_meta WHERE key = 'year'").fetchone()[0])
    owed = {(state, month): cents for state, month, cents in conn.execute(
        "SELECT c.REGIO, CAST(SUBSTR(v.FKDAT, 6, 2) AS INTEGER), CAST(ROUND(SUM(v.MWSBK) * 100) AS INTEGER) FROM VBRK v "
        "JOIN KNA1 c ON c.KUNNR = v.KUNRG WHERE v.MWSBK <> 0 AND v.FKDAT LIKE ? GROUP BY 1, 2", [f"{year}-%"])}
    paid = {key: (day, cents) for key, day, cents in conn.execute(
        "SELECT b.AWKEY, a.BUDAT, CAST(ROUND(a.HSL * 100) AS INTEGER) FROM BKPF b JOIN ACDOCA a ON a.BELNR = b.BELNR AND a.GJAHR = b.GJAHR "
        "WHERE a.RACCT = '0000220000' AND a.HSL > 0 AND a.GJAHR = ?", [str(year)])}
    bad = 0
    for state, (months, due) in co.TAX_RETURNS.items():
        for last in range(months, 12, months):
            cents = sum(owed.get((state, m), 0) for m in range(last - months + 1, last + 1))
            day, got = paid.pop(f"{state}{year}-{last:02d}{year}", (None, 0))
            on = dt.date(year, last + 1, min(due, calendar.monthrange(year, last + 1)[1]))
            bad += got != cents or (got != 0 and not 0 <= (dt.date.fromisoformat(day) - on).days <= 4)
    return bad + len(paid) + len({state for state, _m in owed} - set(co.TAX_RETURNS))


def bad_loan_months(conn):
    """Months whose interest is not the rate on what was still owed, or whose payment is not the agreed one."""
    left, bad = co.LOAN, 0
    rows = conn.execute("SELECT SUM(CASE WHEN a.RACCT = '0000650000' THEN a.HSL ELSE 0 END), SUM(CASE WHEN a.RACCT = '0000230000' "
                        "THEN a.HSL ELSE 0 END) FROM BKPF b JOIN ACDOCA a USING (BELNR, GJAHR) WHERE b.AWTYP = 'LOAN' "
                        "GROUP BY b.AWKEY ORDER BY b.AWKEY").fetchall()
    payment = rows[0][0] + rows[0][1]
    for interest, back in rows:
        bad += abs(interest - left * co.LOAN_PERCENT / 1200) > 0.0051 or abs(interest + back - payment) > 0.004
        left -= back
    owed = -conn.execute("SELECT SUM(HSL) FROM ACDOCA WHERE RACCT = '0000230000'").fetchone()[0]
    return bad + (len(rows) != 12) + (abs(owed - left) > 0.004)


def bad_business_tax(conn):
    """Oregon's business tax, worked out again from the invoices and the journal of the year."""
    year = conn.execute("SELECT value FROM s4style_meta WHERE key = 'year'").fetchone()[0]
    oregon, everywhere = conn.execute("SELECT SUM(CASE WHEN c.REGIO = 'OR' THEN v.NETWR ELSE 0 END), SUM(v.NETWR) FROM VBRK v "
                                      "JOIN KNA1 c ON c.KUNNR = v.KUNRG WHERE v.FKDAT LIKE ?", [year + "-%"]).fetchone()
    booked = {a: v for a, v in conn.execute("SELECT RACCT, SUM(HSL) FROM ACDOCA WHERE GJAHR = ? GROUP BY RACCT", [year])}
    labor = sum(booked.get(f"0000{a}", 0) for a in (620000, 621000, 622000, 623000))
    tax = co.business_tax(oregon, everywhere, booked["0000500000"], labor)
    return (abs(booked.get("0000660000", 0) - tax) > 0.0051) + (abs(booked.get("0000222000", 0) + tax) > 0.0051)


def main() -> int:
    conn = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
    orf_sap_map.as_sap(conn)
    names = [n for n, _s in s4style_checks.CHECKS]
    if missing := (set(REPLACED) | set(PLAIN)) - set(names):
        raise SystemExit(f"STOP: the bicycle checks were renamed: {missing}")
    results = [(PLAIN.get(n, n), conn.execute(REPLACED.get(n, sql)).fetchone()[0]) for n, sql in s4style_checks.CHECKS + OWN + MADE_HERE]
    results += checks.run(conn, co, orf_people, orf_schema.T, orf_books.LINES)
    results.append(("the map to SAP names every column of our own tables", sum(
        set(columns) != {c[0] for c in orf_schema.T[table]["cols"]} for table, (_holds, columns) in orf_sap_map.NAMES.items())))
    results.append(("credit passed or stopped each wholesale order as its documents say", bad_credit_answers(conn)))
    results.append(("no wholesale buyer's unpaid invoices ever pass the credit limit", over_the_limit(conn)))
    results.append(("wholesale invoices are paid on their terms, none later than that buyer's habit", bad_payment_days(conn)))
    results.append(("each state got its sales tax, in full and on time", bad_tax_payments(conn)))
    results.append(("the loan: interest on what is still owed, the same payment each month", bad_loan_months(conn)))
    results.append(("Oregon's business tax, worked out again from the invoices", bad_business_tax(conn)))
    results.append(("hull numbers have the federal twelve-character form", bad_hull_numbers(conn)))

    def one(sql):
        return conn.execute(sql).fetchone()[0]
    bal = "SELECT ROUND({}SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000{}'"
    for label, val in [
        ("boats delivered", one("SELECT SUM(LFIMG) FROM LIPS JOIN MARA USING (MATNR) WHERE MATKL = 'BOATS'")),
        ("boat orders delivered after the requested day",
         one("SELECT SUM(k.WADAT_IST > o.VDATU) || ' of ' || COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) "
             "JOIN MARA m USING (MATNR) JOIN VBAK o ON o.VBELN = l.VGBEL WHERE m.MATKL = 'BOATS'")),
        ("of those, held for credit first", one(
            "SELECT COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) JOIN MARA m USING (MATNR) JOIN VBAK o ON o.VBELN = l.VGBEL "
            "WHERE m.MATKL = 'BOATS' AND k.WADAT_IST > o.VDATU AND o.CMGST = 'D'")),
        ("late by boat", ", ".join(f"{t}: {late} of {n}" for t, late, n in conn.execute(
            "SELECT SUBSTR(l.MATNR, 1, 7), SUM(k.WADAT_IST > o.VDATU), COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) "
            "JOIN MARA m USING (MATNR) JOIN VBAK o ON o.VBELN = l.VGBEL WHERE m.MATKL = 'BOATS' GROUP BY 1"))),
        ("sales by what we sell", ", ".join(f"{g} {v:,.0f}" for g, v in conn.execute(
            "SELECT MATKL, SUM(NETWR) FROM VBRP JOIN MARA USING (MATNR) GROUP BY 1"))),
        ("sales by channel", ", ".join(f"{t} {v:,.0f}" for t, v in conn.execute(
            "SELECT t.VTEXT, SUM(r.NETWR) FROM VBRP r JOIN VBAK k ON k.VBELN = r.AUBEL JOIN TVTWT t USING (VTWEG) GROUP BY t.VTWEG"))),
        ("wholesale credit: passed / released later / still blocked",
         one("SELECT SUM(CMGST = 'A') || ' / ' || SUM(CMGST = 'D') || ' / ' || SUM(CMGST = 'B') FROM VBAK")),
        ("truck days, pieces sent", one("SELECT COUNT(DISTINCT MBLNR) || ', ' || SUM(MENGE) FROM MATDOC "
                                        "WHERE BWART = '301' AND SHKZG = 'S'")),
        ("runs finished / started / opened",
         one("SELECT SUM(WEMNG > 0) || ' / ' || (SELECT COUNT(DISTINCT AUFNR) FROM MATDOC WHERE BWART = '261') || ' / ' "
             "|| COUNT(*) FROM AFPO")),
        ("fullest Ergs, busiest month (weekdays, holidays not taken off)", busiest(conn)),
        ("forecast in force: boats guessed / wanted / months' misses added up", forecast_misses(conn)),
        ("revenue", one(bal.format("-", "400000"))), ("cost of goods sold", one(bal.format("", "500000"))),
        ("salaries, wages, overhead", one("SELECT ROUND(SUM(HSL), 2) FROM ACDOCA WHERE RACCT IN "
                                          "('0000610000', '0000620000', '0000621000', '0000622000', '0000623000')")),
        ("deposits owed to customers at year end", one(bal.format("-", "212000"))),
        ("orders by where they were taken", ", ".join(f"{t} {n}" for t, n in conn.execute(
            "SELECT t.BEZEI, COUNT(*) FROM VBAK k JOIN TVKBT t USING (VKBUR) GROUP BY t.VKBUR"))),
        ("labor charged to runs", one("SELECT ROUND(SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000940000' "
                                      "AND AUFNR IS NOT NULL")),
        ("bought / built above or below plan", f"{one(bal.format('', '530000'))} / {one(bal.format('', '540000'))}"),
        ("profit", one("SELECT ROUND(-SUM(HSL), 2) FROM ACDOCA JOIN SKA1 ON SAKNR = RACCT "
                                         "WHERE XBILK IS NULL")),
        ("lowest bank balance", one("SELECT ROUND(MIN(Q), 2) FROM (SELECT SUM(HSL) OVER (ORDER BY BUDAT) Q FROM ACDOCA "
                                    "WHERE RACCT = '0000110000')")),
        ("bank balance at year end", one(bal.format("", "110000"))),
    ]:
        print(f"INFO  {label}: {val}")
    bad = checks.report(results)
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
