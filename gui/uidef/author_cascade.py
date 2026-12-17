#!/usr/bin/env python3
"""Author CASCADEAPP: a rough-out sales app over Cascade ERP. AIF-120 + AIF-201.

Owner 2026-12-16: "can we rough out a sample app over our db?" ... "rough it out
over cascade erp" ... captions "on Cascade itself" ... "and the views".

The document describes WHAT the app shows, in the UIDEF vocabulary the house
already has (contract AIF120_DESIGN_TABLE_CONTRACT_V1.md): one form, a pageset of
five pages, each page a data frame (grid / detail / tree / statusbar) bound to
Cascade tables and views through the DOC record's SOURCE. Nothing here says
how wide a column is or what it is called: captions, formats and widths are the
DATABASE's, stored by systems/cascade_erp/scripts/cascade_erp_display.dts and
read through DESCRIBE (AIF-201). Read-only, as contract 4b(b) requires.

Aliases are the table names: the sample host opens each area under its file's
name, so a relation between short aliases ("customers -> orders") found no open
area (measured 2026-12-16: "REL: add failed (parent/child not open)").

Every grid binds `alias.*`: BINDING is C(64) in the design table (contract
section 3), and a column list of Cascade's long field names passes 64 bytes and
was cut without a word (measured 2026-12-16: a six-column list showed four).
Which columns show is the database's call (the stored `hidden` hint), not this
document's.

Pages:
  Customers     the customer list
  Sales orders  order headers; the order's lines underneath (relation)
  Items         the item master
  Open orders   view CASCADE_v_Open_Sales_Orders
  AR aging      view CASCADE_v_AR_Aging
"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import uidef

SOURCE = "\n".join([
    "Alias = cascade_customers",
    "Table = CASCADE_Customers.dbf",
    "Alias = cascade_sales_orders",
    "Table = CASCADE_Sales_Orders.dbf",
    "Alias = cascade_so_lines",
    "Table = CASCADE_SO_Lines.dbf",
    "Alias = cascade_items",
    "Table = CASCADE_Items.dbf",
    "Alias = cascade_v_open_sales_orders",
    "Table = CASCADE_v_Open_Sales_Orders.dbf",
    "Alias = cascade_v_ar_aging",
    "Table = CASCADE_v_AR_Aging.dbf",
    "Relation = cascade_customers -> cascade_sales_orders ON Customer_ID",
    "Relation = cascade_sales_orders -> cascade_so_lines ON SO_ID",
])


def main(stem):
    out = [{'RECKIND': 'DOC', 'OBJID': 'DOC', 'PROVENANCE': 'authored',
            'SOURCE': SOURCE,
            'PROPS': uidef.props([('SourceFile', '"CASCADE SALES APP"')])}]

    def obj(oid, parent, kind, ordinal, flow='', binding='', pairs=(), origin=()):
        out.append({'RECKIND': 'OBJ', 'OBJID': oid, 'PARENT': parent, 'KIND': kind,
                    'ORDINAL': ordinal, 'FLOW': flow, 'BINDING': binding,
                    'PROVENANCE': 'authored', 'PROPS': uidef.props(list(pairs))})
        if origin:
            out[-1]['ORIGIN'] = uidef.props(list(origin))

    ro = ('ReadOnly', '.T.')
    obj('F1', '', 'form', 1, flow='column',
        pairs=[('Caption', '"Cascade Precision Mfg -- Sales"')],
        origin=[('ORIGIN_WIDTH', '1180'), ('ORIGIN_HEIGHT', '680'), ('ORIGIN_SCALE', 'px')])
    obj('PS', 'F1', 'pageset', 1, pairs=[('Weight', '1'), ('Fill', '.T.')])

    # Customers: the list. (A one-record `detail` is a placeholder in the stream
    # generator today, so the rough-out leaves it out.)
    obj('P1', 'PS', 'page', 1, flow='column', pairs=[('Caption', '"Customers"')])
    obj('G11', 'P1', 'grid', 1,
        binding='cascade_customers.*',
        pairs=[('Caption', '"Customers"'), ('RowLimit', '50'), ('Order', '"physical"'), ro,
               ('Weight', '1'), ('Fill', '.T.')])

    # Sales orders: header grid, then the order's lines through the relation.
    obj('P2', 'PS', 'page', 2, flow='column', pairs=[('Caption', '"Sales orders"')])
    obj('G21', 'P2', 'grid', 1,
        binding='cascade_sales_orders.*',
        pairs=[('Caption', '"Orders"'), ('RowLimit', '50'), ('Order', '"physical"'), ro,
               ('Weight', '1'), ('Fill', '.T.')])
    obj('G22', 'P2', 'grid', 2,
        binding='cascade_so_lines.*',
        pairs=[('Caption', '"Order lines"'), ('RowLimit', '50'), ('Order', '"physical"'), ro,
               ('Weight', '1'), ('Fill', '.T.')])

    # Items: the item master.
    obj('P3', 'PS', 'page', 3, flow='column', pairs=[('Caption', '"Items"')])
    obj('G31', 'P3', 'grid', 1,
        binding='cascade_items.*',
        pairs=[('Caption', '"Items"'), ('RowLimit', '100'), ('Order', '"physical"'), ro,
               ('Weight', '1'), ('Fill', '.T.')])

    # The two views.
    obj('P4', 'PS', 'page', 4, flow='column', pairs=[('Caption', '"Open orders"')])
    obj('G41', 'P4', 'grid', 1, binding='cascade_v_open_sales_orders.*',
        pairs=[('Caption', '"Open sales orders"'), ('RowLimit', '100'), ('Order', '"physical"'),
               ro, ('Weight', '1'), ('Fill', '.T.')])
    obj('P5', 'PS', 'page', 5, flow='column', pairs=[('Caption', '"AR aging"')])
    obj('G51', 'P5', 'grid', 1, binding='cascade_v_ar_aging.*',
        pairs=[('Caption', '"Receivables aging"'), ('RowLimit', '100'), ('Order', '"physical"'),
               ro, ('Weight', '1'), ('Fill', '.T.')])

    obj('B1', 'F1', 'statusbar', 2, pairs=[('Shows', '"rows limit order root recno status"')])

    nrec, rlen, hlen = uidef.write(stem + '.DBF', stem + '.FPT', out)
    print("%s.DBF records=%d rlen=%d hlen=%d" % (stem, nrec, rlen, hlen))
    print("  conformance findings:", uidef.validate(out) or "none")
    return out


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'CASCADEAPP')
