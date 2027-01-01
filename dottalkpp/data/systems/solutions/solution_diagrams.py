# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: the diagrams of a solution, drawn from its file: data, flow, screens, and the rules of each form
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution.py, when a solution.yaml has nothing to fix
"""Diagrams for the people who build an app and for the ones who asked for it. Mermaid text, so anyone can open and change a copy.

Every diagram has two views under one anchor, such as DIAG-BOOKSHELF-LEND. The customer's view has captions, the developer's view table and column
names and the SQL. An anchor never changes: a remark on one points at the same place later. A form that is gone keeps its anchor, marked retired,
and that is why diagrams.md is kept with the solution. diagrams.html has the same drawings for a browser, and is made again each time.
"""
from __future__ import annotations

import html
import re
import textwrap

STYLE = """  classDef form fill:#ede9fe,stroke:#6d28d9,color:#111
  classDef kept fill:#dbeafe,stroke:#1d4ed8,color:#111
  classDef out fill:#dcfce7,stroke:#15803d,color:#111
  classDef no fill:#fee2e2,stroke:#b91c1c,color:#111
  classDef ask fill:#fef3c7,stroke:#b45309,color:#111
  classDef step fill:#ffffff,stroke:#6b7280,color:#111
"""
HOLE = re.compile(r"\{([^{}]+)\}")
ANCHOR = re.compile(r'<a id="(DIAG-[A-Z0-9_-]+)"></a>')
BESIDE = re.compile(r"(not |before |after |less than |more than |at least |at most |empty$)")
VERBS = {"INSERT": "adds", "UPDATE": "changes", "DELETE": "removes"}
SAID = {"none in": "None in", "some in": "Some in", "fewer than": "Fewer than", "less than": "Less than", "more than": "More than", "at least": "At least", "at most": "At most"}


def plain(name):
    return name.capitalize().replace("_", " ")


def label(*lines, head="", wide=38):
    """Text for a box, in lines that are not too long. Nothing in it can end the label."""
    safe = lambda x: html.escape(x, quote=False).replace("#", "#35;").replace('"', "#quot;")  # noqa: E731    Mermaid's own way to write # and "
    out = [f"<b>{safe(x)}</b>" for x in textwrap.wrap(head, wide)] + [safe(x) for line in lines for x in textwrap.wrap(str(line), wide)]
    return '"' + "<br/>".join(out) + '"'


def tables_of(sql, s):
    return [t for t in dict.fromkeys(re.findall(r"\b(?:FROM|JOIN)\s+(\w+)", sql or "")) if t in s.tables]


