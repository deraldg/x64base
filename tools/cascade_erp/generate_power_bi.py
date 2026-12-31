#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: generator
# owns: writes the Cascade ERP Power BI Project (model and report as text) from the stored display captions
# project: project.x64base.runtime
# lane: AIF-177
# owner: member.derald
# status: candidate
# entry: python tools/cascade_erp/generate_power_bi.py
# invoked_by: manual
"""Generate the Cascade ERP Power BI Project (owner 2026-12-30: "YOu do the reports").

Writes docs/demos/power_bi_cascade/: Cascade.pbip, Cascade.SemanticModel (TMDL)
and Cascade.Report (PBIR). Power BI Desktop opens Cascade.pbip and reads the
tables through the x64base ODBC driver, read only.

What it reuses, so a reader can predict the output:
  - Column headings and number kinds come from systems/cascade_erp/display/
    (generate_display.py), the same captions the Cascade app shows.
      KEY, COUNT, FLAG -> whole number   MONEY, QTY, PCT -> fixed decimal
      a C(10) field named *_Date -> date  anything else -> text
  - The nine reports are the views of sqlite/schema.sql, worked out here from
    the base tables. The CASCADE_v_* tables are loaded too, hidden, only so the
    Checks page can put both totals side by side.

Power BI rewrites these files when the project is saved. Edit this script and
run it again, or save from Power BI and stop using the script; not both.
"""
import json
import os
import shutil
import uuid

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
DISPLAY = os.path.join(ROOT, 'dottalkpp', 'data', 'systems', 'cascade_erp', 'display')
OUT = os.path.join(ROOT, 'docs', 'demos', 'power_bi_cascade')
DSN = 'x64base_cascade_lmdb'
SCHEMA = 'https://developer.microsoft.com/json-schemas/fabric/'
NS = uuid.UUID('6f0c5f0e-7f0b-4f43-9a55-0d5b3a1c9e77')   # fixed: same ids on every run

BASE = ['Customers', 'Vendors', 'Employees', 'Items', 'Warehouses', 'Stock_Levels',
        'Sales_Orders', 'AR_Invoices', 'AP_Invoices', 'Purchase_Orders', 'PO_Lines',
        'Receiving', 'Work_Orders', 'BOM_Headers', 'BOM_Details', 'GL_Accounts',
        'GL_Journal']
SAVED = ['v_Open_Sales_Orders', 'v_AR_Aging', 'v_AP_Aging', 'v_Available_Stock',
         'v_Reorder_Alert', 'v_Three_Way_Match', 'v_Trial_Balance',
         'v_Work_Order_Status', 'v_BOM_Explosion']

# many side -> one side, on the same-name key unless a pair is given
RELATIONS = [
    ('Sales_Orders', 'Customer_ID', 'Customers', 'Customer_ID'),
    ('Sales_Orders', 'Sales_Rep_ID', 'Employees', 'Employee_ID'),
    ('AR_Invoices', 'Customer_ID', 'Customers', 'Customer_ID'),
    ('AP_Invoices', 'Vendor_ID', 'Vendors', 'Vendor_ID'),
    ('Purchase_Orders', 'Vendor_ID', 'Vendors', 'Vendor_ID'),
    ('PO_Lines', 'PO_ID', 'Purchase_Orders', 'PO_ID'),
    ('Receiving', 'POLine_ID', 'PO_Lines', 'POLine_ID'),
    ('Stock_Levels', 'Item_ID', 'Items', 'Item_ID'),
    ('Stock_Levels', 'Warehouse_ID', 'Warehouses', 'Warehouse_ID'),
    ('Work_Orders', 'Item_ID', 'Items', 'Item_ID'),
    ('Work_Orders', 'SO_ID', 'Sales_Orders', 'SO_ID'),
    ('BOM_Headers', 'Item_ID', 'Items', 'Item_ID'),
    ('BOM_Details', 'BOM_ID', 'BOM_Headers', 'BOM_ID'),
    ('GL_Journal', 'Account_ID', 'GL_Accounts', 'Account_ID'),
]

MONEY, QTY, COUNT = '#,0.00', '#,0.##', '#,0'
OPEN_INV = "KEEPFILTERS('{0}'[Status] IN {{\"OPEN\", \"PARTIAL\"}})"

