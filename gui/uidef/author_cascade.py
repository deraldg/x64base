#!/usr/bin/env python3
"""Author CASCADEAPP: the Cascade ERP sample app. AIF-120 + AIF-201.

Owner 2026-12-16: "can we rough out a sample app over our db?" ... "rough it out
over cascade erp" ... captions "on Cascade itself" ... "and the views".
Phase 1 "Reach" (spec "Cascade sample app: full spec outline", ruled 2026-12-17):
every Cascade table and view on screen, read-only except the grids that were
already editable.

The document describes WHAT the app shows, in the UIDEF vocabulary the house
already has (contract AIF120_DESIGN_TABLE_CONTRACT_V1.md): one form, a pageset of
eight pages (seven modules plus Reports), each holding a pageset of tabs; a tab
is a master grid with its children as tabs below it, bound to Cascade tables and
views through the DOC record's SOURCE. Nothing here says how wide a column is or
what it is called: captions, formats and widths are the DATABASE's, stored by
systems/cascade_erp/scripts/cascade_erp_display.dts and read through DESCRIBE
(AIF-201). Six of the nine reports are live views; three are saved copies and say
so on their tab. The Customers, Sales orders and Items masters are editable through
the Workbench staged-edit path (root build, --edit).

Aliases are the table names: the sample host opens each area under its file's
name, so a relation between short aliases ("customers -> orders") found no open
area (measured 2026-12-16: "REL: add failed (parent/child not open)").

Every grid binds `alias.*`: BINDING is C(64) in the design table (contract
section 3), and a column list of Cascade's long field names passes 64 bytes and
was cut without a word (measured 2026-12-16: a six-column list showed four).
Which columns show is the database's call (the stored `hidden` hint), not this
document's. The longest `alias.*` here is 29 bytes (measured 2026-12-17).

Drill-down (owner 2026-12-16 "when you click on an order it should show the line
items of that order ... et al"): every child follows the master's clicked row
through a declared same-name relation; check_reach() refuses a layout with a
table on no tab or a child its master does not declare.
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import erp_pages

HERE = os.path.dirname(os.path.abspath(__file__))
# Cascade's declared relations, from its own DDL schema (schema_json_v1
# "relations": parent_table / child_table / on[{parent, child}]) -- the files
# DDL CREATE built the tables from. Round 2 read the SQLite schema instead,
# because the emitted .ddl.json sidecars carry "relations": [] (a DDL EMIT
# SIDECARS defect, fixed separately); the schema copies always had them.
META_DIR = os.path.join(HERE, '..', '..', 'dottalkpp', 'data', 'systems',
                        'cascade_erp', 'meta')

# Phase 1 "Reach" (spec "Cascade sample app: full spec outline", owner rulings
# 2026-12-17: keep our 7 modules, Reach first). One top-level page per module,
# one sub-tab per master; each tab is (master, [children]), the children
# as tabs below the master, each following the master's clicked row. Every link below is
# a declared same-name relation (48 of the 58 in Cascade's schemas); the other
# 10 (different field names, self-relations) are phase 2.
MODULES = [
    ('Sales and receivables', [
        ('Customers', ['Sales_Orders', 'Price_Lists', 'AR_Invoices']),
        ('Sales_Orders', ['SO_Lines', 'Shipments', 'AR_Invoices', 'Work_Orders']),
        ('Shipments', ['Shipment_Lines']),
        ('AR_Invoices', ['AR_Payments']),
    ]),
    ('Purchasing and payables', [
        ('Vendors', ['Vendor_Items', 'Purchase_Orders', 'AP_Invoices']),
        ('Purchase_Orders', ['PO_Lines', 'Receiving', 'AP_Invoices']),
        ('AP_Invoices', ['AP_Payments']),
    ]),
    ('Inventory', [
        ('Items', ['Stock_Levels', 'Inventory_Movements', 'SO_Lines', 'PO_Lines',
                   'Vendor_Items']),
        ('Warehouses', ['Stock_Levels', 'Inventory_Movements']),
    ]),
    ('Production', [
        ('BOM_Headers', ['BOM_Details', 'Work_Orders']),
        ('Work_Centers', ['Routings', 'WO_Operations', 'Time_Cards']),
        ('Work_Orders', ['WO_Materials', 'WO_Operations', 'Time_Cards']),
    ]),
    ('Quality', [
        ('Quality_Tests', ['Quality_Results']),
    ]),
    ('People', [
        ('Departments', ['Employees']),
        ('Employees', ['Payroll_Runs', 'Time_Cards']),
    ]),
    ('Finance', [
        ('GL_Accounts', ['GL_Journal']),
    ]),
]
REPORTS = ['v_Open_Sales_Orders', 'v_AR_Aging', 'v_AP_Aging', 'v_Available_Stock',
           'v_Reorder_Alert', 'v_Three_Way_Match', 'v_Trial_Balance',
           'v_Work_Order_Status', 'v_BOM_Explosion']
# The reports that are live: the views of cascade_erp_views.dts, run each time
# they are read (owner "yes" 2026-12-24 PT, to six live and the rest labelled).
# The CASCADE_v_* tables hold rows copied when the database was built; under a
# live report such a table only gives the columns their captions and formats. A
# report with no VIEW ADD line there still shows its copy, and says so.
VIEWS_DTS = os.path.join(HERE, '..', '..', 'dottalkpp', 'data', 'systems',
                         'cascade_erp', 'scripts', 'cascade_erp_views.dts')
with open(VIEWS_DTS, encoding='utf-8') as _f:
    VIEWS = dict(_l.split(None, 2)[2].rstrip().split(' AS ', 1)
                 for _l in _f if _l.upper().startswith('VIEW ADD '))
# The grids that were editable before phase 1 stay editable (module, master).
EDITABLE = {('Sales and receivables', 'Customers'),
            ('Sales and receivables', 'Sales_Orders'),
            ('Inventory', 'Items')}

# Each screen's fixed id (its page's OBJID, at most 12 characters). A menu row
# that opens a screen names this id, so a caption can change and a tab can move
# without breaking a menu. Do not change an id once it has shipped; add a line
# for a new screen. screen_id() refuses a screen with none.
SCREEN_IDS = {
    'Sales and receivables': 'SALES',
    'Purchasing and payables': 'PURCHASING',
    'Inventory': 'INVENTORY',
    'Production': 'PRODUCTION',
    'Quality': 'QUALITY',
    'People': 'PEOPLE',
    'Finance': 'FINANCE',
    'Reports': 'REPORTS',
    'Customers': 'CUSTOMERS',
    'Sales_Orders': 'SALES_ORDERS',
    'Shipments': 'SHIPMENTS',
    'AR_Invoices': 'AR_INVOICES',
    'Vendors': 'VENDORS',
    'Purchase_Orders': 'PURCH_ORDERS',
    'AP_Invoices': 'AP_INVOICES',
    'Items': 'ITEMS',
    'Warehouses': 'WAREHOUSES',
    'BOM_Headers': 'BOMS',
    'Work_Centers': 'WORK_CENTERS',
    'Work_Orders': 'WORK_ORDERS',
    'Quality_Tests': 'TESTS',
    'Departments': 'DEPARTMENTS',
    'Employees': 'EMPLOYEES',
    'GL_Accounts': 'GL_ACCOUNTS',
    'v_Open_Sales_Orders': 'OPEN_ORDERS',
    'v_AR_Aging': 'AR_AGING',
    'v_AP_Aging': 'AP_AGING',
    'v_Available_Stock': 'AVAIL_STOCK',
    'v_Reorder_Alert': 'REORDER',
    'v_Three_Way_Match': 'THREE_WAY',
    'v_Trial_Balance': 'TRIAL_BAL',
    'v_Work_Order_Status': 'ORDER_STATUS',
    'v_BOM_Explosion': 'BOM_EXPLODE',
}


# A list under a master is a screen too. Its id is two table codes, so moving a
# tab does not change it: CU_SO is a customer's sales orders.
TABLE_CODES = {
    'Customers': 'CU', 'Sales_Orders': 'SO', 'SO_Lines': 'SOL', 'Price_Lists': 'PL',
    'Shipments': 'SH', 'Shipment_Lines': 'SHL', 'AR_Invoices': 'ARI', 'AR_Payments': 'ARP',
    'Vendors': 'VN', 'Vendor_Items': 'VI', 'Purchase_Orders': 'PO', 'PO_Lines': 'POL',
    'Receiving': 'RCV', 'AP_Invoices': 'API', 'AP_Payments': 'APP', 'Items': 'IT',
    'Stock_Levels': 'STK', 'Inventory_Movements': 'MOV', 'Warehouses': 'WH',
    'BOM_Headers': 'BOM', 'BOM_Details': 'BOD', 'Work_Orders': 'WO', 'WO_Materials': 'WOM',
    'WO_Operations': 'WOP', 'Work_Centers': 'WC', 'Routings': 'RTG', 'Time_Cards': 'TIM',
    'Quality_Tests': 'QT', 'Quality_Results': 'QR', 'Departments': 'DEP', 'Employees': 'EMP',
    'Payroll_Runs': 'PAY', 'GL_Accounts': 'GLA', 'GL_Journal': 'GLJ',
}


def child_id(master, child):
    for t in (master, child):
        if t not in TABLE_CODES or list(TABLE_CODES.values()).count(TABLE_CODES[t]) != 1:
            raise SystemExit('REFUSED: table %r has no code of its own; add it to TABLE_CODES' % t)
    return TABLE_CODES[master] + '_' + TABLE_CODES[child]


def screen_id(what):
    """The fixed id of a module, master tab or report. Refuse one with no id, or
    one the C(12) OBJID column would cut."""
    sid = SCREEN_IDS.get(what)
    if not sid:
        raise SystemExit('REFUSED: screen %r has no fixed id; add it to SCREEN_IDS' % what)
    if len(sid) > 12 or list(SCREEN_IDS.values()).count(sid) != 1:
        raise SystemExit('REFUSED: screen id %r is longer than 12 characters or used twice' % sid)
    return sid


def _all_tables():
    seen = []
    for _m, tabs in MODULES:
        for master, children in tabs:
            for t in [master] + list(children):
                if t not in seen:
                    seen.append(t)
    return seen


TABLES = _all_tables() + REPORTS


def declared_relations(tables, meta_dir=META_DIR):
    """(parent, child, field) for every declared single-column relation where
    both tables are in this document and the column has the same name on
    both sides (the only shape a SOURCE Relation line can say)."""
    import glob, json
    out = []
    for f in sorted(glob.glob(os.path.join(meta_dir, 'CASCADE_*.schema.copy.json'))):
        with open(f, encoding='utf-8') as fh:
            rels = json.load(fh).get('relations') or []
        for r in rels:
            parent, child, on = r.get('parent_table'), r.get('child_table'), r.get('on') or []
            if len(on) != 1 or parent not in tables or child not in tables or parent == child:
                continue
            pc, cc = on[0].get('parent', ''), on[0].get('child', '')
            if pc and pc.lower() == cc.lower():
                out.append((parent, child, cc))
    return out


def alias(t):
    return 'cascade_' + t.lower()


SOURCE = "\n".join(sum([["Alias = %s" % alias(t), "Table = CASCADE_%s.dbf" % t]
                         for t in TABLES], []) +
                    ["Relation = %s -> %s ON %s" % (alias(p), alias(c), f)
                     for p, c, f in declared_relations(TABLES)] +
                    ["View = %s AS %s" % v for v in VIEWS.items()])



def caption(t):
    """Readable name for a tab or grid title: Sales_Orders -> Sales orders,
    v_AR_Aging -> AR aging. Field captions stay the database's (DESCRIBE)."""
    words = t[2:].split('_') if t.startswith('v_') else t.split('_')
    out = [words[0]] + [w if w.isupper() else w.lower() for w in words[1:]]
    return ' '.join(out)