# ---------------------------------------------------------------- the rules of one form
class Rules:
    """One form as a flowchart. dev: with names and SQL instead of captions."""

    def __init__(self, s, form, dev):
        self.s, self.form, self.dev, self.lines, self.arrows, self.n = s, form, dev, [], [], 0       # arrows apart: one inside a frame would pull its boxes in
        self.boxes = s.plan[form]["boxes"]

    def text(self, text):
        """{BOOK} is a name for a developer. A customer reads the caption of the box."""
        def put(m):
            name = m[1]
            if name in self.s.numbers:
                return f"{name} ({self.s.numbers[name]})" if self.dev else self.s.numbers[name]
            if self.dev:
                return m[0]
            if name in self.boxes:
                return f"[{self.boxes[name]['ask']}]"
            if name == "me":
                return "[you]"
            return "[the new number]" if name.startswith("new ") else f"[{name.replace('_', ' ')}]"
        return " ".join(HOLE.sub(put, str(text)).split())

    def table(self, name):
        return name if self.dev else plain(name) if name in self.s.tables else next((title for n, title, *_ in self.s.pages if n == name), plain(name))

    def cap(self, table, col):
        if self.dev:
            return col
        cols = {c[0]: c[3] for c in self.s.tables[table]["cols"]} if table in self.s.tables else {c[0]: c[2] for r in self.s.lists if r["name"] == f"V_{table}" for c in r["cols"]}
        return cols.get(col, col)

    def rows(self, table, where):
        out = []
        for c, v in ((c, v) for c, one in (where or {}).items() for v in (one if isinstance(one, list) else [one])):
            cap, text = self.cap(table, c), self.value(table, v)
            out.append(f"this {cap}" if not self.dev and text == f"[{cap}]" else f"{cap} {'' if BESIDE.match(str(v)) else '= '}{text}")
        return ", ".join(out)

    def value(self, table, v):
        text = self.text(v)
        for c in sorted((c[0] for c in self.s.tables.get(table, {}).get("cols", ())), key=len, reverse=True) if not self.dev else ():
            text = re.sub(rf"(?<!\[)\b{c}\b(?!\])", self.cap(table, c), text)        # JARS - {QTY}: a column in a calculation
        return text

    # -------------------------------------------- boxes and arrows. ends: where the next arrow starts, with its word
    def node(self, ends, text, kind="step", shape="[]"):
        self.n += 1
        at = f"n{self.n}"
        self.lines.append(f"  {at}{shape[:len(shape) // 2]}{text}{shape[len(shape) // 2:]}:::{kind}")
        self.arrows += [f"  {a} -->{f'|{word}|' if word else ''} {at}" for a, word in ends]
        return [(at, "")]

    def check(self, ends, text, refusal):
        ((at, _w),) = self.node(ends, text, "ask", "{{}}")
        self.node([(at, "no")], label(self.text(refusal), head="Refused"), "no")
        return [(at, "yes")]

    def draw(self):
        ends = self.node([], label(*[b["ask"] if not self.dev else f"{n}: {b['kind']}" for n, b in self.boxes.items()], head=self.form if self.dev else self.s.forms[self.form][0]), "form", "([])")
        rules = self.s.doc["process"][self.form]
        if isinstance(rules, dict):                     # the rules as SQL
            ends = self.in_sql(ends, rules)
        else:
            ends = self.steps(ends, rules)
        return "flowchart TB\n" + "\n".join(self.lines + self.arrows) + "\n" + STYLE

    def in_sql(self, ends, rules):
        if find := rules.get("find"):
            ends = self.node(ends, label(*([f"{w}: {self.text(q)}" for w, q in find.items()] if self.dev else [", ".join(w.replace("_", " ") for w in find)]), head="Look up"))
        for rule in rules.get("refuse") or ():
            ends = self.check(ends, label(self.text(rule["when"]) + " finds nothing") if self.dev else label("May it go on?"), rule["say"])
        for step in rules.get("do") or ():
            ends = self.one(ends, "run", step)
        return self.one(ends, "say", rules["say"])

    def steps(self, ends, steps):
        for step in steps:
            ((word, about),) = step.items()
            ends = self.one(ends, word, about)
        return ends

    def one(self, ends, word, a):
        t = self.text
        if word == "say":
            self.node(ends, label(t(a), head="Done"), "out", "([])")
            return []
        if word == "run":
            sql = a["run"] if isinstance(a, dict) else a
            verb, table = re.match(r"(\w+)(?: INTO| FROM)? (\w+)", sql.strip()).groups()
            return self.node(ends, label(t(sql)) if self.dev else label(self.table(table), head={"INSERT": "Keep a new row", "DELETE": "Take a row away"}.get(verb.upper(), "Change a row")), "kept")
        if word == "decide" and "if" in a:
            ((at, _w),) = self.node(ends, label(t(a["if"]) + "?"), "ask", "{{}}")
            return self.steps([(at, "yes")], a["then"]) + self.steps([(at, "no")], a.get("else") or [])
        if word == "decide":
            return self.node(ends, label(*(f"{w.replace('_', ' ')}: {v['then']} when {t(v['if'])}, else {v['else']}" for w, v in a.items()), head="Decide"))
        if word == "calculate":
            return self.node(ends, label(*(f"{w.replace('_', ' ')} = {t(v)}" for w, v in a.items()), head="Work out"))
        if word == "check":
            how = next(k for k in ("that", "no rows", *SAID) if k in a)
            if how in ("that", "no rows"):
                asked = t(a[how]) if how == "that" else t(a[how]) + " finds nothing" if self.dev else "May it go on?"
                return self.check(ends, label(asked if asked[-1] == "?" else asked + "?"), a["else"])
            table = a.get("in") or a[how]
            rows = self.rows(table, a.get("where"))
            return self.check(ends, label(f"{SAID[how]} {t(a[how]) + ' in ' if 'in' in a else ''}{self.table(table)}{' with ' + rows if rows else ''}?"), a["else"])
        if word in ("find", "choose", "total"):
            named = {w: v for w, v in a.items() if w not in ("where", "else", "first by", "last by")}
            by = next((w for w in ("first by", "last by") if w in a), None)
            told, table = [], ""
            for w, v in named.items():
                table, _dot, col = v.partition(".")
                if " " in v:
                    told.append(f"{w}: {t(v)}" if self.dev else w.replace("_", " "))
                else:
                    told.append(f"{w.replace('_', ' ')}: {'number of rows in ' if word == 'total' and not col else ''}{self.cap(table, col) + ' in ' if col else ''}{self.table(table)}")
            if a.get("where"):
                told.append("where " + self.rows(table, a["where"]))
            if by:
                told.append(f"the {by.split()[0]} by {self.cap(table, a[by])}")
            return self.node(ends, label(*told, head={"find": "Look up", "choose": "Choose", "total": "Add up" if any("." in v for v in named.values()) else "Count"}[word]))
        if word in ("repeat", "split"):
            return self.again(ends, word, a)
        table = a.get("in") or a.get("from")
        if word == "transfer":
            say = f"{self.cap(table, a['column'])}: {t(a['amount'])} from {self.rows(table, a.get('from'))} to {self.rows(table, a.get('to'))}"
            return self.node(self.check(ends, label(f"Is there enough to take, in {self.table(table)}?"), a["else"]), label(say, head=f"Move in {self.table(table)}"), "kept")
        if word == "approve":
            who = self.s.people["table"]
            if a.get("who"):
                ends = self.check(ends, label(f"Are you in {self.table(who)} with {self.rows(who, a['who'])}?"), a["else"])
            ends = self.check(ends, label("Has nobody approved it yet?"), "Somebody approved it already")
            ends = self.check(ends, label(f"Did somebody else ask? {self.cap(table, a['asked by'])} is not {t('{me}')}"), "You asked for it yourself, so somebody else must approve it")
            return self.node(ends, label(f"{self.cap(table, a['approved by'])} = {t('{me}')}", *([f"{self.cap(table, a['on'])} = today"] if a.get("on") else []), head="Approve in " + self.table(table)), "kept")
        if word == "export":
            return self.node(ends, label(f"rows of {self.table(table)}", self.rows(table, a.get("where")), head=f"Make the file {t(a['file'])}"), "out")
        if word == "paper":
            return self.node(ends, label(f"rows of {self.table(table)}", self.rows(table, a.get("where")), head=f"Print {t(a['title'])}"), "out")
        if word == "calendar":
            return self.node(ends, label(f"rows of {self.table(table)}", self.rows(table, a.get("where")), head=f"Put on the Google calendar {t(a['name'])}"), "out")
        if word == "send":
            if "else" in a:
                ends = self.check(ends, label(f"Is there an address in {t(a['to'])}?"), a["else"])
            return self.node(ends, label(f"to {t(a['to'])}", t(a["subject"]), head="Put a letter in the outbox"), "out")
        values = [f"{self.cap(table, c)} = {'the next number' if v == 'new' else self.value(table, v)}" for c, v in a.items() if c not in ("in", "where")]
        if not self.dev:                                # Tool = [Tool] says nothing to a customer
            values = [re.sub(r"^(.+) = \[\1\]$", r"\1", v) for v in values]
        rows = [f"where {self.rows(table, a['where'])}"] if a.get("where") else []
        return self.node(ends, label(*values, *rows, head={"store": "Keep a new row in", "save": "Change", "remove": "Take a row away from"}[word] + " " + self.table(table)), "kept")

    def again(self, ends, word, a):
        """The steps for each row stand in a frame, with an arrow back to the first."""
        table = a.get("for each") or a["over"]
        rows = self.rows(table, a.get("where"))
        by = next((f"{w.split()[0]} by {self.cap(table, a[w])}" for w in ("first by", "last by") if w in a), "")
        told = [f"with {rows}" if rows else "", by]
        if word == "split":
            ends = self.check(ends, label(f"Do these rows of {self.table(table)} together have {self.text(a['amount'])}?"), a["else"])
            told = [f"spread {self.text(a['amount'])} over their {self.cap(table, a['column'])}", *told]
        elif "else" in a:
            ends = self.check(ends, label(f"Are there such rows in {self.table(table)}?"), a["else"])
        self.n += 1
        frame, first = f"g{self.n}", f"n{self.n + 1}"
        self.lines.append(f"  subgraph {frame}[{label(head='For each row')}]")
        inside = self.node(ends, label(*(x for x in told if x), head=self.table(table)))
        inside = self.steps(inside, a["do"])
        self.arrows += [f"  {at} -.->|{(w + ', ' if w else '') + 'next row'}| {first}" for at, w in inside]
        self.lines.append("  end")
        return [(at, "no more" if not w else w) for at, w in inside]


