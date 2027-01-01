#!/usr/bin/env python3
"""Cascade's moving screens: writes the data that screens/index.html shows. Follow one order from the day it was taken to the ledger.

    python -I cascade_screens.py                  write screens/data.js from Cascade's x64base tables
    python -I cascade_screens.py --check          say if it is out of date
    python -I cascade_screens.py --single FILE    also write everything as one HTML file, to send to someone
    add --year for the made-up year: it reads year/data, which cascade_year.py makes, and writes screens/yeardata.js for screens/year.html
    add --engine <dottalkpp> to name the program that reads the tables; without it, the one datarun.ps1 put in dottalkpp/bin

It reads a copy of dbf/, made for the run under dottalkpp/data/tmp and removed after it, so the sealed V1 tables are never opened. The SQLite
file beside them is asked the same questions, and nothing is written unless every answer agrees. The two share the questions, so a wrong question fools both.
The page gets a saved copy, not a live link. No pay, time card, phone number or e-mail address is read into it.
Status: review-needed.
"""
from __future__ import annotations

import argparse
import json
import shutil
import sys
import tempfile
from collections import defaultdict
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(BUNDLE.parent))
from company_kit import Problem  # noqa: E402
from company_kit import screens as kit  # noqa: E402

SCREENS, SQLITE = BUNDLE / "screens", BUNDLE / "sqlite" / "cascade_precision_mfg_erp.sqlite"
USED = ("Sales_Orders", "SO_Lines", "Customers", "Items", "Work_Orders", "WO_Operations", "Work_Centers", "Shipments", "Shipment_Lines",
        "AR_Invoices", "AR_Payments", "GL_Journal", "GL_Accounts")
ALSO = ("Status_Log", "Inventory_Movements", "Stock_Levels", "Purchase_Orders", "PO_Lines", "Receiving", "Vendors")      # the year has these too
ALONE = "<script>window.ALONE = true</script>\n"                   # a page sent by itself has no other page to link to


def definitions(names):
    """The columns of each table, from Cascade's own schema files."""
    T = {}
    for name in names:
        own = BUNDLE / "year" / "tables" / f"CASCADE_{name}.schema.json"
        fields = json.loads((own if own.exists() else BUNDLE / "meta" / f"CASCADE_{name}.schema.copy.json").read_text(encoding="utf-8"))["fields"]
        T[f"CASCADE_{name}"] = {"cols": [(f["name"], f["type"]) for f in fields]}
    return T


class Copy(kit.X64base):
    """Cascade's x64base tables. An empty number comes back as empty text, and means there is none."""

    def value(self, column, kinds, text):
        return None if text == "" else super().value(column, kinds, text)


class V1(kit.Referee):
    """The SQLite file, where the tables have no CASCADE_ before their names."""

    def rows(self, sql):
        return super().rows(sql.replace("CASCADE_", ""))


def plain(row):
    """Both sources in one form: no text is None, and 2.0 is 2."""
    return {k: (v.strip() or None) if isinstance(v, str) else None if v is None else kit.num(v) for k, v in row.items()}


