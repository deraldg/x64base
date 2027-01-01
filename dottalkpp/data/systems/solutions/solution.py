#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: turning one solution file (what is kept, input, process, output) into an app, and trying its cases
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python solution.py <name> --engine <dottalkpp> [--read]
# invoked_by: solution.run.ps1 and solution.run.sh at the repo root
"""One file in, one app out.

    python solution.py book_shelf --read               reads solution.yaml and says what is wrong with it. Writes nothing
    python solution.py --look old/books.csv            shows what a customer's old file holds. Writes nothing
    python solution.py book_shelf --engine <program>   also makes the app and tries every case on a copy of its rows

Everything it makes is in <name>/app, which git ignores: solution.yaml is the solution. The app's tables, screens, menu and forms are
written by company_kit/app_maker.py, as for the sample companies, and drawn by house_app. README.md says what a solution file holds.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from collections import Counter
from decimal import Decimal
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
DATA = HERE.parents[1]                                  # dottalkpp/data, where the engine runs
sys.path[:0] = [str(HERE), str(HERE.parent), str(DATA.parents[1] / "gui" / "uidef")]
import yaml  # noqa: E402
import solution_diagrams  # noqa: E402
import uidef  # noqa: E402
from company_kit.app_desk import AppEngine  # noqa: E402
from company_kit.app_maker import App, as_json, table_csv  # noqa: E402
from company_kit.steps import literal  # noqa: E402
import solution_calendar  # noqa: E402
import solution_import  # noqa: E402
import solution_send  # noqa: E402
from solution_paper import words_of  # noqa: E402
from solution_words import Rules  # noqa: E402
from solution_work import HOLE, account, day_of  # noqa: E402

NAME = re.compile(r"[A-Z][A-Z0-9_]{0,9}")
PARTS = ("name", "problem", "numbers", "kept", "people", "input", "choices", "process", "output", "try")
STARS = "*" * 10                                         # what stands there when somebody may not see it
AFTER_TABLE = "WHERE|JOIN|LEFT|RIGHT|FULL|INNER|CROSS|ON|ORDER|GROUP|HAVING|LIMIT|UNION|EXCEPT|INTERSECT"
BOX_TYPES = ("text", "whole", "number", "money", "date", "check")
WORDS_OF_SQL = {"SELECT", "FROM", "WHERE", "GROUP", "ORDER", "BY", "JOIN", "ON", "AS", "AND", "OR", "NOT", "NULL", "CASE", "WHEN", "THEN", "ELSE", "END", "SET", "TABLE",
                "INDEX", "KEY", "VALUES", "INTO", "IN", "IS", "LIKE", "BETWEEN", "UNION", "HAVING", "DATE", "TIME", "USER", "ALL", "DISTINCT", "LEFT", "RIGHT", "INNER", "OUTER"}


class Words(yaml.BaseLoader):
    """Plain YAML where every value is the text that was typed (NO stays NO, 007 stays 007), and nothing may be there twice."""

    def construct_mapping(self, node, deep=False):
        seen = set()
        for key, _value in node.value:
            if key.value in seen:
                raise yaml.MarkedYAMLError(problem=f"{key.value} is there twice", problem_mark=key.start_mark)
            seen.add(key.value)
        return super().construct_mapping(node, deep)


Words.add_constructor("tag:yaml.org,2002:map", lambda loader, node: loader.construct_mapping(node, True))


class Solution:
    """solution.yaml, read and checked. problems: a sentence for each thing to fix."""

    def __init__(self, path):
        self.problems, self.folder, self.brought = [], path.parent, {}      # brought: the tables that come from an old file
        try:
            self.doc = yaml.load(path.read_text(encoding="utf-8"), Words)
        except yaml.MarkedYAMLError as e:
            mark = e.problem_mark
            self.doc = {}
            self.problems.append(f"line {mark.line + 1 if mark else '?'}: {e.problem}. The file cannot be read past this")
            return
        if not isinstance(self.doc, dict):
            self.doc = {}
            self.problems.append("the file has no parts")
            return
        for part in self.doc:
            if part not in PARTS:
                self.say(part, "a solution has no such part. The parts are " + ", ".join(PARTS))
        for part in ("name", "problem", "kept", "output"):
            if not self.doc.get(part):
                self.say(part, "is missing or empty")
        if self.problems:
            return
        try:
            self.read()
        except (KeyError, TypeError, AttributeError, ValueError, IndexError) as e:
            # a shape nobody foresaw: name it, rather than a trace
            self.say("the file", f"a part does not have the shape README.md shows ({type(e).__name__}: {e})")

    def say(self, where, what):
        self.problems.append(f"{where}: {what}")

    def part(self, of, name, where, kind=dict, needed=False):
        """A part of a mapping, or an empty one of the right shape, with a word about it."""
        found = of.get(name)
        if found in (None, ""):
            if needed:
                self.say(where, f"has no {name}")
            return kind()
        if not isinstance(found, kind):
            self.say(where, f"{name} must be {'a list' if kind is list else 'text' if kind is str else 'names with something after each'}")
            return kind()
        return found

    def only(self, of, allowed, where):
        for word in of:
            if word not in allowed:
                self.say(where, f"does not know {word}. It takes {', '.join(allowed)}")

    def good_name(self, name, where):
        if not NAME.fullmatch(name) or name in WORDS_OF_SQL:
            self.say(where, f"{name} cannot be a name. Use 1 to 10 capital letters, digits or _, and no word of SQL")

    def type_of(self, text, where):
        """text 40, whole, number, money or date, as app_maker.py writes it."""
        if m := re.fullmatch(r"text (\d+)", text):
            if 1 <= int(m[1]) <= 250:
                return f"C{int(m[1])}"
            self.say(where, "text can be 1 to 250 letters long")
            return "C10"
        kinds = {"whole": "I", "number": "N11.3", "money": "N11.2", "date": "D"}
        if text not in kinds:
            self.say(where, f"{text} is no kind of column. The kinds are text 40 (or another length), whole, number, money, date")
        return kinds.get(text, "C10")

    def columns(self, of, where):
        out = []
        for name, spec in self.part(of, "columns", where, needed=True).items():
            here = f"{where}, column {name}"
            self.good_name(name, here)
            if not isinstance(spec, list) or len(spec) < 2 or not all(isinstance(x, str) for x in spec):
                self.say(here, "write it as [kind, caption], such as [text 40, Title]")
                spec = ["text 10", name]
            out.append((name, spec[0], self.type_of(spec[0], here), spec[1], spec[2:]))
        return out

    def filled(self, text, known, where):
        """The numbers of the solution put in, and every other {NAME} known."""
        def put(m):
            if m[1] in self.numbers:
                return self.numbers[m[1]]
            if m[1].startswith("today") and day_of(m[1]):
                return m[0]
            if m[1].startswith("new "):
                table, column = m[1][4:].split(".")
                if column not in {c[0] for c in self.tables.get(table, {}).get("cols", ()) if c[1] == "I"}:
                    self.say(where, f"{{{m[1]}}} needs a table and one of its whole-number columns")
            elif m[1] not in known:
                self.say(where, f"{{{m[1]}}} is nothing here. It can be " + (", ".join(known) or "one of the numbers"))
            return m[0]
        return " ".join(HOLE.sub(put, text).split())

    def with_numbers(self, text):
        return HOLE.sub(lambda m: self.numbers.get(m[1], m[0]), text) if isinstance(text, str) else ""

    def statement(self, step, known, where):
        """One INSERT, UPDATE or DELETE, and how many rows it must change."""
        step = step if isinstance(step, dict) else {"run": step}
        if not all(isinstance(v, str) for v in step.values()) or not set(step) <= {"run", "rows"}:
            self.say(where, "write a step as one statement, or as {run: a statement, rows: 3}")
            return None
        sql, rows = self.filled(step.get("run", ""), known, where), step.get("rows", "1")
        target = re.match(r"(?:INSERT INTO|UPDATE|DELETE FROM) (\w+)\b", sql, re.I)
        if not target or target[1] not in self.tables or ";" in sql or "&&" in sql or not re.fullmatch(r"[1-9]\d*", rows):
            self.say(where, "must be an INSERT INTO, UPDATE or DELETE FROM one of the kept tables, without ; or &&")
            return None
        if not sql.upper().startswith("INSERT") and not re.search(r"\bWHERE\b", sql, re.I):
            self.say(where, "an UPDATE or DELETE needs a WHERE, or it changes every row")
        return dict(run=sql, rows=int(rows))

    def select(self, text, known, where):
        text = self.filled(text, known, where)
        if known == () and "{today" in text:
            self.say(where, "write CURRENT_DATE for today. {today} is for forms and rows")
        if not re.match(r"SELECT\s", text, re.I) or ";" in text or "&&" in text:
            self.say(where, "must be one SELECT, without ; or &&")
        for t, cols in self.covered.items() if known != () else ():
            if re.search(rf"\b{t}\b", text) and (found := [c for c in cols if re.search(rf"\b{c}\b", text)]):
                self.say(where, f"{found[0]} of {t} is covered: not everybody may see it. A form can fill it, and cannot read it")
        return re.sub(r"\b(FROM|JOIN) (\w+)", lambda m: f"{m[1]} V_{m[2]}" if m[2] in self.outputs else m[0], text)

    def shapes(self):
        """Every named thing must hold names of its own. Said before the rest is read, which counts on it."""
        before = len(self.problems)
        for part, inner in (("kept", "columns"), ("output", "columns"), ("input", "boxes"), ("process", "find")):
            for name, thing in self.part(self.doc, part, part).items():
                if part == "process" and isinstance(thing, list):
                    continue                # the rules as plain words: solution_words.py
                if not isinstance(thing, dict):
                    self.say(f"{part}, {name}", f"must hold names with something after each, such as {inner}")
                elif thing.get(inner) and not isinstance(thing[inner], dict):
                    self.say(f"{part}, {name}", f"{inner} must be names with something after each")
        for part in ("numbers", "choices"):
            for name, thing in self.part(self.doc, part, part).items():
                if not isinstance(thing, str):
                    self.say(f"{part}, {name}", "must be one value")
        for part in ("name", "problem"):
            if not isinstance(self.doc[part], str):
                self.say(part, "must be plain text")
        return len(self.problems) == before

    def read(self):
        doc = self.doc
        if not self.shapes():
            return
        self.name, self.problem = doc["name"], " ".join(self.part(doc, "problem", "problem", str).split())
        if len(self.name) > 60 or any(c in self.name for c in "\"\\|"):
            self.say("name", 'at most 60 letters, without ", \\ or |')
        self.numbers = self.part(doc, "numbers", "numbers")
        for n, v in self.numbers.items():
            self.good_name(n, "numbers")
            if not isinstance(v, str) or not re.fullmatch(r"-?\d+(\.\d+)?", v):
                self.say(f"numbers, {n}", f"{v} is not a number")
        # ---- kept
        self.tables, self.rows, self.kinds = {}, {}, {}
        kept, self.outputs = self.part(doc, "kept", "kept"), self.part(doc, "output", "output")
        for name, t in kept.items():
            where = f"kept, {name}"
            self.good_name(name, where)
            self.only(t, ("about", "columns", "rows", "import"), where)
            cols, fks = self.columns(t, where), []
            for col, kind, typ, _cap, more in cols:
                self.kinds.setdefault(col, (kind.split()[0], int(typ[1:]) if typ[0] == "C" else 0))
                for extra in more:
                    if m := re.fullmatch(r"from (\w+)", extra):
                        parent = kept.get(m[1])
                        if not parent or m[1] == name:
                            self.say(f"{where}, column {col}", f"{extra}: there is no other table {m[1]}")
                            continue
                        if list(kept).index(m[1]) > list(kept).index(name):
                            self.say(f"{where}, column {col}", f"put the table {m[1]} above {name}, so that it is there first")
                        key, spec = next(iter(parent["columns"].items()))
                        if self.type_of(spec[0], where) != typ:
                            self.say(f"{where}, column {col}", f"must be the same kind as {m[1]}'s key {key}, {spec[0]}")
                        fks.append(([col], m[1], [key]))
                    elif extra not in ("may be empty", "covered"):
                        self.say(f"{where}, column {col}", f"does not know {extra}. It takes may be empty, covered, or from and a table")
            if not cols:
                continue
            if "may be empty" in cols[0][4]:
                self.say(where, f"the key {cols[0][0]} cannot be empty")
            self.tables[name] = dict(desc=t.get("about") or name.capitalize(), pk=[cols[0][0]], fks=fks,
                                     cols=[(c, typ, "may be empty" in more, cap) for c, _k, typ, cap, more in cols])
            if t.get("import"):
                if t.get("rows"):
                    self.say(where, "has rows and import. Its rows come from one place")
                spec = self.part(t, "import", where)
                self.brought[name] = dict(file=spec.get("file"), rows=spec.get("rows"), totals=self.part(spec, "totals", where),
                                          map=solution_import.map_file(self, name, cols, spec, f"{where}, import", self.folder))
                self.rows[name] = []
            else:
                self.rows[name] = self.start_rows(name, cols, self.part(t, "rows", where, list), where)
        for name, t in self.tables.items():
            for (col,), parent, _key in t["fks"]:
                if parent in self.brought:              # the engine has those keys, and refuses a row without one
                    continue
                at, there = [c[0] for c in t["cols"]].index(col), {r[0] for r in self.rows.get(parent, ())}
                for r in self.rows[name]:
                    if r[at] and r[at] not in there:
                        self.say(f"kept, {name}", f"the row {r[0]} has {col} {r[at]}, which is not in {parent}")
        self.people = self.who_is_who(doc.get("people"))
        self.covered = self.cover(doc)
        # ---- output, and what a box offers
        self.lists, self.pages = [], []
        for name in self.outputs:
            if name in self.tables:
                self.say(f"output, {name}", "a table has that name already")
        forms = self.part(doc, "input", "input")
        for name, o in self.outputs.items():
            where = f"output, {name}"
            self.good_name(name, where)
            self.only(o, ("title", "about", "buttons", "columns", "select"), where)
            cols = self.columns(o, where)
            buttons = self.part(o, "buttons", where, list)
            for b in buttons:
                if b not in forms:
                    self.say(where, f"has a button {b}, and input has no such form")
            self.lists.append(dict(name="V_" + name, desc=o.get("about") or o.get("title") or name, cols=[(c, typ, cap, "") for c, _k, typ, cap, _m in cols],
                                   sql=self.select(self.part(o, "select", where, str, True), (), where)))
            self.pages.append((name, o.get("title") or name.capitalize(), "V_" + name, buttons))
        self.choices = {"C_" + n: self.select(s, (), f"choices, {n}") for n, s in self.part(doc, "choices", "choices").items()}
        # ---- input and process
        self.checks = 0         # how many reasons to refuse the file gives
        self.forms, self.plan, process = {}, {}, self.part(doc, "process", "process")
        self.calendar = ""                              # the form that fills a calendar at Google
        self.approvals, self.changes = {}, []           # what approve guards, and every other change the words make: (form, word, table, column, value)
        for name in process:
            if name not in forms:
                self.say(f"process, {name}", "input has no such form")
        for name, f in forms.items():
            self.form(name, f, process.get(name))
            if self.people and name in self.plan:
                self.plan[name]["me"] = "{me}" in json.dumps(self.plan[name]["rules"])
        self.guarded()
        # ---- the cases
        self.cases = self.part(doc, "try", "try", list)
        for n, case in enumerate(self.cases, 1):
            self.case(f"try, case {n}", case)

    def cover(self, doc):
        """Columns only some people may see. {table: [columns]}"""
        out = {}
        for name, t in self.part(doc, "kept", "kept").items():
            for col, spec in t["columns"].items():
                if isinstance(spec, list) and "covered" in spec[2:]:
                    out.setdefault(name, []).append(col)
                    if not str(spec[0]).startswith("text ") or col == next(iter(t["columns"])):
                        self.say(f"kept, {name}, column {col}", "only a text that is not the key can be covered")
        if out and not (self.people or {}).get("may see"):
            self.say("people", "a column is covered, so say who may see it, such as may see: {NAMES: \"Y\"}")
            return {}
        for name, sql in [*((f"output, {n}", o.get("select")) for n, o in self.outputs.items()), *((f"choices, {n}", q) for n, q in self.part(doc, "choices", "choices").items())]:
            for t in out:
                if isinstance(sql, str) and re.search(rf",\s*{t}\b(?!\s*\.)", sql):
                    self.say(name, f"{t} has a covered column, so bring it in with JOIN and not with a comma")
        return out

    def seen_by(self, sql, who):
        """The same SELECT, with what this person may not see as asterisks. who: a condition for their row in the table of people, or None for nobody."""
        for table, cols in self.covered.items():
            p = self.people
            may = f"(SELECT COUNT(*) FROM {p['table']} WHERE {who or '1 = 0'} AND {p['may see']}) > 0"
            shown = ", ".join(f"CASE WHEN {c} IS NULL THEN NULL WHEN {may} THEN {c} ELSE '{STARS}' END AS {c}" if c in cols else c for c, *_ in self.tables[table]["cols"])
            sql = re.sub(rf"\b(FROM|JOIN)\s+{table}\b(?:\s+(?:AS\s+)?(?!(?:{AFTER_TABLE})\b)(\w+))?", lambda m: f"{m[1]} (SELECT {shown} FROM {table}) {m[2] or table}", sql, flags=re.I)
        return sql

    def row_of(self, played=None):
        """A condition that finds the person at the keyboard: who is played, or whose account it is."""
        p = self.people
        if not p or not self.covered:
            return None
        if played:
            return f"{p['key']} = {int(played) if p['whole'] else literal(played)}"
        return f"LOWER({p['account']}) IN ({', '.join(dict.fromkeys(literal(n.lower()) for n in account()))})"

    def who_is_who(self, spec):
        """The table of the people who use the app, and the column with the name of their account on the computer."""
        if not spec:
            return None
        if not isinstance(spec, dict) or not all(isinstance(v, str) for k, v in spec.items() if k != "may see"):
            self.say("people", "write it as {in: PEOPLE, account: ACCOUNT}")
            return None
        self.only(spec, ("in", "account", "practice", "may see"), "people")
        cols = self.tables.get(spec.get("in"), {}).get("cols")
        if not cols:
            self.say("people", f"in: there is no kept table {spec.get('in')}")
            return None
        texts = [c[0] for c in cols if c[1][0] == "C"]
        if spec.get("account") not in texts:
            self.say("people", f"account: {spec['in']} has no text column {spec.get('account')}")
            return None
        if spec.get("practice", "no") not in ("yes", "no"):
            self.say("people", "practice can be yes or no")
        see, kinds = self.part(spec, "may see", "people"), {c[0]: c[1] for c in cols}
        if any(kinds.get(c, "-")[0] != "C" or not isinstance(v, str) for c, v in see.items()):
            self.say("people", f"may see: write a text column of {spec['in']} and its value, such as {{NAMES: \"Y\"}}")
            see = {}
        key = cols[0][0]
        at, seen = [c[0] for c in cols].index(spec["account"]), set()
        for r in self.rows[spec["in"]]:
            if r[at] and r[at].casefold() in seen:
                self.say("people", f"the account {r[at]} belongs to two people")
            seen.add(r[at].casefold())
        return dict(table=spec["in"], key=key, account=spec["account"], name=next((c for c in texts if c not in (key, spec["account"])), key), whole=cols[0][1] == "I", practice=spec.get("practice") == "yes",
                    **{"may see": " AND ".join(f"{c} = {literal(v)}" for c, v in see.items())})

    def guarded(self):
        """A second person's yes is worth nothing when a form can write who asked, or the yes itself."""
        for form, word, table, col, value in self.changes:
            where = f"process, {form}, {word}"
            for asked, approved in self.approvals.get(table, ()):
                if word == "run":
                    self.say(where, f"{table} needs somebody's yes, so change it with the words, not with SQL")
                    break
                if col == asked and not (word == "store" and value == "{me}"):
                    self.say(where, f'{col} says who asked, and approve counts on it. Only a store can fill it, with "{{me}}"')
                if col == approved and value != "NULL":
                    self.say(where, f"{col} says who approved. Only approve can fill it")

    def start_rows(self, name, cols, rows, where):
        out = []
        for n, row in enumerate(rows, 1):
            here = f"{where}, row {n}"
            if not isinstance(row, list) or len(row) != len(cols) or not all(isinstance(v, str) for v in row):
                self.say(here, f"needs {len(cols)} values: {', '.join(c[0] for c in cols)}")
                continue
            for (col, kind, typ, _cap, more), v in zip(cols, row):
                if v == "":
                    if "may be empty" not in more:
                        self.say(here, f"{col} is empty")
                elif kind == "date" and not day_of(v):
                    self.say(here, f"{v} is not a day. Write 2026-01-15, today or today-7")
                elif kind == "whole" and not re.fullmatch(r"-?\d{1,9}", v) or kind in ("number", "money") and not re.fullmatch(r"-?\d{1,9}(\.\d+)?", v):
                    self.say(here, f"{v} is not a number for {col}")
                elif v == r"\N":
                    self.say(here, f"{col} is \\N, which the engine reads as empty")
                elif typ[0] == "C" and (len(v.encode()) > int(typ[1:]) or "|" in v or "\n" in v):
                    self.say(here, f"{col} holds at most {typ[1:]} letters, without |: {v}")
            out.append(row)
        for k in sorted(k for k, n in Counter(r[0] for r in out).items() if n > 1):
            self.say(where, f"the key {k} is there twice")
        return out

    def form(self, name, f, rules):
        where = f"input, {name}"
        self.good_name(name, where)
        self.only(f, ("title", "button", "about", "boxes"), where)
        fields, boxes = [], {}
        for box, spec in self.part(f, "boxes", where).items():
            here = f"{where}, box {box}"
            self.good_name(box, here)
            if box in self.numbers:
                self.say(here, "one of the numbers has that name already")
            if not isinstance(spec, dict):
                self.say(here, "write it as {ask: Book, pick: ON_SHELF} or {ask: Day, type: date}")
                continue
            self.only(spec, ("ask", "pick", "choose", "type", "if_empty", "optional", "help"), here)
            choose, kind = spec.get("pick") or spec.get("choose"), spec.get("type")        # choose is the older spelling
            if choose and "C_" + choose not in self.choices:
                self.say(here, f"pick: choices has no {choose}")
            if bool(choose) == bool(kind):
                self.say(here, "needs either pick or type")
            if kind and kind not in BOX_TYPES:
                self.say(here, f"{kind} is no type. The types are {', '.join(BOX_TYPES)}")
            column, wide = self.kinds.get(box, ("text", 0))      # the column with that name says the kind of a choice, and how long a text can be
            if choose:
                kind = column
            holds = 2147483647 if kind == "whole" else 9999999 if kind in ("number", "money") else wide or 250
            optional = spec.get("optional") == "yes" or kind == "check"
            boxes[box] = dict(ask=spec.get("ask") or box.capitalize(), kind=kind, choice=bool(choose), needed=not optional, holds=holds, if_empty=spec.get("if_empty", ""))
            shown = "choice" if choose else {"whole": "number", "money": "number"}.get(kind, kind)
            help_text = spec.get("help") or (f"Leave it empty for {spec['if_empty']}" if spec.get("if_empty") else "")
            fields.append((box, boxes[box]["ask"], shown, "C_" + choose if choose else "", box, "", "" if optional or spec.get("if_empty") else "Y", help_text))
        about = self.filled(f.get("about") or f.get("title") or name, (), where)
        title = f.get("title") or name.capitalize()
        self.forms[name] = (title, f.get("button") or title, title, about, fields)
        # its rules
        where = f"process, {name}"
        if isinstance(rules, list):
            words = Rules(self, name, boxes)
            self.plan[name] = dict(boxes=boxes, rules=words.read(rules))
            self.checks += words.checks
            return
        if not isinstance(rules, dict):
            self.say(where, "is missing: every form needs what it does")
            return
        self.only(rules, ("find", "refuse", "do", "say"), where)
        known, steps = [*boxes, *(["me"] if self.people else [])], []
        for word, sql in self.part(rules, "find", where).items():
            if not re.fullmatch(r"[a-z][a-z0-9_]*", word):
                self.say(where, f"find: write {word} in small letters, so that it is not taken for a box")
            steps.append(dict(word=word, kind="any", select=self.expanded(self.select(sql, known, f"{where}, find {word}"))))
            known.append(word)
        for rule in self.part(rules, "refuse", where, list):
            if not isinstance(rule, dict) or set(rule) != {"when", "say"}:
                self.say(where, "each refuse needs a when and a say")
                continue
            self.checks += 1
            steps.append(dict(when=self.expanded(self.select(rule["when"], known, f"{where}, refuse")), say=self.filled(rule["say"], known, f"{where}, refuse")))
        for step in self.part(rules, "do", where, list):
            if done := self.statement(step, known, f"{where}, do"):
                steps.append(done)
                self.changes.append((name, "run", re.match(r"\w+(?: INTO| FROM)? (\w+)", done["run"])[1], None, None))
        if not rules.get("say"):
            self.say(where, "has no say: what the form tells when it is done")
        self.plan[name] = dict(boxes=boxes, rules=dict(steps=steps, say=self.filled(rules.get("say") or "", known, f"{where}, say"), kinds={}))

    def expanded(self, sql):
        """A rule can read an output. The engine knows tables only, so the output's SELECT goes in its place, as uidef.py does for a screen."""
        lines = [f"View = {r['name']} AS {r['sql']}" for r in self.lists] + [f"View = Q_THIS AS {sql}"]
        try:
            return uidef.doc_views([{"RECKIND": "DOC", "SOURCE": "\n".join(lines)}])["q_this"][1]
        except ValueError:
            return sql              # said already

    def case(self, where, case):
        if not isinstance(case, dict) or ("do" in case) == ("see" in case):
            self.say(where, "needs either do (a form) or see (an output)")
        elif "do" in case:
            self.only(case, ("do", "as", "with", "get", "because", "same as", "letter", "paper", "calendar"), where)
            if case["do"] not in self.plan:
                self.say(where, f"input has no form {case['do']}")
            elif extra := set(self.part(case, "with", where)) - set(self.plan[case["do"]]["boxes"]):
                self.say(where, f"the form {case['do']} has no box {', '.join(sorted(extra))}")
            people = self.people and {r[0] for r in self.rows[self.people["table"]]}
            if "as" in case and not self.people:
                self.say(where, "as names a person, and the solution has no people part")
            elif "as" in case and case["as"] not in people and self.people["table"] not in self.brought:
                self.say(where, f"as: {self.people['table']} starts without {case['as']}")
            elif "as" not in case and self.plan.get(case["do"], {}).get("me"):
                self.say(where, f"needs as: who presses the button, one of {', '.join(sorted(people)) or 'the people'}")
            if case.get("get") not in ("done", "refused"):
                self.say(where, "get must be done or refused")
            if "same as" in case and (case.get("get") != "done" or not (isinstance(case["same as"], str) and inside(case["same as"]) and (self.folder / case["same as"]).is_file())):
                self.say(where, "same as names a file in the folder of the solution. The form must be done, and hand over a file that says the same")
            if "letter" in case and (case.get("get") != "done" or not isinstance(case["letter"], str) or not case["letter"]):
                self.say(where, "letter is words that must be in a letter. The form must be done, and put it in the outbox")
            if "paper" in case and (case.get("get") != "done" or not isinstance(case["paper"], str) or not case["paper"]):
                self.say(where, "paper is words that must be on a printed paper. The form must be done, and make one")
            if "calendar" in case and (case.get("get") != "done" or not isinstance(case["calendar"], str) or not case["calendar"]):
                self.say(where, "calendar is words that must be among the events for the calendar. The form must be done, and have some")
            if case.get("get") == "refused" and not case.get("because"):
                self.say(where, "a refusal needs a because: words of the sentence you expect, or it may be refused for another reason")
        else:
            self.only(case, ("see", "as", "where", "shows", "rows"), where)
            if "as" in case and (not self.covered or case["as"] not in {r[0] for r in self.rows[self.people["table"]]}):
                self.say(where, "as names one of the people, for an output with something covered")
            r = next((r for r in self.lists if r["name"] == f"V_{case['see']}"), None)
            if not r:
                self.say(where, f"there is no output {case['see']}")
                return
            if extra := {*self.part(case, "where", where), *self.part(case, "shows", where)} - {c[0] for c in r["cols"]}:
                self.say(where, f"{case['see']} has no column {', '.join(sorted(extra))}")
            if not ("rows" in case or "shows" in case):
                self.say(where, "needs shows or rows: the answer you expect")
            if "rows" in case and not str(case["rows"]).isdigit():
                self.say(where, "rows is a count, such as 3")


