# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: doing one form of a solution by the rules in its file
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: app/work/work.py of each solution, which solution.py writes
"""The process part of a solution. The rules are the solution's own, in solution.yaml; this only carries them out.

    steps    in the file's order: values that are looked up or worked out, reasons to refuse, statements, and steps to repeat for each row.
             A statement is only noted. Every question after it is answered as if it were done, and at the end all are written, or none
    say      what the form shows when it is done

The file has them as plain words (solution_words.py) or as SQL (find, refuse, do, say). solution.py makes the same steps of both.

In a statement {BOOK} is what was typed in the box BOOK, written as a value of its own kind, so nothing typed can become part of
the statement. {new LOANS.LOAN} is the next free number. In a sentence they are plain words. Each `do` must change one row, unless it says
how many: {run: UPDATE ..., rows: 3}.
"""
from __future__ import annotations

import ast
import datetime as dt
import json
import os
import re
from decimal import ROUND_HALF_UP, Decimal
from pathlib import Path

from company_kit import app_desk
from company_kit.steps import Refused, literal
from solution_export import Files, rows_in
from solution_calendar import Calendar, event
from solution_paper import Papers, body_of
from solution_send import Letters

HOLE = re.compile(r"\{(new \w+\.\w+|today[+-]\d+|\w+)\}")
COMPARE = {"is": lambda a, b: a == b, "is not": lambda a, b: a != b, "before": lambda a, b: a < b, "less than": lambda a, b: a < b, "fewer than": lambda a, b: a < b,
           "after": lambda a, b: a > b, "more than": lambda a, b: a > b, "at least": lambda a, b: a >= b, "at most": lambda a, b: a <= b}
MOST_ROWS = 500
RELATIVE = re.compile(r"today(?:([+-])(\d+))?")


def day_of(text):
    """today, today-24 or 2026-12-31, as a date. None when it is none of these."""
    if m := RELATIVE.fullmatch(text):
        return dt.date.today() + dt.timedelta(int((m[1] or "+") + (m[2] or "0")))
    try:
        return dt.date.fromisoformat(text)
    except ValueError:
        return None


def value(text, kind, what, holds=250):
    """What was typed, as a value of the box's kind. Empty is None. holds: how long a text can be, or how big a number."""
    if kind == "check":
        return "Y" if text.upper() in ("Y", "1", "T", "TRUE", "YES") else "N"
    if text == "":
        return None
    if kind == "date":
        if not (day := day_of(text)):
            raise Refused(f"{what}: {text} is not a day. Write it as 2026-01-15")
        return f"{day:%Y%m%d}"
    if kind in ("whole", "number", "money"):
        try:
            number = float(text)
        except ValueError:
            raise Refused(f"{what}: {text} is not a number") from None
        if number == number and abs(number) > holds:
            raise Refused(f"{what}: {text} is too big a number")
        if number == number:
            if number.is_integer():
                return int(number)
            if kind != "whole":
                return number
        raise Refused(f"{what}: {text} is not a {'whole ' if kind == 'whole' else ''}number")
    if len(text.encode()) > holds:
        raise Refused(f"{what} can be {holds} letters long, and this is {len(text.encode())}")
    return text


def tree_of(text):
    """A calculation, such as {DAY} + 14, as a tree of + - * / over names and numbers. h_ is a {name}, c_ a column. Anything else is a ValueError."""
    def named(m):
        return f"(h_today{m[1][5:]})" if re.match(r"today[+-]", m[1]) else f"h_{m[1]}"
    if "new " in text or re.search(r"\b[hc]_", text):
        raise ValueError(text)
    tree = ast.parse(HOLE.sub(named, re.sub(r"(?<![\w{.])([A-Za-z]\w*)(?![^{]*\})", r"c_\1", text)).strip(), mode="eval").body
    for n in ast.walk(tree):
        if isinstance(n, ast.Constant) and type(n.value) not in (int, float) or not isinstance(
                n, (ast.Constant, ast.Name, ast.Load, ast.BinOp, ast.Add, ast.Sub, ast.Mult, ast.Div, ast.UnaryOp, ast.USub)):
            raise ValueError(text)
    return tree


