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

# our table: (what it holds, {our column: SAP's name for it})
NAMES = {
    "PARTS": ("everything we buy, make or sell: SAP's material and its text", {
        "PART": "MARA.MATNR", "NAME": "MAKT.MAKTX, one row a language", "KIND": "MARA.MTART: PART is ROH, MADEPART HALB, PRODUCT FERT, GOODS HAWA",
        "FAMILY": "MARA.MATKL, material group", "UNIT": "MARA.MEINS", "WEIGHT": "MARA.NTGEW, typed in; ours comes from the BOM", "ADDED": "MARA.ERSDA"}),
    "STOCK": ("one part at one plant: how many, where from and what one costs. SAP keeps this in three tables", {
        "PART": "MARC.MATNR, MARD.MATNR and MBEW.MATNR", "PLANT": "MARC.WERKS, MARD.WERKS and MBEW.BWKEY", "PLACE": "MARD.LGORT",
        "ON_HAND": "MARD.LABST", "KEEP_MIN": "MARC.MINBE, reorder point", "SOURCE": "MARC.BESKZ and MARC.SOBSL", "BUY_DAYS": "MARC.PLIFZ",
        "MAKE_DAYS": "MARC.DZEIT", "COST": "MBEW.STPRS", "COST_PER": "MBEW.PEINH"}),
    "MOVES": ("a part going on or off the shelf: SAP's material document", {
        "MOVE": "MATDOC.MBLNR", "LINE": "MATDOC.ZEILE", "DAY": "MATDOC.BUDAT",
        "KIND": "MATDOC.BWART: OPENING is 561, BOUGHT and BUILT 101, USED 261, SHIPPED 601, TRUCKED 301", "PART": "MATDOC.MATNR",
        "PLANT": "MATDOC.WERKS", "PLACE": "MATDOC.LGORT", "QTY": "MATDOC.MENGE, with the direction in SHKZG",
        "VALUE": "MATDOC.DMBTR, with the direction in SHKZG", "PURCHASE": "MATDOC.EBELN", "PURCH_LINE": "MATDOC.EBELP", "RUN": "MATDOC.AUFNR",
        "DELIVERY": "MATDOC.VBELN_IM", "DELIV_LINE": "MATDOC.VBELP_IM", "SUPPLIER": "MATDOC.LIFNR", "CUSTOMER": "MATDOC.KUNNR"}),
    "PLANTS": ("where we build", {"PLANT": "T001W.WERKS", "NAME": "T001W.NAME1", "CITY": "T001W.ORT01", "STATE": "T001W.REGIO"}),
    "PLACES": ("where in a plant stock is kept: SAP's storage locations", {
        "PLANT": "T001L.WERKS", "PLACE": "T001L.LGORT", "NAME": "T001L.LGOBE"}),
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
    "MARC": "SELECT PART MATNR, PLANT WERKS, CASE SOURCE WHEN 'MAKE' THEN 'E' ELSE 'F' END BESKZ, 'PD' DISMM, 0.0 EISBE, "
            "COALESCE(BUY_DAYS, 0) PLIFZ, COALESCE(MAKE_DAYS, 0) DZEIT, CASE SOURCE WHEN 'BUY' THEN '001' END EKGRP FROM STOCK",
    "MARD": "SELECT PART MATNR, PLANT WERKS, PLACE LGORT, ON_HAND LABST FROM STOCK",
    "MBEW": f"SELECT s.PART MATNR, s.PLANT BWKEY, {case('p.KIND', {k: v[1] for k, v in KINDS.items()})} BKLAS, 'S' VPRSV, s.COST STPRS, "
            "s.COST_PER PEINH, s.COST VERPR FROM STOCK s JOIN PARTS p USING (PART)",
    "MATDOC": f"SELECT m.MOVE MBLNR, SUBSTR(m.DAY, 1, 4) MJAHR, printf('%04d', m.LINE) ZEILE, {case('m.KIND', MOVE_KINDS)} BWART, "
              "m.PART MATNR, m.PLANT WERKS, m.PLACE LGORT, CASE WHEN m.QTY > 0 THEN 'S' ELSE 'H' END SHKZG, ABS(m.QTY) MENGE, p.UNIT MEINS, "
              "ABS(m.VALUE) DMBTR, m.DAY BUDAT, m.PURCHASE EBELN, m.PURCH_LINE EBELP, m.RUN AUFNR, m.DELIVERY VBELN_IM, "
              "m.DELIV_LINE VBELP_IM, m.SUPPLIER LIFNR, m.CUSTOMER KUNNR FROM MOVES m JOIN PARTS p USING (PART)",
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
                           ("MBEW", "MATNR, BWKEY"), ("MATDOC", "AUFNR, MATNR")):
        conn.execute(f"CREATE INDEX temp.IX_{table} ON {table} ({columns})")


def page():
    lines = ["# Our names and SAP's", "",
             "Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.", "",
             "Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.", "",
             "Oregon Rain Forest stores its data under plain names, one area at a time. If you know SAP, or will work with it,",
             "this page says where each thing lives there. Production, parts and stock have moved. People and pay, and equipment, started under our names.",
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
        "| MATDOC.MJAHR, the year | The year of the move's day |", "| MBEW.BKLAS, valuation class | The part's kind |"]) + "\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        current = OUT.exists() and OUT.read_text(encoding="utf-8") == page()
        print(f"{OUT.name}: {'up to date' if current else 'OUT OF DATE, run orf_sap_map.py'}")
        raise SystemExit(0 if current else 1)
    OUT.write_text(page(), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