def check_reach(rels):
    """Phase 1 promise: every Cascade table is on a tab, and every grid below a
    master has a declared same-name parent above it on that tab. Refuse to
    write a document that would show an unlinked (unfiltered) child grid."""
    import glob
    have = set(_all_tables())
    want = {os.path.basename(f)[len('CASCADE_'):-len('.schema.copy.json')]
            for f in glob.glob(os.path.join(META_DIR, 'CASCADE_*.schema.copy.json'))}
    missing = sorted(t for t in want - have if not t.startswith('v_'))
    if missing:
        raise SystemExit('REFUSED: tables on no tab: %s' % ', '.join(missing))
    parents = {(p, c) for p, c, _f in rels}
    for mod, tabs in MODULES:
        for master, children in tabs:
            for c in children:
                if (master, c) not in parents:
                    raise SystemExit('REFUSED: %s / %s: %s is not a declared same-name '
                                     'child of %s' % (mod, master, c, master))


def main(stem):
    rels = declared_relations(TABLES)
    check_reach(rels)
    pages = [erp_pages.Page(screen_id(mod), mod, [
        erp_pages.Tab(screen_id(master), caption(master), alias(master),
                      [erp_pages.Child(child_id(master, c), caption(c), alias(c)) for c in children],
                      editable=(mod, master) in EDITABLE)
        for master, children in tabs]) for mod, tabs in MODULES]
    reports = erp_pages.Page(screen_id('Reports'), 'Reports', [
        erp_pages.Report(screen_id(v), caption(v), alias(v), view=v if v in VIEWS else '')
        for v in REPORTS])
    return erp_pages.write(stem, 'Cascade Precision Mfg', 'CASCADE ERP APP', SOURCE, pages, reports)


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'CASCADEAPP')