def as_kind(v, kind):
    """What came out of a calculation, in the shape a value of that kind has."""
    if isinstance(v, dt.date):
        return f"{v:%Y%m%d}"
    if isinstance(v, Decimal):
        places = {"money": 2, "number": 3}.get(kind)
        v = v.quantize(Decimal(10) ** -places, ROUND_HALF_UP) if places else v
        return int(v) if v == int(v) else float(v)
    return v


class Office:
    T: dict = {}

    def __init__(self, data):
        self.data, self.ask = data, data.ask

    def today(self, day=None):
        return day or dt.date.today()


def spoken(v, kind=""):
    if v is None:
        return "nothing"
    if kind == "money" and isinstance(v, (int, float)):
        return f"{v:.2f}"
    return f"{v[:4]}-{v[4:6]}-{v[6:]}" if isinstance(v, str) and re.fullmatch(r"(19|20|21)\d{6}", v) else str(v)


def account():
    """The account this program runs under, as the computer itself gives it: with its domain, and alone. No setting a person can type is read."""
    if os.name == "nt":
        import ctypes
        size = ctypes.c_ulong(512)
        name = ctypes.create_unicode_buffer(size.value)
        if not ctypes.windll.secur32.GetUserNameExW(2, name, ctypes.byref(size)):          # 2: DOMAIN\\name
            raise Refused("The computer does not say who is signed in")
        return name.value, name.value.rpartition("\\")[2]
    import pwd
    return (pwd.getpwuid(os.getuid()).pw_name,) * 2