# ---------------------------------------------------------------- the others
def data(s, dev):
    if dev:
        kind = lambda c: {"C": f"text{c[1][1:]}", "I": "whole", "D": "date"}.get(c[1][0], "money" if c[1].endswith(".2") else "number")  # noqa: E731
        out = ["erDiagram"]
        for name, t in s.tables.items():
            fks = {col: parent for (col,), parent, _k in t["fks"]}
            out += [f"  {name} {{"] + [f"    {kind(c)} {c[0]} {'PK' if c[0] == t['pk'][0] else 'FK' if c[0] in fks else ''} \"{c[3].replace(chr(34), chr(39))}{', may be empty' if c[2] else ''}\"" for c in t["cols"]] + ["  }"]
            out += [f"  {parent} ||--o{{ {name} : {col}" for col, parent in fks.items()]
        return "\n".join(out) + "\n"
    out = ["flowchart LR"]
    for name, t in s.tables.items():
        out.append(f"  {name}[({label(*(c[3] + (', may be empty' if c[2] else '') for c in t['cols']), head=plain(name))})]:::kept")
    # Two tables that point at the same two would cross their lines. So the second one goes to the other side; the lines have no heads, and its name says what it is.
    points = {name: {parent for _c, parent, _k in t["fks"]} for name, t in s.tables.items()}
    left = []
    for name, t in s.tables.items():
        other_side = any(len(points[name] & points[x]) > 1 for x in left) and not any(name in p for p in points.values())
        if not other_side:
            left.append(name)
        for (col,), parent, _k in t["fks"]:
            ends = (parent, name) if other_side else (name, parent)
            out.append(f"  {ends[0]} ---|{label(next(c[3] for c in t['cols'] if c[0] == col))}| {ends[1]}")
    return "\n".join(out) + "\n" + STYLE


