#!/usr/bin/env python3
"""Gives Cascade a year of trade: a made-up 2026, in a working copy of its own. V1 is only read.

    python -I cascade_year.py                       make the year, check it, write year/data/sqlite and year/data/csv
    python -I cascade_year.py --engine <dottalkpp>  also build it as x64base tables in year/data/dbf and ask x64base the same checks
    python -I cascade_year.py --checks              only check the year that is there; with --engine, in x64base too
    python -I cascade_year.py --seed 7 --try        make another year and check it, and write nothing

The year starts from V1's customers, vendors, items, prices, bills of material, routings and people, and has none of V1's orders or postings.
cascade_year_rules.py says how the company runs, and year/README.md lists what is guessed. Nothing is saved unless every check holds.
Status: review-needed.
"""
from __future__ import annotations

import argparse
import csv
import json
import shutil
import sqlite3
import subprocess
import sys
from datetime import datetime
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(BUNDLE.parent), str(Path(__file__).resolve().parent)]
import cascade_year_rules as rules  # noqa: E402
from company_kit import Problem  # noqa: E402
from company_kit import screens as kit  # noqa: E402

HOME, OWN = BUNDLE / "year" / "data", BUNDLE / "year" / "tables"
V1, NEW = BUNDLE / "sqlite", ("Status_Log", "GL_Entries", "GL_Periods")

# Each question finds what is wrong, so a good year answers none of them. SQLite and x64base are asked the same ones.
CHECKS = {
    "stock on the shelf is what the movements add up to":
        "SELECT s.Item_ID, s.Qty_OnHand, SUM(m.Qty) AS Moved FROM CASCADE_Stock_Levels s JOIN CASCADE_Inventory_Movements m ON m.Item_ID = s.Item_ID AND m.Warehouse_ID = s.Warehouse_ID "
        "GROUP BY s.Item_ID, s.Qty_OnHand HAVING ABS(SUM(m.Qty) - s.Qty_OnHand) > 0.001",
    "every entry balances":
        "SELECT Source_Module, Source_Ref, SUM(Debit) AS D, SUM(Credit) AS C FROM CASCADE_GL_Journal GROUP BY Source_Module, Source_Ref HAVING ABS(SUM(Debit) - SUM(Credit)) > 0.004",
    "every entry has one header with its total and its lines":
        "SELECT e.Entry_ID, e.Total, e.Line_Count, SUM(j.Debit) AS D FROM CASCADE_GL_Entries e JOIN CASCADE_GL_Journal j ON j.Source_Module = e.Source_Module AND j.Source_Ref = e.Source_Ref "
        "GROUP BY e.Entry_ID, e.Total, e.Line_Count HAVING ABS(SUM(j.Debit) - e.Total) > 0.004 OR COUNT(*) <> e.Line_Count",
    "every invoice is the goods that were shipped for the order":
        "SELECT o.SO_ID, o.Total_Amount, SUM(l.Qty_Shipped * l.Unit_Price) AS Sent FROM CASCADE_Sales_Orders o JOIN CASCADE_SO_Lines l ON l.SO_ID = o.SO_ID WHERE o.Status = 'CLOSED' "
        "GROUP BY o.SO_ID, o.Total_Amount HAVING ABS(SUM(l.Qty_Shipped * l.Unit_Price) - o.Total_Amount) > 0.004",
    "no order is shipped before it was taken": "SELECT s.Shipment_ID FROM CASCADE_Shipments s JOIN CASCADE_Sales_Orders o ON o.SO_ID = s.SO_ID WHERE s.Ship_Date < o.Order_Date",
    "no payment comes before its invoice": "SELECT p.Payment_ID FROM CASCADE_AR_Payments p JOIN CASCADE_AR_Invoices i ON i.AR_Invoice_ID = p.AR_Invoice_ID WHERE p.Payment_Date < i.Invoice_Date",
    "no work order is done before it started": "SELECT WO_ID FROM CASCADE_Work_Orders WHERE Status = 'COMPLETED' AND Completion_Date < Start_Date",
    "what was finished is what was ordered less the scrap": "SELECT WO_ID FROM CASCADE_Work_Orders WHERE Status = 'COMPLETED' AND Qty_Completed + Qty_Scrapped <> Qty_Ordered",
}


