"""A company as a set of drawing sheets: its own sheets first (who, what, with whom), then every table with its links.

A company brings Drawings(...) its schema, its year, where each table goes (areas) and functions that draw its own sheets. Every link is checked in the year
before anything is drawn, and a table that is new or renamed stops the script until it has a place. How boxes and lines are drawn: table_drawing.py.
"""
from __future__ import annotations

import argparse
import base64
import re
import sqlite3
from pathlib import Path

from . import Problem
from .chromium import print_pdf
from .table_drawing import FIR, G, INK, KINDS, PAPER, SOFT, Box, Router, esc, line, link_svg, place, rect, text, up, wide, wrap

BLUE, GRAY = "#235a78", "#66736d"
NUMBERS = "One Two Three Four Five Six Seven Eight Nine Ten".split()


def money(x):
    return f"${x:,.0f}"


def count(n):
    return f"{n:,} row" + ("" if n == 1 else "s")


def key_svg(x, y, dashed=True):
    """How to read the lines, in one row."""
    o = []
    for kind, (color, words) in KINDS.items():
        o += [rect(x, y - 11, 14, 14, color), text(x + 21, y + 1, words, 13, SOFT)]
        x += 44 + wide(words, 13)
    o.append(link_svg([(x, y - 4), (x + 90, y - 4)], 1, -1, False, False, True))
    o.append(text(x + 102, y + 1, "Many rows here, none or more, belong to exactly one there", 13, SOFT))
    x += 125 + wide("Many rows here, none or more, belong to exactly one there", 13)
    if dashed:
        o.append(line([(x, y - 4), (x + 50, y - 4)], INK, 1.5, ' stroke-dasharray="7 5"'))
        o.append(text(x + 60, y + 1, "Followed by the data, not declared", 13, SOFT))
        x += 60 + wide("Followed by the data, not declared", 13)
    return "".join(o), x


def card(x, y, w, title, rows, color=FIR, dashed=False, sub="", h=0):
    """A box with a heading and lines of text. A line that starts with * is bold."""
    head = 52 if sub else 36
    lines = [(bit, r.startswith("*")) for r in rows for bit in wrap(r.lstrip("*"), int((w - 24) / 6.7))]
    h = max(h, head + (14 + 19 * len(lines) if lines else 0))
    dash = ' stroke-width="1.5"' + (' stroke-dasharray="7 5"' if dashed else "")
    o = [rect(x + 4, y + 5, w, h, "#c9d1cd") if not dashed else "", rect(x, y, w, h, "#fff" if not dashed else PAPER, color, dash)]
    o.append(rect(x, y, w, head, color) if not dashed else "")
    ink = "#fff" if not dashed else color
    o.append(text(x + 12, y + 24, title, 17, ink, 800))
    if sub:
        o.append(text(x + 12, y + 42, sub, 13, "#e4ebe8" if not dashed else SOFT))
    for i, (s, bold) in enumerate(lines):
        o.append(text(x + 12, y + head + 21 + 19 * i, s, 13.5, INK, 600 if bold else 400))
    return "".join(o), h


def fork(x, y, xs, to, color=FIR):
    """A line down from (x, y) that branches to each of xs at height `to`."""
    mid = (y + to) / 2
    return line([(x, y), (x, mid)], color, 2) + line([(min([x, *xs]), mid), (max([x, *xs]), mid)], color, 2) + "".join(
        line([(a, mid), (a, to)], color, 2) for a in xs)


def band(xa, ya, xb, yb, h, c):
    """A stream of dollars or tubs, h high, from one place to another."""
    m = (xa + xb) / 2
    return (f'<path d="M{xa:g} {ya:.1f}C{m:g} {ya:.1f} {m:g} {yb:.1f} {xb:g} {yb:.1f}V{yb + h:.1f}C{m:g} {yb + h:.1f} {m:g} {ya + h:.1f} {xa:g} {ya + h:.1f}Z" '
            f'fill="{c}" fill-opacity=".38"/>')