def order_data(source):
    def rows(table, order):
        return [plain(r) for r in source.rows(f"SELECT * FROM CASCADE_{table} ORDER BY {order}")]

    def by(table, key, order):
        out = defaultdict(list)
        for r in rows(table, order):
            out[r[key]].append(r)
        return out

    customers = {r["Customer_ID"]: r for r in rows("Customers", "Customer_ID")}
    items = {r["Item_ID"]: r for r in rows("Items", "Item_ID")}
    centers = {r["Center_ID"]: r["Center_Name"] for r in rows("Work_Centers", "Center_ID")}
    accounts = {r["Account_ID"]: r for r in rows("GL_Accounts", "Account_ID")}
    so_lines, works, ops = by("SO_Lines", "SO_ID", "SOLine_ID"), by("Work_Orders", "SO_ID", "WO_ID"), by("WO_Operations", "WO_ID", "WO_Op_ID")
    ships, ship_lines = by("Shipments", "SO_ID", "Shipment_ID"), by("Shipment_Lines", "Shipment_ID", "Ship_Line_ID")
    invoices, payments = by("AR_Invoices", "SO_ID", "AR_Invoice_ID"), by("AR_Payments", "AR_Invoice_ID", "Payment_ID")
    journal, ledger = rows("GL_Journal", "Journal_ID"), defaultdict(list)
    for r in journal:
        a = accounts[r["Account_ID"]]
        ledger[r["Source_Ref"]].append(dict(id=r["Journal_ID"], day=r["Entry_Date"], account=a["Account_Code"], name=a["Account_Name"], about=r["Description"],
                                            debit=r["Debit"], credit=r["Credit"], ref=r["Source_Ref"], period=r["Period"]))

    def item(i):
        return dict(sku=items[i]["SKU"], item=items[i]["Description"])

    orders = []
    for o in rows("Sales_Orders", "SO_ID"):
        c, mine, line_item = customers[o["Customer_ID"]], so_lines[o["SO_ID"]], {}
        for r in mine:
            line_item[r["SOLine_ID"]] = r["Item_ID"]
        work = [dict(no=w["WO_Number"], **item(w["Item_ID"]), qty=w["Qty_Ordered"], done=w["Qty_Completed"], scrap=w["Qty_Scrapped"], status=w["Status"], start=w["Start_Date"],
                     due=w["Due_Date"], completed=w["Completion_Date"], steps=[dict(step=x["Step_Number"], center=centers[x["Center_ID"]], status=x["Status"], hours=x["Actual_Hours"],
                     good=x["Qty_Good"], scrap=x["Qty_Scrap"]) for x in ops[w["WO_ID"]]]) for w in works[o["SO_ID"]]]
        sent = [dict(id=s["Shipment_ID"], day=s["Ship_Date"], carrier=s["Carrier"], tracking=s["Tracking_No"], status=s["Status"],
                     lines=[dict(**item(line_item[x["SOLine_ID"]]), qty=x["Qty_Shipped"]) for x in ship_lines[s["Shipment_ID"]]]) for s in ships[o["SO_ID"]]]
        bills = [dict(no=i["Invoice_Number"], day=i["Invoice_Date"], due=i["Due_Date"], total=i["Total_Amount"], paid=i["Amount_Paid"], status=i["Status"],
                      payments=[dict(day=p["Payment_Date"], amount=p["Amount"], method=p["Method"], ref=p["Reference"]) for p in payments[i["AR_Invoice_ID"]]]) for i in invoices[o["SO_ID"]]]
        for i in bills:
            if abs(sum(p["amount"] for p in i["payments"]) - i["paid"]) > .005:
                raise Problem(f"{i['no']} says {i['paid']} was paid, and its payments add up to something else")
        refs = [o["SO_Number"], *(i["no"] for i in bills), *(w["no"] for w in work)]
        refs += [f"{i['no']}-2" for i in bills] + [f"{w['no']}-F" for w in work] + [f"SH-26{s['id']:04d}" for s in sent]       # only the year posts under these
        orders.append(dict(id=o["SO_ID"], no=o["SO_Number"], customer=c["Customer_Name"], town=f"{c['City']}, {c['State']}", terms=c["Payment_Terms"], limit=c["Credit_Limit"],
                           day=o["Order_Date"], wanted=o["Required_Date"], status=o["Status"], subtotal=o["Subtotal"], tax=o["Tax_Amount"], total=o["Total_Amount"],
                           lines=[dict(**item(r["Item_ID"]), qty=r["Qty_Ordered"], shipped=r["Qty_Shipped"], back=r["Qty_Backordered"], price=r["Unit_Price"], off=r["Discount_Pct"], total=r["Line_Total"]) for r in mine],
                           works=work, ships=sent, invoices=bills, ledger=sorted((e for ref in refs for e in ledger[ref]), key=lambda e: (e["day"], e["id"]))))
    return dict(journal_ends=max(r["Entry_Date"] for r in journal), read=len(source.used), orders=orders)