def read_v1():
    db = sqlite3.connect((V1 / "cascade_precision_mfg_erp.sqlite").as_uri() + "?mode=ro", uri=True)
    db.row_factory = sqlite3.Row
    names = [n for (n,) in db.execute("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite%'")]
    out = {n: [dict(r) for r in db.execute(f"SELECT * FROM {n}")] for n in names}
    db.close()
    return out


def schema_file(table):
    return OWN / f"CASCADE_{table}.schema.json" if table in NEW else BUNDLE / "meta" / f"CASCADE_{table}.schema.copy.json"


def schema(table):
    return json.loads(schema_file(table).read_text(encoding="utf-8"))


def definitions(tables):
    return {f"CASCADE_{t}": {"cols": [(f["name"], f["type"]) for f in schema(t)["fields"]]} for t in tables}


def fits(T):
    """Every text has to fit its field: V1's fields are as wide as V1's own rows."""
    for t, rows in T.items():
        fields = {f["name"]: f for f in schema(t)["fields"]}
        for k, r in enumerate(rows):
            if set(r) != set(fields):
                raise Problem(f"{t}: the rows and the table do not have the same fields: {sorted(set(r) ^ set(fields))}")
            rows[k] = {name: r[name] for name in fields}            # the CSV files and the tables have one order
            for name, v in r.items():
                if fields[name]["type"] == "C" and v is not None and len(str(v)) > fields[name]["length"]:
                    raise Problem(f"{t}.{name}: '{v}' is longer than {fields[name]['length']}")


def load_sqlite(path, T):
    """V1's own schema, so its CHECK rules and links hold for the year too."""
    db = sqlite3.connect(path)
    db.executescript((V1 / "schema.sql").read_text(encoding="utf-8"))
    db.execute("PRAGMA foreign_keys = OFF")
    made = {(t, r[1]) for t in T for r in db.execute(f"PRAGMA table_xinfo({t})") if r[6]}       # a column SQLite works out by itself
    for t in NEW:
        db.execute(f"CREATE TABLE {t} (" + ", ".join(f["name"] + (" TEXT" if f["type"] == "C" else " REAL" if f["decimals"] else " INTEGER") for f in schema(t)["fields"]) + ")")
    for t, rows in T.items():
        names = [n for n in rows[0] if (t, n) not in made]
        db.executemany(f"INSERT INTO {t} ({', '.join(names)}) VALUES ({', '.join('?' * len(names))})", [[r[n] for n in names] for r in rows])
    db.commit()
    if bad := db.execute("PRAGMA foreign_key_check").fetchall():
        raise Problem(f"a row points at nothing: {bad[:3]}")
    return db


