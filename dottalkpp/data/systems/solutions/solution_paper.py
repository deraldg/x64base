# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: printing rows of a solution on a paper, as a page that opens in the browser
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution_words.py (the captions a paper has without columns) and solution_work.py (make the page)
"""The word paper. The rows come from the engine, in the order it gives them. Here they get captions, a total under each group and one at the end,
and the page is the sample companies' own (company_kit/app_desk.py), which the app opens in the browser. Printing it, or keeping it as a PDF, is
the browser's work. The totals add up the very rows that are on the paper, so a reader can check them with a pencil.
"""
from __future__ import annotations

import html
import re
from decimal import Decimal
from itertools import groupby

NUMBERS = ("whole", "number", "money")


def body_of(about, rows, spoken):
    """The page between its title and the small print. rows: a list of values for each, in the order of about["heads"]. spoken: a value as words."""
    columns, add, per = about["columns"], about["add"], about["per"]
    at = {name: i for i, name in enumerate(about["heads"])}

    def line(cells, tag="td", bold=False):
        side = [" style=\"text-align:right\"" if kind in NUMBERS else "" for _c, _caption, kind in columns]
        return f"<tr{' class=big' if bold else ''}>" + "".join(f"<{tag}{s}>{html.escape(c)}</{tag}>" for s, c in zip(side, cells)) + "</tr>"

    def shown(v, kind):
        return "" if v is None else spoken(v, kind)

    def together(what, some):
        sums = {c: sum(Decimal(str(r[at[c]])) for r in some if r[at[c]] is not None) for c in add}
        return line([what, *(shown(float(sums[c]) if kind == "money" else sums[c], kind) if c in sums else "" for c, _caption, kind in columns[1:])], bold=True)

    lines = []
    for value, some in groupby(rows, (lambda r: r[at[per["column"]]]) if per else lambda _r: None):
        some = list(some)
        lines += [line([shown(r[at[c]], kind) for c, _caption, kind in columns]) for r in some]
        if per:
            lines.append(together(f"Together {shown(value, per['kind'])}" if value is not None else f"Together, no {per['caption'].lower()}", some))
    if add:
        lines.append(together("All together" if per else "Together", rows))
    return ("".join(f"<p>{html.escape(t)}</p>" for t in about["text"].splitlines() if t.strip())
            + f"<table class=left><thead>{line([caption for _c, caption, _k in columns], 'th')}</thead><tbody>{''.join(lines)}</tbody></table>")


class Papers:
    """The papers of one form. They are made when the tables are written, and not before."""

    def __init__(self, desk):
        self.desk, self.made = desk, []

    def add(self, title, body, n):
        self.made.append((title, body, f"Paper with {n} row{'' if n == 1 else 's'}: {title}"))

    def finish(self):
        names = set()
        for title, body, _said in self.made:
            name = first = re.sub(r"[^a-z0-9]+", "-", title.lower()).strip("-")[:60] or "paper"
            while name in names:
                name = f"{first}-{len(names) + 1}"
            names.add(name)
            self.desk.page(name, title, body, f"Made by the app {html.escape(self.desk.firm)} on {self.desk.office.today()}.")
        return [said for *_, said in self.made] + (["It opens in your browser. There, Ctrl+P prints it or keeps it as a PDF"] if self.made else [])


def words_of(page):
    """What is written on a page, without its tags, for a case that looks at it."""
    return " ".join(html.unescape(re.sub(r"<[^>]+>", " ", page.partition("</style>")[2])).split())