class SolutionApp(App):
    """The files of the app, by the maker the sample companies use."""

    def __init__(self, s, folder, who=None):
        k = [(f"KEPT{i}", s.tables[t]["desc"] if len(s.tables[t]["desc"]) < 25 else t.capitalize(), t, [], []) for i, t in enumerate(s.tables, 1)]
        o = [(f"SEE{i}", title, name, buttons, []) for i, (_n, title, name, buttons) in enumerate(s.pages, 1)]
        kept, more = ("KEPT", "What is kept", k), ("REPORTS", "Reports", o[1:])
        design = SimpleNamespace(
            TITLE=s.name, TIES={}, FORMS=s.forms, TODAY=o[0], SECTIONS=[kept, more] if o[1:] else [kept], PLACE="app", LAST_MENU="&Reports" if o[1:] else "&Tables", HIDDEN=s.covered,
            menus=lambda do, _line: [("&Do", [do(f) for f in s.forms])] if s.forms else [])
        super().__init__(folder, folder.parent.name.upper()[:16], s.name, s.tables, SimpleNamespace(PARTLY={}, LISTS=[{**r, "sql": s.seen_by(r["sql"], who)} for r in s.lists], CHOICES={n: s.seen_by(q, who) for n, q in s.choices.items()}), design)
        self.s = s
        self.bundle = f"solutions/{folder.parent.name}"
        self.rel = f"systems/{self.bundle}/app"
        self.made = f"GENERATED from systems/{self.bundle}/solution.yaml -- change that, not this file."

    def files(self):
        out, s, app = super().files(), self.s, self.folder
        old = {t: f"systems/{self.bundle}/{b['file']}" for t, b in s.brought.items()}
        script = app / "tables" / f"{self.low}_app_tables.dts"
        for t, path in old.items():                     # the engine reads the old file itself, by the map
            feed = f"IMPORTSQL FILE {self.rel}/feed/{t}.psv TO {t} DELIM PIPE NULL AS \\N"
            assert feed in out[script], feed
            out[script] = out[script].replace(feed, f'IMPORTSQL MAP LOAD {self.rel}/tables/{t}.map "{path}" TO {t}')
            out[app / "tables" / f"{t}.map"] = s.brought[t]["map"]
        plan = dict(solution=s.name, numbers=s.numbers, tables={t: dict(pk=v["pk"]) for t, v in s.tables.items()}, rows={t: r for t, r in s.rows.items() if t not in old},
                    dates={t: [i for i, c in enumerate(v["cols"]) if c[1] == "D"] for t, v in s.tables.items()}, heads={t: [c[0] for c in v["cols"]] for t, v in s.tables.items()},
                    forms=s.plan, people=s.people)
        out[app / "plan.json"] = as_json(plan)
        # the launcher makes a new data copy when tables/ changes, so make.py carries a mark of the rows, the old files and the captions too
        mark = hashlib.sha256(json.dumps([s.rows, [hashlib.sha256((s.folder / b["file"]).read_bytes()).hexdigest() for b in s.brought.values()], sorted((p.name, t) for p, t in out.items() if p.parent.name == "display")]).encode()).hexdigest()[:16]
        kit = 'sys.path[:0] = [str(APP.parents[1]), str(APP.parents[2])]\n'
        out[app / "tables" / "make.py"] = (f'"""{self.made}\nThe rows the app starts with. The launcher runs it. Rows and captions: {mark}"""\nimport sys\nfrom pathlib import Path\n\n'
                                           f"APP = Path(__file__).resolve().parents[1]\n{kit}from solution import write_rows  # noqa: E402\n\nwrite_rows(APP)\n")
        out[app / "work" / "work.py"] = (f'"""{self.made}\nWhat runs when a form\'s button is pressed."""\nimport sys\nfrom pathlib import Path\n\nAPP = Path(__file__).resolve().parents[1]\n{kit}'
                                         "from solution_work import main  # noqa: E402\n\nraise SystemExit(main(APP))\n")
        row = dict(App_ID=self.app_id, Title=s.name, About=s.problem if len(s.problem) <= 160 else s.problem[:157] + "...", Program="house_app", Folder=self.rel, Tables=f"{self.rel}/tables",
                   Table_List="", Keys="", Indexes=f"{self.rel}/tables", Captions=f"{self.rel}/display", Menu=f"{self.prefix}_App_Menu", Screens=f"{self.prefix}_App_Screens",
                   Work=f"{self.prefix}_App_Work" if s.forms else "", First_Action="open.screen", First_Target="SEE1", Theme="GREENBAR")
        out[app / "HOUSE_Apps.csv"] = table_csv(list(row), [list(row.values())])
        out[app / f"{self.low}_app_design.dts"] += f"DDL CREATE DBF X64 ../{self.rel}/HOUSE_Apps.dbf FROM ../apps/HOUSE_Apps.schema.json OVERWRITE SEED CSV ../{self.rel}/HOUSE_Apps.csv\n"
        return out

    @property
    def app_id(self):
        return self.folder.parent.name