def whole_year(db):
    """Checks that need more than one question: each subledger against its account, the shelf on every single day, and hours against hours."""
    one = lambda sql: db.execute(sql).fetchone()[0] or 0
    account = lambda n: one(f"SELECT SUM(Debit) - SUM(Credit) FROM GL_Journal WHERE Account_ID = {n}")
    sold = one("SELECT SUM(Total_Amount) FROM AR_Invoices")
    pairs = {
        "account 1100 is what customers owe": (account(2), sold - one("SELECT SUM(Amount) FROM AR_Payments")),
        "account 1200 is the stock at standard cost": (account(3), one("SELECT SUM(s.Qty_OnHand * i.Standard_Cost) FROM Stock_Levels s JOIN Items i USING (Item_ID)")),
        "account 1300 is the parts in unfinished work orders": (account(4), one("SELECT SUM(m.Qty_Issued * i.Standard_Cost) FROM WO_Materials m JOIN Items i USING (Item_ID) JOIN Work_Orders w USING (WO_ID) WHERE w.Status <> 'COMPLETED'")),
        "account 2000 is what was accepted and not paid": (-account(6), one("SELECT SUM(r.Qty_Accepted * p.Unit_Price) FROM Receiving r JOIN PO_Lines p USING (POLine_ID)") - one("SELECT SUM(Amount) FROM AP_Payments")),
        "account 4000 is what was invoiced": (-account(8), sold),
        "account 5100 is the pay": (account(10), one("SELECT SUM(Gross_Pay) FROM Payroll_Runs")),
        "hours paid are the hours on the time cards": (one("SELECT SUM(Hours_Regular + Hours_OT) FROM Payroll_Runs"), one("SELECT SUM(Hours_Regular + Hours_OT) FROM Time_Cards WHERE Work_Date <= (SELECT MAX(Period_End) FROM Payroll_Runs)")),
        "hours on work orders are on time cards": (one("SELECT SUM(Actual_Hours) FROM WO_Operations"), one("SELECT SUM(Hours_Regular + Hours_OT) FROM Time_Cards WHERE WO_ID IS NOT NULL")),
        "everything on a shipment left the shelf": (one("SELECT SUM(l.Qty_Shipped) FROM Shipment_Lines l JOIN SO_Lines s USING (SOLine_ID) WHERE s.Item_ID <> 18"), -one("SELECT SUM(Qty) FROM Inventory_Movements WHERE Reference_Type = 'SO'")),
        "every invoice, payment, shipment of goods, receipt and bill paid has its own entry": (
            one("SELECT COUNT(*) FROM GL_Entries WHERE Source_Ref LIKE 'AR-%' OR Source_Ref LIKE 'SH-%' OR Source_Ref LIKE 'RC-%' OR Source_Ref LIKE 'VB-%'"),
            sum(one(f"SELECT COUNT(*) FROM {t}") for t in ("AR_Invoices", "AR_Payments", "Receiving WHERE Qty_Accepted > 0", "AP_Payments"))
            + one("SELECT COUNT(DISTINCT Shipment_ID) FROM Shipment_Lines l JOIN SO_Lines s USING (SOLine_ID) WHERE s.Item_ID <> 18")),
    }
    for name, (a, b) in pairs.items():
        yield name, abs(a - b) < .005, f"{a:.2f} and {b:.2f}"
    short = db.execute("SELECT Item_ID, Movement_Date FROM (SELECT Item_ID, Movement_Date, SUM(Qty) OVER (PARTITION BY Item_ID ORDER BY Movement_ID) AS Left_Over FROM Inventory_Movements) WHERE Left_Over < 0").fetchall()
    yield "no shelf ever holds less than nothing", not short, str(short[:3])
    papers = {"SO": ("Sales_Orders", "SO_ID"), "WO": ("Work_Orders", "WO_ID"), "PO": ("Purchase_Orders", "PO_ID"), "SHIP": ("Shipments", "Shipment_ID")}
    off = [p for p, (t, key) in papers.items() if one(f"SELECT COUNT(*) FROM {t} x WHERE x.Status <> COALESCE((SELECT Status FROM Status_Log g WHERE g.Paper = '{p}' AND g.Paper_ID = x.{key} ORDER BY Log_ID DESC LIMIT 1), '')")]
    yield "the last dated status is the status on the paper", not off, ", ".join(off)
    v1 = read_v1()
    changed = [t for t in ("Departments", "Warehouses", "Work_Centers", "GL_Accounts", "Customers", "Vendors", "Vendor_Items", "Price_Lists", "BOM_Headers", "BOM_Details", "Routings", "Quality_Tests")
               if [tuple(r.values()) for r in v1[t]] != db.execute(f"SELECT * FROM {t}").fetchall()]
    yield "V1's customers, vendors, prices, accounts and ways of making are unchanged", not changed, ", ".join(changed)


def say(name, ok, wrong):
    print(("  ok    " if ok else "  WRONG ") + name + ("" if ok else f": {wrong}"))
    return ok


def check(db):
    good = [say(name, not (bad := db.execute(sql.replace("CASCADE_", "")).fetchall()), str(bad[:3])) for name, sql in CHECKS.items()]
    good += [say(*c) for c in whole_year(db)]
    if not all(good):
        raise Problem(f"{good.count(False)} of {len(good)} checks do not hold")
    print(f"{len(good)} checks hold")


def tables_script(T, home, tags=True):
    """Builds the x64base tables. SEED keeps the rows' own numbers. tags: also an index file for each."""
    at = home.relative_to(kit.DATA).as_posix()
    out = [f"SET PATH {slot} {at}/{folder}" for slot, folder in (("DBF", "dbf"), ("INDEXES", "indexes"), ("LMDB", "lmdb"), ("TMP", "dbf"))]
    for t in T:
        s = schema(t)
        keys = list(dict.fromkeys([*s.get("primary_key", []), *(f["name"] for f in s["fields"] if f["name"] in ("SO_ID", "WO_ID", "PO_ID", "Customer_ID", "Item_ID", "Source_Ref"))]))
        out += [f"DDL CREATE DBF X64 CASCADE_{t}.dbf FROM {schema_file(t).relative_to(kit.DATA).as_posix()} SEED CSV {at}/csv/{t}.csv"]
        if tags and keys:
            out += [f"USE CASCADE_{t} NOINDEX", "CDX CREATE", *(f"CDX ADDTAG {x}" for x in keys), "CLOSE ALL"]
    return out