# table -> [(column, type, format, DAX)]
CALC_COLUMNS = {
    'Employees': [('Employee name', 'string', None,
                   "Employees[First name] & \" \" & Employees[Last name]")],
    'AR Invoices': [('Days past due', 'int64', '0',
                     "INT(TODAY() - 'AR Invoices'[Due date])")],
    'AP Invoices': [('Days past due', 'int64', '0',
                     "INT(TODAY() - 'AP Invoices'[Due date])")],
    'Stock Levels': [
        ('Reorder at', 'decimal', QTY, "RELATED(Items[Reorder point])"),
        ('Needs reorder', 'boolean', None,
         "NOT ISBLANK(RELATED(Items[Reorder point])) && "
         "'Stock Levels'[Qty on hand] - 'Stock Levels'[Qty committed] <= RELATED(Items[Reorder point])")],
    'Purchase Orders': [
        ('Received value', 'decimal', MONEY,
         "VAR po = 'Purchase Orders'[PO ID] RETURN COALESCE(SUMX(FILTER(Receiving, "
         "RELATED('PO Lines'[PO ID]) = po), Receiving[Qty accepted] * RELATED('PO Lines'[Unit price])), 0)"),
        ('Invoice total', 'decimal', MONEY,
         "VAR po = 'Purchase Orders'[PO ID] RETURN COALESCE(SUMX(FILTER('AP Invoices', "
         "'AP Invoices'[PO ID] = po), 'AP Invoices'[Total amount]), 0)"),
        ('Match', 'string', None,
         "IF(ROUND('Purchase Orders'[Total amount], 2) = ROUND('Purchase Orders'[Received value], 2) && "
         "ROUND('Purchase Orders'[Total amount], 2) = ROUND('Purchase Orders'[Invoice total], 2), "
         "\"MATCHED\", \"MISMATCH\")")],
    'BOM Details': [
        ('Component SKU', 'string', None,
         "LOOKUPVALUE(Items[SKU], Items[Item ID], 'BOM Details'[Component item ID])"),
        ('Component', 'string', None,
         "LOOKUPVALUE(Items[Description], Items[Item ID], 'BOM Details'[Component item ID])")],
}

# table -> [(measure, format, DAX)]
MEASURES = {
    'Sales Orders': [
        ('Open order value', MONEY,
         "CALCULATE(SUM('Sales Orders'[Total amount]), "
         "KEEPFILTERS(NOT 'Sales Orders'[Status] IN {\"CLOSED\", \"CANCELLED\"}))"),
        ('Open orders', COUNT,
         "CALCULATE(COUNTROWS('Sales Orders'), "
         "KEEPFILTERS(NOT 'Sales Orders'[Status] IN {\"CLOSED\", \"CANCELLED\"}))")],
    'AR Invoices': [
        ('Customers owe', MONEY,
         "CALCULATE(SUM('AR Invoices'[Total amount]) - SUM('AR Invoices'[Amount paid]), "
         + OPEN_INV.format('AR Invoices') + ")"),
        ('Open customer invoices', COUNT,
         "CALCULATE(COUNTROWS('AR Invoices'), " + OPEN_INV.format('AR Invoices') + ")")],
    'AP Invoices': [
        ('We owe vendors', MONEY,
         "CALCULATE(SUM('AP Invoices'[Total amount]) - SUM('AP Invoices'[Amount paid]), "
         + OPEN_INV.format('AP Invoices') + ")"),
        ('Open vendor invoices', COUNT,
         "CALCULATE(COUNTROWS('AP Invoices'), " + OPEN_INV.format('AP Invoices') + ")")],
    'Stock Levels': [
        ('On hand', QTY, "SUM('Stock Levels'[Qty on hand])"),
        ('Committed', QTY, "SUM('Stock Levels'[Qty committed])"),
        ('On order', QTY, "SUM('Stock Levels'[Qty on order])"),
        ('Available', QTY, "[On hand] - [Committed]"),
        ('Available, reorder due', QTY,
         "CALCULATE([Available], KEEPFILTERS('Stock Levels'[Needs reorder] = TRUE()))"),
        ('Stock lines to reorder', COUNT,
         "CALCULATE(COUNTROWS('Stock Levels'), KEEPFILTERS('Stock Levels'[Needs reorder] = TRUE()))")],
    'Purchase Orders': [
        ('Ordered', MONEY, "SUM('Purchase Orders'[Total amount])"),
        ('Received', MONEY, "SUM('Purchase Orders'[Received value])"),
        ('Invoiced', MONEY, "SUM('Purchase Orders'[Invoice total])"),
        ('Orders not matching', COUNT,
         "CALCULATE(COUNTROWS('Purchase Orders'), KEEPFILTERS('Purchase Orders'[Match] = \"MISMATCH\")) + 0")],
    'Work Orders': [
        ('Units ordered', QTY, "SUM('Work Orders'[Qty ordered])"),
        ('Units completed', QTY, "SUM('Work Orders'[Qty completed])"),
        ('Units scrapped', QTY, "SUM('Work Orders'[Qty scrapped])")],
    'BOM Details': [('Quantity per', QTY, "SUM('BOM Details'[Qty per])")],
    'GL Accounts': [
        ('Total debit', MONEY, "COALESCE(SUM('GL Journal'[Debit]), 0)"),
        ('Total credit', MONEY, "COALESCE(SUM('GL Journal'[Credit]), 0)"),
        ('Net', MONEY, "[Total debit] - [Total credit]")],
    'GL Journal': [('Debits posted', MONEY, "SUM('GL Journal'[Debit])")],
}

