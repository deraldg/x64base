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
}

# SAP's table: how to read it from ours. What SAP stores twice is worked out here once.
VIEWS = {
    "CRHD": "SELECT ERG ARBPL, PLANT WERKS, KIND VERWE, NAME KTEXT, COSTCENTER KOSTL FROM ERGS",
    "STKO": "SELECT 'M' STLTY, BOM STLNR, printf('%02d', VERSION) STLAL, FROM_DAY DATUV, 1.0 BMENG, '01' STLST FROM BOMS",
    "MAST": "SELECT PART MATNR, PLANT WERKS, '1' STLAN, BOM STLNR, printf('%02d', VERSION) STLAL FROM BOMS",
    "STPO": f"SELECT p.BOM STLNR, {STEP4.format('p.LINE')} POSNR, p.PART IDNRK, p.QTY MENGE, m.MEINS, p.OFFCUT AUSCH "
            "FROM BOM_LINES p JOIN MARA m ON m.MATNR = p.PART",
    "PLKO": "SELECT 'N' PLNTY, BOM PLNNR, '01' PLNAL, b.PLANT WERKS, x.MAKTX KTEXT FROM BOMS b JOIN MAKT x ON x.MATNR = b.PART",
    "MAPL": "SELECT PART MATNR, PLANT WERKS, 'N' PLNTY, BOM PLNNR, '01' PLNAL FROM BOMS",
    "PLPO": f"SELECT s.BOM PLNNR, {STEP4.format('s.STEP')} VORNR, s.ERG ARBPL, b.PLANT WERKS, s.WORK LTXA1, 0.0 VGW01, "
            "s.MINUTES VGW02, 1.0 BMSCH FROM BOM_STEPS s JOIN BOMS b USING (BOM)",
    "PLMZ": f"SELECT 'N' PLNTY, BOM PLNNR, {STEP4.format('STEP')} PLNKN, BOM STLNR, {STEP4.format('LINE')} STLKN FROM BOM_LINES",
    "AUFK": "SELECT r.RUN AUFNR, 'PP01' AUART, '10' AUTYP, '1000' BUKRS, b.PLANT WERKS, r.OPENED ERDAT, x.MAKTX KTEXT "
            "FROM RUNS r JOIN BOMS b USING (BOM) JOIN MAKT x ON x.MATNR = b.PART",
    "AFKO": "SELECT RUN AUFNR, START_DAY GSTRP, DUE_DAY GLTRP, QTY GAMNG, BOM PLNNR, BOM STLNR, RUN RSNUM, RUN AUFPL FROM RUNS",
    "AFPO": "SELECT r.RUN AUFNR, '0001' POSNR, b.PART MATNR, r.QTY PSMNG, COALESCE(g.Q, 0) WEMNG, g.LGORT, r.SALESORDER KDAUF, "
            "r.ORDERLINE KDPOS FROM RUNS r JOIN BOMS b USING (BOM) LEFT JOIN (SELECT AUFNR, LGORT, SUM(MENGE) Q FROM MATDOC "
            "WHERE BWART = '101' AND AUFNR IS NOT NULL GROUP BY 1, 2) g ON g.AUFNR = r.RUN",
    "AFVC": f"SELECT s.RUN AUFPL, printf('%08d', s.STEP) APLZL, {STEP4.format('s.STEP')} VORNR, p.ERG ARBPL, b.PLANT WERKS, "
            "p.WORK LTXA1, s.RUN AUFNR FROM RUN_STEPS s JOIN RUNS r USING (RUN) JOIN BOMS b USING (BOM) "
            "JOIN BOM_STEPS p ON p.BOM = r.BOM AND p.STEP = s.STEP",
    "AFRU": f"SELECT s.REPORT RUECK, '00000001' RMZHL, s.RUN AUFNR, {STEP4.format('s.STEP')} VORNR, p.ERG ARBPL, b.PLANT WERKS, "
            "s.DONE_DAY BUDAT, s.GOOD LMNGA, s.SCRAP XMNGA, 0.0 ISM01, s.MINUTES ISM02 FROM RUN_STEPS s JOIN RUNS r USING (RUN) "
            "JOIN BOMS b USING (BOM) JOIN BOM_STEPS p ON p.BOM = r.BOM AND p.STEP = s.STEP WHERE s.REPORT IS NOT NULL",
    "RESB": f"SELECT s.RUN RSNUM, {STEP4.format('s.LINE')} RSPOS, 'R' RSART, s.PART MATNR, b.PLANT WERKS, r.START_DAY BDTER, "
            f"s.QTY BDMNG, COALESCE(g.Q, 0) ENMNG, m.MEINS, s.RUN AUFNR, {STEP4.format('s.STEP')} VORNR FROM RUN_PARTS s "
            "JOIN RUNS r USING (RUN) JOIN BOMS b USING (BOM) JOIN MARA m ON m.MATNR = s.PART LEFT JOIN (SELECT AUFNR, MATNR, "
            "SUM(MENGE) Q FROM MATDOC WHERE BWART = '261' GROUP BY 1, 2) g ON g.AUFNR = s.RUN AND g.MATNR = s.PART",
}


def as_sap(conn):
    """Build SAP's tables beside ours for this connection only. The file is not changed."""
    for name, sql in VIEWS.items():
        conn.execute(f"CREATE TEMP TABLE {name} AS {sql}")
    for table, columns in (("RESB", "AUFNR, MATNR"), ("AFPO", "AUFNR"), ("AFKO", "AUFNR"), ("STPO", "STLNR, IDNRK"),
                           ("PLPO", "PLNNR"), ("AFRU", "AUFNR")):
        conn.execute(f"CREATE INDEX temp.IX_{table} ON {table} ({columns})")


def page():
    lines = ["# Our names and SAP's", "",
             "Written by `scripts/orf_sap_map.py`. Do not edit by hand. Status: review-needed.", "",
             "Not affiliated with or endorsed by SAP SE. SAP and S/4HANA are trademarks of SAP SE.", "",
             "Oregon Rain Forest stores its data under plain names, one area at a time. If you know SAP, or will work with it,",
             "this page says where each thing lives there. Production has moved. The other tables still have SAP's names.", ""]
    for table, (holds, columns) in NAMES.items():
        lines += [f"## {table}", "", holds[0].upper() + holds[1:] + ".", "", "| Our column | In SAP |", "|---|---|"]
        lines += [f"| {ours} | {sap} |" for ours, sap in columns.items()] + [""]
    return "\n".join(lines + [
        "`(ours)` means SAP has no single plain field for it that we know of.", "",
        "## Not stored, because it can be worked out", "", "| In SAP | Here |", "|---|---|",
        "| RESB.ENMNG, quantity withdrawn | Sum of the run's stock movements of type 261 |",
        "| AFPO.WEMNG, quantity received | Sum of the run's stock movements of type 101 |",
        "| STPO.MEINS, RESB.MEINS, the unit | The part's own unit |",
        "| AFRU.ARBPL, AFVC.ARBPL, AUFK.WERKS, AFPO.MATNR | Follow the run to its BOM |"]) + "\n"


if __name__ == "__main__":
    if "--check" in sys.argv:
        current = OUT.exists() and OUT.read_text(encoding="utf-8") == page()
        print(f"{OUT.name}: {'up to date' if current else 'OUT OF DATE, run orf_sap_map.py'}")
        raise SystemExit(0 if current else 1)
    OUT.write_text(page(), encoding="utf-8", newline="\n")
    print(f"wrote {OUT}")
