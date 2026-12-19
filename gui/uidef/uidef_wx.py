#!/usr/bin/env python3
"""A FOURTH backend: generate wx C++ from a UIDEF table. AIF-120, R40.

The three backends so far are Python and interpreted. `src/gui/wx/` in this tree is
C++, and the closeout has named wx as the top of the queue since R34 for a reason:
it is the only candidate that tests a **compiled** target and wx's **sizer** model,
which is a third geometry engine again -- box sizers and a grid-bag sizer, not
`place`/`pack` and not flowed boxes.

This emits C++, and the C++ is compiled and run. A generator whose output is never
built is a text formatter.
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
# R87. Was `from read_vfp_binary import Dbf`, which resolved to the GITIGNORED
# working copy in this directory. `_vfp` loads the TRACKED tools/vfp reader by
# absolute path, so a clean clone works and the ignored copy cannot shadow it.
from _vfp import Dbf
from uidef import doc_source, doc_alias_tables

KINDS_RENDERED = frozenset((
    'form', 'label', 'text', 'button', 'check', 'radio', 'list', 'combo',
    'panel', 'page', 'group', 'pageset', 'splitter', 'menu',
    # R66. wx has a native control for each: wxListCtrl in report mode is the grid,
    # wxTreeCtrl the tree, and a frame owns its own status bar.
    'grid', 'tree', 'detail', 'summary', 'statusbar',
))
FRAME_KINDS = frozenset(('grid', 'tree', 'detail', 'summary', 'statusbar'))
FLOWS_SUPPORTED = frozenset(('row', 'column', 'grid', 'free'))
DISPATCH_SUPPORTED = frozenset(('ui', 'worker', 'host'))
# wx gives a wxTextCtrl these natively, and has no Find.
CAPABILITIES = ('edit.cut', 'edit.copy', 'edit.paste', 'edit.undo', 'edit.redo',
                'edit.select_all')

CONTENT_SIZED = {'label', 'button', 'check', 'radio', 'group', 'page', 'form'}


def parse_props(txt):
    out = {}
    for line in (txt or '').replace('\r\n', '\n').split('\n'):
        if ' = ' in line:
            k, v = line.split(' = ', 1)
            out[k.strip().lower()] = v.strip().strip('"')
    return out


FALSEY = ('false', '.f.', 'f', '0', 'no', 'off')


def weight_of(pr):
    """R79. `Weight` on a child: how much of the FLOW axis it takes. 0 = fixed."""
    v = str(pr.get('weight', '')).strip()
    if not v:
        return 0
    try:
        n = int(float(v))
    except ValueError:
        return 0
    return n if n > 0 else 0


def fill_of(pr):
    """R79. `Fill` on a child: whether it stretches ACROSS the flow axis."""
    v = str(pr.get('fill', '')).strip().lower()
    if not v:
        return False
    return v not in FALSEY


def cstr(s):
    return '"' + (s or '').replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\r', '\\r').replace('\t', '\\t') + '"'


def domains_from_source(src):
    """R36: the lock domains, straight out of the DOC record's SOURCE."""
    aliases, edges = [], []
    for line in (src or '').replace('\r\n', '\n').split('\n'):
        if ' = ' not in line:
            continue
        k, v = line.split(' = ', 1)
        k = k.strip().lower()
        if k == 'alias':
            aliases.append(v.strip().lower())
        elif k == 'relation':
            body = v.split(' ON ', 1)[0]
            if ' -> ' in body:
                a, b = body.split(' -> ', 1)
                edges.append((a.strip().lower(), b.strip().lower()))
    par = {}

    def find(x):
        par.setdefault(x, x)
        while par[x] != x:
            par[x] = par[par[x]]
            x = par[x]
        return x

    for a, b in edges:
        ra, rb = find(a), find(b)
        if ra != rb:
            par[ra] = rb
    for a in aliases:
        find(a)
    g = {}
    for x in par:
        g.setdefault(find(x), []).append(x)
    return sorted((sorted(v) for v in g.values()), key=lambda d: (-len(d), d))


def parse_handlers(txt):
    out = {}
    for line in (txt or '').replace('\r\n', '\n').split('\n'):
        if '=' not in line:
            continue
        ev, rest = line.split('=', 1)
        comp = ''
        if '->' in rest:
            rest, comp = rest.split('->', 1)
            comp = comp.strip()
        parts = [p.strip() for p in rest.split('/')]
        out[ev.strip()] = (parts[0], (parts[1] if len(parts) > 1 else 'ui').lower(), comp)
    return out