# Checks page: report, what is compared, rows here, rows saved, total here, total saved
CHECKS = [
    ('Open sales orders', 'Total amount', '[Open orders]', 'v_Open_Sales_Orders', '[Open order value]', 'Total amount'),
    ('AR aging', 'Balance', '[Open customer invoices]', 'v_AR_Aging', '[Customers owe]', 'Balance'),
    ('AP aging', 'Balance', '[Open vendor invoices]', 'v_AP_Aging', '[We owe vendors]', 'Balance'),
    ('Available stock', 'Available', "COUNTROWS('Stock Levels')", 'v_Available_Stock', '[Available]', 'Available'),
    ('Reorder alert', 'Available', '[Stock lines to reorder]', 'v_Reorder_Alert', '[Available, reorder due]', 'Available'),
    ('Three-way match', 'Received value', "COUNTROWS('Purchase Orders')", 'v_Three_Way_Match', '[Received]', 'Received value'),
    ('Trial balance', 'Debits', "COUNTROWS('GL Accounts')", 'v_Trial_Balance', '[Total debit]', 'Total debit'),
    ('Trial balance', 'Credits', "COUNTROWS('GL Accounts')", 'v_Trial_Balance', '[Total credit]', 'Total credit'),
    ('Work order status', 'Qty ordered', "COUNTROWS('Work Orders')", 'v_Work_Order_Status', '[Units ordered]', 'Qty ordered'),
    ('BOM explosion', 'Qty per', "COUNTROWS('BOM Details')", 'v_BOM_Explosion', '[Quantity per]', 'Qty per'),
]


def gid(*parts):
    return str(uuid.uuid5(NS, '/'.join(parts)))


def q(name):
    return name if name.isidentifier() else "'" + name.replace("'", "''") + "'"


def label(table):
    return ('Saved ' + table[2:] if table.startswith('v_') else table).replace('_', ' ')


def fields(table):
    """(source name, heading, M kind, TMDL type, format) from the stored captions."""
    with open(os.path.join(DISPLAY, f'CASCADE_{table}.display.json'), encoding='utf-8') as f:
        doc = json.load(f)
    out = []
    for x in doc['fields']:
        domain = x['display'].get('domain')
        if domain in ('KEY', 'COUNT', 'FLAG'):
            kind = ('int', 'int64', '0')
        elif x['type'] == 'N':
            kind = ('number', 'decimal', MONEY if domain == 'MONEY' else QTY)
        elif x['name'].endswith('_Date'):
            kind = ('date', 'dateTime', 'yyyy-mm-dd')
        else:
            kind = ('text', 'string', None)
        out.append((x['name'], x['display'].get('caption', x['name'])) + kind)
    return out


def heading(table, source):
    return next(f[1] for f in fields(table) if f[0] == source)


FILES = {}


def put(path, content):
    if not isinstance(content, str):
        content = json.dumps(content, indent=2, ensure_ascii=True) + '\n'
    FILES[path] = content


def column_lines(name, dtype, fmt, extra):
    s = [f'\tcolumn {q(name)}{extra.pop("dax", "")}', f'\t\tdataType: {dtype}']
    if fmt:
        s.append(f'\t\tformatString: {fmt}')
    s += [f'\t\t{k}' if v is None else f'\t\t{k}: {v}' for k, v in extra.items()]
    return s + ['\t\tsummarizeBy: none', '']