def year_data(source):
    """The orders, with the day of each change, and the stock of each item by day. Written short: 450 orders make a big file."""
    data = order_data(source)
    log = defaultdict(list)
    for r in map(plain, source.rows("SELECT * FROM CASCADE_Status_Log WHERE Paper <> 'PO' ORDER BY Log_ID")):
        log[r["Paper"], r["Paper_ID"]].append([r["Changed_On"], r["Status"]])
    accounts = {}
    for o in data["orders"]:
        o["changes"] = log["SO", o["id"]]
        for s in o["ships"]:
            s["delivered"] = next((d for d, status in log["SHIP", s["id"]] if status == "DELIVERED"), None)
        for e in o["ledger"]:
            accounts[e["account"]] = e["name"]
        o["ledger"] = [[e["id"], e["day"], e["account"], e["about"], e["debit"], e["credit"], e["ref"]] for e in o["ledger"]]

    def rows(table, order):
        return [plain(r) for r in source.rows(f"SELECT * FROM CASCADE_{table} ORDER BY {order}")]

    vendors, buys = {r["Vendor_ID"]: r["Vendor_Name"] for r in rows("Vendors", "Vendor_ID")}, {r["PO_ID"]: r for r in rows("Purchase_Orders", "PO_ID")}
    came, coming, moves = defaultdict(list), defaultdict(list), defaultdict(lambda: defaultdict(float))
    for r in rows("Receiving", "Receipt_ID"):
        came[r["POLine_ID"]].append([r["Receipt_Date"], r["Qty_Accepted"], r["Qty_Rejected"]])
    for r in rows("PO_Lines", "POLine_ID"):                         # paper, ordered, promised, how many, from whom, [day, good, turned away]
        b = buys[r["PO_ID"]]
        coming[r["Item_ID"]].append([b["PO_Number"], b["Order_Date"], b["Expected_Date"], r["Qty_Ordered"], vendors[b["Vendor_ID"]], came[r["POLine_ID"]]])
    for r in rows("Work_Orders", "WO_ID"):
        done = [[r["Completion_Date"], r["Qty_Completed"], r["Qty_Scrapped"]]] if r["Completion_Date"] else []
        coming[r["Item_ID"]].append([r["WO_Number"], log["WO", r["WO_ID"]][0][0], r["Due_Date"], r["Qty_Ordered"], "Our shop", done])
    for r in rows("Inventory_Movements", "Movement_ID"):
        moves[r["Item_ID"]][r["Movement_Date"], r["Qty"] < 0 and r["Reference_Type"] != "CT"] += r["Qty"]
    shelf, items, stock = {r["Item_ID"]: r["Qty_OnHand"] for r in rows("Stock_Levels", "Stock_ID")}, rows("Items", "Item_ID"), []
    for i in sorted((i for i in items if i["Item_ID"] in shelf), key=lambda i: (("FINISHED", "WIP", "RAW", "MRO").index(i["Item_Type"]), i["Item_ID"])):
        mine = moves[i["Item_ID"]]
        if abs(sum(mine.values()) - shelf[i["Item_ID"]]) > .001:
            raise Problem(f"{i['SKU']}: the movements add up to {sum(mine.values())}, the shelf says {shelf[i['Item_ID']]}")
        stock.append(dict(sku=i["SKU"], item=i["Description"], kind=i["Item_Type"], least=i["Reorder_Point"], moves=[[d, kit.num(q)] for (d, _out), q in sorted(mine.items())], coming=coming[i["Item_ID"]]))
    return dict(journal_ends=data["journal_ends"], starts="2026-01-01", ends="2026-12-31", read=len(source.used), accounts=accounts, stock=stock, orders=data["orders"])


def one_file(page, data):
    """kit.single for a page that is not index.html."""
    text = (SCREENS / page).read_text(encoding="utf-8").replace('<link rel="stylesheet" href="screens.css">', f"<style>\n{(SCREENS / 'screens.css').read_text(encoding='utf-8')}</style>")
    text = text.replace(f'<script src="{data}">', ALONE + f'<script src="{data}">')
    for name in (data, "board.js", "app.js"):
        text = text.replace(f'<script src="{name}"></script>', "<script>\n" + (SCREENS / name).read_text(encoding="utf-8").replace("</script", "<\\/script") + "</script>")
    return text


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--engine", type=Path, default=kit.STAGED)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--single", metavar="FILE")
    ap.add_argument("--year", action="store_true")
    a = ap.parse_args()
    T, tmp = definitions(USED + ALSO if a.year else USED), kit.DATA / "tmp"
    made, sealed, make, name = (BUNDLE / "year" / "data", BUNDLE / "year" / "data" / "sqlite" / "cascade_year.sqlite", year_data, "yeardata.js") if a.year else (BUNDLE, SQLITE, order_data, "data.js")
    if not sealed.exists():
        print("STOP: there is no year yet; run cascade_year.py --engine <dottalkpp> first")
        return 1
    tmp.mkdir(exist_ok=True)
    home = Path(tempfile.mkdtemp(prefix="cascade_screens_", dir=tmp))
    try:
        for folder in ("dbf", "indexes", "lmdb"):
            (home / folder).mkdir()
        for t in T:
            shutil.copyfile(made / "dbf" / f"{t}.dbf", home / "dbf" / f"{t}.dbf")
        ours, v1 = Copy(a.engine, home, T), V1(sealed)
        data, same = make(ours), make(v1)
        v1.close()
        if data != same:
            wrong = [x["no"] for x, y in zip(data["orders"], same["orders"]) if x != y]
            raise Problem(f"x64base and SQLite do not agree: {', '.join(wrong) or 'not on one order alone'}")
        print(f"read from x64base: {ours.count} rows of answers from {len(ours.used)} tables; SQLite says the same")
        text, file = kit.script("CASCADE", data, "a copy of the x64base tables in " + ("year/data/dbf/" if a.year else "dbf/"), "cascade_screens.py" + (" --year" if a.year else "")), SCREENS / name
        if a.check:
            fresh = file.exists() and file.read_text(encoding="utf-8") == text
            print("screens: up to date" if fresh else f"screens/{name} is out of date: run cascade_screens.py" + (" --year" if a.year else ""))
            return 0 if fresh else 1
        file.write_text(text, encoding="utf-8", newline="\n")
        print(f"wrote screens/{name}, {len(text) // 1024} KB")
        if a.single:
            Path(a.single).write_text(one_file("year.html", name) if a.year else kit.single(SCREENS, ALONE), encoding="utf-8", newline="\n")
            print("wrote", a.single)
    except Problem as e:
        print("STOP:", e)
        return 1
    finally:
        shutil.rmtree(home, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
