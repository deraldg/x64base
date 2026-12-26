"""What the screens of every company need: the year read from its tables, and the files a browser opens.

It only reads. Days are numbers, counted from January 1, so a screen can show any day without asking again.
Nobody's pay is exported: PAYRATES and PAYLINES are never read, and a day off is only a day off, without the reason.
"""
from __future__ import annotations

import argparse
import base64
import datetime as dt
import json
import re
import sqlite3
import sys
from collections import defaultdict
from pathlib import Path

from . import Problem


def num(x):
    return int(x) if x == int(x) else round(x, 2)


def short(key):
    """0000000749 -> 749"""
    return int(key.lstrip("0") or 0)


class Year:
    """One company's year. ledger: its Books."""

    def __init__(self, ledger, views=""):
        self.ledger, self.db = ledger, ledger.conn
        self.db.row_factory = sqlite3.Row
        self.db.executescript(views)
        self.year = int(ledger.year)
        self.zero = dt.date(self.year, 1, 1)
        self.days = (dt.date(self.year + 1, 1, 1) - self.zero).days

    def day(self, text):
        """Days after January 1; earlier dates are minus, no date is None."""
        return None if not text else (dt.date.fromisoformat(text) - self.zero).days

    def rows(self, sql):
        return [dict(r) for r in self.db.execute(sql)]

    def shelf(self):
        """What each day changed, for each part in each plant."""
        changed, used = defaultdict(lambda: defaultdict(float)), defaultdict(lambda: defaultdict(float))
        for r in self.rows("SELECT PART, PLANT, DAY, KIND, SUM(QTY) AS q FROM MOVES GROUP BY PART, PLANT, DAY, KIND"):
            key, d = r["PART"] + "/" + r["PLANT"], self.day(r["DAY"])
            changed[key][d] += r["q"]
            if r["q"] < 0:
                used[key][d] -= r["q"]
        shelf = {}
        for r in self.rows("SELECT * FROM STOCK ORDER BY PLANT, PART"):
            key = r["PART"] + "/" + r["PLANT"]
            total = sum(changed[key].values())
            if abs(total - r["ON_HAND"]) > 0.001:
                raise Problem(f"{key}: the moves add up to {total}, the shelf says {r['ON_HAND']}")
            shelf[key] = dict(source=r["SOURCE"], keep=r["KEEP_MIN"], cost=round(r["COST"] / r["COST_PER"], 4),
                              moves=[[d, num(round(q, 3))] for d, q in sorted(changed[key].items()) if abs(q) > 1e-9],
                              out=[[d, num(round(q, 3))] for d, q in sorted(used[key].items()) if q > 1e-9])
        return shelf

    def purchases(self):
        arrived = {(r["PURCHASE"], r["PURCH_LINE"]): self.day(r["d"])
                   for r in self.rows("SELECT PURCHASE, PURCH_LINE, MAX(DAY) AS d FROM MOVES WHERE KIND = 'BOUGHT' GROUP BY 1, 2")}
        supplier = {r["SUPPLIER"]: r["NAME"] for r in self.rows("SELECT * FROM SUPPLIERS")}
        bought = defaultdict(list)
        for r in self.rows("SELECT * FROM PURCH_LINES ORDER BY PURCHASE, LINE"):
            bought[r["PURCHASE"]].append([r["PART"], num(r["QTY"]), arrived.get((r["PURCHASE"], r["LINE"]))])
        return [dict(id=int(r["PURCHASE"]), supplier=supplier[r["SUPPLIER"]], plant=r["PLANT"], ordered=self.day(r["ORDERED"]), due=self.day(r["DUE"]), lines=bought[r["PURCHASE"]])
                for r in self.rows("SELECT * FROM PURCHASES ORDER BY PURCHASE")]

    def books(self):
        """What each day changed, for each line of the statements, in cents."""
        lines = self.ledger.lines
        line_of = {a: name for name, (accounts, _s) in lines.ALL.items() for a in accounts}
        money = defaultdict(lambda: defaultdict(int))
        for r in self.db.execute("SELECT day, account, SUM(cents) AS c FROM ledger GROUP BY day, account"):
            name = line_of[r["account"]]
            money[name][self.day(r["day"])] += lines.ALL[name][1] * r["c"]
        statement = {k: list(v) for k, v in dict(profit=lines.PROFIT, income=lines.INCOME, own=lines.OWN, owe=lines.OWE, owners=lines.OWNERS).items()}
        return dict(statement=statement, days={name: [[d, c] for d, c in sorted(money[name].items()) if c] for group in statement.values() for name in group})

    def ergs(self):
        return [dict(id=r["ERG"], name=r["NAME"].split(",")[0], plant=r["PLANT"], kind=r["KIND"], spots=r["SPOTS"], hours=num(r["HOURS"]), skill=r["SKILL"], tools=r["TOOLS"])
                for r in self.rows("SELECT * FROM ERGS")]

    def people(self):
        skills, hours, off = defaultdict(list), defaultdict(lambda: defaultdict(float)), defaultdict(set)
        for r in self.rows("SELECT * FROM SKILLS ORDER BY PERSON, KIND"):
            skills[r["PERSON"]].append([r["KIND"], self.day(r["SIGNED_OFF"])])
        for r in self.rows("SELECT PERSON, DAY, KIND, HOURS FROM TIMECARDS"):
            if r["KIND"] in ("WORK", "EXTRA"):
                hours[r["PERSON"]][self.day(r["DAY"])] += r["HOURS"]
            else:
                off[r["PERSON"]].add(self.day(r["DAY"]))
        return [dict(id=r["PERSON"], name=r["NAME"], job=r["JOB"], plant=r["PLANT"], first=self.day(r["FIRST_DAY"]), last=self.day(r["LAST_DAY"]), skills=skills[r["PERSON"]],
                     hours=[[d, num(h)] for d, h in sorted(hours[r["PERSON"]].items())], off=sorted(off[r["PERSON"]]))
                for r in self.rows("SELECT * FROM PEOPLE ORDER BY PERSON")]