def table_tmdl(table):
    name, saved = label(table), table.startswith('v_')
    s = [f'table {q(name)}'] + (['\tisHidden'] if saved else []) + [f'\tlineageTag: {gid(name)}', '']
    for m, fmt, dax in MEASURES.get(name, []) if not saved else []:
        s += [f'\tmeasure {q(m)} = {dax}', f'\t\tformatString: {fmt}', f'\t\tlineageTag: {gid(name, m)}', '']
    cols = fields(table)
    for i, (src, cap, _, dtype, fmt) in enumerate(cols):
        extra = {}
        if i == 0 and not saved:
            extra['isKey'] = None
        if src.endswith('_ID') or src == 'Approved_By':
            extra['isHidden'] = None
        extra['lineageTag'] = gid(name, cap)
        extra['sourceColumn'] = src
        s += column_lines(cap, dtype, fmt, extra)
    for cap, dtype, fmt, dax in CALC_COLUMNS.get(name, []) if not saved else []:
        s += column_lines(cap, dtype, fmt, {'dax': ' = ' + dax, 'lineageTag': gid(name, cap)})
    spec = ', '.join('{"%s", "%s"}' % (c[0], c[2]) for c in cols)
    s += [f'\tpartition {q(name)} = m', '\t\tmode: import', '\t\tsource =', '\t\t\t\tlet',
          f'\t\t\t\t    Rows = CascadeTable("CASCADE_{table}", {{{spec}}})',
          '\t\t\t\tin', '\t\t\t\t    Rows', '']
    put(f'Cascade.SemanticModel/definition/tables/{name}.tmdl', '\n'.join(s))


def checks_tmdl():
    rows = []
    for rep, what, n1, saved, t1, col in CHECKS:
        s = label(saved)
        rows.append(f'ROW("Report", "{rep}", "Compared", "{what}", "Rows here", {n1}, "Rows saved", '
                    f"COUNTROWS('{s}'), \"Total here\", CURRENCY({t1}), \"Total saved\", CURRENCY(SUM('{s}'[{col}])))")
    s = ['table Checks', f'\tlineageTag: {gid("Checks")}', '']
    for cap, dtype, fmt in [('Report', 'string', None), ('Compared', 'string', None),
                            ('Rows here', 'int64', '0'), ('Rows saved', 'int64', '0'),
                            ('Total here', 'decimal', MONEY), ('Total saved', 'decimal', MONEY),
                            ('Result', 'string', None)]:
        s += column_lines(cap, dtype, fmt, {'lineageTag': gid('Checks', cap), 'isNameInferred': None,
                                            'sourceColumn': f'[{cap}]'})
    s += ['\tpartition Checks = calculated', '\t\tmode: import', '\t\tsource =',
          '\t\t\t\tADDCOLUMNS(', '\t\t\t\t    UNION(']
    s += ['\t\t\t\t        ' + r + (',' if i < len(rows) - 1 else '') for i, r in enumerate(rows)]
    s += ['\t\t\t\t    ),', '\t\t\t\t    "Result", IF([Rows here] = [Rows saved] && [Total here] = [Total saved], '
          '"Same", "DIFFERENT")', '\t\t\t\t)', '']
    put('Cascade.SemanticModel/definition/tables/Checks.tmdl', '\n'.join(s))


EXPRESSIONS = f'''expression DSN = "{DSN}" meta [IsParameterQuery=true, Type="Text", IsParameterQueryRequired=true]
	lineageTag: {gid('DSN')}

expression CascadeTable =
		(tableName as text, spec as list) as table =>
		let
		    Source = Odbc.DataSource("dsn=" & DSN, [HierarchicalNavigation = false]),
		    Data = Table.SelectRows(Source, each [Name] = tableName){{0}}[Data],
		    Kept = Table.SelectColumns(Data, List.Transform(spec, each _{{0}})),
		    Clean = (v) => if v = null or (v is text and Text.Trim(v) = "") then null else if v is text then Text.Trim(v) else v,
		    AsInt = (v) => Int64.From(Clean(v)),
		    AsNumber = (v) => Currency.From(Clean(v)),
		    AsDate = (v) => let c = Clean(v) in if c is text then Date.FromText(c, [Format = "yyyy-MM-dd", Culture = "en-US"]) else Date.From(c),
		    Rule = (kind as text) => if kind = "int" then {{AsInt, Int64.Type}} else if kind = "number" then {{AsNumber, Currency.Type}} else if kind = "date" then {{AsDate, type date}} else {{Clean, type text}},
		    Typed = Table.TransformColumns(Kept, List.Transform(spec, each {{_{{0}}}} & Rule(_{{1}})))
		in
		    Typed
	lineageTag: {gid('CascadeTable')}
'''


