#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: generator
# owns: the page layout the ERP sample apps share: modules, master tabs, child tabs, reports
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
"""One layout for the ERP sample apps (author_cascade.py, author_sap.py).

A form holds a pageset with one page for each module; a module holds a pageset
with one tab for each master table; a tab is the master's grid with its children
as tabs below it. The last page is the reports. An author script says WHICH
tables, ids and captions; this file says how they are laid out. It was the body
of author_cascade.main() until the second app needed it, and the Cascade
document it writes is byte for byte the one written before.
"""
from collections import namedtuple

import uidef

Page = namedtuple('Page', 'id caption tabs')
# note: a line above the master's list; '' = none. buttons: (input form, caption, what it does), above the list too.
# share: how the height is shared between the list and the lists below it. view: as in Report.
Tab = namedtuple('Tab', 'id caption alias children editable note buttons share view', defaults=('', (), (3, 2), ''))
Child = namedtuple('Child', 'id caption alias editable view', defaults=(False, ''))
# view: the SOURCE View line the grid runs; '' = the rows saved in the table.
Report = namedtuple('Report', 'id caption alias view')


# rows: how many a master list and a child list read (the house's cap is 200).
def write(stem, title, source_file, source, pages, reports, rows=(100, 50)):
    out = [{'RECKIND': 'DOC', 'OBJID': 'DOC', 'PROVENANCE': 'authored',
            'SOURCE': source,
            'PROPS': uidef.props([('SourceFile', '"%s"' % source_file)])}]

    def obj(oid, parent, kind, ordinal, flow='', binding='', pairs=(), origin=()):
        out.append({'RECKIND': 'OBJ', 'OBJID': oid, 'PARENT': parent, 'KIND': kind,
                    'ORDINAL': ordinal, 'FLOW': flow, 'BINDING': binding,
                    'PROVENANCE': 'authored', 'PROPS': uidef.props(list(pairs))})
        if origin:
            out[-1]['ORIGIN'] = uidef.props(list(origin))

    def grid(oid, parent, ordinal, alias, caption, limit, weight, editable=False, view='', fit=False):
        obj(oid, parent, 'grid', ordinal, binding='%s.*' % alias,
            pairs=[('Caption', '"%s"' % caption), ('RowLimit', str(limit)),
                   ('Order', '"physical"'),
                   ('ReadOnly', '.F.' if editable else '.T.'),
                   ('Weight', str(weight)), ('Fill', '.T.')] +
                  ([('View', '"%s"' % view)] if view else []) +
                  ([('Fit', '.T.')] if fit else []))

    obj('F1', '', 'form', 1, flow='column', pairs=[('Caption', '"%s"' % title)],
        origin=[('ORIGIN_WIDTH', '1280'), ('ORIGIN_HEIGHT', '760'), ('ORIGIN_SCALE', 'px')])
    obj('PS', 'F1', 'pageset', 1, pairs=[('Weight', '1'), ('Fill', '.T.')])

    for m, page in enumerate(pages, 1):
        mp = 'M%d' % m
        obj(page.id, 'PS', 'page', m, flow='column', pairs=[('Caption', '"%s"' % page.caption)])
        obj(mp + 'S', page.id, 'pageset', 1, pairs=[('Weight', '1'), ('Fill', '.T.')])
        for t, tab in enumerate(page.tabs, 1):
            tp = '%sT%d' % (mp, t)
            obj(tab.id, mp + 'S', 'page', t, flow='column', pairs=[('Caption', '"%s"' % tab.caption)])
            if tab.note:
                obj(tp + 'L', tab.id, 'label', 1, pairs=[('Caption', '"%s"' % tab.note)])
            if tab.buttons:
                obj(tp + 'B', tab.id, 'panel', 1 + bool(tab.note), flow='row')
                for k, (form, says, does) in enumerate(tab.buttons, 1):
                    obj('%sB%d' % (tp, k), tp + 'B', 'button', k, pairs=[
                        ('Caption', '"%s"' % says), ('Action', 'work.form'), ('Target', form), ('Message', '"%s"' % does)])
            above = bool(tab.note) + bool(tab.buttons)
            grid(tp + 'G0', tab.id, 1 + above, tab.alias, tab.caption, rows[0], tab.share[0], editable=tab.editable, view=tab.view, fit=bool(tab.view))
            # Children as tabs below the master (a wxListCtrl sizes to its
            # columns, so three side by side overlapped -- measured 2026-12-17).
            # The generator's drill scope is page ancestry, so a child on a
            # sub-tab still follows the master's clicked row.
            if tab.children:
                obj(tp + 'C', tab.id, 'pageset', 2 + above, pairs=[('Weight', str(tab.share[1])), ('Fill', '.T.')])
                for k, c in enumerate(tab.children, 1):
                    obj(c.id, tp + 'C', 'page', k, flow='column', pairs=[('Caption', '"%s"' % c.caption)])
                    grid('%sG%d' % (tp, k), c.id, 1, c.alias, c.caption, rows[1], 1, editable=c.editable, view=c.view, fit=bool(c.view))

    rp = 'M%d' % (len(pages) + 1)
    obj(reports.id, 'PS', 'page', len(pages) + 1, flow='column', pairs=[('Caption', '"%s"' % reports.caption)])
    obj(rp + 'S', reports.id, 'pageset', 1, pairs=[('Weight', '1'), ('Fill', '.T.')])
    for t, r in enumerate(reports.tabs, 1):
        tp = '%sT%d' % (rp, t)
        obj(r.id, rp + 'S', 'page', t, flow='column', pairs=[
            ('Caption', '"%s%s"' % (r.caption, '' if r.view else ' (saved copy)'))])
        if not r.view:
            obj(tp + 'L', r.id, 'label', 1, pairs=[
                ('Caption', '"Saved copy, made when the database was built. Your changes do not show here."')])
        grid(tp + 'G0', r.id, 2, r.alias, r.caption, 200, 1, view=r.view)

    obj('B1', 'F1', 'statusbar', 2, pairs=[('Shows', '"rows limit order root recno status"')])

    nrec, rlen, hlen = uidef.write(stem + '.DBF', stem + '.FPT', out)
    print("%s.DBF records=%d rlen=%d hlen=%d" % (stem, nrec, rlen, hlen))
    print("  conformance findings:", uidef.validate(out) or "none")
    return out