def flow(s, dev):
    def walk(steps):
        for step in steps:
            yield step
            for part in ("repeat", "split", "then", "otherwise"):
                if isinstance(step.get(part), list):
                    yield from walk(step[part])
    out, writes, reads, files = ["flowchart LR"], {}, {}, []
    for form, plan in s.plan.items():
        for step in walk(plan["rules"]["steps"]):
            if "run" in step:
                verb, table = re.match(r"(\w+)(?: INTO| FROM)? (\w+)", step["run"]).groups()
                writes.setdefault((form, table), []).append(VERBS[verb.upper()])
            for sql in (step.get("select"), step.get("when")):
                for table in tables_of(sql, s):
                    reads[(form, table)] = True
            if "export" in step:
                files.append((form, "File", step["export"]))
            if "paper" in step:
                files.append((form, "Paper", step["paper"]["title"]))
            if "calendar" in step:
                files.append((form, "Google calendar", step["calendar"]))
            if "send" in step:
                files.append((form, "Letter", step["subject"]))
    out.append(f"  subgraph IN[{label(head='What goes in')}]")
    for f, v in s.forms.items():
        only_read = [t for g, t in reads if g == f and (f, t) not in writes]      # as words: an arrow back would tangle the drawing
        out.append(f"    F_{f}([{label(*(['reads ' + ', '.join(only_read)] if dev and only_read else []), head=f if dev else v[0])}]):::form")
    out += ["  end", f"  subgraph KEPT[{label(head='What is kept')}]"]
    out += [f"    T_{t}[({label(head=t if dev else plain(t))})]:::kept" for t in s.tables]
    out += ["  end", f"  subgraph OUT[{label(head='What comes out')}]"]
    # a list of plain things, such as books, that forms only add to: its lines would cross all the others, so the boxes that use it name it instead
    arrows, changed = [], {t for (_f, t), verbs in writes.items() if s.tables[t]["fks"] or set(verbs) != {VERBS["INSERT"]}}
    for (n, title, *_), r in zip(s.pages, s.lists):
        of = tables_of(s.expanded(r["sql"]), s)
        drawn = [t for t in of if t in changed] or of
        out.append(f"    O_{n}[{label(*(['with ' + ', '.join(t if dev else plain(t) for t in of if t not in drawn)] if len(drawn) < len(of) else []), head=n if dev else title)}]:::out")
        arrows += [f"  T_{t} --> O_{n}" for t in drawn]
    out += [f"    X{i}[/{label(head=what + ' ' + (f if dev else HOLE.sub(lambda m: '[' + s.plan[form]['boxes'].get(m[1], dict(ask=m[1]))['ask'] + ']', f)))}/]:::out" for i, (form, what, f) in enumerate(files, 1)]
    out.append("  end")
    out += [f"  F_{f} ==>|{', '.join(dict.fromkeys(verbs))}| T_{t}" for (f, t), verbs in writes.items()]
    out += arrows
    out += [f"  F_{form} -->|makes| X{i}" for i, (form, *_f) in enumerate(files, 1)]
    return "\n".join(out) + "\n" + STYLE