def model():
    names = [label(t) for t in BASE] + ['Checks'] + [label(t) for t in SAVED]
    put('Cascade.SemanticModel/definition.pbism',
        {'$schema': SCHEMA + 'item/semanticModel/definitionProperties/1.0.0/schema.json',
         'version': '4.2', 'settings': {}})
    put('Cascade.SemanticModel/definition/database.tmdl', 'database\n\tcompatibilityLevel: 1600\n')
    put('Cascade.SemanticModel/definition/model.tmdl', '\n'.join(
        ['model Model', '\tculture: en-US', '\tdefaultPowerBIDataSourceVersion: powerBI_V3',
         '\tsourceQueryCulture: en-US', '\tdataAccessOptions', '\t\tlegacyRedirects',
         '\t\treturnErrorValuesAsNull', '', '\tannotation __PBI_TimeIntelligenceEnabled = 0', '']
        + [f'ref table {q(n)}' for n in names] + ['']))
    put('Cascade.SemanticModel/definition/expressions.tmdl', EXPRESSIONS)
    s = []
    for a, ac, b, bc in RELATIONS:
        s += [f'relationship {gid(a, ac, b)}', f'\tfromColumn: {q(label(a))}.{q(heading(a, ac))}',
              f'\ttoColumn: {q(label(b))}.{q(heading(b, bc))}', '']
    put('Cascade.SemanticModel/definition/relationships.tmdl', '\n'.join(s))
    for t in BASE + SAVED:
        table_tmdl(t)
    checks_tmdl()


# ---------------------------------------------------------------- report

BLUE, ORANGE, AQUA = '#257de0', '#f47230', '#00b894'
THEME = {
    'name': 'Cascade', 'dataColors': [BLUE, ORANGE, AQUA, '#f2a600', '#ee7fac', '#008a17', '#6a4ce2', '#ec4647'],
    'background': '#ffffff', 'foreground': '#191919', 'tableAccent': BLUE,
    'visualStyles': {
        '*': {'*': {
            'background': [{'show': True, 'color': {'solid': {'color': '#ffffff'}}, 'transparency': 0}],
            'border': [{'show': True, 'color': {'solid': {'color': '#e7e7e7'}}, 'radius': 6}],
            'title': [{'show': True, 'fontSize': 12, 'bold': True, 'fontColor': {'solid': {'color': '#191919'}}}]}},
        'page': {'*': {'background': [{'color': {'solid': {'color': '#f9f9f9'}}, 'transparency': 0}]}}}}


def lit(v):
    if isinstance(v, bool):
        v = 'true' if v else 'false'
    elif isinstance(v, (int, float)):
        v = f'{v}D'
    else:
        v = "'" + v.replace("'", "''") + "'"
    return {'expr': {'Literal': {'Value': v}}}


def is_measure(table, name):
    return any(m[0] == name for m in MEASURES.get(table, []))


def proj(ref, shown=None):
    table, name = ref
    kind = 'Measure' if is_measure(table, name) else 'Column'
    p = {'field': {kind: {'Expression': {'SourceRef': {'Entity': table}}, 'Property': name}},
         'queryRef': f'{table}.{name}', 'nativeQueryRef': shown or name}
    if shown and shown != name:
        p['displayName'] = shown
    return p


def visual(page, key, vtype, box, title, roles, objects=None, sort=None):
    x, y, w, h = box
    query = {'queryState': {r: {'projections': [proj(*p) if isinstance(p[0], tuple) else proj(p) for p in ps]}
                            for r, ps in roles.items()}}
    if sort:
        query['sortDefinition'] = {'sort': [{'field': proj(sort[0])['field'], 'direction': sort[1]}]}
    v = {'visualType': vtype, 'query': query, 'drillFilterOtherVisuals': True}
    if objects:
        v['objects'] = objects
    v['visualContainerObjects'] = {'title': [{'properties': {'show': lit(bool(title)), **({'text': lit(title)} if title else {})}}]}
    emit(page, key, box, v)


def emit(page, key, box, v):
    x, y, w, h = box
    order = len([p for p in FILES if p.startswith(f'Cascade.Report/definition/pages/{page}/visuals/')])
    put(f'Cascade.Report/definition/pages/{page}/visuals/{key}/visual.json',
        {'$schema': SCHEMA + 'item/report/definition/visualContainer/2.8.0/schema.json', 'name': key,
         'position': {'x': x, 'y': y, 'z': order * 1000, 'height': h, 'width': w, 'tabOrder': order * 1000},
         'visual': v})