def generate(path, title=None, dispatch=False, stream=False, edit=False):
    rows = list(Dbf(path).rows())
    src_aliases, src_rels = doc_source(rows)
    src_tables = doc_alias_tables(rows)
    objs = [r for r in rows if (r['RECKIND'] or '').strip() == 'OBJ']
    for r in objs:
        if parse_props(r['PROPS']).get('modal', '').lower() not in FALSEY + ('',):
            if r['KIND'].strip().lower() != 'form' or (r['PARENT'] or '').strip():
                raise ValueError('REFUSED Modal on %s -- requires a top-level form' % r['OBJID'])
    fonts = [r for r in rows if (r['RECKIND'] or '').strip() == 'FONT']
    rec = {(r['OBJID'] or '').strip(): r for r in objs}

    def menu_label(pr):
        label = pr.get('caption', '').replace('&', '&&')
        if 'mnemonic' in pr:
            # R18 carries a character index, not a toolkit-specific escape.
            n = int(pr['mnemonic'])
            raw = pr.get('caption', '')
            label = raw[:n].replace('&', '&&') + '&' + raw[n:].replace('&', '&&')
        if pr.get('key'):
            label += '\t' + pr['key']
        return label

    def emit_menu(root, frame, ind):
        """R18: container -> opener item -> submenu container, also recursive."""
        bar = var(root['OBJID'].strip())
        body.append('%sauto* %s = new wxMenuBar;' % (ind, bar))
        made[0] += 1

        def fill(container, owner, top=False):
            for item in kids.get(container['OBJID'].strip(), []):
                oid = item['OBJID'].strip()
                pr = parse_props(item['PROPS'])
                made[0] += 1
                subs = kids.get(oid, [])
                if subs:
                    if len(subs) != 1 or parse_props(subs[0]['PROPS']).get('container', '').lower() in FALSEY + ('',):
                        raise ValueError('REFUSED menu %s: expected one submenu container' % oid)
                    mv = var(oid)
                    body.append('%sauto* %s = new wxMenu;' % (ind, mv))
                    made[0] += 1
                    fill(subs[0], mv)
                    method = 'Append' if top else 'AppendSubMenu'
                    body.append('%s%s->%s(%s, %s);' % (ind, owner, method, mv, cstr(menu_label(pr))))
                elif top:
                    raise ValueError('REFUSED menu %s: menubar items must open a submenu' % oid)
                elif pr.get('separator', '').lower() not in FALSEY + ('',):
                    body.append('%s%s->AppendSeparator();' % (ind, owner))
                else:
                    iv = 'id_' + oid
                    body.append('%sconst int %s = wxWindow::NewControlId();' % (ind, iv))
                    body.append('%sg_menu_ids[%s] = %s;' % (ind, cstr(oid), iv))
                    body.append('%s%s->Append(%s, %s, %s);' % (ind, owner, iv, cstr(menu_label(pr)), cstr(pr.get('message', ''))))
                    hs = parse_handlers(item['HANDLERS'])
                    if dispatch and 'Click' in hs:
                        name, disp, comp = hs['Click']
                        body.append('%s%s->Bind(wxEVT_MENU, [](wxCommandEvent&){ g_rt->fire(%s, %s, g_scope, "", %s); }, %s);' %
                                    (ind, frame, cstr(name), cstr(disp), cstr(comp), iv))
                    else:
                        body.append('%s%s->Enable(%s, false);' % (ind, owner, iv))
                        notes.append('REFUSED menu action on %s -- no dispatch handler' % oid)
        fill(root, bar, True)
        body.append('%s%s->SetMenuBar(%s);' % (ind, frame, bar))
    kids = {}
    for r in objs:
        kids.setdefault((r['PARENT'] or '').strip(), []).append(r)
    for k in kids:
        kids[k].sort(key=lambda r: int((r['ORDINAL'] or '0').strip() or 0))

    body, notes = [], []
    made = [0]
    stream_vars = []      # R70: [(objid, cvar)] -- one entry per BOUND grid
    bound_lines = []      # 4b(c): grids the multi-grid statusbar can follow
    grid_info = {}        # drill-down: oid -> (var, stream var, slot, ALIAS, rows, page)
    edit_grids = {}       # editable grids (--edit): oid -> (var, stream var, slot, ALIAS, rows)
    # R70.1. The first version of --stream bound EVERY grid, including the three
    # the contract already refuses (editable, ordinal spec, unjoined two-alias
    # spec). A generator that ships a binding its own gate refused is worse than
    # no gate. The predicates live in manifest.py so the reasons exist once.
    stream_refused = {}
    if stream:
        import manifest as _mf
        stream_refused = _mf.stream_refusals(_mf.manifest(path))
    def _mf_edit(kind, b, pr):
        if not stream:
            return False
        import manifest as _m
        return _m.edit_candidate(kind, b, pr)
    # R70.5, found by RUNNING the generated window: the tree drew
    # "STUDENTS -> ENROLL ON SID" from SOURCE while the stream returned ENROLL
    # record 1 on every row, because nothing had told the ENGINE about the join.
    # The document declared a relation the runtime never established, and the
    # result was three rows that looked right and were wrong. Contract 10c makes
    # a cross-alias spec legal only when SOURCE relates the aliases, so the SAME
    # declaration must reach the engine -- through the house's own
    # relations_api, not a re-derived join.
    # Correction 49, caught by the fixture sweep: the relation calls were gated on
    # "this document HAS relations" while the includes were gated on "a grid was
    # actually bound" -- so nine of eighteen fixtures emitted relations_api calls
    # with no header. The two must be the SAME condition, and it can only be
    # answered before the walk, because the form is emitted before its children.
    will_bind = bool(stream) and any(
        (r['KIND'] or '').strip().lower() == 'grid'
        and (r['BINDING'] or '').strip()
        and (r['OBJID'] or '').strip() not in stream_refused
        for r in objs)
    stream_relations = list(src_rels) if will_bind else []
    made_rels = []
    live_trees = []       # R74: [treevar]
    live_summaries = []   # R74: [(labelvar, child_alias)]
    rec = {(r['OBJID'] or '').strip(): r for r in objs}

    def var(oid):
        return 'w_' + oid.replace('.', '_')

    def has_statusbar(form_oid):
        return any((c['KIND'] or '').strip().lower() == 'statusbar'
                   for c in kids.get(form_oid, []))

    # R44: R39 fixed this on Tk and the wx generator was written from R38, so it
    # shipped the defect R39 had already named -- one scope for the whole window,
    # which makes ANY container's destruction cancel every SIBLING's queued work.
    # R21.4 scopes cancellation to the container. The generator now emits one
    # std::shared_ptr<Scope> per container and each handler captures its nearest
    # enclosing one BY VALUE, so the scope outlives the widget that owned it and
    # a late completion finds an object to ask rather than a dangling pointer.
    CONTAINER_KINDS = ('form', 'group', 'panel', 'page', 'pageset')
    scopes = {}

    def emit_scope(oid, v, ind):
        """Create this container's scope, and cancel ONLY this container's work
        when it is destroyed. wxEVT_DESTROY propagates up from children, so the
        handler checks the event's window -- without that guard the first child
        destroyed would cancel its parent, which is the same off-by-one-container
        error in the other direction."""
        sc = 'sc_' + oid.replace('.', '_')
        scopes[oid] = sc
        # A target cannot exercise R21.4 without a handle to the container, and
        # unlike Tk (which hands back a dict of widgets) a generated OnInit keeps
        # its locals. wx already has the mechanism: name the window after the
        # OBJID and `wxWindow::FindWindowByName` resolves it.
        body.append('%s%s->SetName("%s");' % (ind, v, oid))
        body.append('%sauto %s = std::make_shared<uidef::Scope>("%s");'
                    % (ind, sc, oid))
        # Both the scope AND the window pointer must be captured: the window is a
        # local of the generated OnInit, so naming it inside the lambda without
        # capturing it does not compile. It is captured BY VALUE as a raw pointer
        # for identity comparison only -- the handler never dereferences it, which
        # matters because it fires while that window is being destroyed.
        body.append('%s%s->Bind(wxEVT_DESTROY, [%s, %s](wxWindowDestroyEvent& e){ '
                    'if (e.GetWindow() == %s) %s->destroy(); e.Skip(); });'
                    % (ind, v, sc, v, v, sc))
        return sc

    def scope_for(oid):
        cur = oid
        while cur:
            if cur in scopes:
                return scopes[cur]
            cur = (rec[cur]['PARENT'] or '').strip() if cur in rec else ''
        return 'g_scope'

    def fontexpr(r):
        fr = int(float((r['FONTREF'] or '0').strip() or 0))
        if not fr or fr > len(fonts):
            if fr:
                notes.append("FONTREF %d on %s names no usable FONT row"
                             % (fr, (r['OBJID'] or '').strip()))
            return None
        fp = parse_props(fonts[fr - 1]['PROPS'])
        if not (fp.get('name') and fp.get('size')):
            return None
        # R56: the four components of a font's identity, not three.
        slant = ('wxFONTSTYLE_ITALIC'
                 if (fp.get('italic') or '').upper().startswith('.T')
                 else 'wxFONTSTYLE_NORMAL')
        weight = ('wxFONTWEIGHT_BOLD'
                  if (fp.get('bold') or '').upper().startswith('.T')
                  else 'wxFONTWEIGHT_NORMAL')
        return ('wxFont(%s, wxFONTFAMILY_DEFAULT, %s, %s, false, %s)'
                % (fp['size'], slant, weight, cstr(fp['name'])))

    def emit(r, parent_var, parent_flow, sizer_var, depth):
        oid = (r['OBJID'] or '').strip()
        kind = (r['KIND'] or '').strip().lower()
        pr = parse_props(r['PROPS'])
        org = parse_props(r['ORIGIN'])
        flow = (r['FLOW'] or '').strip().lower()
        cap = pr.get('caption', '')
        v = var(oid)
        ind = '  ' * depth
        if kind not in KINDS_RENDERED:
            notes.append("REFUSED kind %r on %s -- contract s4" % (kind, oid))
            body.append('%s// REFUSED kind %s on %s' % (ind, kind, oid))
            return
        if kind == 'menu':
            raise ValueError('REFUSED menu %s -- menu bar must be attached directly to a form' % oid)
        made[0] += 1

        # position and size, for `free` parents only (contract s8)
        pos, size = 'wxDefaultPosition', 'wxDefaultSize'
        if parent_flow == 'free' and 'origin_top' in org and 'origin_left' in org:
            pos = 'wxPoint(%d,%d)' % (int(float(org['origin_left'])),
                                      int(float(org['origin_top'])))
            if 'origin_width' in org and kind not in CONTENT_SIZED:
                size = 'wxSize(%d,-1)' % int(float(org['origin_width']))   # R16
        mask = pr.get('mask')
        if mask and kind not in CONTENT_SIZED and size == 'wxDefaultSize':
            size = 'wxSize(%d,-1)' % (7 * len(mask) + 10)                   # R25

        ctor = {
            'label':  'new wxStaticText(%s, wxID_ANY, %s, %s, %s)',
            'text':   'new wxTextCtrl(%s, wxID_ANY, wxEmptyString, %s, %s)',
            'button': 'new wxButton(%s, wxID_ANY, %s, %s, %s)',
            'check':  'new wxCheckBox(%s, wxID_ANY, %s, %s, %s)',
            'radio':  'new wxRadioButton(%s, wxID_ANY, %s, %s, %s)',
            # A long entry scrolls sideways instead of being cut off at a
            # larger text size (owner 2026-12-18).
            'list':   'new wxListBox(%s, wxID_ANY, %s, %s, 0, nullptr, wxLB_HSCROLL)',
            'combo':  'new wxComboBox(%s, wxID_ANY, wxEmptyString, %s, %s)',
            'panel':  'new wxPanel(%s, wxID_ANY, %s, %s)',
            # A page scrolls when its content no longer fits (a large text
            # size), instead of squeezing a panel out of sight (owner
            # 2026-12-18). It is still a wxPanel to everything that holds it.
            'page':   'new wxScrolledWindow(%s, wxID_ANY, %s, %s)',
            'pageset': 'new wxNotebook(%s, wxID_ANY, %s, %s)',
            'splitter': 'new wxSplitterWindow(%s, wxID_ANY, %s, %s)',
        }.get(kind)

        if kind == 'form':
            if pr.get('modal', '').lower() not in FALSEY + ('',):
                if stream:
                    raise ValueError('REFUSED Modal form with --stream: source lifetime belongs to the host')
                body.append('%sauto* %s = new wxDialog(owner, wxID_ANY, %s, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);' % (ind, v, cstr(cap)))
                body.append('%s%s->SetName(%s);' % (ind, v, cstr(oid)))
                if dispatch:
                    emit_scope(oid, v, ind)
                sub = child_sizer(oid, flow, pr, v, ind)
                for c in kids.get(oid, []):
                    emit(c, v, flow, sub, depth)
                close_sizer(oid, flow, v, sub, ind)
                body.append('%s%s->SetAffirmativeId(wxID_OK); %s->SetEscapeId(wxID_CANCEL);' % (ind, v, v))
                # Forms may place their controls inside nested panels. Route
                # the dialog's key hook to its standard result event explicitly
                # so validation runs once, independently of native child layout.
                body.append('%s%s->Bind(wxEVT_CHAR_HOOK, [%s](wxKeyEvent& e) {' % (ind, v, v))
                body.append('%s  auto* input = wxDynamicCast(wxWindow::FindFocus(), wxTextCtrl);' % ind)
                body.append('%s  const bool enter = (e.GetKeyCode() == WXK_RETURN || e.GetKeyCode() == WXK_NUMPAD_ENTER) && input && !(input->GetWindowStyleFlag() & wxTE_MULTILINE);' % ind)
                body.append('%s  if (e.GetKeyCode() == WXK_ESCAPE || enter) {' % ind)
                body.append('%s    wxCommandEvent result(wxEVT_BUTTON, enter ? %s->GetAffirmativeId() : %s->GetEscapeId());' % (ind, v, v))
                body.append('%s    result.SetEventObject(%s); %s->GetEventHandler()->ProcessEvent(result);' % (ind, v, v))
                body.append('%s  } else e.Skip();' % ind)
                body.append('%s});' % ind)
                body.append('%s%s->SetMinSize(wxSize(%s, -1)); %s->Fit(); %s->CentreOnParent();' % (ind, v, org.get('origin_width', '620'), v, v))
                body.append('%sreturn %s;' % (ind, v))
                return
            body.append('%sauto* %s = new wxFrame(nullptr, wxID_ANY, %s, '
                        'wxDefaultPosition, wxSize(%s,%s));'
                        % (ind, v, cstr(cap or title or 'UIDEF'),
                           org.get('origin_width', '620'),
                           str(int(float(org.get('origin_height', 420))) + 40)))
            if stream:
                # The host dresses the window (owner 2026-12-17, "add our icon"):
                # the root build sets the house x64base icon, as the Workbench does.
                body.append('%suidef_host_frame(%s);' % (ind, v))
            if stream_relations and not made_rels:
                made_rels.append(1)
                # R72. This was four inline relations_api calls, emitted per
                # document into widget-construction code. `src/cli/shell.cpp`
                # run_shell() already performs exactly that setup at 532-534 --
                # so R70.5 re-derived the host's own initialization instead of
                # calling it. The document still owns WHAT its relations are; the
                # host lifecycle owns WHEN, and owns the matching teardown that
                # run_shell has at 777-783 and R70 had not at all.
                body.append('%suidef_attach_source();' % ind)
            if dispatch:
                body.append('%sg_rt = new uidef::Runtime(%s, DOMAINS, '
                            'wxTheApp->argc > 2);' % (ind, v))
                body.append('%sg_scope = std::make_shared<uidef::Scope>("%s");'
                            % (ind, oid))
                # The frame's own scope IS g_scope -- a window-wide cancel is still
                # correct FOR THE WINDOW. What R44 removes is every container
                # sharing it.
                scopes[oid] = 'g_scope'
                body.append('%sg_scope_owner = %s;' % (ind, v))
                body.append('%suidef_register(*g_rt);' % ind)
            sub = child_sizer(oid, flow, pr, v, ind)
            for c in kids.get(oid, []):
                if (c['KIND'] or '').strip().lower() == 'menu':
                    emit_menu(c, v, ind)
                else:
                    emit(c, v, flow, sub, depth)
            close_sizer(oid, flow, v, sub, ind)
            for _tv in live_trees:
                body.append('%suidef_fill_tree(%s);' % (ind, _tv))
            for _lv, _child in live_summaries:
                body.append('%suidef_fill_summary(%s, %s);'
                            % (ind, _lv, cstr(_child.upper())))
            if stream and has_statusbar(oid):
                if len(stream_vars) == 1:
                    body.append('%s%s->SetStatusText(wxString::FromUTF8('
                                '%s.status(0).c_str()));'
                                % (ind, v, stream_vars[0][1]))
                elif len(stream_vars) > 1:
                    # Drill-down (owner 2026-12-16: "when you click on an order
                    # it should show the line items of that order ... et al").
                    # Driven by the document's SOURCE relations, never wired per
                    # screen: every relation whose parent and child both have a
                    # bound grid ON THE SAME PAGE (or on a page nested under the
                    # parent grid's page) makes the child grid follow the parent
                    # row the user clicks.
                    # A child grid follows ONE parent: the nearest grid ABOVE it
                    # on the page whose table is a declared parent of the child's.
                    # So customer -> orders -> invoices chains, and a grid never
                    # answers two clicks with two different meanings.
                    _order = list(grid_info.keys())   # emission order = page order
                    for _co in _order:
                        _ci = grid_info[_co]
                        for _po in reversed(_order[:_order.index(_co)]):
                            _pi = grid_info[_po]
                            _ppg = _pi[5][0] if _pi[5] else ''
                            _nest = (_ppg in _ci[5] and
                                     (rec[_ppg]['KIND'] or '').strip().lower() == 'page')
                            if not _ppg or not (_ci[5] and _ci[5][0] == _ppg or _nest):
                                continue
                            _on = next((e for a_, c_, e in src_rels
                                        if e and a_.upper() == _pi[3] and c_.upper() == _ci[3]), '')
                            if not _on:
                                continue
                            body.append('%sg_drill.push_back({%s, %s, &%s, &%s, %s, %d});'
                                        % (ind, _pi[0], _ci[0], _pi[1], _ci[1],
                                           cstr(_on.upper()), _ci[4]))
                            break
                    # Was R70 OPEN ("contract 4b(c) names ONE status source and
                    # does not say which"). Ruled 2026-12-16: the grid the user
                    # is on. Still one source at any moment.
                    body.append('%suidef_status_follow(%s);   // %d bound grids, '
                                'status follows the active one (4b(c))'
                                % (ind, v, len(stream_vars)))
            if sub:
                body.append('%s%s->Layout();' % (ind, v))
            if stream:
                body.append('%suidef_host_frame_ready(%s);   // text size, View menu' % (ind, v))
            body.append('%s%s->Show();' % (ind, v))
            if stream and stream_vars:
                body.append('%suidef_fill_start(%s);   // read the grids on screen; '
                            'the rest when a tab shows them' % (ind, v))
            if dispatch:
                body.append('%suidef_after_init(%s);' % (ind, v))
            return

        if kind == 'group':
            # wx's idiom: a wxStaticBoxSizer OWNS the box, and the box is the
            # parent of the children. Creating a bare wxStaticBox and parenting to
            # it -- which the first version of this file did -- compiles, runs, and
            # renders an empty overlapping label. Compiling is not rendering.
            szname = '%s_sizer' % v
            orient = 'wxHORIZONTAL' if flow == 'row' else 'wxVERTICAL'
            if flow == 'grid' and 'columns' in pr:
                body.append('%sauto* %s_sb = new wxStaticBoxSizer(wxVERTICAL, %s, %s);'
                            % (ind, v, parent_var, cstr(cap)))
                body.append('%sauto* %s = %s_sb->GetStaticBox();' % (ind, v, v))
                if dispatch:
                    emit_scope(oid, v, ind)
                body.append('%sauto* %s = new wxGridBagSizer(4, 8);' % (ind, szname))
                body.append('%sint %s_i = 0; const int %s_n = %s;'
                            % (ind, szname, szname, pr['columns']))
                gridsizers.add(szname)
                for c in kids.get(oid, []):
                    emit(c, v, flow, szname, depth + 1)
                body.append('%s%s_sb->Add(%s, 0, wxALL, 3);' % (ind, v, szname))
                outer = '%s_sb' % v
            else:
                if flow == 'grid':
                    notes.append("REFUSED grid on %s -- FLOW=grid with no Columns "
                                 "property (R23.2); fell back to column" % oid)
                    orient = 'wxVERTICAL'
                body.append('%sauto* %s = new wxStaticBoxSizer(%s, %s, %s);'
                            % (ind, szname, orient, parent_var, cstr(cap)))
                body.append('%sauto* %s = %s->GetStaticBox();' % (ind, v, szname))
                if dispatch:
                    emit_scope(oid, v, ind)
                for c in kids.get(oid, []):
                    emit(c, v, flow, szname, depth + 1)
                outer = szname
            if sizer_var:
                add_to(sizer_var, outer, ind, is_sizer=True)
            return

        if kind in FRAME_KINDS:
            # R66/contract 4b -- the five ERSATZ regions in wx. Structure, not data:
            # a generated frontend has no records until a handler supplies them, the
            # same way a wxTextCtrl is generated empty. The columns come from
            # BINDING (contract 10c) and the tree edges from SOURCE (4b(a)), so
            # nothing is generated from a count property -- R6's objection answered.
            b = (r['BINDING'] or '').strip()
            specs = [x.strip() for x in b.split(',') if x.strip()]
            first = (src_aliases[0] if src_aliases else '?')

            def _heads():
                out = []
                for sp in specs:
                    if sp == '*':
                        out.append(first.upper() + '.*')
                    elif sp.endswith('.*'):
                        out.append(sp.upper())
                    else:
                        out.append(sp.split('.')[-1].upper())
                return out or ['*']

            if kind == 'grid':
                body.append('%sauto* %s = new wxListCtrl(%s, wxID_ANY, %s, %s, '
                            'wxLC_REPORT | wxLC_SINGLE_SEL);'
                            % (ind, v, parent_var, pos, size))
                for i, h in enumerate(_heads()):
                    body.append('%s%s->InsertColumn(%d, %s, wxLIST_FORMAT_LEFT, 90);'
                                % (ind, v, i, cstr(h)))
                # Contract 4b(b): the browse is read-only, and wxLC_REPORT
                # without wxLC_EDIT_LABELS is read-only by construction rather than
                # by convention. Stated so a later edit does not quietly add it.
                body.append('%s// read-only by construction: no wxLC_EDIT_LABELS '
                            '(contract 4b(b))' % ind)
                if stream and oid in stream_refused:
                    body.append('%s// R70 REFUSED stream binding: %s'
                                % (ind, stream_refused[oid]))
                    notes.append('REFUSED stream binding on %s -- %s'
                                 % (oid, stream_refused[oid]))
                elif stream and not specs:
                    notes.append('REFUSED stream binding on %s -- no BINDING' % oid)
                if stream and specs and oid not in stream_refused:
                    spec = b
                    if spec.strip() == '*':
                        spec = '%s.*' % first
                    sv = '%s_stream' % v
                    # R70.5 (AIF-201 D5a, 2026-12-16). A stream walks the
                    # engine's CURRENT area, and the host leaves area 0 selected,
                    # so every grid in a multi-table document walked the first
                    # table (measured on the Cascade sample: AR aging showed
                    # record 1 six times). The driving area is the grid's first
                    # alias; its slot is its position in uidef_source_tables(),
                    # which is the order the host opens them in. The cursor
                    # (uidef_data.hpp) selects it and makes it the relation
                    # anchor whenever it reads, so a grid driven by a CHILD area
                    # is not put back on the anchor's match each row.
                    lead = specs[0].split('.')[0].strip().lower() if specs else ''
                    if not lead or lead == '*':
                        lead = first.lower()
                    opened = [a.lower() for a in src_aliases if src_tables.get(a)]
                    drive = opened.index(lead) if lead in opened else -1
                    if drive < 0:
                        notes.append('DEGRADED grid %s -- alias %s is not an opened '
                                     'SOURCE table; it walks the current area'
                                     % (oid, lead))
                    # The data seam (owner 2026-12-17, "go client mode"): the
                    # generated file asks uidef::data::provider() for a cursor
                    # and never touches the engine itself.
                    body.append('%sg_streams.push_back(uidef::data::provider().cursor(%s, %d, %s));'
                                % (ind, cstr(spec), drive, cstr(lead.upper())))
                    body.append('%sauto& %s = *g_streams.back();' % (ind, sv))
                    # R73. Two modes, not three. `inx` and `cnx` are accepted
                    # as deprecated spellings of `ordered` because the corpus
                    # already says them, and BOTH map to set_order_cnx() --
                    # arbitrary only in appearance: set_order_inx() and
                    # set_order_cnx() are byte-identical in the engine
                    # (db_tuple_stream.cpp:547 and :553), so there is nothing to
                    # choose between. The engine picks the index FORMAT from the
                    # table's flavor; the document cannot and should not.
                    o = str(pr.get('order', '')).strip().lower()
                    if o == 'physical':
                        body.append('%s%s.set_order_physical();' % (ind, sv))
                    elif o in ('ordered', 'inx', 'cnx'):
                        if o != 'ordered':
                            notes.append('DEGRADED Order=%s on %s -- read as '
                                         '`ordered` (R73); the index format is '
                                         'chosen by DBF flavor, not by the '
                                         'document' % (o, oid))
                        body.append('%s%s.set_order_ordered();   '
                                    '// NavMode::OrderVector; see R73' % (ind, sv))
                        # R73.1, and the generator cannot fix it: set_order_* is
                        # void. WORKSPACE OPEN can say "found (not attached)";
                        # a bound grid asks for an order and is told nothing, so
                        # an unattached index browses PHYSICAL in silence. The
                        # emitted line records what was asked for, since that is
                        # the only part the frontend controls.
                        body.append('%s// R73.1 OPEN: if no order is active on '
                                    'the area this browses physical and says so '
                                    'to no one -- set_order_* returns void' % ind)
                    elif o:
                        # Unreachable while stream_refusals gates Order, and left
                        # in on purpose: R70.2 was this branch dropping a declared
                        # property in silence. If the gate is ever loosened the
                        # drop is reported instead of vanishing.
                        notes.append('DROPPED Order=%s on %s -- not a stream order'
                                     % (o, oid))
                    filt = str(pr.get('filter', '')).strip()
                    if filt:
                        body.append('%s%s.set_filter(%s);' % (ind, sv, cstr(filt)))
                    nrows = max(1, min(int(float(pr.get('rowlimit', 20) or 20)), 200))
                    body.append('%suidef_fill_grid(%s, %s, %d);' % (ind, v, sv, nrows))
                    if drive > 0:
                        body.append('%suidef::data::provider().home();' % ind)
                    stream_vars.append((oid, sv))
                    if drive >= 0:
                        # Every page (and the form) above the grid, nearest
                        # first. Drill scope is ANCESTRY, not equality: a child
                        # grid on a sub-tab under the master's page still
                        # follows it (Cascade Reach, 2026-12-17: children as
                        # tabs below the master), while sibling pages stay apart.
                        _pg, _cur = [], (r['PARENT'] or '').strip()
                        while _cur in rec:
                            if (rec[_cur]['KIND'] or '').strip().lower() in ('page', 'form'):
                                _pg.append(_cur)
                            _cur = (rec[_cur]['PARENT'] or '').strip()
                        grid_info[oid] = (v, sv, drive, lead.upper(), nrows, tuple(_pg))
                        if _mf_edit(kind, b, pr):
                            if edit:
                                edit_grids[oid] = (v, sv, drive, lead.upper(), nrows)
                            else:
                                notes.append('DEGRADED grid %s -- ReadOnly=.F. is honoured '
                                             'only with --edit (root build, Workbench '
                                             'staged-edit path); bound read-only' % oid)
                        bound_lines.append('%sg_bound.push_back({%s, &%s, %d});'
                                           % (ind, v, sv, drive))
                        body.append(bound_lines[-1])
            elif kind == 'tree':
                root = b.lower() or first
                body.append('%sauto* %s = new wxTreeCtrl(%s, wxID_ANY, %s, %s, '
                            'wxTR_DEFAULT_STYLE);'
                            % (ind, v, parent_var, pos, size))
                body.append('%sauto %s_root = %s->AddRoot(%s);'
                            % (ind, v, v, cstr(root.upper())))
                edges = [(c, e) for a_, c, e in src_rels if a_ == root]
                for c, e in edges:
                    body.append('%s%s->AppendItem(%s_root, %s);'
                                % (ind, v, v, cstr('%s   ON %s' % (c.upper(),
                                                                   e or '?'))))
                if not edges:
                    body.append('%s%s->AppendItem(%s_root, %s);'
                                % (ind, v, v, cstr('(no Relation edge in SOURCE)')))
                body.append('%s%s->Expand(%s_root);' % (ind, v, v))
                if will_bind:
                    # R74. The static edges above come from SOURCE and are right
                    # about SHAPE. relations_api::list_tree_for_current_parent
                    # is the same tree with MATCH COUNTS at every hop, which is
                    # what `REL LIST ALL` prints and what this control was drawing
                    # a picture of.
                    live_trees.append(v)
            elif kind in ('detail', 'summary'):
                szn = '%s_sizer' % v
                body.append('%sauto* %s = new wxStaticBoxSizer(wxVERTICAL, %s, %s);'
                            % (ind, szn, parent_var, cstr(cap)))
                body.append('%sauto* %s = %s->GetStaticBox();' % (ind, v, szn))
                if kind == 'detail':
                    if any(sp.endswith('.*') or sp == '*' for sp in specs):
                        lines = ['(every field of %s)' % first.upper()]
                    else:
                        lines = ['%s :' % h for h in _heads()]
                else:
                    root = b.lower() or first
                    kidsx = [c for a_, c, _e in src_rels if a_ == root]
                    lines = (['%s : n' % c.upper() for c in kidsx]
                             or ['(no child of %s in SOURCE)' % root.upper()])
                kidsx_live = ([c for a_, c, _e in src_rels
                               if a_ == ((b.lower() or first) if kind == 'summary'
                                         else None)]
                              if (will_bind and kind == 'summary') else [])
                for i, ln in enumerate(lines):
                    if kidsx_live and i < len(kidsx_live):
                        # R74. `ENROLL : n` had a LITERAL n because the generator
                        # had no source for the count. relations_api has one:
                        # match_count_for_child(). The placeholder stays as the
                        # pre-fill text, exactly as the grid's heads do.
                        lv = '%s_sum%d' % (v, i)
                        body.append('%sauto* %s = new wxStaticText(%s, wxID_ANY, %s);'
                                    % (ind, lv, v, cstr(ln)))
                        body.append('%s%s->Add(%s, 0, wxALL, 2);' % (ind, szn, lv))
                        live_summaries.append((lv, kidsx_live[i]))
                    else:
                        body.append('%s%s->Add(new wxStaticText(%s, wxID_ANY, %s), '
                                    '0, wxALL, 2);' % (ind, szn, v, cstr(ln)))
                if sizer_var:
                    add_to(sizer_var, szn, ind, is_sizer=True)
                return
            else:
                labels = {'rows': 'ROWS SHOWN', 'limit': 'LIMIT', 'order': 'ORDER',
                          'root': 'ROOT', 'recno': 'RECNO', 'status': 'STATUS'}
                shows = [x.strip().lower() for x in
                         str(pr.get('shows', '')).replace(',', ' ').split()]
                txt = ' | '.join('%s: --' % labels[x] for x in shows if x in labels)
                pk = (rec.get((r['PARENT'] or '').strip(), {}) or {})
                pkind = ((pk.get('KIND') or '').strip().lower()
                         if hasattr(pk, 'get') else '')
                if pkind == 'form':
                    # wx idiom: a frame OWNS its status bar. Adding a bordered
                    # static text to the frame's sizer instead compiles and renders
                    # something that is not a status bar -- R40's lesson.
                    body.append('%s%s->CreateStatusBar();'
                                % (ind, var((r['PARENT'] or '').strip())))
                    body.append('%s%s->SetStatusText(%s);'
                                % (ind, var((r['PARENT'] or '').strip()),
                                   cstr(txt or '(statusbar declares no Shows)')))
                    return
                body.append('%sauto* %s = new wxStaticText(%s, wxID_ANY, %s, %s, %s, '
                            'wxBORDER_SUNKEN);'
                            % (ind, v, parent_var,
                               cstr(txt or '(statusbar declares no Shows)'),
                               pos, size))
            f = fontexpr(r)
            if f:
                body.append('%s%s->SetFont(%s);' % (ind, v, f))
            if sizer_var:
                # Data-frame controls return before the generic child path.
                # They still owe the same R79 geometry: otherwise a grid with
                # Weight=1 / Fill=.T. stays at its tiny wx default size.
                add_to(sizer_var, v, ind,
                       span=int(float((r['SPAN'] or '0').strip() or 0)) or 1,
                       weight=weight_of(pr), fill=fill_of(pr))
            if oid in edit_grids:
                _e = edit_grids[oid]
                # The hint sits on its own line and wraps to the window's width,
                # and the buttons flow onto a new line when they do not fit, so
                # the row reflows at every text size (8..32 pt, owner 2026-12-18).
                body.append('%sauto* %s_edit = new wxBoxSizer(wxVERTICAL);' % (ind, v))
                body.append('%sauto* %s_buttons = new wxWrapSizer(wxHORIZONTAL, 0);  /* 0: the last button keeps its size */' % (ind, v))
                body.append('%sauto* %s_hint = new wxStaticText(%s, wxID_ANY, '
                            '"Double-click a cell (or F2) to stage a new value; the Delete key stages removing the row.",'
                            ' wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE);'
                            % (ind, v, parent_var))
                body.append('%s%s_hint->SetMinSize(wxSize(1, -1));' % (ind, v))
                # Wrap to the width the sizer gave the hint; a new wrap changes
                # only its height, so the re-layout does not loop.
                body.append('%s%s_hint->Bind(wxEVT_SIZE, [h = %s_hint, text = %s_hint->GetLabel(), last = -1, busy = false](wxSizeEvent& e) mutable {'
                            ' e.Skip(); const int w = e.GetSize().x; const int key = w * 100 + h->GetFont().GetPointSize();'
                            ' if (busy || w <= 40 || key == last) return; last = key; busy = true;'
                            ' h->SetLabel(text); h->Wrap(w); h->InvalidateBestSize(); busy = false;'
                            ' h->CallAfter([h] { if (h->GetParent()) h->GetParent()->Layout(); }); });'
                            % (ind, v, v, v))
                body.append('%sauto* %s_commit = new wxButton(%s, wxID_ANY, "Commit edits");'
                            % (ind, v, parent_var))
                body.append('%sauto* %s_rollback = new wxButton(%s, wxID_ANY, "Roll back");'
                            % (ind, v, parent_var))
                body.append('%s%s_edit->Add(%s_hint, 0, wxEXPAND | wxALL, 3);'
                            % (ind, v, v))
                body.append('%s%s_edit->Add(%s_buttons, 0, wxEXPAND);' % (ind, v, v))
                # DQ-0047: Add row writes at once (the key is minted when it is
                # written); Delete row is staged like an edit.
                body.append('%sauto* %s_add = new wxButton(%s, wxID_ANY, "Add row...");'
                            % (ind, v, parent_var))
                body.append('%sauto* %s_delete = new wxButton(%s, wxID_ANY, "Delete row");'
                            % (ind, v, parent_var))
                body.append('%s%s_buttons->Add(%s_add, 0, wxALL, 3);' % (ind, v, v))
                body.append('%s%s_buttons->Add(%s_delete, 0, wxALL, 3);' % (ind, v, v))
                body.append('%s%s_buttons->Add(%s_commit, 0, wxALL, 3);' % (ind, v, v))
                body.append('%s%s_buttons->Add(%s_rollback, 0, wxALL, 3);' % (ind, v, v))
                body.append('%suidef_edit_wire(%s, &%s, %d, %d, %s_commit, %s_rollback, %s_add, %s_delete);'
                            % (ind, v, _e[1], _e[2], _e[4], v, v, v, v))
                if sizer_var:
                    add_to(sizer_var, '%s_edit' % v, ind, is_sizer=True, fill=True)
            return

        if ctor is None:
            return
        if kind == 'button' and pr.get('dialogresult'):
            result = pr['dialogresult'].lower()
            if result not in ('accept', 'cancel'):
                raise ValueError('REFUSED DialogResult on %s: use accept or cancel' % oid)
            # The native child ID must be correct at creation, not just the wx
            # object's later ID: OS dialog keyboard routing uses the native ID.
            ctor = ctor.replace('wxID_ANY', 'wxID_OK' if result == 'accept' else 'wxID_CANCEL')
        if kind in ('label', 'button', 'check', 'radio'):
            body.append('%sauto* %s = %s;' % (ind, v, ctor % (parent_var, cstr(cap), pos, size)))
        else:
            body.append('%sauto* %s = %s;' % (ind, v, ctor % (parent_var, pos, size)))
        if kind == 'page':
            body.append('%s%s->SetScrollRate(10, 10);' % (ind, v))
        if kind not in ('panel', 'page', 'pageset', 'splitter'):
            # Stable document identity for native host lookup, tooltips and
            # activation tests. Naming does not create a new dispatch scope.
            body.append('%s%s->SetName(%s);' % (ind, v, cstr(oid)))
        if kind == 'button' and pr.get('dialogresult'):
            result = pr['dialogresult'].lower()
            if result not in ('accept', 'cancel'):
                raise ValueError('REFUSED DialogResult on %s: use accept or cancel' % oid)
            if result == 'accept':
                body.append('%s%s->SetDefault();' % (ind, v))

        f = fontexpr(r)
        if f:
            body.append('%s%s->SetFont(%s);' % (ind, v, f))

        if dispatch and kind == 'button':
            hs = parse_handlers(r['HANDLERS'])
            if 'Click' in hs:
                name, disp, comp = hs['Click']
                alias = (r['BINDING'] or '').strip().split('.')[0].lower()
                own = scope_for((r['PARENT'] or '').strip())
                # R58: `g_scope` is a global, and capturing a global by value is
                # redundant -- gcc warns "capture of variable with non-automatic
                # storage duration", which is an error under -Werror. Container
                # scopes ARE locals and must still be captured.
                cap = '' if own == 'g_scope' else own
                body.append('%s%s->Bind(wxEVT_BUTTON, [%s](wxCommandEvent&){ '
                            'g_rt->fire("%s", "%s", %s, "%s", "%s"); });'
                            % (ind, v, cap, name, disp, own, alias, comp))

        if kind in ('panel', 'page', 'pageset', 'splitter'):
            if dispatch:
                emit_scope(oid, v, ind)
            # R78, found by the round trip. A `pageset` puts its children in
            # through AddPage, never through a sizer -- and the branch below
            # already knew that, because it skips close_sizer for pageset. So
            # child_sizer() was creating a wxBoxSizer that nothing ever added to
            # and nothing ever set: `-Wunused-variable`, twice, in the first
            # document that nests a pageset. Nine rulings of fixtures never
            # caught it because not one of them has a pageset. Same class as
            # R70.3 and correction 54 -- something emitted with no consumer --
            # and the third time this lane has paid for it.
            # R85. A splitter takes its two panes through Split*(), never
            # through a sizer -- the same shape as `pageset` and AddPage, and
            # the same reason: a wxBoxSizer nobody adds to is the unused-variable
            # defect R70.3 and correction 54 already paid for twice.
            sub = None if kind in ('pageset', 'splitter') else child_sizer(oid, flow, pr, v, ind)
            for c in kids.get(oid, []):
                if kind == 'splitter':
                    emit(c, v, flow, None, depth + 1)
                elif kind == 'pageset':
                    emit(c, v, flow, None, depth + 1)
                    body.append('%s%s->AddPage(%s, %s);'
                                % (ind, v, var((c['OBJID'] or '').strip()),
                                   cstr(parse_props(c['PROPS']).get('caption', ''))))
                else:
                    emit(c, v, flow, sub, depth + 1)
            if kind == 'splitter':
                panes = kids.get(oid, [])
                if len(panes) != 2:
                    notes.append("REFUSED splitter %s -- %d pane(s); a splitter is "
                                 "exactly two and the boundary between them (R85)"
                                 % (oid, len(panes)))
                else:
                    a = var((panes[0]['OBJID'] or '').strip())
                    b = var((panes[1]['OBJID'] or '').strip())
                    # FLOW says which way the boundary runs. `row` is two panes
                    # side by side, which wx calls SplitVertically -- the wx name
                    # describes the SASH and the UIDEF name describes the FLOW of
                    # the children, so they read opposite and mean the same thing.
                    split = 'SplitVertically' if flow == 'row' else 'SplitHorizontally'
                    # The number is the FIRST pane's extent, so it is a width on a
                    # vertical sash and a height on a horizontal one -- ORIGIN's
                    # existing vocabulary, under R12's quarantine. 0 lets wx centre it.
                    key = 'origin_width' if flow == 'row' else 'origin_height'
                    pos = int(float(org.get(key, 0)))
                    body.append('%s%s->%s(%s, %s, %d);' % (ind, v, split, a, b, pos))
                    mp = str(pr.get('minpane', '')).strip()
                    if mp:
                        body.append('%s%s->SetMinimumPaneSize(%d);'
                                    % (ind, v, int(float(mp))))
                    # R79's Weight IS the gravity here. Not a second property --
                    # the container decides what the shared one means.
                    #
                    # The direction was MEASURED, not remembered. wx 3.2.4 under
                    # Xvfb, a 200|200 split given 200 more pixels of width:
                    #
                    #   gravity 0.0 : first 200 -> 200   second 195 -> 395
                    #   gravity 0.5 : first      +100    second      +100
                    #   gravity 1.0 : first      +200    second  10 ->  10
                    #
                    # So gravity is the share the FIRST pane takes: w1/(w1+w2).
                    # I wrote w2/(w1+w2) from memory of the documentation and it
                    # generated SetSashGravity(1.0) for the measured screen's
                    # 0-then-1 panes -- code that compiles, runs, and resizes the
                    # wrong pane. Nothing in the corpus would have caught it.
                    w1 = weight_of(parse_props(panes[0]['PROPS']))
                    w2 = weight_of(parse_props(panes[1]['PROPS']))
                    if w1 + w2:
                        body.append('%s%s->SetSashGravity(%.4f);'
                                    % (ind, v, float(w1) / float(w1 + w2)))
            elif kind != 'pageset':
                close_sizer(oid, flow, v, sub, ind)
        if sizer_var:
            add_to(sizer_var, v, ind,
                   span=int(float((r['SPAN'] or '0').strip() or 0)) or 1,
                   weight=weight_of(pr), fill=fill_of(pr))

    def child_sizer(oid, flow, pr, owner, ind, staticbox=None):
        name = '%s_sizer' % var(oid)
        if flow == 'row':
            body.append('%sauto* %s = new wxBoxSizer(wxHORIZONTAL);' % (ind, name))
        elif flow == 'column':
            body.append('%sauto* %s = new wxBoxSizer(wxVERTICAL);' % (ind, name))
        elif flow == 'grid':
            if 'columns' not in pr:
                notes.append("REFUSED grid on %s -- FLOW=grid with no Columns "
                             "property (R23.2); fell back to column" % oid)
                body.append('%sauto* %s = new wxBoxSizer(wxVERTICAL);' % (ind, name))
                return name
            # wxGridBagSizer is the only wx sizer with SPAN, which is why it is here
            body.append('%sauto* %s = new wxGridBagSizer(4, 8);' % (ind, name))
            body.append('%sint %s_i = 0; const int %s_n = %s;'
                        % (ind, name, name, pr['columns']))
            gridsizers.add(name)
        else:
            kidsl = kids.get(oid, [])
            if kidsl and not any((c['ORIGIN'] or '').strip() for c in kidsl):
                notes.append("DERIVED layout for %s -- FLOW=free with no ORIGIN on "
                             "any child; fell back to ORDINAL order (R23.3)" % oid)
                body.append('%sauto* %s = new wxBoxSizer(wxVERTICAL);' % (ind, name))
                return name
            return None                          # absolute positioning, no sizer
        return name

    gridsizers = set()


    def add_to(sizer_var, thing, ind, is_sizer=False, span=1, weight=0, fill=False):
        """R79. The proportion argument was hardcoded 0 -- every child fixed.

        wx has carried `proportion` in Add() since forever and this generator
        always passed zero, so a document could describe WHICH children a
        container has and in what ORDER, and never which one absorbs the
        remaining space. Weight and Fill are the two per-child properties every
        one of this lane's four backends has (wx proportion/wxEXPAND, Tk
        expand/fill, CSS flex-grow/align-self, and a character cell renderer
        needs both to divide a row). Absent means 0 and false, which is exactly
        what this function did before, so no existing document moves.
        """
        if not sizer_var:
            return
        if sizer_var in gridsizers and not is_sizer:
            # wxGridBagSizer takes no proportion; growth is per row/column and
            # is a container question, not a child one. Recorded rather than
            # silently dropped -- see R79 section 4.
            if weight:
                notes.append('DROPPED Weight on a FLOW=grid child -- '
                             'wxGridBagSizer grows by row/column, not by child '
                             '(R79)')
            body.append('%s%s->Add(%s, wxGBPosition(%s_i / %s_n, %s_i %% %s_n), '
                        'wxGBSpan(1,%d)%s); %s_i += %d;'
                        % (ind, sizer_var, thing, sizer_var, sizer_var,
                           sizer_var, sizer_var, span,
                           ', wxEXPAND' if fill else '', sizer_var, span))
        else:
            flags = 'wxALL' + ('|wxEXPAND' if fill else '')
            body.append('%s%s->Add(%s, %d, %s, 6);'
                        % (ind, sizer_var, thing, weight, flags))

    def close_sizer(oid, flow, owner, sizer_var, ind, staticbox=False):
        if not sizer_var:
            return
        if staticbox:
            return
        body.append('%s%s->SetSizer(%s);' % (ind, owner, sizer_var))

    roots = kids.get('', [])
    dialogs = []
    modal_ids = []
    for r in roots:
        modal = parse_props(r['PROPS']).get('modal', '').lower() not in FALSEY + ('',)
        if modal:
            if r['KIND'].strip().lower() != 'form':
                raise ValueError('REFUSED Modal: only form can be modal')
            saved_body = body
            body = []
            emit(r, 'owner', '', None, 1)
            oid = r['OBJID'].strip()
            modal_ids.append(oid)
            dialogs += ['static wxDialog* make_%s(wxWindow* owner) {' % oid] + body + ['}']
            body = saved_body
        else:
            emit(r, 'nullptr', '', None, 1)
    if modal_ids:
        dialogs += ['wxDialog* uidef_create_dialog(const std::string& id, wxWindow* owner) {']
        dialogs += ['  if (id == %s) return make_%s(owner);' % (cstr(oid), oid) for oid in modal_ids]
        dialogs += ['  throw std::runtime_error("Unknown generated modal form: " + id);', '}']

    doc = [r for r in rows if (r['RECKIND'] or '').strip() == 'DOC'][0]
    doms = domains_from_source(doc['SOURCE'])
    # R66: <wx/wx.h> does not pull in listctrl or treectrl, and the generator that
    # emits a wxListCtrl without them produces a file that does not compile -- which
    # is the cheapest possible version of R40's lesson and still had to be found by
    # building. Included unconditionally: the cost is compile time, and a
    # conditional include is one more thing that can be wrong per document.
    head = ['#include <wx/wx.h>\n#include <wx/splitter.h>', '#include <wx/notebook.h>', '#include <wx/gbsizer.h>',
            '#include <wx/statbox.h>', '#include <wx/listctrl.h>', '#include <wx/wrapsizer.h>', '#include <wx/scrolwin.h>',
            '#include <wx/treectrl.h>', '#include <map>', '#include <stdexcept>']
    REL_LINES = []
    for _pa, _ch, _ed in stream_relations:
        if not _ed:
            notes.append('SKIPPED relation %s -> %s -- no ON field in SOURCE'
                         % (_pa, _ch))
            continue
        REL_LINES.append('        {%s, %s, %s},'
                         % (cstr(_pa.upper()), cstr(_ch.upper()),
                            cstr(_ed.upper())))
    REL_ANCHOR = cstr(src_aliases[0].upper()) if src_aliases else '""'

    pre = []
    # R70.3. Emitting the helper for a document with no bound grid gives
    # -Wunused-function, and `-fsyntax-only` cannot see it -- gcc only warns
    # once it generates code. A syntax check is not a build (R40 again).
    if will_bind:
        # The data seam (owner 2026-12-17: "definitely go client mode"). The
        # generated file includes no engine header: it asks uidef_data.hpp, and
        # the host decides whether the answer comes from an engine in this
        # process or from one it talks to.
        head += ['#include "uidef_data.hpp"',
                 # AIF-201 D5a: the grid asks the table how to show itself.
                 '#include "cli/field_display.hpp"', '#include "cli/field_fit.hpp"',
                 '#include "cli/picture.hpp"',
                 '#include <wx/bookctrl.h>',
                 '#include <algorithm>', '#include <cctype>', '#include <functional>',
                 '#include <map>', '#include <set>',
                 '#include <memory>', '#include <string>', '#include <vector>']
        pre += [
            '// R70: the frame\'s runtime contract (contract 4c) is TupleStream; the',
            '// data seam (gui/uidef/uidef_data.hpp, owner 2026-12-17) widens it to',
            '// every question a frame asks. The generated file OWNS its cursors for',
            '// the life of the window; the provider behind them is the HOST\'s.',
            '// The host\'s window half (wx_host.cpp): house icon on the frame.',
            'extern "C" void uidef_host_frame(wxFrame* frame);',
            '// Owner 2026-12-19: one text size for all house apps (the host reads it).',
            'extern "C" void uidef_host_frame_ready(wxFrame* frame);',
            'extern "C" void uidef_host_dress(wxWindow* top);',
            '',
            'std::vector<std::unique_ptr<uidef::data::Cursor>> g_streams;',
            '// Which engine column each grid column shows (from the first row).',
            'std::map<wxListCtrl*, std::vector<dottalk::TupleColumn>> g_grid_cols;',
            '',
            '// Start-up (owner 2026-12-17: "about a 20 second start time on the',
            '// app"; Grimwood: 165 SELECTs + 156 META in 17 s, every grid of every',
            '// tab read before the window showed). A grid is read when it is ON',
            '// SCREEN: one that is not (window not shown yet, a tab not current)',
            '// is remembered with its cursor and read when a tab change shows it.',
            '// The cursor keeps its filter, so a drill-down aimed at a hidden child',
            '// is read with the latest parent row when the child appears.',
            'struct UidefPending { uidef::data::Cursor* stream; std::size_t rows; };',
            'std::map<wxListCtrl*, UidefPending> g_pending;',
            'std::set<wxListCtrl*> g_self_refill;            // edit grids re-read themselves',
            'std::function<void(wxListCtrl*)> g_on_filled;   // drill-down: pick row 1',
            'std::function<void()> g_after_fill;             // status bar: the grid on screen',
            'std::function<wxListCtrl*(wxListCtrl*)> g_drill_parent;   // a child\'s master, or null',
            '',
            '// Shown and on the current page of every notebook above it. Window',
            '// flags only, so it is true as soon as Show() returns (not when the',
            '// window manager maps it).',
            'static bool uidef_visible(wxWindow* w) {',
            '    for (; w; w = w->GetParent()) {',
            '        if (!w->IsShown()) return false;',
            '        auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent());',
            '        if (book && book->GetCurrentPage() != w) return false;',
            '        if (w->IsTopLevel()) return true;',
            '    }',
            '    return false;',
            '}',
            '',
            'static void uidef_fill_grid(wxListCtrl* grid, uidef::data::Cursor& s,',
            '                            std::size_t max_rows);',
            '',
            '// Read every remembered grid that is now on screen. from_tab: a tab',
            '// change, where an edit grid re-reads itself (uidef_edit_wire).',
            '[[maybe_unused]] static void uidef_fill_pending(bool from_tab) {',
            '    std::vector<wxListCtrl*> due;',
            '    for (const auto& [g, p] : g_pending)',
            '        if (uidef_visible(g) && !(from_tab && g_self_refill.count(g))) due.push_back(g);',
            '    // A drill-down child whose master is still unread waits: the master\'s',
            '    // first row reads it, filtered (else it is read twice, once unfiltered).',
            '    if (g_drill_parent)',
            '        due.erase(std::remove_if(due.begin(), due.end(), [](wxListCtrl* g) {',
            '            wxListCtrl* m = g_drill_parent(g);',
            '            return m && g_pending.count(m) && uidef_visible(m);',
            '        }), due.end());',
            '    for (wxListCtrl* g : due) {',
            '        const auto it = g_pending.find(g);',
            '        if (it == g_pending.end()) continue;   // read meanwhile by a drill-down',
            '        const UidefPending p = it->second;',
            '        uidef_fill_grid(g, *p.stream, p.rows);',
            '        if (g_on_filled) g_on_filled(g);',
            '    }',
            '    if (!due.empty() && g_after_fill) g_after_fill();',
            '}',
            '',
            '// One remembered grid, if it is one (an edit grid\'s own tab handler).',
            '[[maybe_unused]] static bool uidef_fill_if_pending(wxListCtrl* g) {',
            '    const auto it = g_pending.find(g);',
            '    if (it == g_pending.end()) return false;',
            '    const UidefPending p = it->second;',
            '    uidef_fill_grid(g, *p.stream, p.rows);',
            '    if (g_on_filled) g_on_filled(g);',
            '    if (g_after_fill) g_after_fill();',
            '    return true;',
            '}',
            '',
            '// After the window is shown: read what is on screen, and from then on',
            '// read a remembered grid when a tab change shows it.',
            '[[maybe_unused]] static void uidef_fill_start(wxWindow* top) {',
            '    uidef_fill_pending(false);',
            '    top->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [top](wxBookCtrlEvent& ev) {',
            '        ev.Skip();',
            '        top->CallAfter([] { uidef_fill_pending(true); });',
            '    });',
            '}',
            '',
            '// Contract 4b(c): the statusbar renders ONE stream\'s status_line(). With',
            '// several bound grids the one source is the grid the user is on -- the',
            '// visible page\'s grid, or the grid last clicked -- as an Access or VFP',
            '// status bar follows the active control (owner go, 2026-12-16). A row',
            '// click moves that table\'s record pointer to the row; nothing is written.',
            'struct UidefBound {',
            '    wxListCtrl* grid;',
            '    uidef::data::Cursor* stream;',
            '    int slot;',
            '};',
            'std::vector<UidefBound> g_bound;',
            '',
            '[[maybe_unused]] static void uidef_status_from(wxFrame* f, const UidefBound& b, bool go_selected) {',
            '    if (b.slot < 0) return;',
            '    std::uint64_t rn = 0;',
            '    if (go_selected) {',
            '        const long sel = b.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);',
            '        if (sel >= 0) rn = static_cast<std::uint64_t>(b.grid->GetItemData(sel));',
            '    }',
            '    f->SetStatusText(wxString::FromUTF8(b.stream->status(rn).c_str()));',
            '}',
            '',
            '// One SOURCE relation shown as master and detail on one page: the',
            '// child grid is refilled with the rows whose ON field equals the',
            '// clicked parent row\'s (a FOR filter on the child\'s own stream).',
            'struct UidefDrill {',
            '    wxListCtrl* parent;',
            '    wxListCtrl* child;',
            '    uidef::data::Cursor* parent_stream;',
            '    uidef::data::Cursor* child_stream;',
            '    std::string on;',
            '    int rows;',
            '};',
            'std::vector<UidefDrill> g_drill;',
            'static void uidef_fill_grid(wxListCtrl* grid, uidef::data::Cursor& s,',
            '                            std::size_t max_rows);',
            '',
            '[[maybe_unused]] static void uidef_drill(const UidefDrill& d) {',
            '    std::string val;',
            '    char type = \'C\';',
            '    if (!d.parent_stream->field_text(d.on, val, type)) return;',
            '    const bool num = type == \'N\' || type == \'F\' || type == \'I\' || type == \'B\' || type == \'Y\';',
            '    const std::string expr = d.on + " = " + (num ? (val.empty() ? std::string("0") : val)',
            '                                                 : "\\"" + val + "\\"");',
            '    // The child\'s own cursor reads (R70.5: its area drives and is the',
            '    // relation anchor), then the parent is the current table again.',
            '    d.child_stream->set_filter(expr);',
            '    uidef_fill_grid(d.child, *d.child_stream, static_cast<std::size_t>(d.rows));',
            '    d.parent_stream->focus();',
            '    // A child that is itself a parent on this page passes the drill on.',
            '    for (const auto& n : g_drill)',
            '        if (n.parent == d.child && d.child->GetItemCount() > 0) {',
            '            d.child->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);',
            '            break;',
            '        }',
            '}',
            '',
            '// True when `grid` is on the page the user sees below `page`: every',
            '// notebook between them has the grid\'s branch as its current page.',
            '// A page with sub-tabs holds the grids of ALL its sub-tabs, so',
            '// "first bound grid under the page" named a hidden one (the Cascade',
            '// app showed CASCADE_Customers over the AR invoices sub-tab).',
            '[[maybe_unused]] static bool uidef_on_current_page(wxWindow* grid, wxWindow* page) {',
            '    for (wxWindow* w = grid; w && w != page; w = w->GetParent()) {',
            '        auto* book = dynamic_cast<wxBookCtrlBase*>(w->GetParent());',
            '        if (book && book->GetCurrentPage() != w) return false;',
            '    }',
            '    return true;',
            '}',
            '',
            '[[maybe_unused]] static void uidef_status_follow(wxFrame* f) {',
            '    for (const auto& b : g_bound) {',
            '        const UidefBound bb = b;',
            '        b.grid->Bind(wxEVT_LIST_ITEM_SELECTED, [f, bb](wxListEvent& e) {',
            '            uidef_status_from(f, bb, true);',
            '            for (const auto& d : g_drill)',
            '                if (d.parent == bb.grid) uidef_drill(d);',
            '            uidef_status_from(f, bb, false);',
            '            e.Skip();',
            '        });',
            '    }',
            '    for (const auto& d : g_drill)',
            '        if (d.parent->GetItemCount() > 0)',
            '            d.parent->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);',
            '    // A parent read later (it was not on screen at start) picks its first',
            '    // row the same way, so its children follow it.',
            '    g_on_filled = [](wxListCtrl* g) {',
            '        if (g->GetItemCount() == 0 ||',
            '            g->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED) >= 0) return;',
            '        for (const auto& d : g_drill)',
            '            if (d.parent == g) {',
            '                g->SetItemState(0, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);',
            '                return;',
            '            }',
            '    };',
            '    g_drill_parent = [](wxListCtrl* g) -> wxListCtrl* {',
            '        for (const auto& d : g_drill) if (d.child == g) return d.parent;',
            '        return nullptr;',
            '    };',
            '    g_after_fill = [f] {',
            '        for (const auto& b : g_bound)',
            '            if (uidef_visible(b.grid)) { uidef_status_from(f, b, true); return; }',
            '    };',
            '    f->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [f](wxBookCtrlEvent& e) {',
            '        e.Skip();',
            '        auto* nb = dynamic_cast<wxBookCtrlBase*>(e.GetEventObject());',
            '        wxWindow* page = nb ? nb->GetCurrentPage() : nullptr;',
            '        if (!page) return;',
            '        for (const auto& b : g_bound)',
            '            if (page->IsDescendant(b.grid) && uidef_on_current_page(b.grid, page)) {',
            '                uidef_status_from(f, b, true);',
            '                return;',
            '            }',
            '    });',
            '    if (!g_bound.empty()) uidef_status_from(f, g_bound.front(), false);',
            '}',
            '',
            '// R83, contract 10. The DOCUMENT names its tables; it does not say',
            '// where they are -- that is a workspace fact (R82). Until this',
            '// existed the host read a CSV out of UIDEF_TABLES, so the tables a',
            '// generated frontend opened came from the ENVIRONMENT and the',
            '// document\'s own SOURCE was never consulted. Emitted under the',
            '// same gate as uidef_attach_source so the pair cannot go missing',
            '// separately (correction 54).',
            'const std::vector<std::string>& uidef_source_tables() {',
            '    static const std::vector<std::string> t = {',
           ] + ['        %s,' % cstr(src_tables[a]) for a in src_aliases
                if src_tables.get(a)] + [
            '    };',
            '    return t;',
            '}',
            '',
            '// R72. The DOCUMENT contributes its SOURCE relation graph; the HOST',
            '// owns when it happens and unwinds it. This is run_shell()\'s shape',
            '// (src/cli/shell.cpp: attach at 532-534, detach at 777-783), not a',
            '// new arrangement -- and the detach half is what R70 was missing.',
            'void uidef_attach_source() {',
            '    uidef::data::provider().attach({',
           ] + REL_LINES + [
            '    }, %s);' % REL_ANCHOR,
            '}',
            '',
           ] + ([
            '// R74. `ENROLL : n` was a literal n, and `-> ENROLL ON SID` was',
            '// drawn from SOURCE with no counts, because the generator had no',
            '// source for either. relations_api has both, under a comment in',
            '// set_relations.hpp that reads "Debug / UI" -- the house shipped a',
            '// UI-facing relation surface and these frames rendered placeholders',
            '// beside it. Called after uidef_attach_source and a positioned',
            '// parent; before that there is nothing true to show.',
                        'static void uidef_fill_summary(wxStaticText* t, const std::string& child) {',
            '    const int n = uidef::data::provider().match_count(child);',
            '    t->SetLabel(wxString::FromUTF8(',
            '        (child + " : " + std::to_string(n)).c_str()));',
            '}',
            '',
            ''] if live_summaries else []) + ([
                        'static void uidef_fill_tree(wxTreeCtrl* tree) {',
            '    const auto rows = uidef::data::provider().tree_lines(8);',
            '    if (rows.empty()) return;   // keep the SOURCE-drawn shape',
            '    tree->DeleteAllItems();',
            '    std::vector<wxTreeItemId> stack;',
            '    for (const auto& r : rows) {',
            '        const std::string& ln = r;',
            '        std::size_t indent = 0;',
            '        while (indent < ln.size() && ln[indent] == \' \') ++indent;',
            '        const std::size_t depth = indent / 2;',
            '        const wxString text = wxString::FromUTF8(ln.substr(indent).c_str());',
            '        if (stack.empty()) { stack.push_back(tree->AddRoot(text)); continue; }',
            '        if (depth >= stack.size()) stack.resize(depth, stack.back());',
            '        else stack.resize(depth);',
            '        if (stack.empty()) { stack.push_back(tree->AddRoot(text)); continue; }',
            '        stack.push_back(tree->AppendItem(stack.back(), text));',
            '    }',
            '    if (!stack.empty()) tree->ExpandAll();',
            '}',
            '',
            ''] if live_trees else []) + [
            'void uidef_detach_source() {',
            '    g_streams.clear();          // cursors hold engine state: die first',
            '    // The exit messages, while the program is still running: relations',
            '    // off, close the files, shut down (CLOSE ALL, then SHUTDOWN and',
            '    // shutdown.ini, as the shell does at QUIT; owner 2026-12-17: "the',
            '    // gui can send a message to the engine to close the files"). Left to',
            '    // static teardown, tables closed after registries they call into',
            '    // were gone: access violation at close on Windows MSVC (2026-12-17).',
            '    auto& data = uidef::data::provider();',
            '    data.detach();',
            '    data.close_all();',
            '    data.shutdown();',
            '}',
            '',
            '// AIF-201 D5a (2026-12-16). A generated grid shows a table the way the',
            '// table describes itself: DESCRIBE\'s caption heads the column, the stored',
            '// format (a TRANSFORM picture) shapes the cell, the align hint aligns it,',
            '// FIT\'s width sizes it, and a hidden field gets a zero-width column. A',
            '// table with nothing stored shows its field names and raw values, as',
            '// before. One description per work area, read once per fill.',
            'static const cli::fielddisp::FieldDescription*',
            'uidef_describe(std::map<int, std::vector<cli::fielddisp::FieldDescription>>& cache,',
            '               const dottalk::TupleColumn& c) {',
            '    if (c.area_slot < 0 || c.field.empty()) return nullptr;',
            '    auto it = cache.find(c.area_slot);',
            '    if (it == cache.end())',
            '        it = cache.emplace(c.area_slot, uidef::data::provider().describe(c.area_slot)).first;',
            '    auto up = [](std::string v) {',
            '        for (char& ch : v) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));',
            '        return v;',
            '    };',
            '    const std::string want = up(c.field);',
            '    for (const auto& d : it->second) if (up(d.name) == want) return &d;',
            '    return nullptr;',
            '}',
            '',
            '// The only place rows enter a generated grid. next_page(max_rows) is the',
            '// paging verb (contract 4c); the house clamps max_rows to 1..200 and the',
            '// generator has already clamped RowLimit to the same range.',
            '//',
            '// R70.4. The generator declares one column per comma-separated spec, which',
            '// is right for `alias.field` and WRONG for `*` and `alias.*`: those are one',
            '// spec and N values, and N is a property of the SCHEMA, which the generator',
            '// does not have. So the columns are reconciled against the engine on the',
            '// first row: the arity comes from TupleRow::columns, the labels from',
            '// DESCRIBE (AIF-201 D5a), falling back to the engine\'s column name.',
            'static void uidef_fill_grid(wxListCtrl* grid, uidef::data::Cursor& s,',
            '                            std::size_t max_rows) {',
            '    grid->DeleteAllItems();',
            '    if (!uidef_visible(grid)) { g_pending[grid] = UidefPending{&s, max_rows}; return; }',
            '    g_pending.erase(grid);',
            '    long row = 0;',
            '    bool reconciled = false;',
            '    std::map<int, std::vector<cli::fielddisp::FieldDescription>> described;',
            '    std::vector<const cli::fielddisp::FieldDescription*> descs;',
            '    const int cell = std::max(1, grid->GetCharWidth());',
            '    auto shown = [&](std::size_t c, const std::string& raw) {',
            '        const auto* d = c < descs.size() ? descs[c] : nullptr;',
            '        if (!d) return raw;',
            '        std::string v = raw;',
            '        const auto b = v.find_first_not_of(\' \');',
            '        v.erase(0, b == std::string::npos ? v.size() : b);',
            '        const auto e = v.find_last_not_of(\' \');',
            '        v.erase(e == std::string::npos ? 0 : e + 1);',
            '        // A blank value stays blank: a picture over "" prints its',
            '        // punctuation (" ,  , .") and blank N/F is SQL NULL over ODBC.',
            '        if (v.empty() || d->format.empty()) return v;',
            '        return cli::picture::apply_for_type(raw, d->type, d->format);',
            '    };',
            '    for (const auto& t : s.page(max_rows)) {',
            '        if (t.values.empty()) continue;',
            '        if (!reconciled) {',
            '            const int have = grid->GetColumnCount();',
            '            const int want = static_cast<int>(t.values.size());',
            '            for (int c = have; c < want; ++c)',
            '                grid->InsertColumn(c, wxEmptyString, wxLIST_FORMAT_LEFT, 90);',
            '            descs.assign(static_cast<std::size_t>(want), nullptr);',
            '            for (int c = 0; c < want; ++c) {',
            '                const auto uc = static_cast<std::size_t>(c);',
            '                if (uc >= t.columns.size()) continue;',
            '                const auto* d = uidef_describe(described, t.columns[uc]);',
            '                descs[uc] = d;',
            '                std::string nm = t.columns[uc].name;',
            '                if (d) nm = d->caption.empty() ? d->name : d->caption;',
            '                if (nm.empty()) continue;',
            '                wxListItem col;',
            '                col.SetMask(wxLIST_MASK_TEXT | wxLIST_MASK_FORMAT);',
            '                col.SetText(wxString::FromUTF8(nm.c_str()));',
            '                col.SetAlign(d && d->align == "right" ? wxLIST_FORMAT_RIGHT : wxLIST_FORMAT_LEFT);',
            '                grid->SetColumn(c, col);',
            '                if (d) {',
            '                    const int cells = d->hidden ? 0',
            '                        : std::max(d->display_width, cli::fielddisp::text_cells(nm));',
            '                    grid->SetColumnWidth(c, cells == 0 ? 0 : (cells * 6 / 5 + 2) * cell);',
            '                }',
            '            }',
            '            g_grid_cols[grid] = t.columns;',
            '            reconciled = true;',
            '        }',
            '        const long i = grid->InsertItem(',
            '            row, wxString::FromUTF8(shown(0, t.values[0]).c_str()));',
            '        // The row\'s record number, from the tuple\'s own provenance, so a',
            '        // click can position the table (status bar follows the grid).',
            '        for (const auto& fr : t.fragments)',
            '            if (fr.recno > 0 && !t.columns.empty() && fr.area_slot == t.columns[0].area_slot) {',
            '                grid->SetItemData(i, static_cast<wxUIntPtr>(fr.recno));',
            '                break;',
            '            }',
            '        for (std::size_t c = 1; c < t.values.size(); ++c)',
            '            grid->SetItem(i, static_cast<int>(c),',
            '                          wxString::FromUTF8(shown(c, t.values[c]).c_str()));',
            '        ++row;',
            '    }',
            '}',
            '']
    if edit and edit_grids:
        head += ['#include <wx/textdlg.h>', '#include <wx/msgdlg.h>', '#include <wx/choicdlg.h>',
                 '#include <wx/bookctrl.h>',
                 '#include <wx/dialog.h>', '#include <wx/sizer.h>', '#include <wx/textctrl.h>', '#include <wx/stattext.h>',
                 '#include <sstream>']
        pre += [
            '// Editing (owner go 2026-12-16). No second write path: a cell edit is',
            '// staged through the data seam (in-process: the Workbench\'s',
            '// stage_field_edit, field rules, width, gates, "changed while open",',
            '// TABLE buffer), and Commit / Roll back are the engine\'s own COMMIT /',
            '// ROLLBACK on that table. The grid shows staged values because the',
            '// tuple builder overlays the TABLE buffer.',
            'struct UidefEdit {',
            '    wxListCtrl* grid;',
            '    uidef::data::Cursor* stream;',
            '    int slot;',
            '    int rows;',
            '    int col = -1;',
            '    int guess = -1;',
            '};',
            'std::vector<std::unique_ptr<UidefEdit>> g_edits;',
            '',
            'static void uidef_edit_refill(UidefEdit& e, long keep_row) {',
            '    uidef_fill_grid(e.grid, *e.stream, static_cast<std::size_t>(e.rows));',
            '    if (keep_row >= 0 && keep_row < e.grid->GetItemCount()) {',
            '        e.grid->SetItemState(keep_row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED);',
            '        e.grid->EnsureVisible(keep_row);',
            '    }',
            '}',
            '',
            'static void uidef_edit_say(wxWindow* w, const std::string& text) {',
            '    wxMessageBox(wxString::FromUTF8(text.c_str()), "Cascade", wxOK | wxICON_INFORMATION, w);',
            '}',
            '',
            'static void uidef_edit_cell(UidefEdit& e, long row) {',
            '    if (row < 0) return;',
            '    auto it = g_grid_cols.find(e.grid);',
            '    if (it == g_grid_cols.end() || it->second.empty()) return;',
            '    if (e.col < 0 || e.col >= static_cast<int>(it->second.size())) {',
            '        // No column from the pointer (keyboard, or a platform whose list',
            '        // control cannot hit-test a column): ask which field.',
            '        wxArrayString names;',
            '        for (int c = 0; c < e.grid->GetColumnCount(); ++c) {',
            '            wxListItem li; li.SetMask(wxLIST_MASK_TEXT);',
            '            e.grid->GetColumn(c, li);',
            '            names.Add(li.GetText());',
            '        }',
            '        wxSingleChoiceDialog pick(e.grid, "Which field?", "Edit value", names);',
            '        if (e.guess >= 0 && e.guess < static_cast<int>(names.size())) pick.SetSelection(e.guess);',
            '        if (pick.ShowModal() != wxID_OK) return;',
            '        e.col = pick.GetSelection();',
            '    }',
            '    const auto& tc = it->second[static_cast<std::size_t>(e.col)];',
            '    if (tc.area_slot != e.slot) { uidef_edit_say(e.grid, "Only this table\'s own fields can be edited here."); return; }',
            '    const auto rn = static_cast<std::uint64_t>(e.grid->GetItemData(row));',
            '    if (!rn) return;',
            '    auto& data = uidef::data::provider();',
            '    const auto fv = data.edit_begin(e.slot, rn, tc.field);',
            '    if (!fv.error.empty()) { uidef_edit_say(e.grid, fv.error); return; }',
            '    if (!fv.editable) { uidef_edit_say(e.grid, fv.reason); return; }',
            '    wxTextEntryDialog dlg(e.grid, "New value. It is staged: Commit edits writes it, Roll back drops it.",',
            '                          wxString::FromUTF8(fv.title.c_str()), wxString::FromUTF8(fv.text.c_str()));',
            '    uidef_host_dress(&dlg);',
            '    if (dlg.ShowModal() != wxID_OK) return;',
            '    const std::string err = data.edit_stage(e.slot, fv, std::string(dlg.GetValue().utf8_str()));',
            '    // A refused edit (someone changed the value first, a rule, the width)',
            '    // re-reads the grid too, so the value now stored is what shows.',
            '    if (!err.empty()) { uidef_edit_say(e.grid, err); uidef_edit_refill(e, row); return; }',
            '    uidef_edit_refill(e, row);',
            '}',
            '',
            'static void uidef_edit_finish(UidefEdit& e, bool commit) {',
            '    const std::string said = uidef::data::provider().edit_finish(e.slot, commit);',
            '    const long keep = e.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);',
            '    uidef_edit_refill(e, keep);',
            '    uidef_edit_say(e.grid, said);',
            '}',
            '',
            '// DQ-0047: delete the selected row (staged) after a confirmation.',
            'static void uidef_row_delete(UidefEdit& e) {',
            '    const long row = e.grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED);',
            '    if (row < 0) { uidef_edit_say(e.grid, "Select the row to delete first."); return; }',
            '    const auto rn = static_cast<std::uint64_t>(e.grid->GetItemData(row));',
            '    if (!rn) return;',
            '    auto& data = uidef::data::provider();',
            '    const auto r = data.row_delete_begin(e.slot, rn);',
            '    if (!r.error.empty()) { uidef_edit_say(e.grid, r.error); return; }',
            '    if (!r.editable) { uidef_edit_say(e.grid, r.reason); return; }',
            '    const std::string ask = "Delete " + r.text + "?\\n\\nIt is staged: Commit edits removes the row, Roll back keeps it.";',
            '    wxMessageDialog sure(e.grid, wxString::FromUTF8(ask.c_str()), "Delete row",',
            '                         wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION);',
            '    if (sure.ShowModal() != wxID_YES) return;',
            '    const std::string err = data.row_delete(e.slot, r);',
            '    if (!err.empty()) { uidef_edit_say(e.grid, err); uidef_edit_refill(e, row); return; }',
            '    uidef_edit_refill(e, row > 0 ? row - 1 : 0);',
            '}',
            '',
            '// DQ-0047: a form with one box per field the grid shows (never the key).',
            '// The row is written at once; the server returns the key it minted, and',
            '// the grid selects the new row when it is on the page shown.',
            'static void uidef_row_add(UidefEdit& e) {',
            '    auto& data = uidef::data::provider();',
            '    const auto nr = data.row_add_begin(e.slot);',
            '    if (!nr.error.empty()) { uidef_edit_say(e.grid, nr.error); return; }',
            '    if (!nr.reason.empty()) { uidef_edit_say(e.grid, nr.reason); return; }',
            '    wxDialog dlg(e.grid, wxID_ANY, "Add row", wxDefaultPosition, wxDefaultSize,',
            '                 wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);',
            '    auto* top = new wxBoxSizer(wxVERTICAL);',
            '    top->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(("The key (" + nr.key +',
            '        ") is minted when the row is written. Blank fields are left out.").c_str())), 0, wxALL, 8);',
            '    auto* form = new wxFlexGridSizer(2, 4, 8);',
            '    form->AddGrowableCol(1, 1);',
            '    std::vector<wxTextCtrl*> boxes;',
            '    for (std::size_t i = 0; i < nr.fields.size(); ++i) {',
            '        form->Add(new wxStaticText(&dlg, wxID_ANY, wxString::FromUTF8(nr.captions[i].c_str())),',
            '                  0, wxALIGN_CENTER_VERTICAL);',
            '        auto* box = new wxTextCtrl(&dlg, wxID_ANY, wxEmptyString, wxDefaultPosition, wxSize(260, -1));',
            '        box->SetName(wxString::FromUTF8(nr.fields[i].c_str()));',
            '        if (nr.types[i] == \'D\') box->SetHint("YYYY-MM-DD");',
            '        else if (nr.types[i] == \'L\') box->SetHint("T or F");',
            '        form->Add(box, 1, wxEXPAND);',
            '        boxes.push_back(box);',
            '    }',
            '    top->Add(form, 1, wxEXPAND | wxLEFT | wxRIGHT, 8);',
            '    top->Add(dlg.CreateStdDialogButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);',
            '    dlg.SetSizerAndFit(top);',
            '    uidef_host_dress(&dlg);',
            '    for (;;) {',
            '        if (dlg.ShowModal() != wxID_OK) return;',
            '        std::vector<std::pair<std::string, std::string>> values;',
            '        for (std::size_t i = 0; i < boxes.size(); ++i)',
            '            values.emplace_back(nr.fields[i], std::string(boxes[i]->GetValue().utf8_str()));',
            '        std::string key;',
            '        const std::string err = data.row_add(e.slot, values, key);',
            '        if (!err.empty()) { uidef_edit_say(&dlg, err); continue; }',
            '        uidef_edit_refill(e, -1);',
            '        const auto n = data.row_of_key(e.slot, key);',
            '        for (long i = 0; n && i < e.grid->GetItemCount(); ++i)',
            '            if (static_cast<std::uint64_t>(e.grid->GetItemData(i)) == n) {',
            '                e.grid->SetItemState(i, wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED,',
            '                                     wxLIST_STATE_SELECTED | wxLIST_STATE_FOCUSED);',
            '                e.grid->EnsureVisible(i);',
            '                break;',
            '            }',
            '        uidef_edit_say(e.grid, "Added the row with " + nr.key + " " + (key.empty() ? std::string("(not returned)") : key) +',
            '                       (n ? "." : "; it is not on the page shown."));',
            '        return;',
            '    }',
            '}',
            '',
            'static void uidef_edit_wire(wxListCtrl* grid, uidef::data::Cursor* s, int slot,',
            '                            int rows, wxButton* commit, wxButton* rollback,',
            '                            wxButton* add, wxButton* del) {',
            '    g_edits.push_back(std::make_unique<UidefEdit>(UidefEdit{grid, s, slot, rows}));',
            '    UidefEdit* e = g_edits.back().get();',
            '    g_self_refill.insert(grid);',
            '    // The column is where the pointer is when the row is activated. A',
            '    // mouse handler on the control is not portable: the generic wxListCtrl',
            '    // (GTK) delivers clicks to an inner window, not to the control.',
            '    grid->Bind(wxEVT_LIST_ITEM_ACTIVATED, [e](wxListEvent& ev) {',
            '        int flags = 0; long col = -1;',
            '        const wxPoint at = e->grid->ScreenToClient(wxGetMousePosition());',
            '        e->col = (e->grid->HitTest(at, flags, &col) >= 0 && col >= 0) ? static_cast<int>(col) : -1;',
            '        e->guess = -1;',
            '        for (int c = 0, x = 0; c < e->grid->GetColumnCount(); ++c) {',
            '            x += e->grid->GetColumnWidth(c);',
            '            if (at.x < x) { e->guess = c; break; }',
            '        }',
            '        uidef_edit_cell(*e, ev.GetIndex());',
            '        e->col = -1;',
            '    });',
            '    grid->Bind(wxEVT_LIST_KEY_DOWN, [e](wxListEvent& ev) {',
            '        if (ev.GetKeyCode() == WXK_F2) {',
            '            e->col = -1;',
            '            uidef_edit_cell(*e, e->grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));',
            '        }',
            '        else if (ev.GetKeyCode() == WXK_DELETE) uidef_row_delete(*e);',
            '        else ev.Skip();',
            '    });',
            '    commit->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { uidef_edit_finish(*e, true); });',
            '    rollback->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { uidef_edit_finish(*e, false); });',
            '    add->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { uidef_row_add(*e); });',
            '    del->Bind(wxEVT_BUTTON, [e](wxCommandEvent&) { uidef_row_delete(*e); });',
            '    // Owner 2026-12-17: refreshing is automatic, not a button. Besides the',
            '    // re-reads after an edit, Commit, Roll back, Add and Delete, the grid',
            '    // re-reads whenever a tab change brings it on screen (what others',
            '    // committed since). A tab change is a command event, so it reaches the',
            '    // top-level window from any notebook depth; one bind there per grid.',
            '    // Staged changes stay staged and still show.',
            '    if (wxWindow* top = wxGetTopLevelParent(grid))',
            '        top->Bind(wxEVT_NOTEBOOK_PAGE_CHANGED, [e](wxBookCtrlEvent& ev) {',
            '            ev.Skip();',
            '            e->grid->CallAfter([e] {',
            '                if (!uidef_visible(e->grid)) return;',
            '                // Never read yet (not on screen at start): its first read.',
            '                if (uidef_fill_if_pending(e->grid)) return;',
            '                uidef_edit_refill(*e, e->grid->GetNextItem(-1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED));',
            '            });',
            '        });',
            '}',

            '']
    if dispatch:
        head += ['#include "uidef_rt.h"', '#include <cstdio>']
        # Correction 50: this was `pre =`, which SILENTLY discarded the stream
        # block above whenever both flags were given. --dispatch and --stream are
        # independent modes and must compose; found by asking whether they did,
        # not by anything failing.
        pre += ['uidef::Runtime* g_rt = nullptr;',
               'std::shared_ptr<uidef::Scope> g_scope;',
               'wxWindow* g_scope_owner = nullptr;',
               'void uidef_register(uidef::Runtime&);   // the TARGET supplies these',
               'void uidef_after_init(wxWindow*);        // and its own entry point',
               '']
    # Without dispatch the app has nothing to do, so a run flag exits it after the
    # window is up. With dispatch the target's own `uidef_after_init` owns the exit,
    # and emitting both made the second argument quit before anything ran.
    tail = ([] if dispatch else
            ['  if (wxTheApp->argc > 1) CallAfter([]{ wxTheApp->ExitMainLoop(); });'])
    if any(r['KIND'].strip().lower() == 'menu' for r in objs):
        pre += ['std::map<std::string, int> g_menu_ids;']
    src = head + [''] + pre + dialogs + [
           'class App : public wxApp { public: bool OnInit() override {'] + (
           ['  static const std::vector<std::vector<std::string>> DOMAINS = {%s};'
            % ', '.join('{%s}' % ', '.join('"%s"' % a for a in d) for d in doms)]
           if dispatch else []) + body + [

           ] + tail + (
           # Correction 53: the OnExit override split `return true; } };` into
           # two lines for EVERY document, breaking the byte-identical guarantee
           # that is the whole argument for --stream being additive. The split
           # now happens only where there is an override to put between them.
           ['  return true; }',
            '  int OnExit() override { uidef_detach_source(); return 0; }',
            '};']
           if will_bind else ['  return true; } };']
           ) + ['wxIMPLEMENT_APP(App);']
    return "\n".join(src), notes, made[0]


if __name__ == '__main__':
    src, notes, n = generate(sys.argv[1], dispatch='--dispatch' in sys.argv,
                             stream='--stream' in sys.argv, edit='--edit' in sys.argv)
    args = [a for a in sys.argv[2:] if not a.startswith('--')]
    out = args[0] if args else None
    if out:
        open(out, 'w').write(src)
    print("%s -> %s   %d widget(s)" % (os.path.basename(sys.argv[1]), out or '(stdout)', n))
    for x in dict.fromkeys(notes):
        print("  " + x)
    if not out:
        print(src)