def people_sheet(co, pe, color, town, names, notes):
    """Who answers to whom, two levels under the general manager. color and town: {plant: ...}, None is the office. names: {skill: words}."""
    boss = {}
    for p, row in pe.PEOPLE.items():
        boss.setdefault(row[5], []).append(p)

    def month(d):
        return f"{'Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec'.split()[int(d[5:7]) - 1]} {int(d[8:])}"

    def person(p, x, y, w):
        name, job, _t, plant, _c, _b, first, last, skills = pe.PEOPLE[p]
        rows = [f"{town[plant]}, {month(first)} to {month(last)}" if last else town[plant]]
        if skills:
            rows.append("Trained for " + ", ".join(names[k] for k in skills))
        if not last:
            return card(x, y, w, name, rows, color[plant], sub=job)
        return card(x, y, w, name, rows, color[plant], True, job)
    [chief] = boss[None]
    heads = sorted(boss[chief], key=lambda p: (pe.PEOPLE[p][2] != "OFFICE", pe.PEOPLE[p][3] or "", p))
    w, gap, x0 = 262, 24, 60
    W = 2 * x0 + len(heads) * (w + gap) - gap
    s, h = person(chief, W / 2 - 150, 160, 300)
    top = 160 + h + 70
    xs = [x0 + i * (w + gap) for i in range(len(heads))]
    o, low = [fork(W / 2, 160 + h, [x + w / 2 for x in xs], top), s], top
    for x, p in zip(xs, heads):
        s, h = person(p, x, top, w)
        o.append(s)
        y0, yy = top + h, top + h + 40
        for q in boss.get(p, []):
            if q in boss:
                raise Problem(f"{q} has people of their own: people_sheet draws two levels under the general manager")
            s, h = person(q, x + 22, yy, w - 22)
            o += [line([(x + 8, y0), (x + 8, yy + 26), (x + 22, yy + 26)], color[pe.PEOPLE[p][3]], 2), s]
            yy += h + 20
        low = max(low, yy)
    n = len(pe.PEOPLE)
    season = sum(1 for p in pe.PEOPLE.values() if p[7])
    lx = x0
    for label, c in ((town[None], color[None]), *((town[p[0]], color[p[0]]) for p in co.PLANTS)):
        o += [rect(lx, low + 28, 14, 14, c), text(lx + 21, low + 40, label, 14, SOFT)]
        lx += 60 + wide(label, 14)
    if season:
        o.append(rect(lx, low + 28, 24, 14, PAPER, FIR, ' stroke-dasharray="5 4" stroke-width="1.5"'))
        o.append(text(lx + 32, low + 40, f"Here for the busy season: {season} of the {n}", 14, SOFT))
    o.append(text(x0, low + 66, notes, 14, SOFT))
    return W, low + 80, "".join(o)


def trade_sheet(name, inside, came, went, notes):
    """Dollars in and out, to scale. came: [(who, what they sell, dollars)]. went: [(who, [more], dollars)]. inside: lines in the middle."""
    whole = sum(r[2] for r in went)
    W, top, scale, o = 1840, 190, 640 / whole, []
    tb, x1, x2, x3 = sum(r[2] for r in came), 420, 760, 1080
    x4 = 1400
    height = whole * scale
    o += [text(x1, top - 24, f"Suppliers billed us {money(tb)}", 17, "#235a78", 800, "end"),
          text(x4, top - 24, f"Customers were billed {money(whole)}", 17, FIR, 800)]
    ya, yb = top + 30, top + (height - tb * scale) / 2
    for who, sells, amount in came:
        h = amount * scale
        slot = max(h, 60)
        at = ya + (slot - h) / 2
        o += [band(x1, at, x2, yb, h, "#235a78"), rect(x1 - 12, at, 12, max(h, 2), "#235a78"),
              text(x1 - 24, at + h / 2 - 8, who, 15, INK, 800, "end"), text(x1 - 24, at + h / 2 + 10, sells, 13.5, SOFT, 400, "end"),
              text(x1 - 24, at + h / 2 + 28, money(amount), 14, INK, 600, "end")]
        ya += slot + 28
        yb += h
    o += [rect(x2, top, x3 - x2, height, FIR), text((x2 + x3) / 2, top + height / 2 - 44, name, 21, "#fff", 800, "middle")]
    for i, s in enumerate(inside):
        o.append(text((x2 + x3) / 2, top + height / 2 - 12 + 24 * i, s, 15, "#e4ebe8", 400, "middle"))
    yb, ya = top, top
    for who, parts, amount in went:
        h = amount * scale
        slot = max(h, 105)
        at = ya + (slot - h) / 2
        o += [band(x3, yb, x4 - 24, at, h, FIR), rect(x4 - 24, at, 12, max(h, 2), FIR)]
        ty = at + h / 2 - 9 * (len(parts) + 1) + 8
        o += [text(x4, ty, who, 18, INK, 800), text(x4, ty + 20, f"{money(amount)}, {f'{100 * amount / whole:.0f}%' if amount > whole / 200 else 'under 1%'} of sales", 15, INK, 600)]
        o += [text(x4, ty + 41 + 19 * i, p, 14, SOFT) for i, p in enumerate(parts)]
        ya += slot + 26
        yb += h
    low = max(ya, top + height) + 34
    o.append(text(60, low, notes, 14, SOFT))
    return W, low + 10, "".join(o)