def heading_text(page, title, sub):
    runs = lambda t, size, color, bold: {'textRuns': [{'value': t, 'textStyle': dict(
        {'fontSize': size, 'color': color}, **({'fontWeight': 'bold'} if bold else {}))}]}
    emit(page, 'heading', (24, 12, 1232, 68), {
        'visualType': 'textbox',
        'objects': {'general': [{'properties': {'paragraphs': [
            runs(title, '18pt', '#191919', True), runs(sub, '10pt', '#666666', False)]}}]},
        'visualContainerObjects': {k: [{'properties': {'show': lit(False)}}] for k in ('title', 'background', 'border')}})


def card(page, key, box, ref, title):
    visual(page, key, 'card', box, title, {'Values': [ref]}, {
        'categoryLabels': [{'properties': {'show': lit(False)}}],
        'labels': [{'properties': {'fontSize': lit(22), 'labelDisplayUnits': lit(1)}}]})


def bars(page, key, box, title, cat, values, vtype='clusteredBarChart', sort=None):
    none = [{'properties': {'showAxisTitle': lit(False)}}]
    visual(page, key, vtype, box, title, {'Category': [cat], 'Y': values}, {
        'labels': [{'properties': {'show': lit(True), 'labelDisplayUnits': lit(1)}}],
        'legend': [{'properties': {'show': lit(len(values) > 1), 'position': lit('Top')}}],
        'categoryAxis': none,
        'valueAxis': [{'properties': {'showAxisTitle': lit(False), 'labelDisplayUnits': lit(1)}}]},
        sort or ((values[0][0] if isinstance(values[0][0], tuple) else values[0]), 'Descending'))


def grid(page, key, box, title, cols, sort, totals=True):
    visual(page, key, 'tableEx', box, title, {'Values': cols},
           {'total': [{'properties': {'totals': lit(totals)}}]}, (sort, 'Ascending'))


def slicer(page, key, box, title, ref):
    visual(page, key, 'slicer', box, title, {'Values': [ref]}, {
        'data': [{'properties': {'mode': lit('Dropdown')}}],
        'header': [{'properties': {'show': lit(False)}}]})


PAGES = []


def page(key, name, title, sub):
    PAGES.append(key)
    put(f'Cascade.Report/definition/pages/{key}/page.json',
        {'$schema': SCHEMA + 'item/report/definition/page/2.1.0/schema.json', 'name': key,
         'displayName': name, 'displayOption': 'FitToPage', 'height': 720, 'width': 1280})
    heading_text(key, title, sub)
    return key


