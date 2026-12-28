"""What the screens of every company need: the year read from its tables, and the files a browser opens.

It asks the company's x64base tables, through the dottalkpp program, and only reads. SQLite is the referee: the same questions go to the
file the tables were loaded from, and nothing is written unless every value agrees. The two share the questions, so a wrong question fools both.
What the browser gets is a saved copy, not a live link.
Days are numbers, counted from January 1, so a screen can show any day without asking again.
Nobody's pay is exported: PAYRATES and PAYLINES are never read, and a day off is only a day off, without the reason.
"""
from __future__ import annotations

import argparse
import base64
import datetime as dt
import json
import os
import re
import sqlite3
import sys
from collections import defaultdict
from itertools import zip_longest
from pathlib import Path

from . import Problem
from .app_maker import PRIVATE
from .steps import EngineCopy

DATA = Path(__file__).resolve().parents[2]
STAGED = DATA.parent / "bin" / ("dottalkpp.exe" if os.name == "nt" else "dottalkpp")      # datarun.ps1 puts the newest build there


def num(x):
    return int(x) if x == int(x) else round(x, 2)


def cents(amount):
    return round(amount * 100)


def short(key):
    """0000000749 -> 749"""
    return int(key.lstrip("0") or 0)


class X64base(EngineCopy):
    """The year's x64base tables. The answers are text, and the company's table definitions say what each column holds."""

    def __init__(self, program, year, T):
        self.T, self.tables, self.used, self.count = T, list(T), set(), 0
        if not Path(program).is_file():
            raise Problem(f"there is no program at {program}. On Windows datarun.ps1 puts it there; or name one with --engine")
        if not (Path(year) / "dbf").is_dir():
            raise Problem(f"{year} has no x64base tables. Build them first")
        super().__init__(program, year, DATA)

    def tables_in(self, sql):
        return [t for t in dict.fromkeys(re.findall(r"\b(?:FROM|JOIN)\s+(\w+)", sql)) if t in self.T]

    def value(self, column, kinds, text):
        if text == ".NULL.":
            return None
        if column not in kinds and column.endswith("_DAY"):
            kind = "D"
        else:
            kind = kinds.get(column, "N")       # a column we made up ourselves, such as a sum
        if kind == "D":
            return dt.datetime.strptime(text, "%Y%m%d").date().isoformat() if text else None
        return text if kind == "C" else float(text) if "." in text or kind == "N" else int(text)

    def rows(self, sql):
        tables, kinds = self.tables_in(sql), {}
        if private := set(tables) & set(PRIVATE):
            raise Problem(f"the screens do not read {', '.join(sorted(private))}")
        for t in tables:
            for name, kind, *_ in self.T[t]["cols"]:
                if kinds.setdefault(name, kind[0]) != kind[0]:
                    raise Problem(f"{name} holds different things in two tables of one question: {sql}")
        out = self.run(["ECHO ==ask==", sql, "ECHO ==end=="], tables)
        said = [re.sub(r"^sql> ", "", line) for line in out]
        try:
            start = next(i for i, line in enumerate(said) if line.endswith("==ask==")) + 1
            end = next(i for i in range(start, len(said)) if re.fullmatch(r"\d+ row\(s\) selected\.?", said[i].strip()))
        except StopIteration:
            raise Problem("x64base gave no answer to: " + sql + "\n" + "\n".join(out[-8:])) from None
        body = [line for line in said[start:end] if line.strip() and not line.startswith(("SQLSEL:", "[INDEX TRACE]"))]
        want = int(said[end].split()[0])
        if want == 0:
            return []
        head = [name.strip().split(".")[-1] for name in body[0].split(" | ")]
        if len(body) - 1 != want or any(line.count(" | ") != len(head) - 1 for line in body[1:]):
            raise Problem(f"x64base said {want} rows, and {len(body) - 1} could be read, for: {sql}")
        self.used.update(tables)
        self.count += want
        return [{name: self.value(name, kinds, text.strip()) for name, text in zip(head, line.split(" | "))} for line in body[1:]]