def screens(s, dev):
    out, seen = ["flowchart LR", f"  START([{label(head=s.name)}]):::step"], set()
    for (n, title, _v, _b), r in zip(s.pages, s.lists):
        out.append(f"  O_{n}[{label(' | '.join(c[0] if dev else c[2] for c in r['cols']), head=n if dev else title)}]:::out")
    for f, (title, button, _t, _about, fields) in s.forms.items():
        boxes = [f"{b[0]}: {b[2]}{' ' + b[3][2:] if b[3] else ''}" if dev else f"{b[1]}{', picked from a list' if b[3] else ''}" for b in fields]
        out.append(f"  F_{f}([{label(*boxes, head=f if dev else title)}]):::form")
    out.append(f"  START -->|opens on| O_{s.pages[0][0]}")
    out += [f"  START -->|menu Reports| O_{n}" for n, *_ in s.pages[1:]]
    for n, _title, _v, buttons in s.pages:
        out += [f"  O_{n} -->|{label('button ' + (b if dev else s.forms[b][1]))}| F_{b}" for b in buttons]
        seen |= set(buttons)
    out += [f"  START -->|menu Do| F_{f}" for f in s.forms if f not in seen]
    return "\n".join(out) + "\n" + STYLE


def drawings(s):
    """(anchor, title, what the customer is asked, the two views)."""
    of = f"DIAG-{s.folder.name.upper().replace('_', '')}-"
    both = lambda f, *more: (f(s, *more, False), f(s, *more, True))  # noqa: E731
    out = [(of + "DATA", "What is kept", "Is everything we must remember here?", *both(data)),
           (of + "FLOW", "How the work goes", "Is this how the work goes?", *both(flow)),
           (of + "SCREENS", "What you see", "Can you find what you need?", *both(screens))]
    taken = {a for a, *_ in out}
    for form, f in s.forms.items():
        a = of + form
        out.append((a + "_FORM" if a in taken else a, f[0], "Would you refuse this too?" if "Refused" in Rules(s, form, False).draw() else "Is this what must happen?", *both(lambda s, form, dev: Rules(s, form, dev).draw(), form)))
    return out