def report():
    SO, AR, AP, ST = 'Sales Orders', 'AR Invoices', 'AP Invoices', 'Stock Levels'
    PO, WO, GA, GJ, BD = 'Purchase Orders', 'Work Orders', 'GL Accounts', 'GL Journal', 'BOM Details'
    live = 'Read from the x64base tables over ODBC at the last Refresh.'

    p = page('overview', 'Overview', 'Cascade Precision Mfg', live)
    tiles = [((SO, 'Open order value'), 'Open sales orders ($)'), ((AR, 'Customers owe'), 'Customers owe us ($)'),
             ((AP, 'We owe vendors'), 'We owe vendors ($)'), ((ST, 'Stock lines to reorder'), 'Stock lines to reorder'),
             ((PO, 'Orders not matching'), 'Purchase orders not matching'), ((GA, 'Net'), 'Debits minus credits ($)')]
    for i, (ref, t) in enumerate(tiles):
        card(p, f'tile{i + 1}', (24 + i * 207, 92, 195, 110), ref, t)
    bars(p, 'orders', (24, 218, 400, 480), 'Open orders by customer ($)', ('Customers', 'Customer'), [(SO, 'Open order value')])
    bars(p, 'owed_us', (440, 218, 400, 480), 'What customers owe ($)', ('Customers', 'Customer'), [(AR, 'Customers owe')])
    bars(p, 'we_owe', (856, 218, 400, 480), 'What we owe vendors ($)', ('Vendors', 'Vendor'), [(AP, 'We owe vendors')])

    p = page('sales', 'Sales', 'Sales and receivables', 'Open sales orders, and unpaid customer invoices. Days past due count to the day of the last Refresh.')
    slicer(p, 'customer', (24, 92, 300, 70), 'Customer', ('Customers', 'Customer'))
    card(p, 'open_value', (340, 92, 220, 110), (SO, 'Open order value'), 'Open sales orders ($)')
    card(p, 'owed', (576, 92, 220, 110), (AR, 'Customers owe'), 'Customers owe us ($)')
    grid(p, 'orders', (24, 218, 1232, 230), 'Open sales orders', [
        (SO, 'SO number'), (SO, 'Order date'), (SO, 'Required date'), (SO, 'Status'), ('Customers', 'Customer code'),
        ('Customers', 'Customer'), (('Employees', 'Employee name'), 'Sales rep'),
        ((SO, 'Open order value'), 'Order total')], (SO, 'SO number'))
    grid(p, 'aging', (24, 464, 1232, 234), 'AR aging: unpaid customer invoices', [
        (AR, 'Invoice number'), ('Customers', 'Customer code'), ('Customers', 'Customer'), (AR, 'Invoice date'),
        (AR, 'Due date'), (AR, 'Days past due'), (AR, 'Status'), ((AR, 'Customers owe'), 'Balance')],
        (AR, 'Invoice number'))

    p = page('purchasing', 'Purchasing', 'Purchasing and payables', 'Unpaid vendor invoices, and the three-way match: ordered, received and invoiced should be equal.')
    slicer(p, 'vendor', (24, 92, 300, 70), 'Vendor', ('Vendors', 'Vendor'))
    card(p, 'owed', (340, 92, 220, 110), (AP, 'We owe vendors'), 'We owe vendors ($)')
    card(p, 'mismatch', (576, 92, 220, 110), (PO, 'Orders not matching'), 'Purchase orders not matching')
    three = [(PO, 'Ordered'), (PO, 'Received'), (PO, 'Invoiced')]
    grid(p, 'match', (24, 218, 700, 250), 'Three-way match', [(PO, 'PO number'), ('Vendors', 'Vendor')] + three + [(PO, 'Match')], (PO, 'PO number'))
    bars(p, 'match_chart', (740, 92, 516, 376), 'Ordered, received and invoiced by purchase order ($)', (PO, 'PO number'), three,
         'clusteredColumnChart', ((PO, 'PO number'), 'Ascending'))
    grid(p, 'aging', (24, 484, 1232, 214), 'AP aging: unpaid vendor invoices', [
        (AP, 'Invoice number'), ('Vendors', 'Vendor code'), ('Vendors', 'Vendor'), (AP, 'Invoice date'),
        (AP, 'Due date'), (AP, 'Days past due'), (AP, 'Status'), ((AP, 'We owe vendors'), 'Balance')],
        (AP, 'Invoice number'))

    p = page('inventory', 'Inventory', 'Inventory', 'Available is on hand minus committed. A line needs reordering when available is at or below the reorder point.')
    slicer(p, 'warehouse', (24, 92, 300, 70), 'Warehouse', ('Warehouses', 'Warehouse name'))
    slicer(p, 'item_type', (340, 92, 300, 70), 'Item type', ('Items', 'Item type'))
    card(p, 'to_reorder', (1036, 84, 220, 90), (ST, 'Stock lines to reorder'), 'Stock lines to reorder')
    grid(p, 'stock', (24, 186, 716, 512), 'Available stock', [
        ('Items', 'SKU'), ('Items', 'Description'), ('Warehouses', 'Warehouse code'), (ST, 'Bin location'),
        (ST, 'On hand'), (ST, 'Committed'), (ST, 'On order'), (ST, 'Available')], ('Items', 'SKU'))
    grid(p, 'alerts', (756, 186, 500, 512), 'Reorder alert', [
        ('Items', 'SKU'), ('Warehouses', 'Warehouse code'), ((ST, 'Available, reorder due'), 'Available'),
        ((ST, 'Reorder at'), 'Reorder point'), ('Items', 'Reorder qty')], ('Items', 'SKU'), False)

    p = page('production', 'Production', 'Production', 'Work orders and what goes into each product.')
    grid(p, 'orders', (24, 92, 800, 260), 'Work order status', [
        (WO, 'WO number'), ('Items', 'SKU'), (WO, 'Status'), (WO, 'Start date'), (WO, 'Due date'), (SO, 'SO number'),
        (WO, 'Units ordered'), (WO, 'Units completed'), (WO, 'Units scrapped')], (WO, 'WO number'))
    bars(p, 'progress', (840, 92, 416, 606), 'Units ordered and completed', (WO, 'WO number'),
         [(WO, 'Units ordered'), (WO, 'Units completed')], sort=((WO, 'WO number'), 'Ascending'))
    grid(p, 'bom', (24, 368, 800, 330), 'Bills of material', [
        ('BOM Headers', 'BOM name'), ('BOM Headers', 'Revision'), (BD, 'Sequence'), (BD, 'Component SKU'),
        (BD, 'Component'), (BD, 'Quantity per'), (BD, 'UOM'), (BD, 'Scrap %')], ('BOM Headers', 'BOM name'), False)

    p = page('finance', 'Finance', 'Finance', 'Trial balance from the general ledger journal. Debits and credits should be equal.')
    slicer(p, 'type', (24, 92, 300, 70), 'Account type', (GA, 'Account type'))
    for i, (m, t) in enumerate([('Total debit', 'Debits ($)'), ('Total credit', 'Credits ($)'), ('Net', 'Debits minus credits ($)')]):
        card(p, f'tile{i + 1}', (340 + i * 236, 92, 220, 110), (GA, m), t)
    grid(p, 'trial', (24, 218, 800, 480), 'Trial balance', [
        (GA, 'Account code'), (GA, 'Account name'), (GA, 'Account type'), (GA, 'Normal balance'),
        (GA, 'Total debit'), (GA, 'Total credit'), (GA, 'Net')], (GA, 'Account code'))
    bars(p, 'modules', (840, 218, 416, 480), 'Journal debits by source module ($)', (GJ, 'Source module'), [(GJ, 'Debits posted')])

    p = page('checks', 'Checks', 'Checks', "Totals worked out here beside the totals in Cascade's own saved report tables (CASCADE_v_*). "
             'DIFFERENT means the tables changed after those copies were saved.')
    grid(p, 'checks', (24, 92, 1232, 420), 'This report against the saved copies',
         [('Checks', c) for c in ('Report', 'Compared', 'Rows here', 'Rows saved', 'Total here', 'Total saved', 'Result')],
         ('Checks', 'Report'), False)

    put('Cascade.Report/definition/pages/pages.json',
        {'$schema': SCHEMA + 'item/report/definition/pagesMetadata/1.0.0/schema.json',
         'pageOrder': PAGES, 'activePageName': PAGES[0]})
    put('Cascade.Report/definition/version.json',
        {'$schema': SCHEMA + 'item/report/definition/versionMetadata/1.0.0/schema.json', 'version': '2.0.0'})
    put('Cascade.Report/definition/report.json',
        {'$schema': SCHEMA + 'item/report/definition/report/3.0.0/schema.json',
         'themeCollection': {'customTheme': {'name': 'Cascade.json', 'type': 'RegisteredResources',
                                             'reportVersionAtImport': {'visual': '2.1.0', 'report': '3.0.0', 'page': '2.0.0'}}},
         'resourcePackages': [{'name': 'RegisteredResources', 'type': 'RegisteredResources',
                               'items': [{'name': 'Cascade.json', 'path': 'Cascade.json', 'type': 'CustomTheme'}]}]})
    put('Cascade.Report/StaticResources/RegisteredResources/Cascade.json', THEME)
    put('Cascade.Report/definition.pbir',
        {'$schema': SCHEMA + 'item/report/definitionProperties/2.0.0/schema.json', 'version': '4.0',
         'datasetReference': {'byPath': {'path': '../Cascade.SemanticModel'}}})


def main():
    model()
    report()
    for kind in ('Report', 'SemanticModel'):
        put(f'Cascade.{kind}/.platform',
            {'$schema': SCHEMA + 'gitIntegration/platformProperties/2.0.0/schema.json',
             'metadata': {'type': kind, 'displayName': 'Cascade'},
             'config': {'version': '2.0', 'logicalId': gid(kind)}})
    put('Cascade.pbip', {'$schema': SCHEMA + 'pbip/pbipProperties/1.0.0/schema.json', 'version': '1.0',
                         'artifacts': [{'report': {'path': 'Cascade.Report'}}],
                         'settings': {'enableAutoRecovery': True}})
    put('.gitignore', '**/.pbi/localSettings.json\n**/.pbi/cache.abf\n')
    for sub in ('Cascade.Report/definition', 'Cascade.SemanticModel/definition'):
        shutil.rmtree(os.path.join(OUT, sub), ignore_errors=True)   # generated folders only
    for path, content in FILES.items():
        full = os.path.join(OUT, *path.split('/'))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        with open(full, 'w', encoding='utf-8', newline='\n') as f:
            f.write(content)
    print(f'{len(FILES)} files, {len(PAGES)} pages -> {OUT}')


if __name__ == '__main__':
    main()