class Tables(kit.X64base):
    """The year's x64base tables. An empty number comes back as empty text, and means there is none."""

    def value(self, column, kinds, text):
        return None if text == "" else super().value(column, kinds, text)


def engine_checks(engine, home, tables):
    ours = Tables(engine, home, definitions(tables))
    for t, n in tables.items():
        got = ours.rows(f"SELECT COUNT(*) AS N FROM CASCADE_{t}")[0]["N"]
        if got != n:
            raise Problem(f"x64base has {got:.0f} rows in {t}, and SQLite has {n}")
    good = [say("x64base: " + name, not (bad := ours.rows(sql)), str(bad[:3])) for name, sql in CHECKS.items()]
    if not all(good):
        raise Problem("x64base does not agree that the year is good")
    print(f"x64base: {len(tables)} tables with {sum(tables.values()):,} rows, and the same {len(good)} checks hold")


def told(T):
    """The year in a few numbers, for whoever ran it."""
    moved = lambda *accounts: sum(r["Debit"] - r["Credit"] for r in T["GL_Journal"] if r["Account_ID"] in accounts)
    late = [o for o in T["Sales_Orders"] if o["Ship_Date"] and o["Ship_Date"] > o["Required_Date"]]
    return f"{len(T['Sales_Orders'])} orders, {len(late)} shipped late; sold ${-moved(8):,.2f}, earned ${-moved(8, 9, 10, 11, 12):,.2f}; customers owe ${moved(2):,.2f} on December 31"


def save(T, home, engine, tags=True):
    """Checks a year and writes it to home: SQLite, CSV, and with engine the x64base tables. A year that is there is moved aside."""
    check(load_sqlite(":memory:", T))
    if home.exists():                                               # your own work may be in it, so it is kept
        old = home.with_name(f"data.old-{datetime.now():%Y%m%d-%H%M%S}")
        home.rename(old)
        print("what was there is now", old.relative_to(kit.DATA).as_posix())
    for folder in ("sqlite", "csv", "dbf", "indexes", "lmdb"):
        (home / folder).mkdir(parents=True)
    load_sqlite(home / "sqlite" / "cascade_year.sqlite", T).close()
    for t, rows in T.items():
        with open(home / "csv" / f"{t}.csv", "w", encoding="utf-8", newline="") as f:
            w = csv.writer(f, lineterminator="\n")
            w.writerow(rows[0])
            w.writerows(["" if v is None else v for v in r.values()] for r in rows)
    at = home.relative_to(kit.DATA).as_posix()
    print(f"wrote {at}/sqlite and {at}/csv")
    if engine:
        (home / "dbf" / "CASCADE_GL_COPY.txt").write_text("A working copy: GLOPEN and GLPOST may be used here.\n", encoding="ascii")
        script = home / "tables.dts"
        script.write_text("\n".join(tables_script(T, home, tags)) + "\n", encoding="utf-8")
        done = subprocess.run([str(engine.resolve()), "--script", str(script)], cwd=kit.DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace")
        (home / "tables.log").write_text(done.stdout + done.stderr, encoding="utf-8")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", type=Path)
    ap.add_argument("--checks", action="store_true")
    ap.add_argument("--seed", type=int, default=rules.SEED)
    ap.add_argument("--try", dest="trial", action="store_true")
    a = ap.parse_args()
    file = HOME / "sqlite" / "cascade_year.sqlite"
    try:
        if not a.checks:
            T = rules.Year(read_v1(), a.seed).run()
            fits(T)
            print(told(T))
            if a.trial:
                check(load_sqlite(":memory:", T))
                return 0
            save(T, HOME, a.engine)
        if not file.exists():
            raise Problem("there is no year yet; run cascade_year.py first")
        db = sqlite3.connect(file)
        if a.checks:
            check(db)
        if a.engine:
            names = [n for (n,) in db.execute("SELECT name FROM sqlite_master WHERE type = 'table' AND name NOT LIKE 'sqlite%'")]
            engine_checks(a.engine, HOME, {n: db.execute(f"SELECT COUNT(*) FROM {n}").fetchone()[0] for n in names})
        db.close()
    except Problem as e:
        print("STOP:", e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