def as_md(s, drawn, before):
    now = [a for a, *_ in drawn]
    gone = [a for a in dict.fromkeys(ANCHOR.findall(before)) if a not in now]
    out = [f"# {s.name}: diagrams", "", "Drawn from `solution.yaml` by `solution.py`. Change that file, not this one.",
           "Say which diagram you mean by its anchor, the word that starts with `DIAG-`. It stays the same when the diagram is drawn again.", ""]
    for a, title, question, ours, dev in drawn:
        out += [f'<a id="{a}"></a>', f"## {title}", "", f"`{a}` {question}", "", "```mermaid", ours.rstrip(), "```", "", "<details><summary>For developers</summary>", "", "```mermaid", dev.rstrip(), "```", "", "</details>", ""]
    if gone:
        out += ["## Retired", "", "These are no longer in the solution. Their anchors are not used again.", ""] + [f'- <a id="{a}"></a>`{a}`' for a in gone] + [""]
    return "\n".join(out)


PAGE = """<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>%(name)s: diagrams</title>
<script>const dark = matchMedia("(prefers-color-scheme: dark)").matches; document.documentElement.classList.toggle("dark", dark);</script>
<style>
body{margin:0 auto;max-width:1100px;padding:1.5rem;background:#fff;color:#111;font:16px/1.5 "Segoe UI",system-ui,sans-serif}
nav a{margin-right:1rem}section{border-top:1px solid #d0d7de;margin-top:2rem;padding-top:.5rem}h2{margin:.5rem 0 0}code{color:#555}
pre{overflow-x:auto;margin:1rem 0;text-align:center}pre svg{max-width:100%%;height:auto}.off{display:none}label{margin-right:1rem}
.dark body{background:#0d1117;color:#e6edf3}.dark a{color:#79b8ff}.dark code{color:#9da7b3}.dark section{border-color:#30363d}
@media print{.dark pre{background:#0d1117;print-color-adjust:exact}.dark body{background:#fff;color:#111}}
@media print{nav,form{display:none}section{break-inside:avoid}}
</style></head><body>
<h1>%(name)s</h1><p>%(problem)s</p>
<form><label><input type="radio" name="v" value="ours" checked> In plain words</label><label><input type="radio" name="v" value="dev"> For developers</label></form>
<nav>%(nav)s</nav>
<p id="note" class="off">The drawings need the Mermaid program from cdnjs.cloudflare.com, which did not load. Below is their text.</p>
%(body)s
<script src="https://cdnjs.cloudflare.com/ajax/libs/mermaid/10.6.1/mermaid.min.js"></script>
<script>
const show = v => document.querySelectorAll('pre').forEach(p => p.classList.toggle('off', !p.classList.contains(v)));
const now = () => show(document.querySelector('input:checked').value);
document.querySelectorAll('input').forEach(i => i.addEventListener('change', now));
// drawn first and hidden after, because a hidden drawing has no size
if (window.mermaid) { mermaid.initialize({startOnLoad: false, theme: dark ? 'dark' : 'neutral', themeVariables: dark ? {edgeLabelBackground: '#0d1117', clusterBkg: '#161b22', clusterBorder: '#484f58'} : {}}); mermaid.run({querySelector: 'pre'}).finally(() => { now(); if (location.hash) document.getElementById(location.hash.slice(1))?.scrollIntoView(); }); }
else { document.getElementById('note').classList.remove('off'); now(); }
</script></body></html>
"""


def as_html(s, drawn):
    e = html.escape
    body = "\n".join(f'<section id="{a}"><h2>{e(title)}</h2><p>{e(question)} <code>{a}</code></p>\n<pre class="ours">{e(ours)}</pre>\n<pre class="dev">{e(dev)}</pre></section>' for a, title, question, ours, dev in drawn)
    return PAGE % dict(name=e(s.name), problem=e(s.problem), nav=" ".join(f'<a href="#{a}">{e(title)}</a>' for a, title, *_ in drawn), body=body)


def write(s):
    """Both files. Returns the page."""
    kept, page, drawn = s.folder / "diagrams.md", s.folder / "app" / "diagrams.html", drawings(s)
    before = kept.read_text(encoding="utf-8") if kept.is_file() else ""
    if (text := as_md(s, drawn, before)) != before:
        kept.write_text(text, encoding="utf-8", newline="\n")
    page.parent.mkdir(exist_ok=True)
    page.write_text(as_html(s, drawn), encoding="utf-8", newline="\n")
    return page
