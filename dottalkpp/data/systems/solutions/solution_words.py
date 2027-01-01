# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: the plain words of a form's rules (find, check, store, ...), checked and turned into what solution_work.py carries out
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution.py, for a form whose rules in solution.yaml are a list
"""The words. Each step of a form is one word and what it is about:

    - find: {title: BOOKS.TITLE}
    - check: {none in: LOANS, where: {BOOK: "{BOOK}", BACK: empty}, else: "{title} is already out"}
    - store: {in: LOANS, LOAN: new, BOOK: "{BOOK}", LENT: "{DAY}"}
    - say: "{title} is lent"

Evaluations and processing (find, choose, total, calculate, decide, check) write nothing. The tasks (store, save, transfer, remove, run) are
noted, seen by every step after them, and written at the end, all of them or none. export makes a file, paper a page to print and send a letter in the outbox, at the end too, and calendar
puts rows on a Google calendar. repeat does steps for each row of a table, and split
spreads an amount over rows. decide gives one of two words, or does one of two lists of steps. say comes last. README.md has a table of them.

Every name is looked up in the tables of the solution, and every value must be of its column's kind, so a slip is named before anything runs.
"""
from __future__ import annotations

import ast
import re

from company_kit.steps import literal
from solution_export import SHAPE, map_file, shape_of
from solution_send import ADDRESS, one_line
from solution_work import COMPARE, HOLE, day_of, tree_of

FIRST = ("find", "choose", "total", "calculate", "decide", "check")
TASKS = ("store", "save", "transfer", "remove", "approve", "export", "paper", "send", "calendar", "run")
AGAIN = ("repeat", "split")                 # these and decide hold steps of their own
WORDS = (*FIRST, *TASKS, *AGAIN, "say")
ELSEWHERE = {"pick": "a person picks in a box: write pick in the box, under input", "sort": "rows are sorted in a choice or an output, with ORDER BY",
             "report": "an output is the report. Write it under output, and paper prints it",
    "import": "a form cannot read a file. Write import under a kept table, in place of its rows"}
NUMBERS = ("whole", "number", "money")
SIDES = re.compile(r"(.+?) (is not|is|before|after|less than|more than|at least|at most) (.+)")
BESIDE = re.compile(r"(not|before|after|less than|more than|at least|at most) (.+)")
SQL_OF = {"is": "=", "is not": "<>", "not": "<>", "before": "<", "less than": "<", "after": ">", "more than": ">", "at least": ">=", "at most": "<="}


class Slip(Exception):
    """One thing to fix, in a sentence."""


def kind_of(typ):
    return {"C": "text", "I": "whole", "D": "date"}.get(typ[0]) or ("money" if typ.endswith(".2") else "number")


def fits(have, want):
    return "any" in (have, want) or have == want or have in NUMBERS and want in NUMBERS and (want != "whole" or have == "whole")


