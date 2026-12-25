#!/usr/bin/env python3
"""Checks on a generated Oregon Rain Forest year (SQLite side).

    python -I orf_checks.py <path>/s4style_erp.sqlite

Runs the bicycle version's bookkeeping checks, then the boat builder's own. Exit 0 when all pass.
Three bicycle checks are replaced: stock value has to use the price unit (dollars per 100 feet), a run
that has not started yet has reserved parts but no issues, and each sales channel has its own prices.
"""
from __future__ import annotations

import re
import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import orf_company as co  # noqa: E402
import orf_schema  # noqa: E402,F401  (puts the bicycle scripts on the path)
import s4style_checks  # noqa: E402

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
    "every order item has one price condition (PR00)":
        "SELECT COUNT(*) FROM VBAP p JOIN VBAK k USING (VBELN) WHERE (SELECT COUNT(*) FROM KONH h JOIN KONP c "
        "USING (KNUMH) WHERE h.KSCHL = 'PR00' AND h.VAKEY = k.VKORG || k.VTWEG || p.MATNR AND c.KBETR = p.NETPR) <> 1",
}

# what customers paid ahead of the invoice, per sales order; and what is still owed to them
AHEAD = ("(SELECT KDAUF, -SUM(CASE WHEN HSL < 0 THEN HSL ELSE 0 END) PAID, SUM(HSL) BAL, MIN(BUDAT) DAY FROM ACDOCA "
         "WHERE RACCT = '0000212000' GROUP BY KDAUF)")
BOAT_ORDER = "EXISTS (SELECT 1 FROM VBAP p JOIN MARA m USING (MATNR) WHERE p.VBELN = k.VBELN AND m.MATKL = 'BOATS')"