CSS = """
@FONTS@
:root{color-scheme:light}
*{box-sizing:border-box;min-width:0}
html{scroll-padding-top:16px}
body{margin:0;background:#c9d1cd;color:#1d2925;font:16px/1.55 @FAMILY@;overflow-x:clip}
header{background:#17392f;color:#fff;padding:36px max(3vw,16px) 28px}
h1{margin:0;font-size:clamp(32px,4.5vw,50px);line-height:1.05;font-weight:800;text-wrap:balance}
header p{max-width:68ch;margin:14px 0 0}
nav{display:flex;flex-wrap:wrap;gap:4px 22px;margin-top:18px}
nav a{color:#fff;padding:10px 0;font-weight:600;text-underline-offset:4px}
main{padding:24px max(3vw,16px) 40px}
section{margin-bottom:34px}
.bar{display:flex;justify-content:flex-end;margin-bottom:8px}
button{min-height:44px;padding:0 18px;border:2px solid #17392f;background:#f6f8f7;color:#17392f;font:600 16px @FAMILY@;cursor:pointer}
button:hover{background:#17392f;color:#fff}
:focus-visible{outline:3px solid #b8430f;outline-offset:2px}
.scroll{overflow-x:auto;background:#f6f8f7}
svg{display:block;width:100%;min-width:1100px;height:auto;font-family:@FAMILY@}
.big svg{width:var(--w);min-width:var(--w)}
footer{padding:0 max(3vw,16px) 48px;max-width:80ch}
footer h2{font-size:22px;line-height:1.2;margin:0 0 8px}
footer li{margin-bottom:6px}
@page{size:17in 11in;margin:0}
@media print{header,footer,.bar{display:none}body{background:#f6f8f7}main{padding:0}
section{margin:0;height:11in;break-after:page;break-inside:avoid;overflow:hidden}section:last-child{break-after:auto}
.scroll{overflow:visible}svg,.big svg{width:17in;min-width:0;height:11in}*{-webkit-print-color-adjust:exact;print-color-adjust:exact}}
""".strip()

SCRIPT = """{document.querySelectorAll('button').forEach(b=>b.addEventListener('click',()=>{const s=b.closest('section').querySelector('.scroll'),
v=s.querySelector('svg'),on=s.classList.toggle('big');b.textContent=on?'Fit to width':'Full size';b.setAttribute('aria-pressed',on);
v.style.setProperty('--w',v.viewBox.baseVal.width+'px')}))}"""