def write_rows(app):
    """feed/<table>.psv from plan.json. today-24 becomes a day here, so an example does not grow old."""
    plan = json.loads((app / "plan.json").read_text(encoding="utf-8"))
    (app / "feed").mkdir(exist_ok=True)
    for name, rows in plan["rows"].items():
        lines = ["|".join(plan["heads"][name])]
        for r in rows:
            lines.append("|".join(r"\N" if v == "" else f"{day_of(v):%Y%m%d}" if i in plan["dates"][name] else v for i, v in enumerate(r)))
        (app / "feed" / f"{name}.psv").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def run_script(program, lines, folder):
    script = folder / "run.dts"
    script.write_text("\n".join(lines) + "\n", encoding="utf-8")
    done = subprocess.run([str(program), "--script", str(script)], cwd=DATA, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=300)
    return done.stdout + done.stderr


def make(s, app, program, played=None):
    """Write the app's files, and build its tables of screens, menu and forms."""
    maker = SolutionApp(s, app, s.row_of(played))
    maker.check()
    want = maker.files()
    for d in ("tables", "display", "screens", "menu", "work", "feed"):     # what an older solution.yaml made and this one does not
        for p in (app / d).glob("*"):
            if p.is_file() and p not in want and p.suffix in (".json", ".psv", ".csv", ".map"):
                p.unlink()
    for p, text in want.items():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8", newline="\n")
    write_rows(app)
    made = [app / d / f"{t}.dbf" for d, t, _s in maker.names] + [app / "HOUSE_Apps.dbf"]
    with tempfile.TemporaryDirectory() as tmp:
        said = run_script(program, [f"DOTSCRIPT {maker.rel}/{maker.low}_app_design.dts"], Path(tmp))
    if said.count("seeded_rows") != len(made) - (0 if s.forms else 1) or any(not p.is_file() for p in made[:2] + made[3:]):
        raise SystemExit("STOP: the tables of the app's screens were not built. If the app is open, close it and try again. The engine said:\n" + said[-1500:])
    shutil.copyfile(DATA / "apps" / "HOUSE_Themes.dbf", app / "HOUSE_Themes.dbf")      # the launcher looks for the colors beside the table of apps
    menu = app / "data" / "dbf" / made[1].name          # the copy the app reads
    if menu.is_file():
        shutil.copyfile(made[1], menu)
    return maker