class Rules:
    def __init__(self, solution, form, boxes):
        self.s, self.where = solution, f"process, {form}"
        self.boxes, self.kinds = boxes, {b: "text" if v["kind"] == "check" else v["kind"] for b, v in boxes.items()}
        self.every, self.steps, self.said, self.hidden, self.checks = dict(self.kinds), [], None, 0, 0      # every: also the words of steps inside others
        self.met = set()                        # the words of this form
        self.deep = 0                           # how many decides we are in
        if solution.people:                     # {me}: the person who is signed in
            self.kinds["me"] = self.every["me"] = kind_of(solution.tables[solution.people["table"]]["cols"][0][1])

    def read(self, steps):
        self.each(steps, f"{self.where}, step ")
        if "calendar" in self.met and (more := sorted(self.met & {*TASKS, *AGAIN} - {"calendar"})):       # when Google says no, nothing here may be half done
            self.s.say(self.where, f"calendar goes alone: put {', '.join(more)} in another form")
        if not self.said:
            self.s.say(self.where, "has no say: what the form tells when it is done")
        return dict(steps=self.steps, say=self.said if isinstance(self.said, str) else "", kinds=self.every)

    def each(self, steps, where):
        for n, step in enumerate(steps, 1):
            at = f"{where}{n}"
            if not isinstance(step, dict) or len(step) != 1:
                self.s.say(at, "write a step as one word and what it is about, such as - find: {title: BOOKS.TITLE}")
                continue
            word, about = next(iter(step.items()))
            try:
                if word not in WORDS:
                    raise Slip(ELSEWHERE.get(word) or f"there is no such word. The words are {', '.join(WORDS)}")
                if self.said is not None:
                    raise Slip("say is the last step")
                if not isinstance(about, str if word == "say" else (dict, str) if word == "run" else dict):
                    raise Slip("needs a sentence" if word == "say" else "needs names with something after each, in { }")
                self.met.add(word)
                self.checks += word in ("check", "transfer", "split", "approve")
                if word in AGAIN or word == "decide" and "if" in about:
                    getattr(self, word)(about, f"{at}, {word}, ")
                else:
                    getattr(self, word)(about)
            except Slip as e:
                self.s.say(f"{at}, {word}", str(e))

    # ------------------------------------------------------------------ what the words are made of
    def text(self, text):
        """A sentence. Its {names} must be known here."""
        if not isinstance(text, str) or not text:
            raise Slip("a sentence is missing")
        return self.s.filled(text, [k for k in self.kinds if k[0] != "_"], self.where)

    def plain(self, text):
        return text if isinstance(text, str) else self.none("a letter needs some text")

    def names(self, about, needed=(), may=()):
        """The words of a step apart from the ones it defines or fills. Returns those."""
        for w in needed:
            if not about.get(w):
                raise Slip(f"needs {w}")
        return {k: v for k, v in about.items() if k not in (*needed, *may)}

    def new_word(self, word, kind, hidden=False, **step):
        if not hidden:
            if not re.fullmatch(r"[a-z][a-z0-9_]*", word) or word in ("today", "new", "empty", "me"):
                raise Slip(f"write {word} in small letters, so that it is not taken for a box" if word.lower() != word else f"{word} cannot be a name here")
            if word in self.kinds:
                raise Slip(f"{word} is there already")
            if self.every.get(word, kind) != kind:
                raise Slip(f"{word} is a {self.every[word]} in the steps of a repeat or decide above, and here it is a {kind}. Give it another name")
        self.kinds[word] = self.every[word] = kind
        if step:
            self.steps.append(dict(word=word, kind=kind, **step))

    def hide(self, kind, **step):
        """A value the steps need and nobody named."""
        self.hidden += 1
        self.new_word(f"_{self.hidden}", kind, True, **step)
        return f"{{_{self.hidden}}}"

    def source(self, name, kept=False):
        """A table or an output: its name for the engine, its columns with their kinds, its key."""
        if not isinstance(name, str):
            raise Slip("a table's name is missing")
        if name in self.s.tables:
            t = self.s.tables[name]
            return name, {c[0]: kind_of(c[1]) for c in t["cols"]}, t["pk"][0]
        if not kept and (r := next((r for r in self.s.lists if r["name"] == f"V_{name}"), None)):
            return r["name"], {c[0]: kind_of(c[1]) for c in r["cols"]}, None
        raise Slip(f"{name} is no kept table" + ("" if kept else " or output"))

    def column(self, columns, name, table):
        if name not in columns:
            raise Slip(f"{table} has no column {name}. It has {', '.join(columns)}")
        return columns[name]

    def may_read(self, cols, table):
        """A form works for everybody, so what it reads could come out in what it says. It may fill a covered column, and not read one."""
        for col in cols:
            if any(col in of for t, of in self.s.covered.items() if t == table or table in self.s.outputs):
                raise Slip(f"{col} of {table} is covered: not everybody may see it. A form can fill it, and cannot read it")

    def kind(self, tree, columns=()):
        """The kind of what a calculation makes. Text and mixed-up days are refused."""
        if isinstance(tree, ast.Constant):
            return "whole" if isinstance(tree.value, int) else "number"
        if isinstance(tree, ast.Name):
            name = tree.id[2:]
            if tree.id.startswith("c_"):
                return self.column(columns, name, "the table") if columns else self.none(f"{name} must be in {{ }}, or it is no value here")
            return "date" if name == "today" else self.kinds.get(name) or self.none(f"{{{name}}} is nothing here. It can be " + (", ".join(k for k in self.kinds if k[0] != "_") or "one of the numbers"))
        if isinstance(tree, ast.UnaryOp):
            kind = self.kind(tree.operand, columns)
            return kind if kind in (*NUMBERS, "any") else self.none("only a number can have a minus before it")
        a, b, op = self.kind(tree.left, columns), self.kind(tree.right, columns), type(tree.op)
        if "text" in (a, b):
            raise Slip("a text cannot be calculated with")
        if "any" in (a, b):
            return "any"
        if "date" in (a, b):
            if op is ast.Sub and a == b:
                return "whole"
            if (op is ast.Add and "whole" in (a, b)) or (op is ast.Sub and b == "whole"):
                return "date"
            raise Slip("with a day you can add or take off whole days, or take one day from another")
        if op is ast.Div:
            return "money" if a == "money" != b else "number"
        return "money" if "money" in (a, b) else "number" if "number" in (a, b) else "whole"

    def none(self, why):
        raise Slip(why)

    def tree(self, text):
        try:
            return tree_of(self.s.with_numbers(text))
        except (SyntaxError, ValueError):
            raise Slip(f"{text} cannot be worked out. Use names in {{ }}, numbers, + - * / and ( )") from None

    def value(self, text, kind, what, columns=()):
        """A value for a column of this kind, as SQL. {NAMES} stay, and solution_work.py fills them in."""
        if not isinstance(text, str) or text == "":
            raise Slip(f"{what} has no value. Write empty when it must be empty")
        if text == "empty":
            return "NULL"
        text = self.s.with_numbers(text)
        if m := HOLE.fullmatch(text):
            name = m[1]
            if name.startswith("new "):
                self.s.filled(text, (), self.where)
                have = "whole"
            else:
                have = "date" if name.startswith("today") and day_of(name) else self.kinds.get(name)
            if not have:
                self.kind(self.tree(text))
            if not fits(have, kind):
                raise Slip(f"{what} is {kind}, and {text} is {have}")
            return text
        if kind == "text":
            if "{" in text:
                raise Slip(f"{what}: a text is either one name in {{ }} or plain words")
            return literal(text)
        if kind == "date" and (day := day_of(text)):
            return f"{{{text}}}" if text.startswith("today") else f"'{day:%Y%m%d}'"
        tree = self.tree(text)
        have = self.kind(tree, columns)
        if not fits(have, kind):
            raise Slip(f"{what} is {kind}, and {text} is {have}")
        if isinstance(tree, ast.Constant):
            return repr(tree.value)
        names = {n.id for n in ast.walk(tree) if isinstance(n, ast.Name)}
        if not any(n.startswith("c_") for n in names):
            return self.hide(kind, work_out=text)
        if any(self.kind(ast.Name(n), columns) == "date" for n in names if n.startswith("h_")):
            raise Slip(f"{what}: calculate the day first, in a step of its own")
        return self.sql(tree)

    def sql(self, tree):
        if isinstance(tree, ast.Constant):
            return repr(tree.value)
        if isinstance(tree, ast.Name):
            return tree.id[2:] if tree.id.startswith("c_") else f"{{{tree.id[2:]}}}"
        if isinstance(tree, ast.UnaryOp):
            return f"(0 - {self.sql(tree.operand)})"
        return f"({self.sql(tree.left)} {dict(Add='+', Sub='-', Mult='*', Div='/')[type(tree.op).__name__]} {self.sql(tree.right)})"

    def rows(self, about, table, columns, key, needed=False, word="where"):
        """Which rows: the conditions, or the row whose key was picked in the box of that name. Returns the SQL, and whether it can only be one row."""
        where = about.get(word)
        if where is None:
            if key in self.kinds:
                return f"{key} = {self.value(f'{{{key}}}', columns[key], key)}", True
            if needed:
                raise Slip(f"needs {word}: which row of {table}? No box is called {key or 'like its key'}")
            return "", False
        if not isinstance(where, dict) or not where:
            raise Slip(f"{word} needs columns with a value after each, such as {{BACK: empty}}")
        parts = []
        for col, v in ((col, v) for col, one in where.items() for v in (one if isinstance(one, list) and one else [one])):
            kind = self.column(columns, col, table)
            if v in ("empty", "not empty"):
                parts.append(f"{col} IS {'NOT ' if v[:3] == 'not' else ''}NULL")
                continue
            m = BESIDE.fullmatch(v) if isinstance(v, str) else None
            op = SQL_OF[m[1]] if m else "="
            if kind == "text" and op not in ("=", "<>"):
                raise Slip(f"{col} is text, so it cannot be {m[1]} something")
            parts.append(f"{col} {op} {self.value(m[2] if m else v, kind, col)}")
        return " AND ".join(parts), any(p.startswith(f"{key} = ") for p in parts)

    def select(self, what, table, rows, order=""):
        return self.s.expanded(f"SELECT {what} FROM {table}" + (f" WHERE {rows}" if rows else "") + order)

    def refuse(self, left, how, right, say):
        self.steps.append(dict(unless=[left, how, right], say=say))

    # ------------------------------------------------------------------ evaluations and processing
    def looked_up(self, about, may=()):
        found = self.names(about, (), ("where", "else", *may))
        if not found:
            raise Slip("needs a name and what it is, such as title: BOOKS.TITLE")
        for word, spec in found.items():
            if isinstance(spec, str) and re.match(r"SELECT\s", spec, re.I):
                yield word, spec, None, None, None, None
                continue
            table, _dot, col = spec.partition(".") if isinstance(spec, str) else ("", "", "")
            name, columns, key = self.source(table)
            yield word, None, name, columns, key, col

    def find(self, about, order=None):
        otherwise = self.text(about["else"]) if "else" in about else None
        for word, sql, name, columns, key, col in list(self.looked_up(about, ("first by", "last by"))):
            if sql:
                if order or "where" in about:
                    raise Slip("a SELECT says itself which rows, and in which order")
                sql = self.s.expanded(self.s.select(sql, [k for k in self.kinds if k[0] != "_"], self.where))
                self.new_word(word, "any", select=sql, none=otherwise)
                continue
            kind, table = self.column(columns, col, name.removeprefix("V_")), name.removeprefix("V_")
            self.may_read([col], table)
            rows, _one = self.rows(about, table, columns, key, order is None)
            by = ""
            if order:
                self.column(columns, about[order], table)
                rows = " AND ".join(p for p in (rows, f"{about[order]} IS NOT NULL") if p)
                by = f" ORDER BY {about[order]}{' DESC' if order == 'last by' else ''}" + (f", {key}" if key and key != about[order] else "")
            self.new_word(word, kind, select=self.select(", ".join(dict.fromkeys([col, *([about[order], key] if order else [])] if key or not order else [col, about[order]])), name, rows, by), none=otherwise)

    def choose(self, about):
        by = [w for w in ("first by", "last by") if w in about]
        if len(by) != 1:
            raise Slip("needs first by or last by, and a column: the one that comes first or last in that order is chosen")
        self.find({"else": "There is nothing to choose from"} | about, by[0])

    def total(self, about):
        for word, sql, name, columns, key, col in list(self.looked_up(about, ())) if "else" not in about else self.none("a total is always there, 0 when there are no rows, so it has no else"):
            if sql:
                raise Slip("write a table to count its rows, such as LOANS, or a column to add up, such as BILLS.AMOUNT")
            table = name.removeprefix("V_")
            if col and self.column(columns, col, table) not in NUMBERS:
                raise Slip(f"{col} is {columns[col]}, and only numbers can be added up")
            rows = self.rows(about, table, columns, None)[0]
            self.new_word(word, columns[col] if col else "whole", select=self.select(f"SUM({col}) AS N" if col else "COUNT(*) AS N", name, rows), total=True)

    def calculate(self, about):
        for word, text in about.items():
            if not isinstance(text, str) or not text:
                raise Slip(f"{word} needs something to work out, such as \"{{DAY}} + 14\"")
            self.new_word(word, self.kind(self.tree(text)), work_out=self.s.with_numbers(text))

    def compared(self, text):
        """Two sides and the words between them."""
        m = SIDES.fullmatch(self.s.with_numbers(text)) if isinstance(text, str) else None
        if not m:
            raise Slip('write two sides with is, is not, before, after, less than, more than, at least or at most between them, such as "{owed} at most 500"')
        left, how, right = m[1], m[2], m[3]
        kind = self.kind(self.tree(left))
        if right == "empty":
            if how not in ("is", "is not"):
                raise Slip("a value is empty or is not empty")
            return [left, how, right]
        if kind == "text" and not HOLE.fullmatch(right):
            other, right = "text", dict(text=right)
        else:
            other = "date" if day_of(right) else self.kind(self.tree(right))
            right = f"{{{right}}}" if right.startswith("today") else dict(text=f"{day_of(right):%Y%m%d}") if day_of(right) and "-" in right else right
        if not (fits(kind, other) or fits(other, kind)):
            raise Slip(f"the left side is {kind} and the right side is {other}")
        if kind == "text" and how not in ("is", "is not"):
            raise Slip(f"a text can be the same or not. It cannot be {how} another")
        return [left, how, right]

    def decide(self, about, where=None):
        """One of two words, or, with if on top, one of two lists of steps."""
        if where:
            return self.one_way(about, where)
        for word, way in about.items():
            if not isinstance(way, dict) or set(way) != {"if", "then", "else"} or not all(isinstance(v, str) and v and "{" not in v for v in (way["then"], way["else"])):
                raise Slip(f'write {word} as {{if: "{{owed}} more than 500", then: WAITS, else: OK}}. Both answers are plain words')
            self.new_word(word, "text", decide=self.compared(way["if"]), then=way["then"], otherwise=way["else"])

    def one_way(self, about, where):
        """A word that both ways give is known after them. When a way ends with say, so must the other, and the form is done."""
        if extra := self.names(about, ("if", "then"), ("else",)):
            raise Slip(f"does not know {', '.join(extra)} beside if, then and else")
        test, outside, steps, ways, after, said = self.compared(about["if"]), self.kinds, self.steps, [], [], []
        for way in ("then", "else"):
            todo = about.get(way, [])
            if not isinstance(todo, list) or not todo and way in about:
                raise Slip(f"write under {way} a list of steps. For one of two words, write - decide: {{word: {{if: ..., then: ..., else: ...}}}}")
            self.kinds, self.steps, self.said, self.deep = dict(outside), [], None, self.deep + 1
            self.each(todo, f"{where}{way}, step ")
            ways.append(self.steps)
            after.append(self.kinds)
            said.append(self.said is not None)
            self.kinds, self.steps, self.said, self.deep = outside, steps, None, self.deep - 1
        self.kinds = {w: k for w, k in after[0].items() if after[1].get(w) == k and (w in outside or w[0] != "_")}
        self.steps.append(dict(way=test, then=ways[0], otherwise=ways[1]))
        if any(said):
            if not all(said):
                raise Slip(f"then and else must both end with say, or neither. {'else' if said[0] else 'then'} has none")
            self.said = True

    def check(self, about):
        kinds = [k for k in ("none in", "some in", "that", "no rows", *COMPARE) if k in about and k not in ("is", "is not")]
        if len(kinds) != 1:
            raise Slip(f"needs one of: none in, some in, that, no rows, or {', '.join(('at most', 'at least', 'fewer than', 'more than'))} with in")
        how = kinds[0]
        if extra := self.names(about, ("else",), (how, *(() if how in ("that", "no rows") else ("where",)), *(("in",) if how in COMPARE else ()))):
            raise Slip(f"does not know {', '.join(extra)} beside {how}")
        say = self.text(about["else"])
        if how == "that":
            self.refuse(*self.compared(about["that"]), say)
        elif how == "no rows":
            self.steps.append(dict(when=self.s.expanded(self.s.select(about[how], [k for k in self.kinds if k[0] != "_"], self.where)), say=say))
        else:
            table = about.get("in") if how in COMPARE else about[how]
            name, columns, key = self.source(table)
            rows = self.rows(about, table, columns, None)[0]
            n = self.hide("whole", select=self.select("COUNT(*) AS N", name, rows), total=True)
            limit = self.s.with_numbers(about[how]) if how in COMPARE else "0" if how == "none in" else "1"
            if how in COMPARE and self.kind(self.tree(limit)) not in (*NUMBERS, "any"):
                raise Slip(f"{how} needs a number")
            self.refuse(n, "is" if how == "none in" else "at least" if how == "some in" else how, limit, say)

    # ------------------------------------------------------------------ for each row
    def again(self, about, word, where, needed, first=()):
        """What repeat and split share: the rows, a word for each value of a row, and the steps to do with them. first: words that split adds."""
        if extra := self.names(about, (*needed, "words", "do"), ("where", "first by", "last by", "else")):
            raise Slip(f"does not know {', '.join(extra)}")
        table = about[needed[0]]
        name, columns, key = self.source(table)
        rows = self.rows(about, table, columns, None)[0]
        by = [w for w in ("first by", "last by") if w in about]
        if len(by) > 1:
            raise Slip("takes first by or last by, not both")
        order = about[by[0]] if by else key
        if order:
            self.column(columns, order, table)
        if not isinstance(about["words"], dict) or not isinstance(about["do"], list):
            raise Slip("write words as {item: ITEM, qty: QTY}, and under do a list of steps")
        none = self.text(about["else"]) if "else" in about else f"There are no rows of {table} to go through"
        outside, steps = dict(self.kinds), self.steps
        picked = {**dict(first), **about["words"]}
        self.may_read(picked.values(), table)
        for w, col in picked.items():
            kind = self.column(columns, col, table) if isinstance(col, str) else self.none(f"{w} needs a column of {table}")
            self.new_word(w, kind, w.startswith("_"))
        if word == "split":
            self.new_word("part", columns[about["column"]])
        shown = list(dict.fromkeys([*picked.values(), *([order] if order else []), *([key] if key else [])]))
        by = f" ORDER BY {order}{' DESC' if by == ['last by'] else ''}" + (f", {key}" if key and key != order else "") if order else ""
        # a column can have two words, and the engine shows it once
        words = list(picked) if len(set(picked.values())) == len(picked) else self.none("two words have the same column")
        found = dict(select=self.select(", ".join(shown), name, rows, by), words=words, none=none)
        self.steps = []
        self.each(about["do"], f"{where}step ")
        inside, self.steps, self.kinds = self.steps, steps, outside
        if self.said is not None:
            raise Slip("say is the last step of the form, not of the steps that are repeated")
        if not any(w in WORDS for step in about["do"] if isinstance(step, dict) for w in step):
            raise Slip("has no steps to do")
        self.steps.append({word: inside, **found})
        return self.steps[-1]

    def repeat(self, about, where):
        """The steps under do, once for each row."""
        self.again(about, "repeat", where, ("for each",))

    def split(self, about, where):
        """An amount spread over rows, one after another, until it is used up. {part} is what comes from the row at hand."""
        self.names(about, ("over", "column", "amount", "else"))
        _name, columns, _key = self.source(about["over"])
        kind = self.column(columns, about["column"], about["over"])
        if kind not in NUMBERS:
            raise Slip(f"{about['column']} is {kind}, and only an amount can be split")
        amount = self.s.with_numbers(about["amount"])
        if not fits(have := self.kind(self.tree(amount)), kind):
            raise Slip(f"{about['column']} is {kind}, and the amount is {have}")
        if about["column"] in (about.get("words") or {}).values():
            raise Slip(f"{about['column']} needs no word: {{part}} is what is taken from a row")
        self.hidden += 1
        self.again(about, "split", where, ("over", "column", "amount"), {f"_{self.hidden}": about["column"]})["amount"] = amount

    # ------------------------------------------------------------------ tasks
    def filled(self, about, table, columns, own=()):
        out = {}
        for col, v in about.items():
            kind = self.column(columns, col, table)
            out[col] = self.value(f"{{new {table}.{col}}}" if v == "new" else v, kind, col, own)
            box = self.boxes.get(v[1:-1]) if isinstance(v, str) else None
            if not next(c[2] for c in self.s.tables[table]["cols"] if c[0] == col) and (out[col] == "NULL" or box and not box["needed"] and box["kind"] != "check"):
                raise Slip(f"{col} may not be empty")
        return out

    def there(self, table, rows, one, missing):
        """A change must meet its one row, and say so when it is not there."""
        n = self.hide("whole", select=self.select("COUNT(*) AS N", table, rows), total=True)
        self.refuse(n, "at least", "1", missing)
        if not one:
            self.refuse(n, "at most", "1", f"More than one row of {table} fits, and only one may change")

    def store(self, about):
        table, columns, _key = self.source(about.get("in"), True)
        values = self.filled(self.names(about, ("in",)), table, columns)
        if left := [c[0] for c in self.s.tables[table]["cols"] if not c[2] and c[0] not in values]:
            raise Slip(f"{table} also needs {', '.join(left)}")
        for (col,), parent, (key,) in self.s.tables[table]["fks"]:
            if col in values and values[col] != "NULL":
                self.known_there(col, values[col], parent, key)
        self.s.changes += [(self.where[9:], "store", table, c, v) for c, v in values.items()]
        fresh = next((f"{table}.{c}" for c, v in values.items() if v == f"{{new {table}.{c}}}"), None)
        self.steps.append(dict(run=f"INSERT INTO {table} ({', '.join(values)}) VALUES ({', '.join(values.values())})", rows=1, fresh=fresh))

    def known_there(self, col, value, parent, key):
        """A value that points at another table must be a key there. A box that was picked from a list is, as a rule; what was typed may not be."""
        n = self.hide("whole", select=self.select("COUNT(*) AS N", parent, f"{key} = {value}"), total=True)
        may = [HOLE.fullmatch(value)[1]] if HOLE.fullmatch(value) else []
        self.steps.append(dict(unless=[n, "at least", "1"], say=f"There is no {col} {value if may else value.strip(chr(39))} in {parent}", empty_is_fine=may))

    def save(self, about):
        table, columns, key = self.source(about.get("in"), True)
        rows, one = self.rows(about, table, columns, key, True)
        values = self.filled(self.names(about, ("in",), ("where",)), table, columns, columns)
        if not values:
            raise Slip("needs a column to change and its new value")
        if key in values:
            raise Slip(f"{key} is the key of {table}, and a key stays as it is")
        self.s.changes += [(self.where[9:], "save", table, c, v) for c, v in values.items()]
        self.there(table, rows, one, f"There is no such row in {table}")
        for (col,), parent, (parent_key,) in self.s.tables[table]["fks"]:
            if col in values and values[col] != "NULL":
                self.known_there(col, values[col], parent, parent_key)
        self.steps.append(dict(run=f"UPDATE {table} SET {', '.join(f'{c} = {v}' for c, v in values.items())} WHERE {rows}", rows=1))

    def transfer(self, about):
        if extra := self.names(about, ("in", "column", "amount", "from", "to", "else")):
            raise Slip(f"does not know {', '.join(extra)}")
        table, columns, key = self.source(about["in"], True)
        col, say = about["column"], self.text(about["else"])
        if (kind := self.column(columns, col, table)) not in NUMBERS:
            raise Slip(f"{col} is {kind}, and only an amount can be transferred")
        amount = self.value(about["amount"], kind, "amount")
        (take, one), (give, other) = (self.rows(about, table, columns, key, True, side) for side in ("from", "to"))
        self.refuse(amount, "more than", "0", "The amount must be more than 0")
        self.there(table, take, one, f"There is no such row in {table} to take from")
        self.there(table, give, other, f"There is no such row in {table} to give to")
        self.refuse(self.hide("whole", select=self.select("COUNT(*) AS N", table, f"({take}) OR ({give})"), total=True), "is", "2", "It is there already: from and to are the same")
        self.refuse(self.hide(kind, select=self.select(f"SUM({col}) AS N", table, take), total=True), "at least", amount, say)
        self.steps += [dict(run=f"UPDATE {table} SET {col} = {col} - {amount} WHERE {take}", rows=1), dict(run=f"UPDATE {table} SET {col} = {col} + {amount} WHERE {give}", rows=1)]

    def remove(self, about):
        if extra := self.names(about, ("in",), ("where",)):
            raise Slip(f"does not know {', '.join(extra)}")
        table, columns, key = self.source(about["in"], True)
        rows, one = self.rows(about, table, columns, key, True)
        self.there(table, rows, one, f"There is no such row in {table}")
        gone = self.hide(columns[key], select=self.select(key, table, rows), none=None)
        for child, t in self.s.tables.items():
            for (col,), parent, _key in t["fks"]:
                if parent == table:
                    self.steps.append(dict(when=self.select(t["pk"][0], child, f"{col} = {gone}"), say=f"It is still used in {child}, so it stays"))
        self.steps.append(dict(run=f"DELETE FROM {table} WHERE {rows}", rows=1))

    def approve(self, about):
        """A second person says yes. Not the one who asked, and not twice."""
        who = self.s.people
        if not who:
            raise Slip("needs to know who is at the keyboard. Add a part people, such as people: {in: PEOPLE, account: ACCOUNT}")
        if extra := self.names(about, ("in", "asked by", "approved by"), ("on", "who", "where", "else")):
            raise Slip(f"does not know {', '.join(extra)}")
        table, columns, key = self.source(about["in"], True)
        asked, approved, day = about["asked by"], about["approved by"], about.get("on")
        empty = {c[0]: c[2] for c in self.s.tables[table]["cols"]}
        points = {col: parent for (col,), parent, _key in self.s.tables[table]["fks"]}
        for col in (asked, approved):
            self.column(columns, col, table)
            if points.get(col) != who["table"]:
                raise Slip(f"{col} must say who it was. Write from {who['table']} after its caption")
        if asked == approved or empty[asked] or not empty[approved]:
            raise Slip(f"{asked} must always be filled, and {approved} must be another column that may be empty: nobody has said yes yet")
        if day and (self.column(columns, day, table) != "date" or not empty[day]):
            raise Slip(f"{day} must be a date that may be empty")
        if ("who" in about) != ("else" in about):
            raise Slip("who says which people may approve, and else what the others are told. Write both or neither")
        rows, one = self.rows(about, table, columns, key, True)
        self.there(table, rows, one, f"There is no such row in {table}")
        if "who" in about:
            _name, theirs, _key = self.source(who["table"], True)
            fit = self.rows(about, who["table"], theirs, None, True, "who")[0]
            self.refuse(self.hide("whole", select=self.select("COUNT(*) AS N", who["table"], f"{who['key']} = {{me}} AND {fit}"), total=True), "at least", "1", self.text(about["else"]))
        self.refuse(self.hide(columns[approved], select=self.select(approved, table, rows)), "is", "empty", "Somebody approved it already")
        self.refuse(self.hide(columns[asked], select=self.select(asked, table, rows)), "is not", "{me}", "You asked for it yourself, so somebody else must approve it")
        self.s.approvals.setdefault(table, set()).add((asked, approved))
        self.steps.append(dict(run=f"UPDATE {table} SET {approved} = {{me}}{f', {day} = {{today}}' if day else ''} WHERE {rows}", rows=1))

    def export(self, about):
        """Rows of a table or an output in a file. solution_export.py knows the shapes."""
        if extra := self.names(about, ("from", "file"), ("columns", "where", "first by", "last by", "else", *SHAPE)):
            raise Slip(f"does not know {', '.join(extra)}")
        table = about["from"]
        name, columns, key = self.source(table)
        if not isinstance(about["file"], str):
            raise Slip("file must be a name, such as loans_{today}.csv")
        file = self.text(about["file"])
        if wrong := shape_of(about, columns, HOLE.sub("x", file)):
            raise Slip(wrong)
        rows = self.rows(about, table, columns, None)[0]
        by = [w for w in ("first by", "last by") if w in about]
        if len(by) > 1:
            raise Slip("takes first by or last by, not both")
        order = about[by[0]] if by else key
        if order:
            self.column(columns, order, table)
        theirs = about.get("columns") or {c: c for c in columns}
        self.may_read(theirs, table)
        if rows or by or key:
            shown = list(dict.fromkeys([*theirs, *([order] if order else []), *([key] if key else [])]))
            order = f" ORDER BY {order}{' DESC' if by == ['last by'] else ''}" + (f", {key}" if key and key != order else "") if order else ""
            select = self.select(", ".join(shown), name, rows, order)
        else:                                   # an output keeps the order it has
            select = self.s.expanded(next(r["sql"] for r in self.s.lists if r["name"] == name))
        self.steps.append(dict(export=file, select=select, map=map_file(about, [(c, t, columns[c]) for c, t in theirs.items()], about["file"]), none=self.text(about["else"]) if "else" in about else None))

    def paper(self, about):
        """Rows of a table or an output on a page to print. solution_paper.py makes it."""
        if extra := self.names(about, ("title", "from"), ("columns", "where", "first by", "last by", "add up", "total per", "text", "else")):
            raise Slip(f"does not know {', '.join(extra)}")
        table = about["from"]
        name, columns, key = self.source(table)
        captions = {c[0]: c[3] for c in self.s.tables[table]["cols"]} if table in self.s.tables else {c[0]: c[2] for c in next(r for r in self.s.lists if r["name"] == name)["cols"]}
        shown, add, per = about.get("columns") or [c for c in captions if not any(c in of for of in self.s.covered.values())], about.get("add up") or [], about.get("total per")
        if isinstance(shown, list):
            shown = {c: captions.get(c) for c in shown if isinstance(c, str)}
        if not isinstance(shown, dict) or not shown:
            raise Slip("columns is a list, such as [TITLE, AUTHOR], or has a caption after each")
        for col in (*shown, *([per] if per else [])):
            self.column(columns, col, table)
        if not all(isinstance(v, str) and v for v in shown.values()):
            raise Slip("columns has a caption of its own after each, or is a list without any")
        self.may_read([*shown, *([per] if per else [])], table)
        if not isinstance(add, list) or not set(add) <= set(shown):
            raise Slip(f"add up is a list of columns that are on the paper: {', '.join(shown)}")
        if wrong := [c for c in add if columns[c] not in NUMBERS]:
            raise Slip(f"{wrong[0]} is {columns[wrong[0]]}, and only numbers can be added up")
        if add and next(iter(shown)) in add:
            raise Slip("the first column says what a line is, so it cannot be added up. Put another one first")
        if per and not add:
            raise Slip("total per needs add up: which columns to add up for each")
        rows = self.rows(about, table, columns, None)[0]
        by = [w for w in ("first by", "last by") if w in about]
        if len(by) > 1:
            raise Slip("takes first by or last by, not both")
        if by:
            self.column(columns, about[by[0]], table)
        order = [*([per] if per else []), *([f"{about[by[0]]}{' DESC' if by == ['last by'] else ''}"] if by else []), *([key] if key else [])]
        order = [o for i, o in enumerate(order) if o.split()[0] not in {x.split()[0] for x in order[:i]}]
        if rows or order:
            heads = list(dict.fromkeys([*shown, *(o.split()[0] for o in order)]))
            select = self.select(", ".join(heads), name, rows, f" ORDER BY {', '.join(order)}" if order else "")
        else:                                   # an output keeps the order it has
            heads, select = list(columns), self.s.expanded(next(r["sql"] for r in self.s.lists if r["name"] == name))
        self.steps.append(dict(paper=dict(title=self.text(about["title"]), text=self.text(about["text"]) if "text" in about else "", heads=heads, kinds=[columns[c] for c in heads],
                                          columns=[[c, caption, columns[c]] for c, caption in shown.items()], add=add, per=dict(column=per, caption=shown.get(per) or captions[per], kind=columns[per]) if per else None),
                               select=select, none=self.text(about["else"]) if "else" in about else "There is nothing to print"))

    def send(self, about):
        """A letter for the outbox. It goes out when a person says so, with -Send."""
        if extra := self.names(about, ("to", "subject", "text"), ("else",)):
            raise Slip(f"does not know {', '.join(extra)}. A letter has to, subject and text, and nothing can be added to it")
        to = about["to"]
        if not isinstance(to, str) or not (ADDRESS.fullmatch(to) or HOLE.fullmatch(to) and self.kinds.get(to[1:-1]) in ("text", "any")):
            raise Slip("to is one mail address, or one name in { } with a text, such as {mail}")
        self.steps.append(dict(send=to, subject=one_line(self.text(about["subject"])), text="\n".join(self.text(line) if line.strip() else "" for line in self.plain(about["text"]).strip().splitlines()),
                               none=self.text(about["else"]) if "else" in about else "There is no address to write to"))

    def calendar(self, about):
        """Rows of a table or an output on a Google calendar. solution_calendar.py hands them to the engine's GOOGLE command."""
        if extra := self.names(about, ("name", "from", "title", "day"), ("key", "time", "minutes", "place", "note", "where")):
            raise Slip(f"does not know {', '.join(extra)}")
        if not isinstance(about["name"], str) or not re.fullmatch(r"[^{}|\n&%\"]{1,100}", about["name"]):
            raise Slip("name is what the calendar is called at Google: up to 100 letters, without { } | & % and \"")
        if self.s.calendar:
            raise Slip(f"the form {self.s.calendar} has one already. A solution fills one calendar, and two forms would take out what the other put there")
        table = about["from"]
        name, columns, key = self.source(table)
        key = about.get("key") or key
        if not key:
            raise Slip("needs key: the column that tells the events apart and never changes")
        listed = lambda w: about[w] if isinstance(about.get(w), list) else [about[w]] if w in about else []  # noqa: E731
        used = dict(key=[key], title=listed("title"), day=[about["day"]], time=listed("time"), place=listed("place"), note=listed("note"))
        for cols in used.values():
            for col in cols:
                self.column(columns, col, table)
        for word in ("day", "time"):
            if len(used[word]) > 1:
                raise Slip(f"{word} is one column")
        self.may_read([c for cols in used.values() for c in cols], table)
        if columns[about["day"]] not in ("date", "any"):
            raise Slip(f"day: {about['day']} is {columns[about['day']]}, and it must be a day")
        if used["time"] and columns[used["time"][0]] not in ("text", "any"):
            raise Slip(f"time: {used['time'][0]} is {columns[used['time'][0]]}, and it must be a text such as 15:30")
        minutes = about.get("minutes", "60")
        if not re.fullmatch(r"[1-9]\d{0,3}", str(minutes)) or int(minutes) > 1440:
            raise Slip("minutes is how long an event with a time takes, from 1 to 1440")
        rows = self.rows(about, table, columns, None)[0]
        heads = list(dict.fromkeys(c for cols in used.values() for c in cols))
        self.s.calendar = self.where[9:]
        self.steps.append(dict(calendar=about["name"], select=self.select(", ".join(heads), name, rows, f" ORDER BY {about['day']}, {key}"), heads=heads, kinds=[columns[c] for c in heads],
                               used=used, minutes=int(minutes)))

    def run(self, about):
        """A statement of SQL, for what the words cannot say."""
        if step := self.s.statement(about, [k for k in self.kinds if k[0] != "_"], self.where):
            m = re.match(r"INSERT INTO (\w+)\b.*?\{new (\1\.\w+)\}", step["run"], re.I)
            self.steps.append(step | dict(fresh=m and m[2]))
            self.s.changes.append((self.where[9:], "run", re.match(r"\w+(?: INTO| FROM)? (\w+)", step["run"])[1], None, None))

    def say(self, text):
        self.said = self.text(text)
        if self.deep:
            self.steps.append(dict(tell=self.said))