class Referee:
    """The SQLite file the x64base tables were loaded from. Asked the same questions."""

    def __init__(self, path):
        self.db, self.used = sqlite3.connect(Path(path).resolve().as_uri() + "?mode=ro", uri=True), set()
        self.db.row_factory = sqlite3.Row
        self.names = {name for (name,) in self.db.execute("SELECT name FROM sqlite_master WHERE type = 'table'")}

    def rows(self, sql):
        rows = [dict(r) for r in self.db.execute(sql)]
        if rows:        # a table that gave nothing is not one the page was read from
            self.used.update(self.names & set(re.findall(r"\b(?:FROM|JOIN)\s+(\w+)", sql)))
        return rows

    def close(self):
        self.db.close()


class Year:
    """One company's year. source: X64base, or the Referee. lines: the lines of the company's statements."""

    def __init__(self, source, lines):
        self.source, self.rows, self.lines = source, source.rows, lines
        self.year = int(self.rows("SELECT MIN(DAY) AS FIRST_DAY FROM ENTRIES")[0]["FIRST_DAY"][:4])
        self.zero = dt.date(self.year, 1, 1)
        self.days = (dt.date(self.year + 1, 1, 1) - self.zero).days

    def go_on(self, *dated):
        """An app's tables go on after the year: the days then end with the last one that something is dated. dated: (table, column)."""
        last = [self.day(self.rows(f"SELECT MAX({column}) AS LAST_DAY FROM {table}")[0]["LAST_DAY"]) for table, column in dated]
        self.days = max(self.days, *(d + 1 for d in last if d is not None))

    def day(self, text):
        """Days after January 1; earlier dates are minus, no date is None."""
        return None if not text else (dt.date.fromisoformat(text) - self.zero).days

    def read(self):
        """How many tables all of it came from, for the page to say. Ask for it last."""
        return len(self.source.used)

    def shelf(self):
        """What each day changed, for each part in each plant."""
        changed, used = defaultdict(lambda: defaultdict(float)), defaultdict(lambda: defaultdict(float))
        for r in self.rows("SELECT PART, PLANT, DAY, KIND, SUM(QTY) AS SUM_QTY FROM MOVES GROUP BY PART, PLANT, DAY, KIND"):
            key, d = r["PART"] + "/" + r["PLANT"], self.day(r["DAY"])
            changed[key][d] += r["SUM_QTY"]
            if r["SUM_QTY"] < 0:
                used[key][d] -= r["SUM_QTY"]
        shelf = {}
        for r in self.rows("SELECT * FROM STOCK ORDER BY PLANT, PART"):
            key = r["PART"] + "/" + r["PLANT"]
            total = sum(changed[key].values())
            if abs(total - r["ON_HAND"]) > 0.001:
                raise Problem(f"{key}: the moves add up to {total}, the shelf says {r['ON_HAND']}")
            shelf[key] = dict(source=r["SOURCE"], keep=None if r["KEEP_MIN"] is None else num(r["KEEP_MIN"]), cost=round(r["COST"] / r["COST_PER"], 4),
                              moves=[[d, num(round(q, 3))] for d, q in sorted(changed[key].items()) if abs(q) > 1e-9],
                              out=[[d, num(round(q, 3))] for d, q in sorted(used[key].items()) if q > 1e-9])
        return shelf

    def purchases(self):
        arrived = {(r["PURCHASE"], r["PURCH_LINE"]): self.day(r["CAME_DAY"])
                   for r in self.rows("SELECT PURCHASE, PURCH_LINE, MAX(DAY) AS CAME_DAY FROM MOVES WHERE KIND = 'BOUGHT' GROUP BY PURCHASE, PURCH_LINE")}
        supplier = {r["SUPPLIER"]: r["NAME"] for r in self.rows("SELECT * FROM SUPPLIERS")}
        bought = defaultdict(list)
        for r in self.rows("SELECT * FROM PURCH_LINES ORDER BY PURCHASE, LINE"):
            bought[r["PURCHASE"]].append([r["PART"], num(r["QTY"]), arrived.get((r["PURCHASE"], r["LINE"]))])
        return [dict(id=int(r["PURCHASE"]), supplier=supplier[r["SUPPLIER"]], plant=r["PLANT"], ordered=self.day(r["ORDERED"]), due=self.day(r["DUE"]), lines=bought[r["PURCHASE"]])
                for r in self.rows("SELECT * FROM PURCHASES ORDER BY PURCHASE")]

    def books(self):
        """What each day changed, for each line of the statements, in cents."""
        lines = self.lines
        line_of = {a: name for name, (accounts, _s) in lines.ALL.items() for a in accounts}
        money = defaultdict(lambda: defaultdict(int))
        for r in self.rows("SELECT e.DAY, l.ACCOUNT, SUM(l.AMOUNT) AS SUM_AMOUNT FROM ENTRY_LINES AS l JOIN ENTRIES AS e ON e.ENTRY = l.ENTRY GROUP BY e.DAY, l.ACCOUNT"):
            if r["ACCOUNT"] not in line_of:
                raise Problem(f"account {r['ACCOUNT']} has no line in the statements")
            name = line_of[r["ACCOUNT"]]
            money[name][self.day(r["DAY"])] += lines.ALL[name][1] * cents(r["SUM_AMOUNT"])
        statement = {k: list(v) for k, v in dict(profit=lines.PROFIT, income=lines.INCOME, own=lines.OWN, owe=lines.OWE, owners=lines.OWNERS).items()}
        return dict(statement=statement, days={name: [[d, c] for d, c in sorted(money[name].items()) if c] for group in statement.values() for name in group})

    def ergs(self):
        return [dict(id=r["ERG"], name=r["NAME"].split(",")[0], plant=r["PLANT"], kind=r["KIND"], spots=r["SPOTS"], hours=num(r["HOURS"]), skill=r["SKILL"], tools=r["TOOLS"])
                for r in self.rows("SELECT * FROM ERGS ORDER BY ERG")]

    def people(self):
        skills, hours, off = defaultdict(list), defaultdict(lambda: defaultdict(float)), defaultdict(set)
        for r in self.rows("SELECT * FROM SKILLS ORDER BY PERSON, KIND"):
            skills[r["PERSON"]].append([r["KIND"], self.day(r["SIGNED_OFF"])])
        for r in self.rows("SELECT PERSON, DAY, KIND, HOURS FROM TIMECARDS"):
            if r["KIND"] in ("WORK", "EXTRA"):
                hours[r["PERSON"]][self.day(r["DAY"])] += r["HOURS"]
            else:
                off[r["PERSON"]].add(self.day(r["DAY"]))
        # an app books the hours of a step on its run, and has no time cards
        crew, steps = defaultdict(list), self.rows(f"SELECT RUN, STEP, DONE_DAY, MINUTES FROM RUN_STEPS WHERE DONE_DAY > '{self.year}-12-31'")
        for r in self.rows("SELECT RUN, STEP, PERSON FROM RUN_CREW") if steps else ():
            crew[r["RUN"], r["STEP"]].append(r["PERSON"])
        for r in steps:
            for person in (who := crew[r["RUN"], r["STEP"]]):
                hours[person][self.day(r["DONE_DAY"])] += r["MINUTES"] / 60 / len(who)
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


