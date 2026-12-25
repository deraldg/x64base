#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: generator
# owns: the pseudo-SAP app's screens: which S/4-style tables are on which tab
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""Author SAPAPP: the pseudo-SAP sample app, screens over our S/4-style tables.

Owner 2026-12-25: "can you create a working prototype like students and cascades
using our work and pseudo-sap". Laid out as the Cascade app is (erp_pages.py):
modules, master tabs, and children that follow the master's clicked row. The
tables, their captions and the reports come from systems/s4style_erp/scripts.

A tab names its SAP table, so a student can go from the screen to the course's
words: "Sales orders (VBAK)". S/4-style, not affiliated with or endorsed by SAP SE.

A child is (table, field): a SOURCE Relation line needs one field with the same
name on both sides. check() refuses a field that is not in both tables, and a
table that is on no tab. A customer's billing documents (KNA1-KUNNR, VBRK-KUNRG)
and an account's postings (SKA1-SAKNR, ACDOCA-RACCT) have two names, so they are
not children here.

Every link costs time: each row a child list shows, the engine finds the first
record in the children of the clicked row, and of theirs. A text key made of
digits is found by reading the table, not by its index (src/cli/set_relations.cpp,
"A numeric-looking needle also scans"), and SAP's keys are all digits. So a big
table is a child only where it is the point: the goods receipts of a purchase
order are in its history (EKBE), not a second time from MATDOC.
"""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', '..', 'dottalkpp', 'data', 'systems', 's4style_erp', 'scripts'))
import erp_pages
from s4style_reports import REPORTS
from s4style_schema import ORDER, T

# (module id, caption, [(master, tab caption, editable, [(child, tab caption, field), ...])])
# A menu row opens a screen by its id: a module's is given here, a master tab's is
# its table's name, a child's is master_child. Do not change one once it has shipped.
#
# Editable: master data, and orders with their items. Read-only: deliveries,
# billing, goods movements, supplier invoices, confirmations and the journal. In
# SAP those are posted, and a posted document is reversed, not changed.
MODULES = [
    ('SALES', 'Sales (SD)', [
        ('KNA1', 'Customers', True, [('VBAK', 'Sales orders', 'KUNNR'), ('LIKP', 'Deliveries', 'KUNNR'),
                                     ('KNVV', 'Sales areas', 'KUNNR'), ('KNB1', 'Company code data', 'KUNNR')]),
        ('VBAK', 'Sales orders', True, [('VBAP', 'Items', 'VBELN'), ('VBEP', 'Schedule lines', 'VBELN')]),
        ('LIKP', 'Deliveries', False, [('LIPS', 'Items', 'VBELN')]),
        ('VBRK', 'Billing', False, [('VBRP', 'Items', 'VBELN'), ('ACDOCA', 'Journal lines', 'BELNR')]),
        ('VBFA', 'Document flow', False, []),
        ('KONH', 'Prices', True, [('KONP', 'Items', 'KNUMH')]),
    ]),
    ('PURCHASING', 'Purchasing (MM)', [
        ('LFA1', 'Vendors', True, [('EKKO', 'Purchase orders', 'LIFNR'), ('EINA', 'Info records', 'LIFNR'),
                                   ('RBKP', 'Invoices', 'LIFNR'), ('LFM1', 'Purchasing data', 'LIFNR'),
                                   ('LFB1', 'Company code data', 'LIFNR')]),
        ('EBAN', 'Requisitions', True, []),
        ('EKKO', 'Purchase orders', True, [('EKPO', 'Items', 'EBELN'), ('EKET', 'Schedule lines', 'EBELN'),
                                           ('EKBE', 'History', 'EBELN')]),
        ('RBKP', 'Supplier invoices', False, [('RSEG', 'Items', 'BELNR')]),
        ('EINA', 'Info records', True, [('EINE', 'Conditions', 'INFNR')]),
    ]),
    ('MATERIALS', 'Materials (MM)', [
        ('MARA', 'Materials', True, [('MAKT', 'Descriptions', 'MATNR'), ('MARD', 'Stock', 'MATNR'),
                                     ('MARC', 'Plant data', 'MATNR'), ('MBEW', 'Valuation', 'MATNR'),
                                     ('MATDOC', 'Goods movements', 'MATNR'), ('VBAP', 'Sales order items', 'MATNR'),
                                     ('EKPO', 'Purchase order items', 'MATNR')]),
        ('MATDOC', 'Goods movements', False, []),
    ]),
    ('PRODUCTION', 'Production (PP)', [
        ('AUFK', 'Production orders', True, [('AFPO', 'Items', 'AUFNR'), ('AFKO', 'Dates and quantity', 'AUFNR'),
                                             ('RESB', 'Components', 'AUFNR'), ('AFVC', 'Operations', 'AUFNR'),
                                             ('AFRU', 'Confirmations', 'AUFNR'), ('ACDOCA', 'Journal lines', 'AUFNR')]),
        ('STKO', 'Bills of material', True, [('STPO', 'Items', 'STLNR'), ('MAST', 'Materials', 'STLNR')]),
        ('PLKO', 'Routings', True, [('PLPO', 'Operations', 'PLNNR'), ('MAPL', 'Materials', 'PLNNR')]),
        ('CRHD', 'Work centers', True, [('PLPO', 'Routing operations', 'ARBPL'), ('AFRU', 'Confirmations', 'ARBPL')]),
    ]),
    ('FINANCE', 'Finance (FI/CO)', [
        ('BKPF', 'Journal entries', False, [('ACDOCA', 'Lines', 'BELNR')]),
        ('SKA1', 'G/L accounts', True, [('SKAT', 'Names', 'SAKNR'), ('SKB1', 'Company code data', 'SAKNR')]),
        ('CSKS', 'Cost centers', True, [('CRHD', 'Work centers', 'KOSTL')]),
    ]),
    ('ORG', 'Organization', [
        ('T001', 'Company codes', True, [('T001W', 'Plants', 'BUKRS'), ('TVKO', 'Sales organizations', 'BUKRS')]),
        ('T001W', 'Plants', True, [('T001L', 'Storage locations', 'WERKS'), ('CRHD', 'Work centers', 'WERKS')]),
        ('BUT000', 'Business partners', True, []),
    ]),
]
# Items that can be edited under their own editable header.
EDITABLE_ITEMS = {('VBAK', 'VBAP'), ('EKKO', 'EKPO'), ('STKO', 'STPO'), ('PLKO', 'PLPO'), ('MARA', 'MAKT')}


def check():
    fields = {t: {c[0] for c in T[t]['cols']} for t in ORDER}
    shown, ids = set(), []
    for mid, _cap, tabs in MODULES:
        ids.append(mid)
        for master, _c, _e, children in tabs:
            shown.add(master)
            ids.append(master)
            for child, _t, field in children:
                shown.add(child)
                ids.append(master + '_' + child)
                if field not in fields[master] or field not in fields[child]:
                    raise SystemExit('REFUSED: %s is not a field of both %s and %s' % (field, master, child))
    ids += ['REPORTS'] + [r['id'] for r in REPORTS]
    if set(ORDER) - shown:
        raise SystemExit('REFUSED: tables on no tab: %s' % ', '.join(sorted(set(ORDER) - shown)))
    wrong = [i for i in ids if len(i) > 12 or ids.count(i) != 1]
    if wrong:
        raise SystemExit('REFUSED: screen ids longer than 12 characters or used twice: %s' % ', '.join(wrong))


def links():
    """(parent, child, field), once each."""
    out = []
    for _m, _c, tabs in MODULES:
        for master, _t, _e, children in tabs:
            for child, _cap, field in children:
                if (master, child, field) not in out:
                    out.append((master, child, field))
    return out


def source():
    names = ORDER + [r['name'] for r in REPORTS]
    return "\n".join(sum([["Alias = %s" % n.lower(), "Table = %s.dbf" % n] for n in names], []) +
                     ["Relation = %s -> %s ON %s" % (p.lower(), c.lower(), f) for p, c, f in links()] +
                     ["View = %s AS %s" % (r['name'].lower(), r['sql']) for r in REPORTS])


def main(stem):
    check()
    pages = [erp_pages.Page(mid, cap, [
        erp_pages.Tab(master, '%s (%s)' % (tab, master), master.lower(),
                      [erp_pages.Child(master + '_' + child, '%s (%s)' % (c, child), child.lower(),
                                       (master, child) in EDITABLE_ITEMS)
                       for child, c, _f in children], editable)
        for master, tab, editable, children in tabs]) for mid, cap, tabs in MODULES]
    reports = erp_pages.Page('REPORTS', 'Reports', [
        erp_pages.Report(r['id'], r['caption'], r['name'].lower(), r['name'].lower()) for r in REPORTS])
    return erp_pages.write(stem, 'Pseudo-SAP ERP', 'PSEUDO-SAP ERP APP', source(), pages, reports, rows=(200, 50))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'SAPAPP')