OWN = [
    ("standard cost = parts with offcuts + labor",
     f"SELECT COUNT(*) FROM MBEW h JOIN MAST a ON a.MATNR = h.MATNR AND a.WERKS = h.BWKEY "
     f"JOIN MAPL l ON l.MATNR = h.MATNR AND l.WERKS = h.BWKEY WHERE ABS(h.STPRS - "
     f"(SELECT SUM(ROUND(p.MENGE * (1 + p.AUSCH / 100.0) * c.STPRS / c.PEINH, 2)) FROM STPO p "
     f"JOIN MBEW c ON c.MATNR = p.IDNRK WHERE p.STLNR = a.STLNR) - "
     f"(SELECT SUM(o.VGW02) / 60.0 * {co.LABOR_RATE} FROM PLPO o WHERE o.PLNNR = l.PLNNR)) > 0.004"),
    ("reserved parts = bill of material x run size x offcuts",
     "SELECT COUNT(*) FROM RESB r JOIN AFKO k USING (AUFNR) LEFT JOIN STPO p ON p.STLNR = k.STLNR "
     "AND p.IDNRK = r.MATNR WHERE p.STLNR IS NULL OR ABS(r.BDMNG - k.GAMNG * p.MENGE * (1 + p.AUSCH / 100.0)) > 0.0005"),
    ("one unit per material, everywhere",
     "SELECT COUNT(*) FROM MARA m JOIN (SELECT MATNR, MEINS FROM MATDOC UNION SELECT MATNR, MEINS FROM RESB "
     "UNION SELECT MATNR, MEINS FROM EKPO UNION SELECT IDNRK, MEINS FROM STPO) x USING (MATNR) WHERE x.MEINS <> m.MEINS"),
    ("stock never below zero on any day",
     "SELECT COUNT(*) FROM (SELECT SUM(CASE SHKZG WHEN 'S' THEN MENGE ELSE -MENGE END) OVER "
     "(PARTITION BY MATNR, WERKS, LGORT ORDER BY BUDAT, MBLNR, ZEILE) Q FROM MATDOC) WHERE Q < -0.0005"),
    ("every boat run builds one boat for one sales order item; other runs are for stock",
     "SELECT COUNT(*) FROM AFPO f JOIN MARA m USING (MATNR) LEFT JOIN VBAP p ON p.VBELN = f.KDAUF AND p.POSNR = f.KDPOS "
     "AND p.MATNR = f.MATNR WHERE (m.MATKL = 'BOATS' AND (p.VBELN IS NULL OR f.PSMNG <> 1)) "
     "OR (m.MATKL <> 'BOATS' AND f.KDAUF IS NOT NULL)"),
    ("delivered boats = finished runs for that order item, finished by the delivery day",
     "SELECT COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) JOIN MARA m USING (MATNR) WHERE m.MATKL = 'BOATS' "
     "AND l.LFIMG <> (SELECT COUNT(*) FROM AFPO f JOIN MATDOC g ON g.AUFNR = f.AUFNR AND g.BWART = '101' "
     "WHERE f.KDAUF = l.VGBEL AND f.KDPOS = l.VGPOS AND g.BUDAT <= k.WADAT_IST)"),
    ("every finished run settles to zero",
     "SELECT COUNT(*) FROM (SELECT a.AUFNR FROM ACDOCA a JOIN AFPO f USING (AUFNR) WHERE f.WEMNG > 0 AND a.RACCT IN "
     "('0000510000', '0000520000', '0000940000') GROUP BY a.AUFNR HAVING ABS(SUM(a.HSL)) > 0.004)"),
    ("labor posted = confirmed minutes x rate",
     f"SELECT COUNT(*) FROM AFRU c LEFT JOIN BKPF b ON b.AWTYP = 'AFRU' AND b.AWKEY = c.RUECK || b.GJAHR "
     f"LEFT JOIN ACDOCA a ON a.BELNR = b.BELNR AND a.GJAHR = b.GJAHR AND a.AUFNR = c.AUFNR "
     f"WHERE a.HSL IS NULL OR a.RACCT <> '0000940000' OR ABS(a.HSL - c.ISM02 / 60.0 * {co.LABOR_RATE}) > 0.0051"),
    ("trading goods are bought and sold, never built",
     "SELECT COUNT(*) FROM MARA m WHERE m.MTART = 'HAWA' AND (EXISTS (SELECT 1 FROM MAST a WHERE a.MATNR = m.MATNR) "
     "OR EXISTS (SELECT 1 FROM STPO p WHERE p.IDNRK = m.MATNR) OR NOT EXISTS (SELECT 1 FROM EKPO e WHERE e.MATNR = m.MATNR) "
     "OR NOT EXISTS (SELECT 1 FROM VBAP v WHERE v.MATNR = m.MATNR))"),
    ("purchase price = the supplier's info record",
     "SELECT COUNT(*) FROM EKPO p JOIN EKKO k USING (EBELN) LEFT JOIN EINA a ON a.MATNR = p.MATNR AND a.LIFNR = k.LIFNR "
     "LEFT JOIN EINE e ON e.INFNR = a.INFNR AND e.WERKS = p.WERKS "
     "WHERE e.NETPR IS NULL OR e.NETPR <> p.NETPR OR e.PEINH <> p.PEINH "
     "OR ABS(p.NETWR - 1.0 * p.MENGE * p.NETPR / p.PEINH) > 0.0051"),
    ("sales tax follows the customer's state, none in Oregon",
     "SELECT COUNT(*) FROM VBRK v JOIN KNA1 c ON c.KUNNR = v.KUNRG LEFT JOIN KONH h ON h.KSCHL = 'MWST' "
     "AND h.VAKEY = c.LAND1 || c.REGIO LEFT JOIN KONP p ON p.KNUMH = h.KNUMH "
     "WHERE p.KBETR IS NULL OR ABS(v.MWSBK - v.NETWR * p.KBETR / 100.0) > 0.0051 OR (c.REGIO = 'OR' AND v.MWSBK <> 0)"),
    ("no sales tax on parts bought to build with", "SELECT COUNT(*) FROM RBKP WHERE WMWST1 <> 0"),
    (f"boat deposits = {co.DEPOSIT_PERCENT}% of the order; online orders paid in full; nothing ahead at the counter",
     f"SELECT COUNT(*) FROM VBAK k LEFT JOIN {AHEAD} a ON a.KDAUF = k.VBELN LEFT JOIN VBRP r ON r.AUBEL = k.VBELN AND r.POSNR = '000010' "
     f"LEFT JOIN VBRK v ON v.VBELN = r.VBELN WHERE CASE WHEN {BOAT_ORDER} "
     f"THEN COALESCE(a.PAID, 0) <> 0 AND ABS(a.PAID - k.NETWR * {co.DEPOSIT_PERCENT} / 100.0) > 0.0051 "
     f"WHEN k.VTWEG = '20' THEN COALESCE(a.PAID, 0) < k.NETWR OR ABS(a.PAID - v.NETWR - v.MWSBK) > 0.004 "
     f"ELSE a.PAID IS NOT NULL END"),
    ("deposits still owed = those of orders not invoiced yet",
     f"SELECT COUNT(*) FROM {AHEAD} a WHERE ABS(a.BAL + CASE WHEN EXISTS (SELECT 1 FROM VBRP r WHERE r.AUBEL = a.KDAUF) "
     f"THEN 0 ELSE a.PAID END) > 0.004"),
    ("no boat run opened, and no online order shipped, before the money is in",
     f"SELECT (SELECT COUNT(*) FROM AFPO f JOIN AUFK o USING (AUFNR) LEFT JOIN {AHEAD} a USING (KDAUF) "
     f"WHERE f.KDAUF IS NOT NULL AND (a.DAY IS NULL OR a.DAY > o.ERDAT)) + (SELECT COUNT(*) FROM LIPS l JOIN LIKP d USING (VBELN) "
     f"JOIN VBAK k ON k.VBELN = l.VGBEL LEFT JOIN {AHEAD} a ON a.KDAUF = k.VBELN "
     f"WHERE k.VTWEG = '20' AND (a.DAY IS NULL OR a.DAY > d.WADAT_IST))"),
    ("cleared customer items add up to zero",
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
    ("delivered hull numbers are those built for that order item",
     "SELECT (SELECT COUNT(*) FROM SER01 h JOIN LIPS l ON l.VBELN = h.LIEF_NR AND l.POSNR = h.POSNR JOIN OBJK o USING (OBKNR) "
     "WHERE NOT EXISTS (SELECT 1 FROM OBJK b JOIN SER05 s USING (OBKNR) JOIN AFPO f ON f.AUFNR = s.PPAUFNR "
     "WHERE b.SERNR = o.SERNR AND f.KDAUF = l.VGBEL AND f.KDPOS = l.VGPOS)) + (SELECT COUNT(*) FROM LIPS l JOIN MARA m USING (MATNR) "
     "WHERE m.MATKL = 'BOATS' AND l.LFIMG <> (SELECT COUNT(*) FROM SER01 h JOIN OBJK o USING (OBKNR) "
     "WHERE h.LIEF_NR = l.VBELN AND h.POSNR = l.POSNR))"),
    ("no run has waited more than six weeks for its parts",
     "SELECT COUNT(*) FROM AFKO k JOIN AFPO f USING (AUFNR) WHERE julianday(COALESCE((SELECT MIN(g.BUDAT) FROM MATDOC g "
     "WHERE g.AUFNR = k.AUFNR AND g.BWART = '261'), (SELECT value || '-12-31' FROM s4style_meta WHERE key = 'year'))) "
     "- julianday(k.GSTRP) > 42"),
    ("nothing is built, bought or stored in Portland yet",
     f"SELECT COUNT(*) FROM MARC WHERE WERKS <> '{co.MEDFORD}'"),
]


def bad_hull_numbers(conn):
    """Twelve characters: builder, serial without I, O or Q, month letter and year finished, model year."""
    form = re.compile(re.escape(co.BUILDER_CODE) + r"[0-9A-HJ-NPR-Z]{5}([A-L])(\d)(\d\d)")
    rows = conn.execute("SELECT o.SERNR, g.BUDAT FROM OBJK o JOIN SER05 s USING (OBKNR) JOIN MATDOC g "
                        "ON g.AUFNR = s.PPAUFNR AND g.BWART = '101'").fetchall()
    bad = 0
    for number, built in rows:
        m = form.fullmatch(number)
        bad += not m or (m[1], m[2], m[3]) != ("ABCDEFGHIJKL"[int(built[5:7]) - 1], built[3], built[2:4])
    return bad + (not rows)


def season_misses(conn):
    """Boats wanted per month of the year against the season table, within one boat."""
    got = dict(conn.execute(
        "SELECT CAST(strftime('%m', k.VDATU) AS INTEGER), SUM(p.KWMENG) FROM VBAK k JOIN VBAP p USING (VBELN) "
        "JOIN MARA m USING (MATNR) WHERE m.MATKL = 'BOATS' AND strftime('%Y', k.VDATU) = "
        "(SELECT value FROM s4style_meta WHERE key = 'year') GROUP BY 1"))
    off = [m for m, pct in enumerate(co.SEASON, 1) if abs(got.get(m, 0) - co.BOATS_A_YEAR * pct / 100) >= 1]
    return len(off) + (sum(got.values()) != co.BOATS_A_YEAR)


def main() -> int:
    conn = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
    names = [n for n, _s in s4style_checks.CHECKS]
    if missing := set(REPLACED) - set(names):
        raise SystemExit(f"STOP: the bicycle checks were renamed: {missing}")
    results = [(n, conn.execute(REPLACED.get(n, sql)).fetchone()[0]) for n, sql in s4style_checks.CHECKS + OWN]
    results.append(("boats wanted per month follow the season table", season_misses(conn)))
    results.append(("hull numbers have the federal twelve-character form", bad_hull_numbers(conn)))
    for name, n in results:
        print(f"{'PASS' if n == 0 else 'FAIL'}  {name}  ({n})")

    def one(sql):
        return conn.execute(sql).fetchone()[0]
    bal = "SELECT ROUND({}SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000{}'"
    for label, val in [
        ("boats delivered", one("SELECT SUM(LFIMG) FROM LIPS JOIN MARA USING (MATNR) WHERE MATKL = 'BOATS'")),
        ("boat orders delivered after the requested day",
         one("SELECT SUM(k.WADAT_IST > o.VDATU) || ' of ' || COUNT(*) FROM LIPS l JOIN LIKP k USING (VBELN) "
             "JOIN MARA m USING (MATNR) JOIN VBAK o ON o.VBELN = l.VGBEL WHERE m.MATKL = 'BOATS'")),
        ("revenue, trailers / gear / options",
         one("SELECT SUM((MATKL = 'TRAILERS') * NETWR) || ' / ' || SUM((MATKL = 'GEAR') * NETWR) || ' / ' "
             "|| SUM((MATKL = 'OPTIONS') * NETWR) FROM VBRP "
             "JOIN MARA USING (MATNR)")),
        ("runs finished / started / opened",
         one("SELECT SUM(WEMNG > 0) || ' / ' || (SELECT COUNT(DISTINCT AUFNR) FROM MATDOC WHERE BWART = '261') || ' / ' "
             "|| COUNT(*) FROM AFPO")),
        ("revenue", one(bal.format("-", "400000"))), ("cost of goods sold", one(bal.format("", "500000"))),
        ("salaries, wages, overhead", one("SELECT ROUND(SUM(HSL), 2) FROM ACDOCA WHERE RACCT IN "
                                          "('0000610000', '0000620000')")),
        ("deposits owed to customers at year end", one(bal.format("-", "212000"))),
        ("orders by sales office", ", ".join(f"{t} {n}" for t, n in conn.execute(
            "SELECT t.BEZEI, COUNT(*) FROM VBAK k JOIN TVKBT t USING (VKBUR) GROUP BY t.VKBUR"))),
        ("labor charged to runs", one("SELECT ROUND(SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000940000' "
                                      "AND AUFNR IS NOT NULL")),
        ("purchase / production variance", f"{one(bal.format('', '530000'))} / {one(bal.format('', '540000'))}"),
        ("profit (all P&L accounts)", one("SELECT ROUND(-SUM(HSL), 2) FROM ACDOCA JOIN SKA1 ON SAKNR = RACCT "
                                         "WHERE XBILK IS NULL")),
        ("lowest bank balance", one("SELECT ROUND(MIN(Q), 2) FROM (SELECT SUM(HSL) OVER (ORDER BY BUDAT) Q FROM ACDOCA "
                                    "WHERE RACCT = '0000110000')")),
        ("bank balance at year end", one(bal.format("", "110000"))),
    ]:
        print(f"INFO  {label}: {val}")
    bad = sum(n != 0 for _name, n in results)
    print(f"{len(results) - bad}/{len(results)} checks pass")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
