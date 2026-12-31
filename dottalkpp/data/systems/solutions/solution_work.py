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

    before   in the file's order: values that are looked up or worked out, and reasons to refuse. Nothing is written yet
    do       the statements, all of them or none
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
import re
from decimal import ROUND_HALF_UP, Decimal
from pathlib import Path

from company_kit import app_desk
from company_kit.steps import Refused, literal

HOLE = re.compile(r"\{(new \w+\.\w+|today[+-]\d+|\w+)\}")
COMPARE = {"is": lambda a, b: a == b, "is not": lambda a, b: a != b, "before": lambda a, b: a < b, "less than": lambda a, b: a < b, "fewer than": lambda a, b: a < b,
           "after": lambda a, b: a > b, "more than": lambda a, b: a > b, "at least": lambda a, b: a >= b, "at most": lambda a, b: a <= b}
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


class Desk(app_desk.Desk):
    plan: dict = {}

    def steps(self, _today):
        return {form: (lambda form=form: self.follow(form)) for form in self.plan["forms"]}

    def follow(self, form):
        boxes, rules, office = self.plan["forms"][form]["boxes"], self.plan["forms"][form]["rules"], self.office
        known, kinds = {}, rules["kinds"]
        for name, box in boxes.items():
            typed = self[name].strip() or box["if_empty"]
            if not typed and box["needed"]:
                raise Refused(f"{box['ask']} is empty")
            known[name] = value(typed, box["kind"], box["ask"], box["holds"])

        def hole(m):
            name = m[1]
            if name.startswith("new ") and name not in known:
                table, column = name[4:].split(".")
                known[name] = int(float(office.ask(f"SELECT MAX({column}) FROM {table}")[0][0] or 0)) + 1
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
        for step in rules["before"]:
            if "unless" in step:                                        # a reason to refuse, from two values
                if not any(known[x] is None for x in step.get("empty_is_fine", ())) and not holds(*step["unless"]):
                    raise Refused(words(step["say"]))
            elif "when" in step:                                        # a reason to refuse, when there is such a row
                if office.ask(sql(step["when"])):
                    raise Refused(words(step["say"]))
            elif "decide" in step:
                known[step["word"]] = step["then"] if holds(*step["decide"]) else step["otherwise"]
            elif "work_out" in step:
                known[step["word"]] = as_kind(work_out(tree_of(step["work_out"])), step["kind"])
            else:
                found = office.ask(sql(step["select"]))
                if not found:
                    raise Refused(words(step["none"]) if step.get("none") else f"There is no {step['word']} for what was picked")
                got = found[0][0]
                known[step["word"]] = got if step["kind"] == "any" else value(got or ("0" if step.get("total") else ""), step["kind"], step["word"], 1e15)
        said = words(rules["say"])
        if rules["do"]:
            try:
                office.data.write([(sql(d["run"]), d["rows"]) for d in rules["do"]])
            except RuntimeError as e:
                if twice := re.search(r"would repeat unique key \w+ \(\w+\) = ([^,]+),", str(e)):      # the engine's own check of a table's key
                    raise Refused(f"There is already one with the number {twice[1]}") from None
                raise
        return ["Only tried. Nothing was written. It would do this:", "", said] if office.data.only_try else [said]


def main(app: Path) -> int:
    """app: the solution's app folder, which holds plan.json."""
    plan = json.loads((app / "plan.json").read_text(encoding="utf-8"))
    typed = tuple(name for f in plan["forms"].values() for name, box in f["boxes"].items() if box["kind"] == "text" and not box["choice"])
    office = type("ThisOffice", (Office,), {"T": plan["tables"]})
    desk = type("ThisDesk", (Desk,), {"plan": plan, "free_text": typed})
    return app_desk.main(desk, office, Path(__file__).resolve().parents[2])