class Desk(app_desk.Desk):
    plan: dict = {}
    app = Path()
    small = ""                      # the last words under a sample company's paper are about PSAP, and a solution is not

    def steps(self, _today):
        return {form: (lambda form=form: self.follow(form)) for form in self.plan["forms"]}

    def me(self, trial):
        """Who is at the keyboard: the key of their row, and a line that says so. A case, and an app with practice: yes, can play somebody."""
        p, played = self.plan["people"], os.environ.get("SOLUTION_AS", "")
        everybody = self.office.data.ask(f"SELECT {p['key']}, {p['name']}, {p['account']} FROM {p['table']}")
        if played and (trial or p["practice"]):
            found, how = [r for r in everybody if str(r[0]) == played], "practice, no sign-in"
            if not found:
                raise Refused(f"{p['table']} has nobody with the number {played}")
        else:
            names = account()
            found, how = [r for r in everybody if r[2] and r[2].casefold() in {n.casefold() for n in names}], f"the account {names[0]}"
            if len(found) != 1:
                raise Refused(f"You are signed in to this computer as {names[0]}, and {p['table']} has {'nobody' if not found else 'more than one person'} with that account"
                              + (". This app can be practiced with: start it again with -As and one of " + ", ".join(f"{r[0]} ({r[1]})" for r in everybody[:8]) if p["practice"] else ""))
        key = found[0][0]
        return int(float(key)) if p["whole"] else key, f"By {found[0][1]} ({how})"

    def follow(self, form):
        boxes, rules, office = self.plan["forms"][form]["boxes"], self.plan["forms"][form]["rules"], self.office
        known, kinds, noted, told = {}, rules["kinds"], [], []
        home = self.papers.parent
        trial = not home.is_relative_to(self.app)
        files = Files((home if trial else self.app) / "out", office.data)       # a case is tried on a copy, and its files go away with it
        letters = Letters((home if trial else self.app) / "outbox")
        papers = Papers(self)
        calendar = Calendar(self.app.parent.name)
        ask = lambda select: [[None if v == "<UNMATCHED>" else v for v in row] for row in office.data.ask(select, [q for q, _rows in noted])]  # noqa: E731
        for name, box in boxes.items():
            typed = self[name].strip() or box["if_empty"]
            if not typed and box["needed"]:
                raise Refused(f"{box['ask']} is empty")
            known[name] = value(typed, box["kind"], box["ask"], box["holds"])
        if self.plan["forms"][form].get("me"):
            known["me"], by = self.me(trial)

        def hole(m):
            name = m[1]
            if name.startswith("new ") and name not in known:
                table, column = name[4:].split(".")
                known[name] = max(int(float(ask(f"SELECT MAX({column}) FROM {table}")[0][0] or 0)), highest(office.data, table, column)) + 1
            return f"{day_of(name):%Y%m%d}" if name.startswith("today") else known[name]

        def work_out(tree):
            """A number as a Decimal, so that cents stay cents; a day as a date; a text as it is."""
            if isinstance(tree, ast.Constant):
                return Decimal(str(tree.value))
            if isinstance(tree, ast.UnaryOp):
                return -work_out(tree.operand)
            if isinstance(tree, ast.Name):
                name = tree.id[2:]
                v, kind = (f"{dt.date.today():%Y%m%d}", "date") if name == "today" else (known[name], kinds[name])
                if v is None:
                    raise Refused(f"{boxes[name]['ask'] if name in boxes else name} is empty")
                return day_of(v) if kind == "date" else v if kind == "text" else Decimal(str(v)) if re.fullmatch(r"-?\d+(\.\d+)?", str(v)) else v
            a, b, op = work_out(tree.left), work_out(tree.right), tree.op
            try:
                if isinstance(a, dt.date) and isinstance(b, Decimal):
                    return a + dt.timedelta(int(b)) if isinstance(op, ast.Add) else a - dt.timedelta(int(b))
                if isinstance(b, dt.date) and isinstance(a, Decimal):
                    return b + dt.timedelta(int(a))
                if isinstance(a, dt.date):
                    return Decimal((a - b).days)
                return a + b if isinstance(op, ast.Add) else a - b if isinstance(op, ast.Sub) else a * b if isinstance(op, ast.Mult) else a / b
            except (ArithmeticError, OverflowError):
                raise Refused("That cannot be worked out: it divides by 0, or the day is too far away") from None

        def holds(left, how, right):
            if right == "empty":
                return (known[HOLE.fullmatch(left)[1]] is None) == (how == "is")
            a = work_out(tree_of(left))
            b = right["text"] if isinstance(right, dict) else work_out(tree_of(right))
            return COMPARE[how](a, day_of(b) if isinstance(a, dt.date) and isinstance(b, str) else b)

        sql = lambda text: HOLE.sub(lambda m: literal(hole(m)), text)  # noqa: E731
        words = lambda text: HOLE.sub(lambda m: spoken(hole(m), kinds.get(m[1])), text)  # noqa: E731

        def go(steps):
            for step in steps:
                one(step)

        def rows_of(step):
            """The rows to repeat for, with a word for each value."""
            rows = ask(sql(step["select"]))
            if len(rows) > MOST_ROWS:
                raise Refused(f"That is {len(rows)} rows, and a form can go through {MOST_ROWS}")
            return [{w: got if kinds[w] == "any" else value(got or "", kinds[w], w, 1e15) for w, got in zip(step["words"], row)} for row in rows]

        def one(step):
            if "run" in step:                                           # a statement
                if step.get("fresh"):
                    known.pop("new " + step["fresh"], None)             # a new row takes the next number, also when this form gave one before
                noted.append((sql(step["run"]), step["rows"]))
            elif "export" in step:
                if not files.add(words(step["export"]), step["map"], sql(step["select"]), [q for q, _rows in noted]) and step["none"]:
                    raise Refused(words(step["none"]))
            elif "paper" in step:
                about = step["paper"]
                rows = [[value(v or "", kind, head, 1e15) for v, kind, head in zip(row, about["kinds"], about["heads"])] for row in ask(sql(step["select"]))]
                if not rows:
                    raise Refused(words(step["none"]))
                papers.add(words(about["title"]), body_of(about | dict(text=words(about["text"])), rows, spoken), len(rows))
            elif "calendar" in step:
                rows = ask(sql(step["select"]))
                if len(rows) > MOST_ROWS:
                    raise Refused(f"That is {len(rows)} events, and a button can put {MOST_ROWS} on a calendar")
                events = []
                for row in rows:
                    of = {head: value(v or "", kind, head, 1e15) for v, kind, head in zip(row, step["kinds"], step["heads"])}
                    joined = {w: ", ".join(spoken(of[c], dict(zip(step["heads"], step["kinds"]))[c]) for c in cols if of[c] is not None) for w, cols in step["used"].items()}
                    day = of[step["used"]["day"][0]]
                    events.append(event(joined["key"], joined["title"], day and re.sub(r"\D", "", day)[:8], joined["time"], step["minutes"], joined["place"], joined["note"]))
                calendar.add(step["calendar"], events)
            elif "send" in step:
                to = words(step["send"]) if "{" not in step["send"] or hole(HOLE.fullmatch(step["send"])) else ""
                if not to:
                    raise Refused(words(step["none"]))
                letters.add(to, words(step["subject"]), words(step["text"]))
            elif "repeat" in step:
                rows = rows_of(step)
                if not rows:
                    raise Refused(words(step["none"]))
                for row in rows:
                    known.update(row)
                    go(step["repeat"])
            elif "split" in step:
                left, rows = work_out(tree_of(step["amount"])), rows_of(step)
                if left <= 0:
                    raise Refused("The amount must be more than 0")
                there = [work_out(tree_of(f"{{{step['words'][0]}}}")) if row[step["words"][0]] is not None else Decimal(0) for row in rows if known.update(row) is None]
                if sum(there) < left:
                    raise Refused(words(step["none"]))
                for row, have in zip(rows, there):
                    if left > 0:
                        known.update(row)
                        known["part"] = as_kind(min(left, have), kinds["part"])
                        left -= min(left, have)
                        go(step["split"])
            elif "unless" in step:                                      # a reason to refuse, from two values
                if not any(known[x] is None for x in step.get("empty_is_fine", ())) and not holds(*step["unless"]):
                    raise Refused(words(step["say"]))
            elif "when" in step:                                        # a reason to refuse, when there is such a row
                if ask(sql(step["when"])):
                    raise Refused(words(step["say"]))
            elif "way" in step:                                         # one list of steps or the other
                go(step["then"] if holds(*step["way"]) else step["otherwise"])
            elif "tell" in step:
                told.append(step["tell"])
            elif "decide" in step:
                known[step["word"]] = step["then"] if holds(*step["decide"]) else step["otherwise"]
            elif "work_out" in step:
                known[step["word"]] = as_kind(work_out(tree_of(step["work_out"])), step["kind"])
            else:
                found = ask(sql(step["select"]))
                if not found:
                    raise Refused(words(step["none"]) if step.get("none") else f"There is no {step['word']} for what was picked")
                got = found[0][0]
                known[step["word"]] = got if step["kind"] == "any" else value(got or ("0" if step.get("total") else ""), step["kind"], step["word"], 1e15)

        try:
            go(rules["steps"])
            said = [words(rules["say"] or told[0]), *([by] if "me" in known else [])]
            if noted:
                try:
                    office.data.write(noted)
                except RuntimeError as e:
                    if twice := re.search(r"would repeat unique key \w+ \(\w+\) = ([^,]+),", str(e)):      # the engine's own check of a table's key
                        raise Refused(f"There is already one with the number {twice[1]}") from None
                    raise
            if office.data.only_try:
                return ["Only tried. Nothing was written. It would do this:", "", *said, *(f"{rows_in(n)}: {name}" for _part, name, n in files.made), *(f"Letter to {to}" for _draft, to in letters.made), *(line for *_, line in papers.made), *calendar.lines()]
            at_google = calendar.keep(home / "calendar") if trial else calendar.finish(os.environ.get("UIDEF_ENGINE", ""), home)
            return said + files.finish() + letters.finish() + papers.finish() + at_google
        finally:
            files.drop()
            letters.drop()


def highest(data, table, column):
    """The highest number in the table's file. A row that was taken away keeps its number there until the table is packed, because RECALL can bring
    it back, and the engine gives that number to nobody else. SQL does not show such rows, so this asks with the engine's own MAX."""
    said = data.run(["SET MODE NATIVE", f"SELECT {data.tables.index(table) + 1}", *(f"MAX {column} {which}DELETED" for which in ("", "NOT ")), "SET MODE SQL"], None)
    return max((int(float(m[1])) for line in said if (m := re.fullmatch(r"(?:\. )?(\d+(?:\.\d+)?)", line.strip()))), default=0)


def main(app: Path) -> int:
    """app: the solution's app folder, which holds plan.json."""
    plan = json.loads((app / "plan.json").read_text(encoding="utf-8"))
    typed = tuple(name for f in plan["forms"].values() for name, box in f["boxes"].items() if box["kind"] == "text" and not box["choice"])
    office = type("ThisOffice", (Office,), {"T": plan["tables"]})
    desk = type("ThisDesk", (Desk,), {"plan": plan, "free_text": typed, "app": app, "firm": plan["solution"]})
    return app_desk.main(desk, office, Path(__file__).resolve().parents[2])