def main(about, year, T, folder, by, make, stale=lambda: [], extra=lambda: {}, before_data=lambda: ""):
    """The command every company has. year: the folder with its tables. T: what they hold. make: from a source to {file name: text}. stale: more files that are out of date.
    extra: more files, made only when writing."""
    ap = argparse.ArgumentParser(description=about, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--year", type=Path, default=year)
    ap.add_argument("--engine", type=Path, default=STAGED)
    ap.add_argument("--check", action="store_true")
    ap.add_argument("--single", metavar="FILE")
    a = ap.parse_args()
    try:
        referee = a.year / "sqlite" / "s4style_erp.sqlite"
        if not referee.exists():
            raise Problem(f"{referee} was not found. Generate the year first")
        ours = X64base(a.engine, a.year.resolve(), T)
        made = make(ours)
        for n, text in make(Referee(referee)).items():
            for a_line, b_line in zip_longest(made[n].splitlines(), text.splitlines(), fillvalue=""):
                if a_line != b_line:
                    at = max(0, next((i for i, (x, y) in enumerate(zip(a_line, b_line)) if x != y), 0) - 60)
                    raise Problem(f"x64base and SQLite do not agree. Build the year's x64base tables again, and if this stays, look for the cause.\n"
                                  f"  x64base: ...{a_line[at:at + 100]}\n  SQLite:  ...{b_line[at:at + 100]}")
        print(f"read from x64base: {ours.count:,} rows of answers from {len(ours.used)} tables; SQLite says the same")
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