# -- files ------------------------------------------------------------------------------------------------------------
def script(name, value, note, by, lines=True):
    """A value as a script that a page can load from disk. lines: one record a line, so a change shows as a small change."""
    head = f"// Generated by scripts/{by} from {note}. Do not edit. Status: review-needed.\n"
    if lines:
        body = ",\n".join(json.dumps(k) + ":" + (("[\n" if isinstance(v, list) else "{\n") + ",\n".join(
            (json.dumps(x) + ":" if isinstance(v, dict) else "") + json.dumps(v[x] if isinstance(v, dict) else x, separators=(",", ":"), ensure_ascii=False) for x in v) +
            ("\n]" if isinstance(v, list) else "\n}") if isinstance(v, (list, dict)) else json.dumps(v)) for k, v in value.items())
        return f"{head}window.{name} = {{\n{body}\n}};\n"
    return f"{head}window.{name} = {json.dumps(value, separators=(',', ':'))};\n"


def data_url(path, kind):
    return f"data:{kind};base64," + base64.b64encode(Path(path).read_bytes()).decode()


def single(folder, before_data=""):
    """The page with its style, scripts and fonts inside it. before_data: one more script, put before data.js."""
    def read(name):
        return (folder / name).read_text(encoding="utf-8")
    css = re.sub(r'url\("(\.\./catalog/fonts/[^"]+\.(woff2|ttf))"\)', lambda m: f'url("{data_url((folder / m[1]).resolve(), "font/" + m[2])}")', read("screens.css"))
    page = read("index.html").replace('<link rel="stylesheet" href="screens.css">', f"<style>\n{css}</style>")
    page = page.replace('<script src="data.js"></script>', before_data + '<script src="data.js"></script>')
    return re.sub(r'<script src="([a-z]+\.js)"></script>', lambda m: "<script>\n" + read(m[1]).replace("</script", "<\\/script") + "</script>", page)


def main(about, db, folder, by, make, stale=lambda: [], extra=lambda: {}, before_data=lambda: ""):
    """The command every company has. make: from the year's file to {file name: text}. stale: more files that are out of date.
    extra: more files, made only when writing."""
    ap = argparse.ArgumentParser(description=about, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--db", default=db)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--single", metavar="FILE")
    a = ap.parse_args()
    try:
        if not Path(a.db).exists():
            raise Problem(f"{a.db} was not found. Generate the year first")
        made = make(a.db)
        if a.check:
            old = [n for n, text in made.items() if not (folder / n).exists() or (folder / n).read_text(encoding="utf-8") != text] + stale()
            print("\n".join(f"screens/{n} is out of date: run {by}" for n in old) or "screens: up to date")
            return 1 if old else 0
        made.update(extra())
        for n, text in made.items():
            (folder / n).write_text(text, encoding="utf-8", newline="\n")
            print(f"wrote screens/{n}, {len(text) // 1024} KB")
        if a.single:
            Path(a.single).write_text(single(folder, before_data()), encoding="utf-8", newline="\n")
            print("wrote", a.single)
    except Problem as e:
        print("STOP:", e, file=sys.stdout)
        return 1
    return 0
