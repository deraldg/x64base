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
SOLD = "printf('%06d', {} * 10)"        # an order's line 1, 2, 3 is SAP's item 000010, 000020, 000030
PAID = "ROUND({} * l.PRICE / l.PRICE_PER + 0.000001, 2)"        # a quantity at the price agreed, rounded to the cent

# our table: (what it holds, {our column: SAP's name for it})
NAMES = {
    "PARTS": ("everything we buy, make or sell: SAP's material and its text", {
        "PART": "MARA.MATNR", "NAME": "MAKT.MAKTX, one row a language", "KIND": "MARA.MTART: PART is ROH, MADEPART HALB, PRODUCT FERT, GOODS HAWA",
        "FAMILY": "MARA.MATKL, material group", "UNIT": "MARA.MEINS", "WEIGHT": "MARA.NTGEW, typed in; ours comes from the BOM", "ADDED": "MARA.ERSDA"}),
    "STOCK": ("one part at one plant: how many, where from and what one costs. SAP keeps this in three tables", {
        "PART": "MARC.MATNR, MARD.MATNR and MBEW.MATNR", "PLANT": "MARC.WERKS, MARD.WERKS and MBEW.BWKEY", "PLACE": "MARD.LGORT",
        "ON_HAND": "MARD.LABST", "KEEP_MIN": "MARC.MINBE, reorder point", "SOURCE": "MARC.BESKZ and MARC.SOBSL; ORDER is MARC.SBDKZ, each order on its own",
        "MAKE_DAYS": "MARC.DZEIT", "COST": "MBEW.STPRS", "COST_PER": "MBEW.PEINH"}),
    "MOVES": ("a part going on or off the shelf: SAP's material document", {
        "MOVE": "MATDOC.MBLNR", "LINE": "MATDOC.ZEILE", "DAY": "MATDOC.BUDAT",
        "KIND": "MATDOC.BWART: OPENING is 561, BOUGHT and BUILT 101, USED 261, SHIPPED 601, TRUCKED 301", "PART": "MATDOC.MATNR",
        "PLANT": "MATDOC.WERKS", "PLACE": "MATDOC.LGORT", "QTY": "MATDOC.MENGE, with the direction in SHKZG",
        "VALUE": "MATDOC.DMBTR, with the direction in SHKZG", "PURCHASE": "MATDOC.EBELN", "PURCH_LINE": "MATDOC.EBELP", "RUN": "MATDOC.AUFNR",
        "SALESORDER": "LIPS.VGBEL, through the delivery in MATDOC.VBELN_IM", "ORDERLINE": "LIPS.VGPOS, through MATDOC.VBELP_IM"}),
    "COMPANY": ("the company itself, in one row: SAP's company code, with a sales organization beside it", {
        "NAME": "T001.BUTXT", "CITY": "T001.ORT01", "STATE": "(ours)", "MONEY": "T001.WAERS and TVKO.WAERS", "HULLCODE": "(ours)"}),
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
    "CHANNELS": ("the ways we sell: SAP's distribution channels", {
        "CHANNEL": "TVTWT.VTWEG: DIRECT is 10, ONLINE 20, WHOLESALE 30", "NAME": "TVTWT.VTEXT", "SHIPPING": "KONP.KBETR, condition HD00"}),
    "OUTLETS": ("where we sell: SAP's sales offices", {
        "OUTLET": "TVKBT.VKBUR", "NAME": "TVKBT.BEZEI", "CHANNEL": "VBAK.VTWEG, chosen again on each order"}),
    "SALESTAX": ("sales tax by state: SAP's condition records for tax", {
        "STATE": "KONH.VAKEY, after the country", "PERCENT": "KONP.KBETR, condition MWST", "FROM_DAY": "KONH.DATAB"}),
    "PRICES": ("what one piece costs in a channel: SAP's condition records for price", {
        "CHANNEL": "KONH.VAKEY, after the sales organization", "PART": "KONH.VAKEY, at its end", "PRICE": "KONP.KBETR, condition PR00",
        "FROM_DAY": "KONH.DATAB"}),
    "CUSTOMERS": ("who buys from us: SAP's business partner and customer, five tables", {
        "CUSTOMER": "KNA1.KUNNR and BUT000.PARTNER", "NAME": "KNA1.NAME1; BUT000 splits a person's into NAME_FIRST and NAME_LAST",
        "KIND": "KNVV.KDGRP, customer group, and BUT000.BU_TYPE, person or company", "STREET": "KNA1.STRAS", "CITY": "KNA1.ORT01",
        "STATE": "KNA1.REGIO", "ZIP": "KNA1.PSTLZ", "PAY_DAYS": "KNVV.ZTERM and KNB1.ZTERM: 30 days is NT30, at once NT00",
        "CREDITLIMIT": "UKMBP_CMS_SGM.CREDIT_LIMIT", "ADDED": "KNA1.ERDAT and BUT000.CRDAT"}),
    "ORDERS": ("who ordered, where, and the day they want it: SAP's sales order header", {
        "SALESORDER": "VBAK.VBELN", "CUSTOMER": "VBAK.KUNNR", "OUTLET": "VBAK.VKBUR", "PLANT": "VBAP.WERKS, on each line", "DAY": "VBAK.ERDAT",
        "WANTED": "VBAK.VDATU and VBEP.EDATU", "THEIR_NO": "VBAK.BSTNK", "SHIPPING": "in VBAP.NETWR of the first line; here on its own",
        "CREDIT": "VBAK.CMGST: PASSED is A, BLOCKED B, RELEASED D"}),
    "ORDER_LINES": ("the lines of an order: SAP's items and their schedule lines", {
        "SALESORDER": "VBAP.VBELN", "LINE": "VBAP.POSNR", "PART": "VBAP.MATNR", "QTY": "VBAP.KWMENG and VBEP.WMENG", "PRICE": "VBAP.NETPR",
        "FOR_LINE": "VBAP.UEPOS, higher-level item"}),
    "INVOICES": ("what we ask a customer to pay, one for a whole order: SAP's billing document", {
        "INVOICE": "VBRK.VBELN and VBRK.BELNR", "SALESORDER": "VBRP.AUBEL, on each line", "DAY": "VBRK.FKDAT", "TAX": "VBRK.MWSBK"}),
    "HULLS": ("the hull number of each boat we finish: SAP's serial numbers", {
        "HULL": "OBJK.SERNR", "RUN": "SER05.PPAUFNR, through OBJK.OBKNR"}),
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
    "FORECASTS": ("each guess the planner made for the months ahead: SAP's planned independent requirements, the header", {
        "FORECAST": "PBIM.VERSB, version", "MADE_ON": "(ours)", "FIRST_DAY": "(ours)", "BASIS": "(ours)"}),
    "FORECAST_LINES": ("its lines, one for a hull and a month: SAP's planned independent requirements, the schedule", {
        "FORECAST": "PBIM.VERSB", "PART": "PBIM.MATNR", "PLANT": "PBIM.WERKS", "FOR_MONTH": "PBED.PDATU", "WANTED": "PBED.PLNMG", "TO_MAKE": "PLAF.GSMNG, planned orders, added up by month"}),
    "RUNS": ("one job in the shop: SAP's production order, three tables in one", {
        "RUN": "AUFK.AUFNR", "BOM": "AFKO.PLNNR and AFKO.STLNR", "QTY": "AFKO.GAMNG and AFPO.PSMNG", "OPENED": "AUFK.ERDAT",
        "START_DAY": "AFKO.GSTRP", "DUE_DAY": "AFKO.GLTRP", "SALESORDER": "AFPO.KDAUF", "ORDERLINE": "AFPO.KDPOS"}),
    "RUN_STEPS": ("the steps of a run, and what was reported when each was done: SAP's order operations and confirmations", {
        "RUN": "AFVC, AFRU.AUFNR", "STEP": "AFVC.VORNR and AFRU.VORNR", "DONE_DAY": "AFRU.BUDAT", "MINUTES": "AFRU.ISM02",
        "GOOD": "AFRU.LMNGA", "SCRAP": "AFRU.XMNGA", "REPORT": "AFRU.RUECK"}),
    "RUN_PARTS": ("the parts set aside for a run: SAP's reservations", {
        "RUN": "RESB.AUFNR", "LINE": "RESB.RSPOS", "PART": "RESB.MATNR", "QTY": "RESB.BDMNG", "STEP": "RESB.VORNR"}),
    "ACCOUNTS": ("what the books count: SAP's general ledger accounts, three tables", {
        "ACCOUNT": "SKA1.SAKNR and SKB1.SAKNR, filled up to 10 digits", "NAME": "SKAT.TXT50, one row a language",
        "KIND": "SKA1.KTOKS, XBILK and GLACCOUNT_TYPE: OWN is ASST, OWE LIAB, OWNERS EQTY, INCOME and COST are PL, INSIDE SECC"}),
    "COSTCENTERS": ("each part of the company that costs money: SAP's cost centers", {
        "COSTCENTER": "CSKS.KOSTL", "NAME": "CSKS.KTEXT", "LEAD": "CSKS.VERAK, who is responsible"}),
    "ENTRIES": ("one event in the books: SAP's accounting document header", {
        "ENTRY": "BKPF.BELNR", "DAY": "BKPF.BUDAT and BLDAT, and again in ACDOCA.BUDAT",
        "KIND": "BKPF.BLART with BKPF.AWTYP: INVOICE is RV and VBRK, BILL RE and RMRP, PAID KZ, RECEIVED DZ, HOURS CO and AFRU",
        "SOURCE": "BKPF.AWKEY, with the year behind it", "MADE_BY": "BKPF.USNAM"}),
    "ENTRY_LINES": ("the lines of an entry: SAP's universal journal", {
        "ENTRY": "ACDOCA.BELNR", "LINE": "ACDOCA.DOCLN", "ACCOUNT": "ACDOCA.RACCT", "AMOUNT": "ACDOCA.HSL, with the side again in DRCRK",
        "QTY": "ACDOCA.MSL", "PART": "ACDOCA.MATNR", "PLANT": "ACDOCA.WERKS", "COSTCENTER": "ACDOCA.RCNTR", "RUN": "ACDOCA.AUFNR",
        "SALESORDER": "ACDOCA.KDAUF", "PURCHASE": "ACDOCA.EBELN", "PURCH_LINE": "ACDOCA.EBELP", "BILL": "through the supplier and the clearing, not a field",
        "SETTLED_BY": "ACDOCA.AUGBL, clearing document"}),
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
CHANNEL_CODES = {"DIRECT": "10", "ONLINE": "20", "WHOLESALE": "30"}
OUTLET_CODES = {"MEDFORD": "0100", "PORTLAND": "0110", "BEND": "0200", "SHOWS": "0300", "TRADEDESK": "0400", "WEB": "0900"}
GROUPS = {"GUIDE": "01", "FAMILY": "02", "WEB": "03", "COUNTER": "04", "MARINA": "05", "SHOP": "06", "CAMP": "07"}
CREDIT_CODES = {"PASSED": "A", "BLOCKED": "B", "RELEASED": "D"}


ACCOUNT_KINDS = {"OWN": ("ASST", "X"), "OWE": ("LIAB", "X"), "OWNERS": ("EQTY", "X"), "INCOME": ("PL", "P"), "COST": ("PL", "P"), "INSIDE": ("SECC", "S")}
# what happened: SAP's document type, and the kind of paper behind it. A MOVE is WE when goods came in and WA when not
ENTRY_KINDS = {"OPENING": ("SA", "BKPF"), "MOVE": ("WA", "MKPF"), "HOURS": ("CO", "AFRU"), "OFFPLAN": ("SA", "AUAK"), "UNFINISHED": ("SA", "WIP"),
               "BILL": ("RE", "RMRP"), "PAID": ("KZ", "BKPF"), "INVOICE": ("RV", "VBRK"), "RECEIVED": ("DZ", "BKPF"), "APPLIED": ("DA", "BKPF"),
               "WARRANTY": ("SA", "WARTY"), "COSTS": ("SA", "BKPF"), "LOAN": ("SA", "LOAN"), "WEAR": ("SA", "WEAR"), "SALESTAX": ("SA", "SALTX"),
               "OURTAX": ("SA", "CATAX"), "PAYRUN": ("PY", "PAYRN"), "PAYTAX": ("PY", "PAYTX")}


def case(column, pairs):
    return f"CASE {column} " + " ".join(f"WHEN '{ours}' THEN '{sap}'" for ours, sap in pairs.items()) + " END"


PERSON = "KIND IN ('FAMILY', 'WEB')"
DIRECT_DAYS = "CASE KIND WHEN 'GUIDE' THEN 0 ELSE COALESCE(PAY_DAYS, 0) END"
TERMS = "'NT' || printf('%02d', {})"
NET = "ROUND(l.QTY * l.PRICE + CASE l.LINE WHEN 1 THEN o.SHIPPING ELSE 0 END, 2)"      # SAP's first line carries the shipping

VIEWS = {
    # SAP numbers a delivery and its goods issue apart. Here both are the move, so the delivery's number is counted.
    "SENT": "SELECT printf('%010d', 80000000 + DENSE_RANK() OVER (ORDER BY MOVE)) DELIVERY, MOVE, LINE, DAY, PART, PLANT, PLACE, "
            "-QTY QTY, SALESORDER, ORDERLINE FROM MOVES WHERE KIND = 'SHIPPED'",
    "T001": "SELECT '1000' BUKRS, NAME BUTXT, CITY ORT01, 'US' LAND1, MONEY WAERS, 'ORF1' KTOPL FROM COMPANY",
    "TVKO": "SELECT '1000' VKORG, 'Boat sales' VTEXT, '1000' BUKRS, MONEY WAERS FROM COMPANY",
    "T001W": "SELECT PLANT WERKS, NAME NAME1, PLANT BWKEY, '1000' BUKRS, CITY ORT01, STATE REGIO, 'US' LAND1 FROM PLANTS",
    "T001L": "SELECT PLANT WERKS, PLACE LGORT, NAME LGOBE FROM PLACES",
    "MARA": f"SELECT PART MATNR, {case('KIND', {k: v[0] for k, v in KINDS.items()})} MTART, FAMILY MATKL, UNIT MEINS, WEIGHT BRGEW, "
            "WEIGHT NTGEW, 'LB' GEWEI, ADDED ERSDA, NULL LVORM FROM PARTS",
    "MAKT": "SELECT PART MATNR, 'E' SPRAS, NAME MAKTX FROM PARTS",
    "MARC": "SELECT s.PART MATNR, s.PLANT WERKS, CASE SOURCE WHEN 'MAKE' THEN 'E' ELSE 'F' END BESKZ, 'PD' DISMM, 0.0 EISBE, "
            "COALESCE(o.DAYS, 0) PLIFZ, COALESCE(MAKE_DAYS, 0) DZEIT, CASE WHEN SOURCE IN ('BUY', 'ORDER') THEN '001' END EKGRP FROM STOCK s "
            "LEFT JOIN OFFERS o ON o.PART = s.PART",
    "MARD": "SELECT PART MATNR, PLANT WERKS, PLACE LGORT, ON_HAND LABST FROM STOCK",
    "MBEW": f"SELECT s.PART MATNR, s.PLANT BWKEY, {case('p.KIND', {k: v[1] for k, v in KINDS.items()})} BKLAS, 'S' VPRSV, s.COST STPRS, "
            "s.COST_PER PEINH, s.COST VERPR FROM STOCK s JOIN PARTS p USING (PART)",
    "MATDOC": f"SELECT m.MOVE MBLNR, SUBSTR(m.DAY, 1, 4) MJAHR, printf('%04d', m.LINE) ZEILE, {case('m.KIND', MOVE_KINDS)} BWART, "
              "m.PART MATNR, m.PLANT WERKS, m.PLACE LGORT, CASE WHEN m.QTY > 0 THEN 'S' ELSE 'H' END SHKZG, ABS(m.QTY) MENGE, p.UNIT MEINS, "
              "ABS(m.VALUE) DMBTR, m.DAY BUDAT, m.PURCHASE EBELN, "
              f"CASE WHEN m.PURCH_LINE IS NOT NULL THEN {ITEM.format('m.PURCH_LINE')} END EBELP, m.RUN AUFNR, s.DELIVERY VBELN_IM, "
              f"CASE WHEN m.ORDERLINE IS NOT NULL THEN {SOLD.format('m.ORDERLINE')} END VBELP_IM, h.SUPPLIER LIFNR, o.CUSTOMER KUNNR "
              "FROM MOVES m JOIN PARTS p USING (PART) LEFT JOIN PURCHASES h ON h.PURCHASE = m.PURCHASE "
              "LEFT JOIN ORDERS o ON o.SALESORDER = m.SALESORDER LEFT JOIN SENT s ON s.MOVE = m.MOVE AND s.LINE = m.LINE",
    "BUT000": f"SELECT CUSTOMER PARTNER, CASE WHEN {PERSON} THEN '1' ELSE '2' END BU_TYPE, CASE WHEN NOT {PERSON} THEN NAME END NAME_ORG1, "
              f"CASE WHEN {PERSON} THEN SUBSTR(NAME, 1, INSTR(NAME, ' ') - 1) END NAME_FIRST, "
              f"CASE WHEN {PERSON} THEN SUBSTR(NAME, INSTR(NAME, ' ') + 1) END NAME_LAST, "
              f"SUBSTR(UPPER(CASE WHEN {PERSON} THEN SUBSTR(NAME, INSTR(NAME, ' ') + 1) ELSE SUBSTR(NAME, 1, INSTR(NAME, ' ') - 1) END), 1, 20) BU_SORT1, "
              "'FLCU01' BPROLE, ADDED CRDAT FROM CUSTOMERS UNION ALL SELECT SUPPLIER, '2', NAME, NULL, NULL, UPPER(SUBSTR(NAME, 1, INSTR(NAME, ' ') - 1)), "
              "'FLVN01', ADDED FROM SUPPLIERS",
    "LFA1": "SELECT SUPPLIER LIFNR, NAME NAME1, STREET STRAS, CITY ORT01, ZIP PSTLZ, STATE REGIO, 'US' LAND1, 'SUPL' KTOKK, ADDED ERDAT "
            "FROM SUPPLIERS",
    "LFB1": "SELECT SUPPLIER LIFNR, '1000' BUKRS, '0000211000' AKONT, 'NT' || PAY_DAYS ZTERM FROM SUPPLIERS",
    "LFM1": "SELECT SUPPLIER LIFNR, '1000' EKORG, 'USD' WAERS, 'NT' || PAY_DAYS ZTERM, 'X' WEBRE FROM SUPPLIERS",
    "EINA": "SELECT CAST(5300000000 + ROW_NUMBER() OVER (ORDER BY rowid) AS TEXT) INFNR, PART MATNR, SUPPLIER LIFNR FROM OFFERS",
    "EINE": "SELECT a.INFNR, '1000' EKORG, s.PLANT WERKS, o.PRICE NETPR, o.PRICE_PER PEINH, o.DAYS APLFZ FROM EINA a JOIN OFFERS o "
            "ON o.PART = a.MATNR AND o.SUPPLIER = a.LIFNR JOIN STOCK s ON s.PART = o.PART AND s.SOURCE IN ('BUY', 'ORDER')",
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
    "TVTWT": f"SELECT 'E' SPRAS, {case('CHANNEL', CHANNEL_CODES)} VTWEG, NAME VTEXT FROM CHANNELS",
    "TVKBT": f"SELECT 'E' SPRAS, {case('OUTLET', OUTLET_CODES)} VKBUR, NAME BEZEI FROM OUTLETS",
    "KNA1": "SELECT CUSTOMER KUNNR, NAME NAME1, STREET STRAS, CITY ORT01, ZIP PSTLZ, STATE REGIO, 'US' LAND1, 'CUST' KTOKD, ADDED ERDAT "
            "FROM CUSTOMERS",
    "KNB1": f"SELECT CUSTOMER KUNNR, '1000' BUKRS, '0000121000' AKONT, {TERMS.format(DIRECT_DAYS)} "
            "ZTERM FROM CUSTOMERS",
    # one row for each channel a customer can buy through: a guide buys direct and wholesale
    "KNVV": f"SELECT CUSTOMER KUNNR, '1000' VKORG, CASE KIND WHEN 'WEB' THEN '20' ELSE '10' END VTWEG, '00' SPART, {case('KIND', GROUPS)} KDGRP, "
            "'USD' WAERS, 'NT00' ZTERM, '00' KONDA FROM CUSTOMERS WHERE PAY_DAYS IS NULL OR KIND = 'GUIDE' UNION ALL "
            f"SELECT CUSTOMER, '1000', '30', '00', {case('KIND', GROUPS)}, 'USD', {TERMS.format('PAY_DAYS')}, '00' FROM CUSTOMERS "
            "WHERE PAY_DAYS IS NOT NULL",
    "UKMBP_CMS_SGM": "SELECT CUSTOMER PARTNER, '1000' CREDIT_SGMNT, CREDITLIMIT CREDIT_LIMIT FROM CUSTOMERS WHERE CREDITLIMIT IS NOT NULL",
    # SAP keeps prices, shipping and tax as one kind of thing, a condition, with its key packed into one text
    "CONDITIONS": "SELECT printf('%010d', ROW_NUMBER() OVER (ORDER BY K, R)) KNUMH, KSCHL, KOTABNR, VAKEY, DATAB, RATE, UNIT FROM ("
                  f"SELECT 1 K, rowid R, 'PR00' KSCHL, '304' KOTABNR, '1000' || {case('CHANNEL', CHANNEL_CODES)} || PART VAKEY, FROM_DAY DATAB, "
                  "PRICE RATE, 'USD' UNIT FROM PRICES UNION ALL "
                  f"SELECT 2, c.rowid, 'HD00', '303', '1000' || {case('c.CHANNEL', CHANNEL_CODES)}, "
                  "(SELECT MIN(FROM_DAY) FROM PRICES p WHERE p.CHANNEL = c.CHANNEL), SHIPPING, 'USD' FROM CHANNELS c WHERE SHIPPING > 0 UNION ALL "
                  "SELECT 3, rowid, 'MWST', '078', 'US' || STATE, FROM_DAY, PERCENT, '%' FROM SALESTAX)",
    "KONH": "SELECT KNUMH, KSCHL, KOTABNR, VAKEY, DATAB, '9999-12-31' DATBI FROM CONDITIONS",
    "KONP": "SELECT KNUMH, '01' KOPOS, KSCHL, RATE KBETR, UNIT KONWA, 1 KPEIN FROM CONDITIONS",
    "VBAK": f"SELECT o.SALESORDER VBELN, 'OR' AUART, o.DAY ERDAT, '1000' VKORG, {case('t.CHANNEL', CHANNEL_CODES)} VTWEG, '00' SPART, "
            f"{case('o.OUTLET', OUTLET_CODES)} VKBUR, o.CUSTOMER KUNNR, CASE c.KIND WHEN 'FAMILY' THEN 'BOAT ORDER' WHEN 'COUNTER' THEN 'COUNTER' "
            "WHEN 'WEB' THEN 'WEB-' || SUBSTR(o.SALESORDER, -5) ELSE o.THEIR_NO END BSTNK, o.WANTED VDATU, "
            "ROUND(SUM(l.QTY * l.PRICE) + o.SHIPPING, 2) NETWR, 'USD' WAERK, "
            f"{case('o.CREDIT', CREDIT_CODES)} CMGST FROM ORDERS o JOIN OUTLETS t USING (OUTLET) JOIN CUSTOMERS c USING (CUSTOMER) "
            "JOIN ORDER_LINES l USING (SALESORDER) GROUP BY o.SALESORDER",
    "VBAP": f"SELECT l.SALESORDER VBELN, {SOLD.format('l.LINE')} POSNR, l.PART MATNR, o.PLANT WERKS, l.QTY KWMENG, p.UNIT VRKME, l.PRICE NETPR, "
            f"{NET} NETWR, NULL ABGRU, CASE WHEN l.FOR_LINE IS NOT NULL THEN {SOLD.format('l.FOR_LINE')} END UEPOS "
            "FROM ORDER_LINES l JOIN ORDERS o USING (SALESORDER) JOIN PARTS p USING (PART)",
    "VBEP": f"SELECT l.SALESORDER VBELN, {SOLD.format('l.LINE')} POSNR, '0001' ETENR, o.WANTED EDATU, l.QTY WMENG, l.QTY BMENG "
            "FROM ORDER_LINES l JOIN ORDERS o USING (SALESORDER)",
    "LIKP": "SELECT DISTINCT s.DELIVERY VBELN, 'LF' LFART, s.DAY ERDAT, s.PLANT VSTEL, o.CUSTOMER KUNNR, s.DAY WADAT_IST "
            "FROM SENT s JOIN ORDERS o USING (SALESORDER)",
    "LIPS": f"SELECT DELIVERY VBELN, {SOLD.format('ORDERLINE')} POSNR, PART MATNR, PLANT WERKS, PLACE LGORT, QTY LFIMG, SALESORDER VGBEL, "
            f"{SOLD.format('ORDERLINE')} VGPOS FROM SENT",
    "VBRK": "SELECT i.INVOICE VBELN, 'F2' FKART, i.DAY FKDAT, k.KUNNR KUNRG, k.NETWR, i.TAX MWSBK, 'USD' WAERK, '1000' BUKRS, i.INVOICE BELNR "
            "FROM INVOICES i JOIN VBAK k ON k.VBELN = i.SALESORDER",
    "VBRP": "SELECT i.INVOICE VBELN, p.POSNR, p.MATNR, p.KWMENG FKIMG, p.NETWR, d.VBELN VGBEL, d.POSNR VGPOS, p.VBELN AUBEL, p.POSNR AUPOS "
            "FROM INVOICES i JOIN VBAP p ON p.VBELN = i.SALESORDER LEFT JOIN LIPS d ON d.VGBEL = p.VBELN AND d.VGPOS = p.POSNR",
    # the document flow: order to delivery, delivery to goods issue, delivery to invoice
    "VBFA": f"SELECT SALESORDER VBELV, {SOLD.format('ORDERLINE')} POSNV, DELIVERY VBELN, {SOLD.format('ORDERLINE')} POSNN, 'C' VBTYP_V, "
            "'J' VBTYP_N, QTY RFMNG, DAY ERDAT FROM SENT UNION ALL "
            f"SELECT DELIVERY, {SOLD.format('ORDERLINE')}, MOVE, printf('%06d', LINE), 'J', 'R', QTY, DAY FROM SENT UNION ALL "
            "SELECT r.VGBEL, r.VGPOS, r.VBELN, r.POSNR, 'J', 'M', r.FKIMG, k.FKDAT FROM VBRP r JOIN VBRK k USING (VBELN)",
    # a hull number stands in two of SAP's lists, one for the run that built the boat and one for the delivery it left on
    "HULL_LISTS": "SELECT printf('%010d', ROW_NUMBER() OVER (ORDER BY DAY, KIND DESC, NR, LINE)) OBKNR, * FROM (SELECT 'SER05' KIND, m.DAY, "
                  "h.RUN NR, 0 LINE, NULL DELIVERY, NULL ORDERLINE FROM HULLS h JOIN MOVES m ON m.RUN = h.RUN AND m.KIND = 'BUILT' UNION ALL SELECT 'SER01', "
                  "s.DAY, s.MOVE, s.LINE, s.DELIVERY, s.ORDERLINE FROM SENT s JOIN PARTS p USING (PART) WHERE p.FAMILY = 'BOATS')",
    "SER05": "SELECT s.OBKNR, s.NR PPAUFNR, '0001' PPPOSNR, b.PLANT PPWERK FROM HULL_LISTS s JOIN RUNS r ON r.RUN = s.NR JOIN BOMS b USING (BOM) "
             "WHERE s.KIND = 'SER05'",
    "SER01": f"SELECT s.OBKNR, s.DELIVERY LIEF_NR, {SOLD.format('s.ORDERLINE')} POSNR, s.DAY DATUM, k.KUNNR KUNDE, CAST(d.QTY AS INTEGER) ANZSN "
             "FROM HULL_LISTS s JOIN SENT d ON d.MOVE = s.NR AND d.LINE = s.LINE JOIN LIKP k ON k.VBELN = s.DELIVERY WHERE s.KIND = 'SER01'",
    "OBJK": "SELECT s.OBKNR, 1 OBZAE, b.PART MATNR, h.HULL SERNR, 'SER05' TASER FROM HULL_LISTS s JOIN HULLS h ON h.RUN = s.NR JOIN RUNS r "
            "ON r.RUN = h.RUN JOIN BOMS b USING (BOM) WHERE s.KIND = 'SER05' UNION ALL SELECT s.OBKNR, ROW_NUMBER() OVER (PARTITION BY s.OBKNR "
            "ORDER BY r.RUN), b.PART, h.HULL, 'SER01' FROM HULL_LISTS s JOIN SENT d ON d.MOVE = s.NR AND d.LINE = s.LINE JOIN RUNS r "
            "ON r.SALESORDER = d.SALESORDER AND r.ORDERLINE = d.ORDERLINE JOIN HULLS h ON h.RUN = r.RUN JOIN BOMS b USING (BOM) WHERE s.KIND = 'SER01'",
    "SKA1": f"SELECT 'ORF1' KTOPL, '0000' || ACCOUNT SAKNR, {case('KIND', {k: v[0] for k, v in ACCOUNT_KINDS.items()})} KTOKS, "
            f"CASE WHEN KIND IN ('OWN', 'OWE', 'OWNERS') THEN 'X' END XBILK, {case('KIND', {k: v[1] for k, v in ACCOUNT_KINDS.items()})} GLACCOUNT_TYPE FROM ACCOUNTS",
    "SKAT": "SELECT 'E' SPRAS, 'ORF1' KTOPL, '0000' || ACCOUNT SAKNR, NAME TXT50 FROM ACCOUNTS",
    "SKB1": "SELECT '1000' BUKRS, '0000' || ACCOUNT SAKNR, 'USD' WAERS, CASE ACCOUNT WHEN '121000' THEN 'D' WHEN '211000' THEN 'K' END MITKZ, "
            "CASE WHEN ACCOUNT IN ('110000', '121000', '211000', '219000') THEN 'X' END XOPVW, 'X' XKRES FROM ACCOUNTS",
    "CSKS": "SELECT 'A000' KOKRS, COSTCENTER KOSTL, '9999-12-31' DATBI, '1000' BUKRS, CASE WHEN COSTCENTER IN (SELECT COSTCENTER FROM ERGS) "
            "THEN 'F' ELSE 'H' END KOSAR, NAME KTEXT, LEAD VERAK FROM COSTCENTERS",
    "BKPF": f"SELECT '1000' BUKRS, ENTRY BELNR, SUBSTR(DAY, 1, 4) GJAHR, CASE WHEN KIND = 'MOVE' AND SOURCE IN (SELECT MOVE FROM MOVES WHERE KIND IN "
            f"('BOUGHT', 'BUILT')) THEN 'WE' ELSE {case('KIND', {k: v[0] for k, v in ENTRY_KINDS.items()})} END BLART, DAY BLDAT, DAY BUDAT, "
            f"SUBSTR(DAY, 6, 2) MONAT, 'USD' WAERS, {case('KIND', {k: v[1] for k, v in ENTRY_KINDS.items()})} AWTYP, "
            "COALESCE(SOURCE, '') || SUBSTR(DAY, 1, 4) AWKEY, MADE_BY USNAM FROM ENTRIES",
    # SAP's lines carry the customer and the supplier as well. Ours follow from the order, the purchase and the bill
    "ACDOCA": f"SELECT '0L' RLDNR, '1000' RBUKRS, k.GJAHR, l.ENTRY BELNR, printf('%06d', l.LINE) DOCLN, '0000' || l.ACCOUNT RACCT, "
              "CASE WHEN l.AMOUNT < 0 THEN 'H' ELSE 'S' END DRCRK, l.AMOUNT HSL, 'USD' RHCUR, l.QTY MSL, k.BUDAT, '0' || k.MONAT POPER, k.BLART, "
              "l.COSTCENTER RCNTR, l.RUN AUFNR, l.PART MATNR, l.PLANT WERKS, CASE WHEN l.ACCOUNT IN ('121000', '212000', '400000', '401000') "
              "THEN o.CUSTOMER END KUNNR, CASE l.ACCOUNT WHEN '211000' THEN b.SUPPLIER WHEN '219000' THEN p.SUPPLIER END LIFNR, l.PURCHASE EBELN, "
              f"CASE WHEN l.PURCH_LINE IS NOT NULL THEN {ITEM.format('l.PURCH_LINE')} END EBELP, l.SALESORDER KDAUF, l.SETTLED_BY AUGBL, s.DAY AUGDT "
              "FROM ENTRY_LINES l JOIN BKPF k ON k.BELNR = l.ENTRY LEFT JOIN ORDERS o ON o.SALESORDER = l.SALESORDER LEFT JOIN BILLS b ON b.BILL = l.BILL "
              "LEFT JOIN PURCHASES p ON p.PURCHASE = l.PURCHASE LEFT JOIN ENTRIES s ON s.ENTRY = l.SETTLED_BY",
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
            f"CASE WHEN r.ORDERLINE IS NOT NULL THEN {SOLD.format('r.ORDERLINE')} END KDPOS FROM RUNS r JOIN BOMS b USING (BOM) LEFT JOIN (SELECT RUN, PLACE, SUM(QTY) Q FROM MOVES "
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
                           ("MBEW", "MATNR, BWKEY"), ("MATDOC", "AUFNR, MATNR"), ("EKPO", "EBELN, EBELP"), ("EKBE", "EBELN, EBELP"), ("RSEG", "EBELN, EBELP"),
                           ("VBAP", "VBELN, POSNR"), ("VBAK", "VBELN"), ("LIPS", "VGBEL, VGPOS"), ("VBRP", "AUBEL"), ("VBRK", "VBELN"), ("KNA1", "KUNNR"),
                           ("BKPF", "BELNR, GJAHR"), ("ACDOCA", "BELNR, GJAHR"), ("SKA1", "SAKNR")):
        conn.execute(f"CREATE INDEX temp.IX_{table} ON {table} ({columns})")


def page():
    lines = ["# Our names and SAP's", "",
             "Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.", "",
             "Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.", "",
             "Oregon Rain Forest stores its data under plain names. If you know SAP, or will work with it,",
             "this page says where each thing lives there. People and pay, and equipment, started under our names; the other tables had SAP's until",
             "December 26, 2026. SAP's names from PEOPLE down are from general",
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
        "| LIKP and LIPS, the delivery | The order's moves of kind SHIPPED |",
        "| VBFA, document flow | Moves and invoices name their order |",
        "| VBRP, the lines of an invoice | The lines of its order |",
        "| VBAP.NETWR, VBAK.NETWR, VBRK.NETWR, amounts | Quantity x price, added up, and the order's shipping |",
        "| VBAP.WERKS, LIPS.WERKS, the plant on each line | The order's plant |",
        "| VBAK.VTWEG, the channel | Follow the order to its outlet |",
        "| SER01, the delivery and customer of a hull number | Follow the hull to its run, and the run to its order |",
        "| ACDOCA.KUNNR, the customer on a line | Follow the line to its order |",
        "| ACDOCA.LIFNR, the supplier on a line | Follow the line to its purchase or its bill |",
        "| ACDOCA.GJAHR, POPER, BUDAT and BLART, repeated on every line | The entry's day and kind |",
        "| ACDOCA.DRCRK, debit or credit | The sign of the amount |", "| ACDOCA.AUGDT, the day a line was cleared | The day of the entry that settled it |",
        "| BUKRS, VKORG and EKORG, the company's codes on other tables | There is one company |",
        "| CSKS.KOSAR, making or office | Whether an Erg belongs to it |",
        "| MATDOC.MJAHR, the year | The year of the move's day |", "| MBEW.BKLAS, valuation class | The part's kind |"]) + "\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        current = OUT.exists() and OUT.read_text(encoding="utf-8") == page()
        print(f"{OUT.name}: {'up to date' if current else 'OUT OF DATE, run orf_sap_map.py'}")
        raise SystemExit(0 if current else 1)
    OUT.write_text(page(), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
