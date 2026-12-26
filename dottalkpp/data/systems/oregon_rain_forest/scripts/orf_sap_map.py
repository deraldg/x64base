"""The map from our names to SAP's, for the areas that have moved to plain names.

Each entry says how an S/4-style table of the bicycle version reads from ours. It is also a test: orf_checks.py
builds these tables in memory and runs the bicycle version's own checks on them, so a wrong map fails a check.

    python -I orf_sap_map.py            write SAP_NAMES.md, the map for students
    python -I orf_sap_map.py --check    say if it is out of date
"""
from __future__ import annotations

import sys
from pathlib import Path

OUT = Path(__file__).resolve().parents[1] / "SAP_NAMES.md"

STEP4 = "printf('%04d', {} * 10)"       # our step 1, 2, 3 is SAP's operation 0010, 0020, 0030
ITEM = "printf('%05d', {} * 10)"        # a purchase's line 1, 2, 3 is SAP's item 00010, 00020, 00030
PAID = "ROUND({} * l.PRICE / l.PRICE_PER + 0.000001, 2)"        # a quantity at the price agreed, rounded to the cent

# our table: (what it holds, {our column: SAP's name for it})
NAMES = {
    "PARTS": ("everything we buy, make or sell: SAP's material and its text", {
        "PART": "MARA.MATNR", "NAME": "MAKT.MAKTX, one row a language", "KIND": "MARA.MTART: PART is ROH, MADEPART HALB, PRODUCT FERT, GOODS HAWA",
        "FAMILY": "MARA.MATKL, material group", "UNIT": "MARA.MEINS", "WEIGHT": "MARA.NTGEW, typed in; ours comes from the BOM", "ADDED": "MARA.ERSDA"}),
    "STOCK": ("one part at one plant: how many, where from and what one costs. SAP keeps this in three tables", {
        "PART": "MARC.MATNR, MARD.MATNR and MBEW.MATNR", "PLANT": "MARC.WERKS, MARD.WERKS and MBEW.BWKEY", "PLACE": "MARD.LGORT",
        "ON_HAND": "MARD.LABST", "KEEP_MIN": "MARC.MINBE, reorder point", "SOURCE": "MARC.BESKZ and MARC.SOBSL",
        "MAKE_DAYS": "MARC.DZEIT", "COST": "MBEW.STPRS", "COST_PER": "MBEW.PEINH"}),
    "MOVES": ("a part going on or off the shelf: SAP's material document", {
        "MOVE": "MATDOC.MBLNR", "LINE": "MATDOC.ZEILE", "DAY": "MATDOC.BUDAT",
        "KIND": "MATDOC.BWART: OPENING is 561, BOUGHT and BUILT 101, USED 261, SHIPPED 601, TRUCKED 301", "PART": "MATDOC.MATNR",
        "PLANT": "MATDOC.WERKS", "PLACE": "MATDOC.LGORT", "QTY": "MATDOC.MENGE, with the direction in SHKZG",
        "VALUE": "MATDOC.DMBTR, with the direction in SHKZG", "PURCHASE": "MATDOC.EBELN", "PURCH_LINE": "MATDOC.EBELP", "RUN": "MATDOC.AUFNR",
        "DELIVERY": "MATDOC.VBELN_IM", "DELIV_LINE": "MATDOC.VBELP_IM", "CUSTOMER": "MATDOC.KUNNR"}),
    "PLANTS": ("where we build", {"PLANT": "T001W.WERKS", "NAME": "T001W.NAME1", "CITY": "T001W.ORT01", "STATE": "T001W.REGIO"}),
    "PLACES": ("where in a plant stock is kept: SAP's storage locations", {
        "PLANT": "T001L.WERKS", "PLACE": "T001L.LGORT", "NAME": "T001L.LGOBE"}),
    "SUPPLIERS": ("who we buy from: SAP's business partner and vendor, four tables", {
        "SUPPLIER": "LFA1.LIFNR and BUT000.PARTNER", "NAME": "LFA1.NAME1 and BUT000.NAME_ORG1", "STREET": "LFA1.STRAS", "CITY": "LFA1.ORT01",
        "STATE": "LFA1.REGIO", "ZIP": "LFA1.PSTLZ", "PAY_DAYS": "LFB1.ZTERM and LFM1.ZTERM: 30 days is NT30", "ADDED": "LFA1.ERDAT"}),
    "OFFERS": ("what a supplier sells us, for how much and how soon: SAP's purchasing info record", {
        "SUPPLIER": "EINA.LIFNR", "PART": "EINA.MATNR", "PRICE": "EINE.NETPR", "PRICE_PER": "EINE.PEINH", "DAYS": "EINE.APLFZ and MARC.PLIFZ"}),
    "PURCHASES": ("one purchase, from asking to ordering: SAP's requisition and purchase order", {
        "PURCHASE": "EKKO.EBELN; a requisition has its own number, EBAN.BANFN", "SUPPLIER": "EKKO.LIFNR", "PLANT": "EKPO.WERKS and EBAN.WERKS",
        "ASKED": "EBAN.BADAT", "ORDERED": "EKKO.BEDAT", "DUE": "EKET.EINDT and EBAN.LFDAT"}),
    "PURCH_LINES": ("the lines of a purchase: SAP's requisition items, order items and schedule lines", {
        "PURCHASE": "EKPO.EBELN", "LINE": "EKPO.EBELP and EBAN.BNFPO", "PART": "EKPO.MATNR and EBAN.MATNR", "QTY": "EKPO.MENGE, EBAN.MENGE and EKET.MENGE",
        "PRICE": "EKPO.NETPR", "PRICE_PER": "EKPO.PEINH"}),
    "BILLS": ("what suppliers ask us to pay: SAP's supplier invoice", {
        "BILL": "RBKP.BELNR", "SUPPLIER": "RBKP.LIFNR", "DAY": "RBKP.BLDAT and RBKP.BUDAT"}),
    "BILL_LINES": ("the lines of a bill, each for a line of a purchase: SAP's invoice items", {
        "BILL": "RSEG.BELNR", "LINE": "RSEG.BUZEI", "PURCHASE": "RSEG.EBELN", "PURCH_LINE": "RSEG.EBELP", "QTY": "RSEG.MENGE", "AMOUNT": "RSEG.WRBTR"}),
    "ERGS": ("an Erg: a place where a crew turns inputs into an output", {
        "ERG": "CRHD.ARBPL", "NAME": "CRTX.KTEXT", "PLANT": "CRHD.WERKS", "KIND": "CRHD.VERWE, work center category",
        "SPOTS": "KAKO, capacity", "HOURS": "KAKO, capacity", "SKILL": "(ours)", "TOOLS": "(ours)", "COSTCENTER": "CRCO.KOSTL"}),
    "BOMS": ("a BOM: how one thing is made in one plant. SAP's bill of material and routing headers in one", {
        "BOM": "STKO.STLNR and PLKO.PLNNR", "PART": "MAST.MATNR and MAPL.MATNR", "PLANT": "MAST.WERKS and MAPL.WERKS",
        "VERSION": "STKO.STLAL, alternative", "FROM_DAY": "STKO.DATUV, valid from"}),
    "BOM_STEPS": ("the steps of a BOM, from Erg to Erg: SAP's routing operations", {
        "BOM": "PLPO.PLNNR", "STEP": "PLPO.VORNR", "ERG": "PLPO, work center", "WORK": "PLPO.LTXA1", "MINUTES": "PLPO.VGW02",
        "MAKES": "(ours)"}),
    "BOM_LINES": ("what a BOM is made of, each line with the step that takes it in: SAP's bill of material items", {
        "BOM": "STPO.STLNR", "LINE": "STPO.POSNR", "PART": "STPO.IDNRK", "QTY": "STPO.MENGE", "OFFCUT": "STPO.AUSCH",
        "STEP": "PLMZ, component allocation"}),
    "RUNS": ("one job in the shop: SAP's production order, three tables in one", {
        "RUN": "AUFK.AUFNR", "BOM": "AFKO.PLNNR and AFKO.STLNR", "QTY": "AFKO.GAMNG and AFPO.PSMNG", "OPENED": "AUFK.ERDAT",
        "START_DAY": "AFKO.GSTRP", "DUE_DAY": "AFKO.GLTRP", "SALESORDER": "AFPO.KDAUF", "ORDERLINE": "AFPO.KDPOS"}),
    "RUN_STEPS": ("the steps of a run, and what was reported when each was done: SAP's order operations and confirmations", {
        "RUN": "AFVC, AFRU.AUFNR", "STEP": "AFVC.VORNR and AFRU.VORNR", "DONE_DAY": "AFRU.BUDAT", "MINUTES": "AFRU.ISM02",
        "GOOD": "AFRU.LMNGA", "SCRAP": "AFRU.XMNGA", "REPORT": "AFRU.RUECK"}),
    "RUN_PARTS": ("the parts set aside for a run: SAP's reservations", {
        "RUN": "RESB.AUFNR", "LINE": "RESB.RSPOS", "PART": "RESB.MATNR", "QTY": "RESB.BDMNG", "STEP": "RESB.VORNR"}),
    # People, pay and equipment: SAP's names here are from general knowledge and have not been checked against a source.
    "PEOPLE": ("everyone who works here: SAP keeps a person in infotypes, one table for each kind of fact", {
        "PERSON": "PERNR, in every infotype", "NAME": "PA0002, personal data", "JOB": "PA0001.STELL", "TEAM": "PA0001.PERSK, employee subgroup",
        "PLANT": "PA0001.WERKS, personnel area", "COSTCENTER": "PA0001.KOSTL", "BOSS": "HRP1001, reports to",
        "FIRST_DAY": "PA0000, hiring", "LAST_DAY": "PA0000, leaving"}),
    "SKILLS": ("the kinds of Erg a person is trained for: SAP's qualifications", {
        "PERSON": "HRP1001.OBJID", "KIND": "HRP1001, qualification", "SIGNED_OFF": "HRP1001.BEGDA"}),
    "RUN_CREW": ("who did each step of a run", {"RUN": "AFRU.AUFNR", "STEP": "AFRU.VORNR", "PERSON": "AFRU.PERNR"}),
    "TIMECARDS": ("hours by person, day and kind of time: SAP splits absences and hours worked", {
        "PERSON": "PA2001.PERNR and PA2002.PERNR", "DAY": "PA2001.BEGDA and PA2002.BEGDA", "KIND": "PA2001.AWART and PA2002.AWART",
        "HOURS": "PA2001.STDAZ and PA2002.STDAZ"}),
    "PAYRATES": ("private: what a person is paid, and their tax choices, from a day on", {
        "PERSON": "PA0008.PERNR", "FROM_DAY": "PA0008.BEGDA", "PER": "PA0008, pay scale", "RATE": "PA0008, basic pay",
        "FILING": "PA0210, tax form W-4", "ALLOWANCES": "PA0210, state form"}),
    "PAYRULES": ("taxes and insurance on pay: SAP's wage types and tax tables", {
        "RULE": "T512W, wage type", "NAME": "T512T.LGTXT", "PAID_BY": "T512W, processing class", "PER": "(ours)", "RATE": "tax tables",
        "CEILING": "tax tables", "APPLIES_TO": "(ours)", "ACCOUNT": "T030, symbolic account", "SOURCE": "(ours)"}),
    "PAYRUNS": ("pay runs, everyone at once: SAP's payroll periods", {
        "PAYRUN": "T549Q, period", "FIRST_DAY": "T549Q.BEGDA", "LAST_DAY": "T549Q.ENDDA", "PAY_DAY": "T549S, pay day"}),
    "PAYLINES": ("private: the lines of each pay slip. SAP packs payroll results into one cluster, not a plain table", {
        "PAYRUN": "PCL2, results", "PERSON": "PCL2, results", "LINE": "(ours)", "KIND": "PCL2, table RT, wage type",
        "HOURS": "PCL2, table RT", "AMOUNT": "PCL2, table RT"}),
    "EQUIPMENT": ("the machines and vehicles the shop owns: SAP's fixed assets", {
        "ITEM": "ANLA.ANLN1", "NAME": "ANLA.TXT50", "COSTCENTER": "ANLZ.KOSTL", "FROM_DAY": "ANLA.AKTIV, capitalized on",
        "WORTH": "ANLC, acquisition value", "YEARS": "ANLB.NDJAR, useful life"}),
}

