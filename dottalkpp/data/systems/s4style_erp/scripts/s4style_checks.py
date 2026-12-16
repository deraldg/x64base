#!/usr/bin/env python3
"""Bookkeeping invariants of a generated S/4-style database (SQLite side).

    python -I s4style_checks.py <path>/s4style_erp.sqlite

Exit 0 when every check passes. These same questions are the SQLSEL oracle's
"must be zero" queries on the x64 side.
"""
from __future__ import annotations

import sqlite3
import sys

INV = {"ROH": "0000140000", "HALB": "0000141000", "FERT": "0000142000", "HAWA": "0000143000"}

CHECKS = [
    ("every journal entry balances",
     "SELECT COUNT(*) FROM (SELECT BELNR, GJAHR FROM ACDOCA GROUP BY BELNR, GJAHR "
     "HAVING ABS(ROUND(SUM(HSL), 2)) > 0.004)"),
    ("every BKPF header has lines",
     "SELECT COUNT(*) FROM BKPF b WHERE NOT EXISTS (SELECT 1 FROM ACDOCA a WHERE a.RBUKRS=b.BUKRS "
     "AND a.BELNR=b.BELNR AND a.GJAHR=b.GJAHR)"),
    ("MARD stock = signed MATDOC sum",
     "SELECT COUNT(*) FROM MARD m LEFT JOIN (SELECT MATNR, WERKS, LGORT, "
     "SUM(CASE SHKZG WHEN 'S' THEN MENGE ELSE -MENGE END) Q FROM MATDOC GROUP BY 1,2,3) x "
     "USING (MATNR, WERKS, LGORT) WHERE ABS(m.LABST - COALESCE(x.Q, 0)) > 0.0005"),
    ("no negative stock", "SELECT COUNT(*) FROM MARD WHERE LABST < 0"),
    ("inventory G/L = stock x standard price",
     "SELECT COUNT(*) FROM (SELECT a.RACCT, a.BAL, b.VAL FROM "
     "(SELECT RACCT, SUM(HSL) BAL FROM ACDOCA WHERE RACCT IN ('0000140000','0000141000','0000142000','0000143000') "
     "GROUP BY RACCT) a JOIN (SELECT CASE m.MTART WHEN 'ROH' THEN '0000140000' WHEN 'HALB' THEN '0000141000' "
     "WHEN 'FERT' THEN '0000142000' ELSE '0000143000' END RACCT, SUM(ROUND(d.LABST * b.STPRS, 2)) VAL "
     "FROM MARD d JOIN MARA m USING (MATNR) JOIN MBEW b ON b.MATNR = d.MATNR AND b.BWKEY = d.WERKS GROUP BY 1) b "
     "USING (RACCT) WHERE ABS(a.BAL - b.VAL) > 0.004)"),
    ("billing header = sum of items",
     "SELECT COUNT(*) FROM VBRK k JOIN (SELECT VBELN, SUM(NETWR) S FROM VBRP GROUP BY VBELN) p USING (VBELN) "
     "WHERE ABS(k.NETWR - p.S) > 0.004"),
    ("order header = sum of open items",
     "SELECT COUNT(*) FROM VBAK k JOIN (SELECT VBELN, SUM(NETWR) S FROM VBAP WHERE ABGRU IS NULL GROUP BY VBELN) p "
     "USING (VBELN) WHERE ABS(k.NETWR - p.S) > 0.004"),
    ("delivery items reference order items",
     "SELECT COUNT(*) FROM LIPS l LEFT JOIN VBAP p ON p.VBELN = l.VGBEL AND p.POSNR = l.VGPOS WHERE p.VBELN IS NULL"),
    ("billed qty = delivered qty",
     "SELECT COUNT(*) FROM VBRP r JOIN LIPS l ON l.VBELN = r.VGBEL AND l.POSNR = r.VGPOS WHERE r.FKIMG <> l.LFIMG"),
    ("invoice items reference PO items",
     "SELECT COUNT(*) FROM RSEG r LEFT JOIN EKPO p USING (EBELN, EBELP) WHERE p.EBELN IS NULL"),
    ("cleared items come in pairs with a clearing doc",
     "SELECT COUNT(*) FROM ACDOCA a WHERE a.AUGBL IS NOT NULL AND NOT EXISTS "
     "(SELECT 1 FROM BKPF b WHERE b.BUKRS = a.RBUKRS AND b.BELNR = a.AUGBL)"),
    ("PO history GR qty = MATDOC 101 qty per PO item",
     "SELECT COUNT(*) FROM (SELECT EBELN, EBELP, SUM(MENGE) Q FROM EKBE WHERE VGABE = '1' GROUP BY 1, 2) e "
     "LEFT JOIN (SELECT EBELN, EBELP, SUM(MENGE) Q FROM MATDOC WHERE BWART = '101' AND EBELN IS NOT NULL GROUP BY 1, 2) m "
     "USING (EBELN, EBELP) WHERE m.Q IS NULL OR ABS(e.Q - m.Q) > 0.0005"),
    ("PO history invoice amount = RSEG per PO item",
     "SELECT COUNT(*) FROM (SELECT EBELN, EBELP, SUM(DMBTR) A FROM EKBE WHERE VGABE = '2' GROUP BY 1, 2) e "
     "LEFT JOIN (SELECT EBELN, EBELP, SUM(WRBTR) A FROM RSEG GROUP BY 1, 2) r "
     "USING (EBELN, EBELP) WHERE r.A IS NULL OR ABS(e.A - r.A) > 0.004"),
    ("PO schedule line received qty = PO history GR qty",
     "SELECT COUNT(*) FROM EKET t LEFT JOIN (SELECT EBELN, EBELP, SUM(MENGE) Q FROM EKBE WHERE VGABE = '1' "
     "GROUP BY 1, 2) e USING (EBELN, EBELP) WHERE ABS(t.WEMNG - COALESCE(e.Q, 0)) > 0.0005"),
    ("component issues (261) = reservation withdrawals",
     "SELECT COUNT(*) FROM (SELECT AUFNR, MATNR, SUM(ENMNG) Q FROM RESB GROUP BY 1, 2) r LEFT JOIN "
     "(SELECT AUFNR, MATNR, SUM(MENGE) Q FROM MATDOC WHERE BWART = '261' GROUP BY 1, 2) m USING (AUFNR, MATNR) "
     "WHERE m.Q IS NULL OR ABS(r.Q - m.Q) > 0.0005"),
    ("order receipts = confirmed yield of the last operation",
     "SELECT COUNT(*) FROM AFPO f WHERE f.WEMNG <> COALESCE((SELECT a.LMNGA FROM AFRU a WHERE a.AUFNR = f.AUFNR "
     "ORDER BY a.VORNR DESC LIMIT 1), 0)"),
    ("every order item has one price condition (PR00)",
     "SELECT COUNT(*) FROM VBAP p WHERE (SELECT COUNT(*) FROM KONH h WHERE h.KSCHL = 'PR00' "
     "AND h.VAKEY = '1000' || '10' || p.MATNR) <> 1"),
    ("every FK value has its parent (sales, purchasing, production)",
     "SELECT (SELECT COUNT(*) FROM VBAK v LEFT JOIN KNA1 k USING (KUNNR) WHERE k.KUNNR IS NULL)"
     " + (SELECT COUNT(*) FROM EKKO e LEFT JOIN LFA1 l USING (LIFNR) WHERE l.LIFNR IS NULL)"
     " + (SELECT COUNT(*) FROM AFPO a LEFT JOIN MARA m USING (MATNR) WHERE m.MATNR IS NULL)"
     " + (SELECT COUNT(*) FROM ACDOCA a LEFT JOIN SKA1 s ON s.SAKNR = a.RACCT WHERE s.SAKNR IS NULL)"),
]


