# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: doing one form of a solution by the rules in its file: find, refuse, do, say
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: app/work/work.py of each solution, which solution.py writes
"""The process part of a solution. The rules are the solution's own, in solution.yaml; this only carries them out.

    find     looks a word up, to use in what is said
    refuse   the form is refused when the SELECT finds a row
    do       the statements, all of them or none
    say      what the form shows when it is done

In a statement {BOOK} is what was typed in the box BOOK, written as a value of its own kind, so nothing typed can become part of
the statement. {new LOANS.LOAN} is the next free number. In a sentence they are plain words. Each `do` must change one row, unless it says
how many: {run: UPDATE ..., rows: 3}.
"""
from __future__ import annotations

import datetime as dt
import json
import re
from pathlib import Path

from company_kit import app_desk
from company_kit.steps import Refused, literal

HOLE = re.compile(r"\{(new \w+\.\w+|\w+)\}")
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


class Office:
    T: dict = {}

    def __init__(self, data):
        self.data, self.ask = data, data.ask

    def today(self, day=None):
        return day or dt.date.today()


def spoken(v):
    if v is None:
        return "nothing"
    return f"{v[:4]}-{v[4:6]}-{v[6:]}" if isinstance(v, str) and re.fullmatch(r"(19|20|21)\d{6}", v) else str(v)


class Desk(app_desk.Desk):
    plan: dict = {}

    def steps(self, _today):
        return {form: (lambda form=form: self.follow(form)) for form in self.plan["forms"]}

    def follow(self, form):
        boxes, rules, office = self.plan["forms"][form]["boxes"], self.plan["forms"][form]["rules"], self.office
        known = dict(self.plan["numbers"])
        for name, box in boxes.items():
            typed = self[name].strip() or box["if_empty"]
            if not typed and box["needed"]:
                raise Refused(f"{box['ask']} is empty")
            known[name] = value(typed, box["kind"], box["ask"], box["holds"])

        def hole(m):
            if not m[1].startswith("new "):
                return known[m[1]]
            if m[1] not in known:
                table, column = m[1][4:].split(".")
                known[m[1]] = int(float(office.ask(f"SELECT MAX({column}) FROM {table}")[0][0] or 0)) + 1
            return known[m[1]]

        sql = lambda text: HOLE.sub(lambda m: literal(hole(m)), text)  # noqa: E731
        words = lambda text: HOLE.sub(lambda m: spoken(hole(m)), text)  # noqa: E731
        for name, select in rules["find"].items():
            found = office.ask(sql(select))
            if not found:
                raise Refused(f"There is no {name} for what was picked")
            known[name] = found[0][0]
        for rule in rules["refuse"]:
            if office.ask(sql(rule["when"])):
                raise Refused(words(rule["say"]))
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