def short(text):
    """The engine's last word on a statement, out of all it says on the way."""
    parts = [" ".join(p.split()) for p in re.split(r"sql> ;[^\n]*?==\w+==|sql>|SQLSEL:", text)]
    parts = [p for p in parts if p.strip(" ;")]
    return " ".join(parts[0].split()) + (f"\n         The engine said: {parts[-1]}" if len(parts) > 1 else "")


def shown(v):
    """One spelling for what the engine shows and what a case expects."""
    v = "" if v is None or v == "<UNMATCHED>" else str(v).strip()      # what a LEFT JOIN did not find. The window shows it as empty
    if day := day_of(v):
        return f"{day:%Y%m%d}"
    return f"{float(v):g}" if re.fullmatch(r"-?\d{1,15}(\.\d+)?", v) and not re.fullmatch(r"0\d+", v) else v


def inside(name):
    """A file under the folder of the solution, and nowhere else."""
    return not re.match(r"[/\\]|[A-Za-z]:", name) and ".." not in Path(name).parts


def lines_of(path):
    """What a file says, without how its lines end, and without the mark at the end of a DOS file."""
    return path.read_bytes().rstrip(b"\x1a").replace(b"\r\n", b"\n").rstrip(b"\n").split(b"\n")


def refusal(said, table):
    """Why the engine did not take an old file, in its own words, or None."""
    part = said.partition(f"Target: {table}\n")[2].partition("IMPORTSQL command invoked")[0].partition("IMPORT: REFUSED\n")[2]
    return "\n         ".join(re.match(r"((?:  .*\n)*)", part)[1].replace("\n  ", "\n").strip().split("\n")) or None