def main() -> int:
    conn = sqlite3.connect(f"file:{sys.argv[1]}?mode=ro", uri=True)
    bad = 0
    for name, sql in CHECKS:
        n = conn.execute(sql).fetchone()[0]
        print(f"{'PASS' if n == 0 else 'FAIL'}  {name}  ({n})")
        bad += n != 0
    for label, sql in [
        ("trial balance (sum of all lines)", "SELECT ROUND(SUM(HSL), 2) FROM ACDOCA"),
        ("open AR lines / amount", "SELECT COUNT(*) || ' / ' || ROUND(SUM(HSL), 2) FROM ACDOCA "
                                   "WHERE RACCT = '0000121000' AND AUGBL IS NULL"),
        ("open AP lines / amount", "SELECT COUNT(*) || ' / ' || ROUND(SUM(HSL), 2) FROM ACDOCA "
                                   "WHERE RACCT = '0000211000' AND AUGBL IS NULL"),
        ("GR/IR balance", "SELECT ROUND(SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000219000'"),
        ("revenue", "SELECT ROUND(-SUM(HSL), 2) FROM ACDOCA WHERE RACCT = '0000400000'"),
    ]:
        print(f"INFO  {label}: {conn.execute(sql).fetchone()[0]}")
    print(f"{len(CHECKS) - bad}/{len(CHECKS)} checks pass")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
