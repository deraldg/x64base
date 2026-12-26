#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: metadata
# owns: what the boat company's app looks like: its pages, buttons, menu and input forms
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""The screens, menu and input forms of the boat company's app, as rows. orf_app.py writes them.

The words people read are all here and in orf_app_reports.py. The rows' columns are explained in
dottalkpp/data/apps/README.md (screens and menu) and gui/uidef/uidef_work.hpp (input forms).
"""
from __future__ import annotations

from orf_app_reports import CHOICES, LISTS, PARTLY

TITLE = "Oregon Rain Forest LLC, small boats for Oregon's waters (a made-up company)"
MENU, SCREENS, WORK = "ORF_App_Menu", "ORF_App_Screens", "ORF_App_Work"
MENU_SCHEMA, SCREEN_SCHEMA, WORK_SCHEMA = "systems/s4style_erp/app/menu/SAP_App_Menu.schema.json", "apps/UIDEF_Screen.schema.json", "apps/UIDEF_Work.schema.json"
TABLES = [("screens", SCREENS, SCREEN_SCHEMA), ("menu", MENU, MENU_SCHEMA), ("work", WORK, WORK_SCHEMA)]

# ------------------------------------------------------------------ the pages
# (id, tab, list, buttons, [(id, tab, list below)]). A list starting V_ or R_ is one of orf_app_reports.py; any other is a table,
# which can be edited on the page. A button is an input form's id.
SELL, SHOP = ["NEWORDER", "DEPOSIT", "OPEN", "WORK", "DELIVER", "INVOICE", "COLLECT"], ["WORK", "MAKE", "TRUCK", "TRAVELER"]
_order = lambda p: [(p + "_LINES", "What is on it", "V_ORDER_LINES"), (p + "_STEPS", "Steps, Erg by Erg", "V_ORDER_STEPS"),  # noqa: E731
                    (p + "_PARTS", "Parts", "V_ORDER_PARTS"), (p + "_MONEY", "In the books", "V_ORDER_BOOKS")]
TODAY = ("TODAY", "Today", "V_TODO", ["NEWORDER", "DEPOSIT", "CHECK", "BUYMISSING", "OPEN", "WORK", "DELIVER", "INVOICE", "COLLECT"], _order("TD"))
SECTIONS = [
    ("SELLING", "Selling", [
        ("ORDERS", "Orders", "V_ORDERS", SELL, _order("OR")),
        ("CUSTOMERS", "Customers", "CUSTOMERS", ["NEWCUSTOMER", "NEWORDER"], [("CU_ORDERS", "Their orders", "V_THEIR_ORDERS")]),
        ("INVOICES", "Invoices", "V_INVOICES", ["INVOICE", "COLLECT", "PAPER"], _order("IN")[:1] + _order("IN")[3:]),
        ("PRICES", "Prices", "V_PRICES", ["NEWORDER"], [])]),
    ("SHOP", "The shop", [
        ("QUEUE", "What waits at each Erg", "V_QUEUE", SHOP, [("QU_WAIT", "Waiting here", "V_WAITING")]),
        ("TRAVELERS", "Travelers", "V_RUNS", SHOP, [("TR_STEPS", "Steps, Erg by Erg", "V_RUN_STEPS"), ("TR_PARTS", "Parts", "V_RUN_PARTS")]),
        ("COOKBOOK", "Cookbook", "V_COOKBOOK", ["MAKE"], [("CK_STEPS", "Steps", "V_BOM_STEPS"), ("CK_PARTS", "Parts", "V_BOM_PARTS")]),
        ("HULLS", "Boats built", "V_HULLS", [], [])]),
    ("PARTS", "Parts", [
        ("SHELF", "On the shelf", "V_SHELF", ["BUY", "MAKE", "TRUCK"], [("SH_MOVES", "In and out", "V_MOVES"), ("SH_OFFERS", "Who sells it", "V_OFFERS")]),
        ("PURCHASES", "Purchases", "V_PURCHASES", ["BUY", "ARRIVED", "BILL", "PAYBILL"], [("PU_LINES", "What is on it", "V_PURCHASE_LINES")]),
        ("BILLS", "Bills", "V_BILLS", ["BILL", "PAYBILL"], []),
        ("SUPPLIERS", "Suppliers", "SUPPLIERS", ["BUY"], [("SU_SELL", "What they sell us", "V_THEY_SELL"), ("SU_BUYS", "What we ordered", "V_THEIR_PURCHASES")])]),
    ("BOOKS", "The books", [
        ("ENTRIES", "What happened", "V_ENTRIES", [], [("EN_LINES", "Its lines", "V_ENTRY_LINES")]),
        ("ACCOUNTS", "Accounts", "V_ACCOUNTS", [], [("AC_LINES", "What went into it", "V_ACCOUNT_LINES")]),
        ("EQUIPMENT", "Equipment", "V_EQUIPMENT", [], [])]),
    ("PEOPLE", "People", [
        ("CREW", "Who works here", "V_PEOPLE", [], [("CR_WORK", "Steps they did", "V_THEIR_WORK"), ("CR_SKILLS", "Signed off for", "V_SKILLS"), ("CR_TIME", "Hours in 2025", "V_TIME")])]),
    ("REPORTS", "Reports", [
        ("RP_BOATS", "Sales by boat", "R_BOATS", [], []),
        ("RP_PROFIT", "Profit and loss", "R_PROFIT", [], []),
        ("RP_OWNS", "What we own and owe", "R_OWNS", [], []),
        ("RP_CASH", "Cash by month", "R_CASH", [], []),
        ("RP_THEY_OWE", "Who owes us", "R_THEY_OWE", [], []),
        ("RP_WE_OWE", "Whom we owe", "R_WE_OWE", [], []),
        ("RP_TO_BUY", "Parts to buy or make", "R_TO_BUY", [], []),
        ("RP_COMING", "Parts on their way", "R_COMING", [], []),
        ("RP_LATE", "Late boats", "R_LATE", [], []),
        ("RP_GUESS", "Forecast and orders", "R_GUESS", [], []),
        ("RP_ERGS", "Hours by Erg", "R_ERGS", [], [])]),
]
# which field ties a list to the one above it
TIES = {"SALESORDER": ["V_ORDER_LINES", "V_ORDER_STEPS", "V_ORDER_PARTS", "V_ORDER_BOOKS"], "CUSTOMER": ["V_THEIR_ORDERS"], "ERG": ["V_WAITING"],
        "RUN": ["V_RUN_STEPS", "V_RUN_PARTS"], "BOM": ["V_BOM_STEPS", "V_BOM_PARTS"], "PART": ["V_MOVES", "V_OFFERS"], "PURCHASE": ["V_PURCHASE_LINES"],
        "SUPPLIER": ["V_THEY_SELL", "V_THEIR_PURCHASES"], "ENTRY": ["V_ENTRY_LINES"], "ACCOUNT": ["V_ACCOUNT_LINES"], "PERSON": ["V_THEIR_WORK", "V_SKILLS", "V_TIME"]}

# ------------------------------------------------------------------ the input forms
# id: (title, button on the form, button on a page, what it does, [(field, caption, kind, choices, take, preset, needed, help)])
DAY = ("DAY", "Day", "date", "", "", "", "", "Leave it empty for the next open day in the books")
_on = lambda choices, caption="Order": ("ORDER", caption, "choice", choices, "SALESORDER", "", "Y", "")  # noqa: E731
FORMS = {
    "NEWORDER": ("New order", "Take the order", "New order", "Writes the order at today's prices. Nothing is promised to the shop until the deposit is in.", [
        ("CUSTOMER", "Customer", "choice", "C_CUSTOMERS", "CUSTOMER", "", "Y", "Not in the list? Add them first, with New customer"),
        ("BOAT", "Boat", "choice", "C_BOATS", "", "", "Y", ""),
        ("OUTLET", "Taken at", "choice", "C_OUTLETS", "", "", "", "Leave it empty for the counter of the plant that builds the boat"),
        ("WANTED", "Wanted by", "date", "", "", "", "", "Leave it empty for six weeks from now"),
        ("TRAILER", "With its trailer", "check", "", "", "", "", ""),
        ("MOTOR", "With its motor", "check", "", "", "", "", ""),
        ("OPTION1", "Option", "choice", "C_OPTIONS", "", "", "", ""),
        ("OPTION2", "Another option", "choice", "C_OPTIONS", "", "", "", ""),
        ("GEAR", "Gear", "choice", "C_GEAR", "", "", "", ""),
        ("GEAR_QTY", "How many", "number", "", "", "1", "", ""), DAY]),
    "NEWCUSTOMER": ("New customer", "Add the customer", "New customer", "Someone who buys direct. Wholesale customers need a credit check, which this app does not do.", [
        ("NAME", "Name", "text", "", "", "", "Y", ""), ("STREET", "Street", "text", "", "", "", "Y", ""), ("CITY", "City", "text", "", "", "", "Y", ""),
        ("STATE", "State", "choice", "C_STATES", "", "OR", "Y", "Where we have sales tax set up"), ("ZIP", "Zip code", "text", "", "", "", "Y", ""),
        ("GUIDE", "Is a fishing guide", "check", "", "", "", "", "")]),
    "DEPOSIT": ("Take the deposit", "Take the deposit", "Take deposit", "30 percent of the order goes into the bank. The company owes the customer a boat for it until the invoice.", [_on("C_DEPOSIT"), DAY]),
    "CHECK": ("Are the parts there?", "Look", "Check parts", "Compares what the order still needs with the shelf, less what other boats were promised. Changes nothing.", [_on("C_UNSENT")]),
    "BUYMISSING": ("Order the parts that are missing", "Order them", "Order missing parts", "A purchase for each supplier, for what is short and not on its way yet.", [_on("C_UNSENT", "For order"), DAY]),
    "OPEN": ("Open the traveler", "Open it", "Open traveler", "Starts the boat: a copy of its recipe goes to the first Erg.", [_on("C_OPEN"), DAY]),
    "WORK": ("Do the next step", "Report it done", "Do the next step", "Takes the step's parts off the shelf, and books the hours. The last step puts the boat on the shelf and gives it its hull number.", [
        ("RUN", "Traveler", "choice", "C_RUNS", "RUN", "", "Y", ""), ("PERSON", "Who did it", "choice", "C_CREW", "", "", "", "Leave it empty for whoever is signed off for that Erg"),
        ("MINUTES", "Minutes it took", "number", "", "", "", "", "Leave it empty for the time in the recipe"), DAY]),
    "DELIVER": ("Deliver the boat", "It is delivered", "Deliver", "The boat and all that goes with it leave the shelf.", [_on("C_DELIVER"), DAY]),
    "INVOICE": ("Send the invoice", "Send it", "Send invoice", "Books the sale and the sales tax, and uses up the deposit. The invoice opens in your browser, to print.", [_on("C_INVOICE"), DAY]),
    "COLLECT": ("Take the payment", "It is paid", "Take payment", "What is left on the invoice goes into the bank.", [_on("C_COLLECT"), DAY]),
    "MAKE": ("Make something for the shelf", "Open its traveler", "Make for the shelf", "Hulls, seats, kits and options. A boat is made for an order.", [
        ("BOM", "What to make", "choice", "C_MAKE", "BOM", "", "Y", ""), ("QTY", "How many", "number", "", "", "1", "Y", "Hulls one at a time"), DAY]),
    "TRUCK": ("Send the truck to Portland", "Send it", "Send the truck", "Medford makes the seats and options for both plants.", [
        ("PART1", "What", "choice", "C_TRUCK", "PART", "", "Y", ""), ("QTY1", "How many", "number", "", "", "1", "Y", ""),
        ("PART2", "And", "choice", "C_TRUCK", "", "", "", ""), ("QTY2", "How many", "number", "", "", "1", "", ""), DAY]),
    "BUY": ("Order parts", "Order them", "Order parts", "A purchase for each supplier, at the price they offer.", [
        ("PLANT", "For the plant in", "choice", "C_PLANTS", "PLANT", "1000", "Y", ""),
        ("PART1", "Part", "choice", "C_BUYABLE", "PART", "", "Y", ""), ("QTY1", "How many", "number", "", "", "", "Y", "In the unit beside the part"),
        ("PART2", "Another part", "choice", "C_BUYABLE", "", "", "", ""), ("QTY2", "How many", "number", "", "", "", "", ""),
        ("PART3", "Another part", "choice", "C_BUYABLE", "", "", "", ""), ("QTY3", "How many", "number", "", "", "", "", ""), DAY]),
    "ARRIVED": ("Parts arrived", "They are here", "Parts arrived", "The whole purchase goes on the shelf. We owe the supplier for it, though the bill comes later.", [
        ("PURCHASE", "Purchase", "choice", "C_ARRIVE", "PURCHASE", "", "Y", ""), DAY]),
    "BILL": ("The bill came", "Book it", "Bill came", "For what arrived, at the price agreed.", [("PURCHASE", "Purchase", "choice", "C_BILL", "PURCHASE", "", "Y", ""), DAY]),
    "PAYBILL": ("Pay a bill", "Pay it", "Pay a bill", "The money leaves the bank.", [("BILL", "Bill", "choice", "C_PAY", "BILL", "", "Y", ""), DAY]),
    "PAPER": ("Print an invoice", "Show it", "Print invoice", "Opens the invoice in your browser, to print. Changes nothing.", [("INVOICE", "Invoice", "choice", "C_PAPER", "INVOICE", "", "Y", "")]),
    "TRAVELER": ("Print a traveler", "Show it", "Print traveler", "The paper that goes through the shop with the job. Opens in your browser. Changes nothing.", [("RUN", "Traveler", "choice", "C_RUNS", "RUN", "", "Y", "")]),
}


# ------------------------------------------------------------------ as rows
def is_view(name):
    return name.startswith(("V_", "R_"))


def every_page():
    yield TODAY
    for _id, _caption, pages in SECTIONS:
        yield from pages


def props(*pairs):
    return "\n".join(f"{k} = {v}" for k, v in pairs)


def screens(tables):
    """The rows of the table of screens: one for the document, then one for each part."""
    head = ["RECKIND", "OBJID", "PARENT", "ORDINAL", "TABORDINAL", "SPAN", "KIND", "FLOW", "BINDING", "FONTREF", "PROVENANCE", "PROPS", "ORIGIN", "HANDLERS", "SOURCE", "NOTES"]
    rows, used, ties = [], [], []
    for _id, _tab, main, _b, below in every_page():
        used += [main] + [x[2] for x in below]
        ties += [(main, x[2], next(f for f, lists in TIES.items() if x[2] in lists)) for x in below]
    used, sql = list(dict.fromkeys(used + tables)), {r["name"]: r["sql"] for r in LISTS}
    # every table is opened, because a question reads only open ones
    source = [f"Alias = {u.lower()}\nTable = {u}.dbf" for u in used] + [f"Relation = {p.lower()} -> {c.lower()} ON {f}" for p, c, f in dict.fromkeys(ties)]
    source += [f"View = {n} AS {s}" for n, s in [*PARTLY.items(), *((u, sql[u]) for u in used if is_view(u)), *CHOICES.items()]]
    rows.append(dict(RECKIND="DOC", OBJID="DOC", PROVENANCE="authored", SOURCE="\n".join(source), PROPS=props(("SourceFile", '"orf_app_design.py"'))))

    def obj(oid, parent, kind, ordinal, flow="", binding="", pairs=(), origin=""):
        rows.append(dict(RECKIND="OBJ", OBJID=oid, PARENT=parent, KIND=kind, ORDINAL=ordinal, FLOW=flow, BINDING=binding, PROVENANCE="authored", PROPS=props(*pairs), ORIGIN=origin))

    def grid(oid, parent, ordinal, name, caption, weight):
        obj(oid, parent, "grid", ordinal, binding=name.lower() + ".*", pairs=[
            ("Caption", f'"{caption}"'), ("RowLimit", 200), ("Order", '"physical"'), ("ReadOnly", ".T." if is_view(name) else ".F."), ("Weight", weight), ("Fill", ".T."), ("Fit", ".T."),
            *([("View", f'"{name}"')] if is_view(name) else [])])

    def page(n, parent, at, what):
        oid, tab, main, buttons, below = what
        g = f"G{n}"
        obj(oid, parent, "page", at, "column", pairs=[("Caption", f'"{tab}"')])
        desc = next((r["desc"] for r in LISTS if r["name"] == main), "Change a value in the row below the list, then Commit edits")
        obj(g + "L", oid, "label", 1, pairs=[("Caption", f'"{desc}"')])
        if buttons:
            obj(g + "B", oid, "panel", 2, "row")
            for i, b in enumerate(buttons, 1):
                obj(f"{g}B{i}", g + "B", "button", i, pairs=[("Caption", f'"{FORMS[b][2]}"'), ("Action", "work.form"), ("Target", b), ("Message", f'"{FORMS[b][3]}"')])
        grid(g, oid, 3, main, tab, 3)
        if below:
            obj(g + "S", oid, "pageset", 4, pairs=[("Weight", 2), ("Fill", ".T.")])
            for i, (cid, ctab, name) in enumerate(below, 1):
                obj(cid, g + "S", "page", i, "column", pairs=[("Caption", f'"{ctab}"')])
                grid(f"{g}G{i}", cid, 1, name, ctab, 1)

    obj("F1", "", "form", 1, "column", pairs=[("Caption", f'"{TITLE}"')], origin=props(("ORIGIN_WIDTH", 1280), ("ORIGIN_HEIGHT", 760), ("ORIGIN_SCALE", "px")))
    obj("PS", "F1", "pageset", 1, pairs=[("Weight", 1), ("Fill", ".T.")])
    page(1, "PS", 1, TODAY)
    n = 1
    for s, (sid, caption, pages) in enumerate(SECTIONS, 2):
        obj(sid, "PS", "page", s, "column", pairs=[("Caption", f'"{caption}"')])
        obj(f"S{s}", sid, "pageset", 1, pairs=[("Weight", 1), ("Fill", ".T.")])
        for i, p in enumerate(pages, 1):
            n += 1
            page(n, f"S{s}", i, p)
    obj("B1", "F1", "statusbar", 2, pairs=[("Shows", '"rows limit order root recno status"')])
    return head, [[r.get(h, "") for h in head] for r in rows]


def menu():
    head = ["Menu_ID", "Parent_ID", "Ordinal", "Caption", "Shortcut", "Action", "Target", "Message"]
    line = ("-", "", "", "", "")
    do = lambda form, key="": (FORMS[form][0].replace("?", "") + "...", key, "work.form", form, FORMS[form][3][:120])  # noqa: E731
    go = lambda page, key="": (page[1], key, "open.screen", page[0], next((r["desc"] for r in LISTS if len(page) > 3 and r["name"] == page[2]), "")[:120])  # noqa: E731
    menus = [
        ("&File", [("&Print this list", "Ctrl+P", "file.print_list", "", "Opens the list on screen in your browser, to print"), line,
                   ("&Commit edits", "Ctrl+S", "row.commit", "", "Write the changes you made in this list"),
                   ("&Roll back edits", "", "row.rollback", "", "Drop the changes you made in this list"), line,
                   ("&Open table...", "Ctrl+O", "file.open_table", "", "Open any table of the company"), line, ("E&xit", "Alt+F4", "file.exit", "", "Close the app")]),
        ("&Edit", [("&Copy row", "Ctrl+C", "edit.copy", "", "Copy the selected row to the clipboard"), ("&Edit value...", "", "row.edit", "", "Change one value in the selected row (F2)")]),
        ("&Sell", [do("NEWORDER", "Ctrl+N"), do("NEWCUSTOMER"), line, do("DEPOSIT"), do("DELIVER"), do("INVOICE"), do("COLLECT"), line, do("PAPER")]),
        ("S&hop", [do("CHECK"), do("OPEN"), do("WORK", "Ctrl+W"), line, do("MAKE"), do("TRUCK"), line, do("TRAVELER")]),
        ("&Buy", [do("BUY"), do("BUYMISSING"), do("ARRIVED"), line, do("BILL"), do("PAYBILL")]),
        ("&Go to", [go(TODAY, "Ctrl+1")] + [go((s[0], s[1]), f"Ctrl+{i}") for i, s in enumerate(SECTIONS, 2)]),
        ("&Reports", [go(p) for p in SECTIONS[-1][2]]),
        ("&View", [("&Larger text", "Ctrl+=", "view.text_larger", "", "Make the letters larger"), ("&Smaller text", "Ctrl+-", "view.text_smaller", "", "Make the letters smaller"),
                   ("&Normal text size", "Ctrl+0", "view.text_normal", "", "Back to the computer's own size")]),
        ("He&lp", [("About this &menu", "", "help.menu", "", "Where this menu is kept and how to change it"), ("&About this app", "", "help.about", "", "What this app is, and the version of the engine")]),
    ]
    rows = []
    for m, (caption, items) in enumerate(menus, 1):
        rows.append([m, 0, m * 10, caption, "", "", "", ""])
        rows += [[m * 100 + i, m, i * 10, *item] for i, item in enumerate(items, 1)]
    return head, rows


def work():
    head = ["Form_ID", "Ordinal", "Field", "Caption", "Kind", "Choices", "Take", "Preset", "Needed", "Help"]
    rows = []
    for fid, (title, button, _short, about, fields) in FORMS.items():
        rows.append([fid, 0, "", title, "", "", "", button, "", about])
        rows += [[fid, i * 10, *f] for i, f in enumerate(fields, 1)]
    return head, rows


def check(tables):
    """Stop on a slip that the app would only show as an empty list."""
    lists, by = {r["name"]: r for r in LISTS}, []
    ids = [s[0] for s in SECTIONS]
    for oid, tab, main, buttons, below in every_page():
        ids += [oid] + [b[0] for b in below]
        by += [b for b in buttons if b not in FORMS]
        for name in [main] + [b[2] for b in below]:
            by += [] if name in lists or name in tables else [name]
        for _c, _t, name in below:
            tie = next((f for f, group in TIES.items() if name in group), None)
            for n in (main, name):
                if n in lists and tie not in [c[0] for c in lists[n]["cols"]]:
                    by.append(f"{n} has no {tie}")
    by += [i for i in ids if len(i) > 12 or ids.count(i) > 1]
    by += [f"{fid}: {f[3]}" for fid, form in FORMS.items() for f in form[4] if f[2] == "choice" and f[3] not in CHOICES]
    by += [n for n in lists if n not in [x for p in every_page() for x in (p[2], *(b[2] for b in p[4]))]]
    if by:
        raise SystemExit("STOP: " + "; ".join(map(str, by)))