class Drawings:
    def __init__(self, name, schema, db, out, year, own, areas, heart, everyday, followed, script, page, colors=None, fonts="", family="", extra_heart=(),
                 unused=()):
        """name: the company. own: how many sheets of its own come before the tables. heart: columns of the tables that matter most, by their everyday names.
        followed: links the data follows and the schema does not declare; the last item of each may limit it to some rows. extra_heart: tables whose undeclared links the
        heart shows too. unused: declared links this company has no rows for, as (table, fields). page: the words around the sheets. colors: {a color of the kit: this company's}. fonts, family: its letters."""
        self.name, self.T, self.order, self.db_file, self.out, self.year = name, schema, list(schema), Path(db), Path(out), year
        self.data_sheet_no, self.areas, self.heart, self.everyday, self.followed = own + 1, areas, heart, everyday, followed
        self.script, self.page, self.colors, self.extra_heart, self.unused = script, page, colors or {}, extra_heart, unused
        self.css = CSS.replace("@FONTS@", fonts).replace("@FAMILY@", family)
        self.sheet_of = {t: self.data_sheet_no + 1 + i for i, (_n, _s, cols) in enumerate(areas) for c in cols for t in c}

    def open(self):
        if not self.db_file.exists():
            raise Problem(f"{self.db_file} is missing: make the year first")
        self.db = sqlite3.connect(self.db_file.as_uri() + "?mode=ro", uri=True)
        self.rows = {t: self.ask(f'SELECT COUNT(*) FROM "{t}"')[0][0] for t in self.order}
        return self

    def links(self):
        """Every link: (table, fields, table it points to, its key, declared?)."""
        out = [(t, tuple(a), p, tuple(b), True) for t in self.order for a, p, b in self.T[t]["fks"]]
        return out + [(*f[:4], False) for f in self.followed]

    def ask(self, sql, *args):
        return self.db.execute(sql, args).fetchall()

    def broken(self):
        """Tables without one place on the sheets, and links that point at nothing."""
        placed = [t for _n, _s, cols in self.areas for c in cols for t in c]
        bad = [f"{t} is not on exactly one sheet: give it a place in AREAS" for t in self.order if placed.count(t) != 1]
        bad += [f"{t} is on a sheet but not in the schema" for t in {*placed, *self.everyday} - set(self.order)]
        if bad:
            return bad
        for t, a, p, b, *where in [(*x[:4],) for x in self.links() if x[4]] + self.followed:
            some = " AND ".join([f"c.\"{f}\" IS NOT NULL AND c.\"{f}\" <> ''" for f in a] + [f"c.{w}" for w in where])
            same = " AND ".join(f'p."{y}" = c."{x}"' for x, y in zip(a, b))
            n, lost = self.ask(f'SELECT COUNT(*), SUM(NOT EXISTS (SELECT 1 FROM "{p}" p WHERE {same})) FROM "{t}" c WHERE {some}')[0]
            idle = (t, tuple(a)) in self.unused
            if lost or bool(n) == idle:
                bad.append(f"{t} ({', '.join(a)}) -> {p}: {lost or 0} of {n} rows point at nothing" + ("; take it out of the unused links" if n and idle else "" if n else "; no row uses it"))
        return bad

    def in_heart(self, x):
        """The declared links between the tables of HEART, and those of extra_heart."""
        return x[0] in self.everyday and x[2] in self.everyday and (x[4] or x[0] in self.extra_heart)

    def table_box(self, t, on_sheet, full):
        held = {}
        mine = [x for x in self.links() if x[0] == t and (full or self.in_heart(x))]
        for _t, a, p, _b, _d in mine:
            held.setdefault(a[0], []).append(p)
        linked = {f for x in mine for f in x[1]}
        rows = []
        for name, typ, _null, desc in self.T[t]["cols"]:
            if not full and name not in self.T[t]["pk"] and name not in linked:
                continue
            away = [] if not full else [p for p in held.get(name, []) if p not in on_sheet]
            note = "to " + ", ".join(f"{p} ({self.sheet_of[p]})" for p in away) if away else ""
            rows.append((name, typ if full else "", desc if full else "", name in self.T[t]["pk"], name in linked, note))
        foot = []
        if full:
            users = {}
            for x in self.links():
                if x[2] == t and x[0] not in on_sheet:
                    users.setdefault(self.sheet_of[x[0]], set()).add(x[0])
            if users:
                foot = ["Used by " + "; ".join(f"{', '.join(sorted(v))} ({k})" for k, v in sorted(users.items()))]
        title = self.T[t]["desc"].replace("PRIVATE: ", "")
        title = title[0].upper() + title[1:]
        if not full:
            return Box(t, t, self.T[t]["kind"], rows, count(self.rows[t]))
        return Box(t, title, self.T[t]["kind"], rows, count(self.rows[t]), foot, self.T[t]["desc"].startswith("PRIVATE"))

    def data_sheet(self, columns, full=True):
        here = {t for c in columns for t in c}
        boxes = {t: self.table_box(t, here, full) for c in columns for t in c}
        top = 190
        if not full:
            for t, b in boxes.items():
                b.name, b.title = self.everyday[t], t
                b.w = up(max(210, wide(b.name, 19) + wide(b.count, 12) + 50))
        w, bottom = place(columns, boxes, top)
        edges = [(t, a, p, b, d) for t, a, p, b, d in self.links() if t in here and p in here]
        if not full:
            edges = [e for e in edges if self.in_heart((*e,))]
        router = Router(boxes, w, bottom + 60, top - 40)
        nulls = {t: {c[0] for c in self.T[t]["cols"] if c[2]} for t in here}
        drawn, low = [], 0

        def far(e):
            a, b = boxes[e[0]], boxes[e[2]]
            return abs(a.x - b.x) + abs(a.y - b.y), e[0], e[1]
        for t, a, p, b, declared in sorted(edges, key=far):
            way = router.route(boxes[t], (boxes[t].y + boxes[t].at[a[-1] if t == p else a[0]]) // G,
                               boxes[p], (boxes[p].y + boxes[p].at.get(b[0], 60)) // G)
            low = max([low] + [y for _x, y in way[0]])
            drawn.append(link_svg(*way, set(a) == set(self.T[t]["pk"]), any(f in nulls[t] for f in a), declared))
        return w, max(bottom + 40, low + 30), "".join(drawn) + "".join(b.svg() for b in boxes.values()), len(edges)

    def sheets(self, own):
        """own: [(title, what it shows, width, height, drawing)]"""
        if len(own) != self.data_sheet_no - 1:
            raise Problem(f"{len(own)} sheets of its own, and {self.data_sheet_no - 1} were promised")
        w, h, body, _n = self.data_sheet(self.heart, False)
        out = [*own, ("Entity relationships: the heart of the data", self.page["heart"], w, h, body)]
        for name, says, cols in self.areas:
            w, h, body, _n = self.data_sheet(cols)
            out.append((f"Entity relationships: {name[0].lower() + name[1:]}", says, w, h, body))
        return out

    def frame(self, n, total, title, says, w, h, body):
        """The sheet's border, heading and title block, in the shape of 11 by 17 inch paper."""
        data = n >= self.data_sheet_no
        key, need = key_svg(60, 0) if data else ("", 0)
        bw = 620
        w = max(w, need + 60, 60 + wide(title, 43) + 40 + bw)
        full = h + (60 if data else 50)
        H = full
        W = max(w, H * 17 / 11)            # never taller than the paper
        dx, dy = (W - w) / 2, (H - full) / 2.6
        o = [f'<svg viewBox="0 0 {W:.0f} {H:.0f}" role="img" aria-label="{esc(title)}. {esc(says)}" style="--w:{W:.0f}px">', rect(0, 0, W, H, PAPER),
             rect(18, 18, W - 36, H - 36, "none", FIR, ' stroke-width="2"'),
             text(60, 78, title, 38, FIR, 800), text(60, 110, says, 18, SOFT)]
        o.append(f'<g transform="translate({dx:.0f} {dy:.0f})">{body}</g>')
        if data:
            o.append(f'<g transform="translate(0 {H - 38:.0f})">{key}</g>')
        x, yy = W - 18 - bw, 18
        o += [rect(x, yy, bw, 62, "#fff", FIR, ' stroke-width="2"'), line([(x + 500, yy), (x + 500, yy + 62)], FIR, 1),
              text(x + 14, yy + 25, self.name, 17, FIR, 800), text(x + 14, yy + 47, f"Fictional teaching company. Year {self.year}. Not affiliated with or endorsed by SAP SE.", 12, SOFT),
              text(x + 560, yy + 23, "Sheet", 12, SOFT, 400, "middle"), text(x + 560, yy + 48, f"{n} of {total}", 20, FIR, 800, "middle")]
        return "".join(o) + "</svg>"

    def build(self, own):
        bad = self.broken()
        if bad:
            raise Problem("\n".join(bad))
        done, n_links = self.sheets(own()), len(self.links())
        total = len(done)
        svgs = [self.frame(i, total, *s) for i, s in enumerate(done, 1)]
        declared = sum(1 for x in self.links() if x[4])
        nav = "".join(f'<a href="#sheet-{i}">{i}. {esc(s[0].replace("Entity relationships: ", "").capitalize() if "Entity" in s[0] else s[0])}</a>' for i, s in enumerate(done, 1))
        body = "\n".join(f'<section id="sheet-{i}"><div class="bar"><button type="button" aria-pressed="false" id="size-{i}">Full size</button></div>'
                         f'<div class="scroll">{v}</div></section>' for i, v in enumerate(svgs, 1))
        words = dict(total=total, tables=len(self.order), rows=f"{sum(self.rows.values()):,}", year=self.year, links=n_links)
        done = f"""<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>{self.page["name"]} drawings</title>
<meta name="claude:search" content="{self.page["about"].format(**words)}">
<meta name="viewport" content="width=device-width, initial-scale=1">
<style>
{self.css}
</style></head><body>
<header><h1>{self.page["name"]}, drawn to its data</h1>
<p>{self.page["intro"].format(**words)}</p>
<nav>{nav}</nav></header>
<main>
{body}
</main>
<footer><h2>Reading the drawings</h2><ul>
<li>PK marks the fields that name a row. FK marks a field that points to another table. An orange note such as "to PARTS ({self.sheet_of["PARTS"]})" means that table is on sheet {self.sheet_of["PARTS"]}.</li>
<li>The end that splits in three is the side with many rows. A circle means there may be none, and two bars mean exactly one.</li>
<li>{declared} links are declared in the schema, with solid lines. {self.undeclared(n_links - declared)}</li></ul>
<p>{self.page["credit"]}</p></footer>
<script>{SCRIPT}</script></body></html>
"""
        for kit, ours in self.colors.items():
            done = done.replace(kit, ours)
        return done

    @staticmethod
    def undeclared(n):
        if not n:
            return "Every link the drawings show is."
        if n == 1:
            return "One more is not declared, but every row that uses it points at a real row. It has a dashed line."
        return f"The other {n} are not declared, but every row that uses one points at a real row. They have dashed lines."

    def main(self, about, own):
        ap = argparse.ArgumentParser(description=about, formatter_class=argparse.RawDescriptionHelpFormatter)
        ap.add_argument("--check", action="store_true")
        ap.add_argument("--single", metavar="FILE")
        ap.add_argument("--pdf", metavar="FILE")
        a = ap.parse_args()
        try:
            page = self.open().build(own)
            if a.check:
                same = self.out.exists() and self.out.read_text(encoding="utf-8") == page
                print("drawings: up to date" if same else f"STOP: diagrams/index.html is out of date: run {Path(self.script).name}")
                return 0 if same else 1
            self.out.parent.mkdir(exist_ok=True)
            self.out.write_text(page, encoding="utf-8", newline="\n")
            print("wrote", self.out)
            if a.single:
                def font(m):
                    kind = "ttf" if m[1].endswith("ttf") else "woff2"
                    return f"url(data:font/{kind};base64," + base64.b64encode((self.out.parent / m[1]).resolve().read_bytes()).decode() + ")"
                Path(a.single).write_text(re.sub(r'url\("([^"]+)"\)', font, page), encoding="utf-8", newline="\n")
                print("wrote", a.single)
            if a.pdf:
                print_pdf(a.pdf, self.out)
                print("wrote", a.pdf)
        except Problem as e:
            print("STOP:", e)
            return 1
        return 0