# SAP's table: how to read it from ours. What SAP stores twice is worked out here once.
KINDS = {"PART": ("ROH", "3000"), "MADEPART": ("HALB", "7900"), "PRODUCT": ("FERT", "7920"), "GOODS": ("HAWA", "3100")}
MOVE_KINDS = {"OPENING": "561", "BOUGHT": "101", "BUILT": "101", "USED": "261", "SHIPPED": "601", "TRUCKED": "301"}


def case(column, pairs):
    return f"CASE {column} " + " ".join(f"WHEN '{ours}' THEN '{sap}'" for ours, sap in pairs.items()) + " END"


VIEWS = {
    "T001W": "SELECT PLANT WERKS, NAME NAME1, PLANT BWKEY, '1000' BUKRS, CITY ORT01, STATE REGIO, 'US' LAND1 FROM PLANTS",
    "T001L": "SELECT PLANT WERKS, PLACE LGORT, NAME LGOBE FROM PLACES",
    "MARA": f"SELECT PART MATNR, {case('KIND', {k: v[0] for k, v in KINDS.items()})} MTART, FAMILY MATKL, UNIT MEINS, WEIGHT BRGEW, "
            "WEIGHT NTGEW, 'LB' GEWEI, ADDED ERSDA, NULL LVORM FROM PARTS",
    "MAKT": "SELECT PART MATNR, 'E' SPRAS, NAME MAKTX FROM PARTS",
    "MARC": "SELECT s.PART MATNR, s.PLANT WERKS, CASE SOURCE WHEN 'MAKE' THEN 'E' ELSE 'F' END BESKZ, 'PD' DISMM, 0.0 EISBE, "
            "COALESCE(o.DAYS, 0) PLIFZ, COALESCE(MAKE_DAYS, 0) DZEIT, CASE SOURCE WHEN 'BUY' THEN '001' END EKGRP FROM STOCK s "
            "LEFT JOIN OFFERS o ON o.PART = s.PART",
    "MARD": "SELECT PART MATNR, PLANT WERKS, PLACE LGORT, ON_HAND LABST FROM STOCK",
    "MBEW": f"SELECT s.PART MATNR, s.PLANT BWKEY, {case('p.KIND', {k: v[1] for k, v in KINDS.items()})} BKLAS, 'S' VPRSV, s.COST STPRS, "
            "s.COST_PER PEINH, s.COST VERPR FROM STOCK s JOIN PARTS p USING (PART)",
    "MATDOC": f"SELECT m.MOVE MBLNR, SUBSTR(m.DAY, 1, 4) MJAHR, printf('%04d', m.LINE) ZEILE, {case('m.KIND', MOVE_KINDS)} BWART, "
              "m.PART MATNR, m.PLANT WERKS, m.PLACE LGORT, CASE WHEN m.QTY > 0 THEN 'S' ELSE 'H' END SHKZG, ABS(m.QTY) MENGE, p.UNIT MEINS, "
              "ABS(m.VALUE) DMBTR, m.DAY BUDAT, m.PURCHASE EBELN, "
              f"CASE WHEN m.PURCH_LINE IS NOT NULL THEN {ITEM.format('m.PURCH_LINE')} END EBELP, m.RUN AUFNR, m.DELIVERY VBELN_IM, "
              "m.DELIV_LINE VBELP_IM, h.SUPPLIER LIFNR, m.CUSTOMER KUNNR FROM MOVES m JOIN PARTS p USING (PART) "
              "LEFT JOIN PURCHASES h ON h.PURCHASE = m.PURCHASE",
    "BUT000": "SELECT * FROM main.BUT000 UNION ALL SELECT SUPPLIER, '2', NAME, NULL, NULL, UPPER(SUBSTR(NAME, 1, INSTR(NAME, ' ') - 1)), "
              "'FLVN01', ADDED FROM SUPPLIERS",
    "LFA1": "SELECT SUPPLIER LIFNR, NAME NAME1, STREET STRAS, CITY ORT01, ZIP PSTLZ, STATE REGIO, 'US' LAND1, 'SUPL' KTOKK, ADDED ERDAT "
            "FROM SUPPLIERS",
    "LFB1": "SELECT SUPPLIER LIFNR, '1000' BUKRS, '0000211000' AKONT, 'NT' || PAY_DAYS ZTERM FROM SUPPLIERS",
    "LFM1": "SELECT SUPPLIER LIFNR, '1000' EKORG, 'USD' WAERS, 'NT' || PAY_DAYS ZTERM, 'X' WEBRE FROM SUPPLIERS",
    "EINA": "SELECT CAST(5300000000 + ROW_NUMBER() OVER (ORDER BY rowid) AS TEXT) INFNR, PART MATNR, SUPPLIER LIFNR FROM OFFERS",
    "EINE": "SELECT a.INFNR, '1000' EKORG, s.PLANT WERKS, o.PRICE NETPR, o.PRICE_PER PEINH, o.DAYS APLFZ FROM EINA a JOIN OFFERS o "
            "ON o.PART = a.MATNR AND o.SUPPLIER = a.LIFNR JOIN STOCK s ON s.PART = o.PART AND s.SOURCE = 'BUY'",
    # SAP counts a requisition from its own number range, in the order they were asked for
    "EBAN": f"SELECT printf('%010d', 10000000 + h.N) BANFN, {ITEM.format('l.LINE')} BNFPO, l.PART MATNR, h.PLANT WERKS, l.QTY MENGE, "
            f"h.ASKED BADAT, h.DUE LFDAT, CASE WHEN h.ORDERED IS NOT NULL THEN h.PURCHASE END EBELN, "
            f"CASE WHEN h.ORDERED IS NOT NULL THEN {ITEM.format('l.LINE')} END EBELP FROM (SELECT *, ROW_NUMBER() OVER "
            "(ORDER BY ASKED, PURCHASE) N FROM PURCHASES) h JOIN PURCH_LINES l USING (PURCHASE)",
    "EKKO": "SELECT p.PURCHASE EBELN, '1000' BUKRS, 'NB' BSART, p.SUPPLIER LIFNR, '1000' EKORG, '001' EKGRP, p.ORDERED BEDAT, 'USD' WAERS, "
            "'NT' || s.PAY_DAYS ZTERM FROM PURCHASES p JOIN SUPPLIERS s USING (SUPPLIER) WHERE p.ORDERED IS NOT NULL",
    "EKPO": f"SELECT l.PURCHASE EBELN, {ITEM.format('l.LINE')} EBELP, l.PART MATNR, h.PLANT WERKS, s.PLACE LGORT, l.QTY MENGE, p.UNIT MEINS, "
            f"l.PRICE NETPR, l.PRICE_PER PEINH, {PAID.format('l.QTY')} NETWR, r.BANFN, r.BNFPO FROM PURCH_LINES l JOIN PURCHASES h USING (PURCHASE) "
            "JOIN PARTS p USING (PART) JOIN STOCK s ON s.PART = l.PART AND s.PLANT = h.PLANT "
            f"JOIN EBAN r ON r.EBELN = l.PURCHASE AND r.EBELP = {ITEM.format('l.LINE')}",
    "EKET": f"SELECT l.PURCHASE EBELN, {ITEM.format('l.LINE')} EBELP, '0001' ETENR, h.DUE EINDT, l.QTY MENGE, COALESCE(m.Q, 0) WEMNG "
            "FROM PURCH_LINES l JOIN PURCHASES h USING (PURCHASE) LEFT JOIN (SELECT PURCHASE, PURCH_LINE, SUM(QTY) Q FROM MOVES "
            "WHERE KIND = 'BOUGHT' GROUP BY 1, 2) m ON m.PURCHASE = l.PURCHASE AND m.PURCH_LINE = l.LINE WHERE h.ORDERED IS NOT NULL",
    "RBKP": "SELECT b.BILL BELNR, SUBSTR(b.DAY, 1, 4) GJAHR, '1000' BUKRS, b.DAY BLDAT, b.DAY BUDAT, b.SUPPLIER LIFNR, ROUND(SUM(l.AMOUNT), 2) RMWWR, "
            "0.0 WMWST1, 'USD' WAERS FROM BILLS b JOIN BILL_LINES l USING (BILL) GROUP BY b.BILL",
    "RSEG": f"SELECT l.BILL BELNR, SUBSTR(b.DAY, 1, 4) GJAHR, printf('%06d', l.LINE) BUZEI, l.PURCHASE EBELN, {ITEM.format('l.PURCH_LINE')} EBELP, "
            "p.PART MATNR, l.QTY MENGE, l.AMOUNT WRBTR FROM BILL_LINES l JOIN BILLS b USING (BILL) JOIN PURCH_LINES p ON p.PURCHASE = l.PURCHASE "
            "AND p.LINE = l.PURCH_LINE",
    "EKBE": f"SELECT m.PURCHASE EBELN, {ITEM.format('m.PURCH_LINE')} EBELP, '1' VGABE, SUBSTR(m.DAY, 1, 4) GJAHR, m.MOVE BELNR, "
            f"printf('%06d', m.LINE) BUZEI, 'E' BEWTP, '101' BWART, m.DAY BUDAT, m.QTY MENGE, {PAID.format('m.QTY')} DMBTR, 'S' SHKZG "
            "FROM MOVES m JOIN PURCH_LINES l ON l.PURCHASE = m.PURCHASE AND l.LINE = m.PURCH_LINE WHERE m.KIND = 'BOUGHT' UNION ALL "
            "SELECT r.EBELN, r.EBELP, '2', r.GJAHR, r.BELNR, r.BUZEI, 'Q', NULL, k.BUDAT, r.MENGE, r.WRBTR, 'S' FROM RSEG r JOIN RBKP k USING (BELNR)",
    "CRHD": "SELECT ERG ARBPL, PLANT WERKS, KIND VERWE, NAME KTEXT, COSTCENTER KOSTL FROM ERGS",
    "STKO": "SELECT 'M' STLTY, BOM STLNR, printf('%02d', VERSION) STLAL, FROM_DAY DATUV, 1.0 BMENG, '01' STLST FROM BOMS",
    "MAST": "SELECT PART MATNR, PLANT WERKS, '1' STLAN, BOM STLNR, printf('%02d', VERSION) STLAL FROM BOMS",
    "STPO": f"SELECT p.BOM STLNR, {STEP4.format('p.LINE')} POSNR, p.PART IDNRK, p.QTY MENGE, m.UNIT MEINS, p.OFFCUT AUSCH "
            "FROM BOM_LINES p JOIN PARTS m USING (PART)",
    "PLKO": "SELECT 'N' PLNTY, BOM PLNNR, '01' PLNAL, b.PLANT WERKS, x.NAME KTEXT FROM BOMS b JOIN PARTS x USING (PART)",
    "MAPL": "SELECT PART MATNR, PLANT WERKS, 'N' PLNTY, BOM PLNNR, '01' PLNAL FROM BOMS",
    "PLPO": f"SELECT s.BOM PLNNR, {STEP4.format('s.STEP')} VORNR, s.ERG ARBPL, b.PLANT WERKS, s.WORK LTXA1, 0.0 VGW01, "
            "s.MINUTES VGW02, 1.0 BMSCH FROM BOM_STEPS s JOIN BOMS b USING (BOM)",
    "PLMZ": f"SELECT 'N' PLNTY, BOM PLNNR, {STEP4.format('STEP')} PLNKN, BOM STLNR, {STEP4.format('LINE')} STLKN FROM BOM_LINES",
    "AUFK": "SELECT r.RUN AUFNR, 'PP01' AUART, '10' AUTYP, '1000' BUKRS, b.PLANT WERKS, r.OPENED ERDAT, x.NAME KTEXT "
            "FROM RUNS r JOIN BOMS b USING (BOM) JOIN PARTS x USING (PART)",
    "AFKO": "SELECT RUN AUFNR, START_DAY GSTRP, DUE_DAY GLTRP, QTY GAMNG, BOM PLNNR, BOM STLNR, RUN RSNUM, RUN AUFPL FROM RUNS",
    "AFPO": "SELECT r.RUN AUFNR, '0001' POSNR, b.PART MATNR, r.QTY PSMNG, COALESCE(g.Q, 0) WEMNG, g.PLACE LGORT, r.SALESORDER KDAUF, "
            "r.ORDERLINE KDPOS FROM RUNS r JOIN BOMS b USING (BOM) LEFT JOIN (SELECT RUN, PLACE, SUM(QTY) Q FROM MOVES "
            "WHERE KIND = 'BUILT' GROUP BY 1, 2) g ON g.RUN = r.RUN",
    "AFVC": f"SELECT s.RUN AUFPL, printf('%08d', s.STEP) APLZL, {STEP4.format('s.STEP')} VORNR, p.ERG ARBPL, b.PLANT WERKS, "
            "p.WORK LTXA1, s.RUN AUFNR FROM RUN_STEPS s JOIN RUNS r USING (RUN) JOIN BOMS b USING (BOM) "
            "JOIN BOM_STEPS p ON p.BOM = r.BOM AND p.STEP = s.STEP",
    "AFRU": f"SELECT s.REPORT RUECK, '00000001' RMZHL, s.RUN AUFNR, {STEP4.format('s.STEP')} VORNR, p.ERG ARBPL, b.PLANT WERKS, "
            "s.DONE_DAY BUDAT, s.GOOD LMNGA, s.SCRAP XMNGA, 0.0 ISM01, s.MINUTES ISM02 FROM RUN_STEPS s JOIN RUNS r USING (RUN) "
            "JOIN BOMS b USING (BOM) JOIN BOM_STEPS p ON p.BOM = r.BOM AND p.STEP = s.STEP WHERE s.REPORT IS NOT NULL",
    "RESB": f"SELECT s.RUN RSNUM, {STEP4.format('s.LINE')} RSPOS, 'R' RSART, s.PART MATNR, b.PLANT WERKS, r.START_DAY BDTER, "
            f"s.QTY BDMNG, COALESCE(g.Q, 0) ENMNG, m.UNIT MEINS, s.RUN AUFNR, {STEP4.format('s.STEP')} VORNR FROM RUN_PARTS s "
            "JOIN RUNS r USING (RUN) JOIN BOMS b USING (BOM) JOIN PARTS m ON m.PART = s.PART LEFT JOIN (SELECT RUN, PART, "
            "-SUM(QTY) Q FROM MOVES WHERE KIND = 'USED' GROUP BY 1, 2) g ON g.RUN = s.RUN AND g.PART = s.PART",
}