def try_cases(s, maker, program):
    """Every list, then every case in order, on a copy that is thrown away. Returns how many went wrong."""
    wrong = 0

    def tell(ok, what, why=""):
        nonlocal wrong
        wrong += not ok
        print(f"  {'ok   ' if ok else 'WRONG'} {what}" + (f"\n         {why}" if why and not ok else ""))

    with tempfile.TemporaryDirectory(prefix="solution-") as tmp:
        home = Path(tmp)
        dbf, lmdb = home / "dbf", home
        dbf.mkdir()
        (home / "schemas").mkdir()
        said = run_script(program, [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {lmdb}", f"SET PATH TMP {dbf}",
                                    f"DOTSCRIPT {maker.rel}/tables/{maker.low}_app_tables.dts", *(x for t in s.tables for x in (f"USE {t}", "BUILDLMDB YES QUIET", "CLOSE ALL"))], home)
        if missing := [t for t in s.tables if not (dbf / f"{t}.dbf").is_file()]:
            raise SystemExit(f"STOP: these tables were not built: {', '.join(missing)}. The engine said:\n{said[-1500:]}")

        def views_of(person):
            return uidef.doc_views([{"RECKIND": "DOC", "SOURCE": "\n".join(f"View = {n} AS {s.seen_by(q, s.row_of(person) if person else None)}" for n, q in [*((r["name"], r["sql"]) for r in s.lists), *s.choices.items()])}])

        views = views_of(None)

        def ask(*selects):
            data = AppEngine(s.tables, DATA, program, dbf, lmdb, True)
            try:
                return [data.ask(q) for q in selects]
            finally:
                data.close()

        no = {t: why for t in s.tables if (why := refusal(said, t))}
        for t, why in no.items():                       # a table that needs one of these was refused for that alone
            if not any(f"names no record of {other} " in why for other in no):
                tell(False, f"{t} from {s.brought[t]['file'] if t in s.brought else 'its rows in solution.yaml'}", why)
        if no:
            return wrong
        counted = ask(*(f"SELECT COUNT(*) FROM {t}" for t in s.tables))
        for t, n in zip(s.tables, counted):
            want = int(s.brought[t]["rows"]) if t in s.brought else len(s.rows[t])
            tell(int(float(n[0][0])) == want, f"{t} starts with {want} rows" + (f", from {s.brought[t]['file']}" if t in s.brought else ""), f"it has {n[0][0]}. The engine said:\n{said[-800:]}")
        for t in s.brought:                             # the forms read a row as one line with " | " between its values
            cols = [c[0] for c in s.tables[t]["cols"]]
            rows = ask(f"SELECT {', '.join(cols)} FROM {t}")[0]
            if odd := [r[0] for r in rows if len(r) != len(cols)]:
                tell(False, f"{t}: the forms can read every row", f"a text has a | between spaces, or a line break, in it. The rows start with: {', '.join(str(k) for k in odd[:8])}")
                return wrong
        for t, b in s.brought.items():                  # the engine checked the totals in the file. This asks the table
            for col, total in b["totals"].items():
                has = ask(f"SELECT SUM({col}) FROM {t}")[0][0][0]
                tell(Decimal(str(has or 0)) == Decimal(total), f"{t}: {col} adds up to {total}", f"the table has {has}")
        for name, sql in views.values():
            label = ("output " if name.startswith("V_") else "choices ") + name[2:]
            try:
                rows = ask(sql)[0]
                want = next((len(r["cols"]) for r in s.lists if r["name"] == name), None)
                tell(want is None or not rows or len(rows[0]) == want, f"{label} can be asked: {len(rows)} rows", f"it has {len(rows[0]) if rows else 0} columns, and the file names {want}")
            except RuntimeError as e:
                tell(False, f"{label} can be asked", short(str(e)))
        if wrong:
            return wrong        # a case on a broken list says nothing new
        for n, case in enumerate(s.cases, 1):
            if "do" in case:
                typed = {k: "" for k in s.plan[case["do"]]["boxes"]} | {k: f"{d:%Y-%m-%d}" if (d := day_of(v)) else v for k, v in (case.get("with") or {}).items()}
                request, answer = home / "request.txt", home / "answer.txt"
                request.write_text("".join(f"{k}={v}\n" for k, v in {"form": case["do"], "try": 0, "dbf": dbf, "lmdb": lmdb, **typed}.items()), encoding="utf-8")
                answer.unlink(missing_ok=True)
                run = subprocess.run([sys.executable, "-I", str(maker.folder / "work" / "work.py"), str(request), str(answer)], capture_output=True, text=True, encoding="utf-8", errors="replace",
                                     timeout=120, env={**os.environ, "UIDEF_ENGINE": str(program), "SOLUTION_AS": case.get("as", "")})
                first, _nl, rest = answer.read_text(encoding="utf-8").partition("\n") if answer.is_file() else ("WRONG", "", run.stderr[-800:])
                got = {"OK": "done", "NO": "refused"}.get(first, "an error")
                rest = " ".join(rest.replace(f"{home / 'out'}{os.sep}", "").replace("Not done: ", "").replace("Nothing was written.", "").split())
                ok = got == case["get"] and case.get("because", "").lower() in rest.lower()
                rest = short(rest) if got == "an error" else rest
                made, like = sorted((home / "out").glob("*")), case.get("same as")
                if like and ok:
                    ok = len(made) == 1 and lines_of(made[0]) == lines_of(s.folder / like)
                    rest += f". It is {'the same as' if ok else 'NOT the same as'} {like}"
                letters = [" ".join(p.read_text(encoding="utf-8").split()) for p in sorted((home / "outbox").glob("*"))]
                if "letter" in case and ok:
                    ok = any(" ".join(case["letter"].split()) in text for text in letters)
                    rest += ". A letter says" + ("" if ok else " not") + f": {case['letter']}" + ("" if ok else f". The letters are: {' / '.join(letters) or 'none'}")
                papers = [words_of(p.read_text(encoding="utf-8")) for p in sorted((home / "papers").glob("*"))]
                if "paper" in case and ok:
                    ok = any(" ".join(case["paper"].split()) in text for text in papers)
                    rest += ". A paper says" + ("" if ok else " not") + f": {case['paper']}" + ("" if ok else f". The papers are: {' / '.join(papers) or 'none'}")
                dates = [" ".join(p.read_text(encoding="utf-8").split()) for p in sorted((home / "calendar").glob("*"))]
                if "calendar" in case and ok:
                    ok = any(" ".join(case["calendar"].split()) in text for text in dates)
                    rest += ". The calendar says" + ("" if ok else " not") + f": {case['calendar']}"
                if got != "done" and (made or letters or papers or dates):
                    ok, rest = False, rest + ". It left a file, a letter, a paper or events behind"
                for folder in ("out", "outbox", "papers", "calendar"):                # each case starts with empty folders
                    shutil.rmtree(home / folder, ignore_errors=True)
                tell(ok, f"case {n}: {case['as'] + ' does ' if 'as' in case else ''}{' '.join(p for p in (case['do'], ', '.join((case.get('with') or {}).values())) if p)}: {got}. {rest}", f"you expected {case['get']}" + (f", because: {case['because']}" if case.get("because") else ""))
            else:
                heads = [c[0] for c in next(r for r in s.lists if r["name"] == "V_" + case["see"])["cols"]]
                rows = [dict(zip(heads, map(shown, r))) for r in ask(views_of(case.get("as"))["v_" + case["see"].lower()][1])[0]]
                rows = [r for r in rows if all(r[k] == shown(v) for k, v in (case.get("where") or {}).items())]
                want, bad = case.get("shows") or {}, []
                if "rows" in case and len(rows) != int(case["rows"]):
                    bad.append(f"it shows {len(rows)} rows")
                if want and not rows:
                    bad.append("no such row")
                bad += [f"{k} is {r[k] or 'empty'}" for r in rows for k, v in want.items() if r[k] != shown(v)]
                about = [f"{k} {v}" for k, v in (case.get("where") or {}).items()] + [f"{k} is {v or 'empty'}" for k, v in want.items()] + ([f"{case['rows']} rows"] if "rows" in case else [])
                tell(not bad, f"case {n}: {case['see']}{' as ' + case['as'] if 'as' in case else ''} shows {', '.join(about)}", "; ".join(bad))
    return wrong