def as_sap(conn):
    """Build SAP's tables beside ours for this connection only. The file is not changed."""
    for name, sql in VIEWS.items():
        conn.execute(f"CREATE TEMP TABLE {name} AS {sql}")
    for table, columns in (("RESB", "AUFNR, MATNR"), ("AFPO", "AUFNR"), ("AFKO", "AUFNR"), ("STPO", "STLNR, IDNRK"),
                           ("PLPO", "PLNNR"), ("AFRU", "AUFNR"), ("MARA", "MATNR"), ("MAKT", "MATNR"), ("MARD", "MATNR, WERKS"),
                           ("MBEW", "MATNR, BWKEY"), ("MATDOC", "AUFNR, MATNR"), ("EKPO", "EBELN, EBELP"), ("EKBE", "EBELN, EBELP"), ("RSEG", "EBELN, EBELP")):
        conn.execute(f"CREATE INDEX temp.IX_{table} ON {table} ({columns})")


def page():
    lines = ["# Our names and SAP's", "",
             "Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.", "",
             "Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.", "",
             "Oregon Rain Forest stores its data under plain names, one area at a time. If you know SAP, or will work with it,",
             "this page says where each thing lives there. Production, parts and stock, and buying have moved. People and pay, and equipment, started under our names.",
             "The other tables still have SAP's names. SAP's names from PEOPLE down are from general",
             "knowledge and have not been checked against a source.", ""]
    for table, (holds, columns) in NAMES.items():
        lines += [f"## {table}", "", holds[0].upper() + holds[1:] + ".", "", "| Our column | In SAP |", "|---|---|"]
        lines += [f"| {ours} | {sap} |" for ours, sap in columns.items()] + [""]
    return "\n".join(lines + [
        "`(ours)` means SAP has no single plain field for it that we know of.", "",
        "## Not stored, because it can be worked out", "", "| In SAP | Here |", "|---|---|",
        "| RESB.ENMNG, quantity withdrawn | The run's moves of kind USED, added up |",
        "| AFPO.WEMNG, quantity received | The run's moves of kind BUILT, added up |",
        "| MATDOC.MEINS, STPO.MEINS, RESB.MEINS, the unit | The part's own unit |",
        "| AFRU.ARBPL, AFVC.ARBPL, AUFK.WERKS, AFPO.MATNR | Follow the run to its BOM |",
        "| EKBE, purchase history | The moves and the bill lines of that purchase line |",
        "| EKET.WEMNG, quantity received | The purchase line's moves of kind BOUGHT, added up |",
        "| EKPO.NETWR, RBKP.RMWWR, amounts | Quantity x price; the bill's lines added up |",
        "| MATDOC.LIFNR, the supplier | Follow the move to its purchase |",
        "| MATDOC.MJAHR, the year | The year of the move's day |", "| MBEW.BKLAS, valuation class | The part's kind |"]) + "\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        current = OUT.exists() and OUT.read_text(encoding="utf-8") == page()
        print(f"{OUT.name}: {'up to date' if current else 'OUT OF DATE, run orf_sap_map.py'}")
        raise SystemExit(0 if current else 1)
    OUT.write_text(page(), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