def main() -> int:
    ap = argparse.ArgumentParser(description="Make an app from solution.yaml, and try its cases.")
    ap.add_argument("name", nargs="?", help="a folder in dottalkpp/data/systems/solutions. Without one, the solutions there are listed")
    ap.add_argument("--read", action="store_true", help="only read the file and say what is wrong with it")
    ap.add_argument("--draw", action="store_true", help="only draw the diagrams, and say where the page is. Needs no dottalkpp")
    ap.add_argument("--look", metavar="FILE", help="show what a customer's old file holds. Writes nothing")
    for word, more in (("table", "of a SQLite file"), ("separator", "comma, semicolon, tab or pipe"), ("encoding", "utf-8, windows-1252, cp437 or cp850")):
        ap.add_argument(f"--{word}", help=f"with --look: {more}")
    ap.add_argument("--as", dest="who", metavar="PERSON", help="only say whether this person can be played. Only an app with practice: yes allows it")
    ap.add_argument("--send", action="store_true", help="show each letter in the outbox of the app, and send the ones a person says yes to")
    ap.add_argument("--to-me", action="store_true", help="with --send: a trial. They go to your own mailbox, and stay in the outbox")
    ap.add_argument("--google", action="store_true", help="only ask whether a login and a sign-in at Google are there, and sign in when not. Sends nothing")
    ap.add_argument("--engine", type=Path, help="the dottalkpp program")
    a = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")     # a name may have letters the console cannot show
    if a.look:
        if a.separator and a.separator not in solution_import.SEPARATORS or a.encoding and a.encoding not in solution_import.ENCODINGS:
            print("separator can be comma, semicolon, tab or pipe, and encoding utf-8, windows-1252, cp437 or cp850")
            return 2
        try:
            solution_import.look(a.look, dict(table=a.table, separator=a.separator, encoding=a.encoding))
        except solution_import.Bad as e:
            print(f"{a.look}: {e}")
            return 1
        return 0
    if not a.name:
        for p in sorted(HERE.glob("*/solution.yaml")):
            print(f"{p.parent.name:<20}{Solution(p).doc.get('name', '')}")
        return 0
    path = HERE / a.name / "solution.yaml"
    if not re.fullmatch(r"[a-z][a-z0-9_]{0,15}", a.name) or not path.is_file():
        print(f"There is no {path}. A solution's folder has a name of 1 to 16 small letters, digits or _")
        print("If it should be there, this copy of the project may be behind GitHub. On Windows: .\\Sync-Development.ps1")
        return 2
    if a.send or a.to_me:
        if not a.engine or not a.engine.is_file():
            print(f"There is no dottalkpp program at {a.engine or '(--engine was not given)'}")
            return 2
        return solution_send.outbox(path.parent / "app", a.engine.resolve(), a.to_me)
    s = Solution(path)
    if a.google:
        if not s.calendar:
            print(f"{a.name} has no calendar for Google in its solution.yaml, so start it without -Google")
            return 2
        return 0 if solution_calendar.ready(a.engine.resolve()) else 1
    if s.problems:
        print(f"{a.name}: {len(s.problems)} to fix in solution.yaml")
        for p in s.problems:
            print("  " + p)
        return 1
    print(f"{s.name}: {len(s.tables)} tables kept, {len(s.forms)} input forms, {s.checks} reasons to refuse, {len(s.lists)} outputs, {len(s.cases)} cases")
    if a.read:
        return 0
    if a.who:
        if not s.people or not s.people["practice"]:
            print("Nobody can be played here. That needs practice: yes under people, in solution.yaml, and is for examples and trials only")
            return 2
        if a.who not in (keys := {r[0] for r in s.rows[s.people["table"]]}) and s.people["table"] not in s.brought:
            print(f"{s.people['table']} starts without {a.who}. It has {', '.join(sorted(keys))}")
            return 2
    page = solution_diagrams.write(s)
    print(f"  drawn  {page}")
    if a.draw:
        return 0
    if not a.engine or not a.engine.is_file():
        print(f"There is no dottalkpp program at {a.engine or '(--engine was not given)'}. Build it first: cmake --build build --config Release --target dottalkpp")
        return 2
    maker = make(s, path.parent / "app", a.engine.resolve(), a.who)
    wrong = try_cases(s, maker, a.engine.resolve())
    if not s.cases:
        print("  It has no cases, so nobody has checked its answers. Add a try part.")
    elif not any(c.get("get") == "refused" for c in s.cases) and s.forms:
        print("  No case tries something that must be refused.")
    print(f"{wrong} went wrong" if wrong else "All went as expected" if s.cases else "It was made")
    return 1 if wrong else 0


if __name__ == "__main__":
    raise SystemExit(main())
