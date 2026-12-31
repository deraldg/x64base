# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: handing rows of a solution over in a file others can open, and proving that the file says the same as the tables
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution_words.py (is the step written right) and solution_work.py (write the file)
"""The word export. It is import the other way round, with the same words for the shape of a file: separated text, lines of fixed lengths, or JSON.

A file goes to another program, where nobody sees what is wrong with it. So nothing is cut off to make it fit, a letter the file cannot hold is
an error, and before the file gets its name it is read back with the reader of solution_import.py and compared with the rows, value by value.
"""
from __future__ import annotations

import csv
import io
import json
import re
from decimal import Decimal
from pathlib import Path

import solution_import as old
from company_kit.steps import Refused

SHAPE = ("fixed", "separator", "encoding", "dates", "decimal", "empty", "change", "cents")
NUMBERS = ("whole", "number", "money")
NAME = re.compile(r"[A-Za-z0-9_][\w .-]*")
KINDS = (".csv", ".tsv", ".psv", ".txt", ".dat", ".json")


def shape_of(about, columns, name):
    """What is wrong with the file a step describes, as a sentence, or None. columns: ours and their kinds."""
    ending = Path(name).suffix.lower()
    if not NAME.fullmatch(name) or ending not in KINDS:
        return f"file needs a plain name that ends with {', '.join(KINDS)}. It is put in the folder app/out"
    for part, allowed in (("encoding", old.ENCODINGS), ("separator", tuple(old.SEPARATORS)), ("decimal", ("point", "comma"))):
        if about.get(part) and about[part] not in allowed:
            return f"{part} can be {', '.join(allowed)}"
    for part in ("columns", "fixed", "change"):
        if part in about and (not isinstance(about[part], dict) or not about[part]):
            return f"{part} needs names with something after each"
    if "cents" in about and not isinstance(about["cents"], list) or "empty" in about and not isinstance(about["empty"], str):
        return "cents is a list of columns, and empty is one word"
    theirs = about.get("columns") or {c: c for c in columns}
    if len(set(theirs.values())) < len(theirs) or not all(isinstance(v, str) and v for v in theirs.values()):
        return "columns gives each of ours a name of its own in the file"
    if lost := [c for c in (*theirs, *about.get("change", {}), *about.get("cents", [])) if c not in columns]:
        return f"there is no column {lost[0]}. It has {', '.join(columns)}"
    if wrong := [c for c in about.get("cents", []) if columns[c] != "money"]:
        return f"{wrong[0]} is {columns[wrong[0]]}, and only money has cents"
    if any(not isinstance(codes, dict) or not all(isinstance(v, str) for v in codes.values()) for codes in about.get("change", {}).values()):
        return "change needs our value and theirs, such as {KIND: {adult: A}}"
    if ending == ".json" and (extra := [p for p in ("fixed", "separator", "encoding", "decimal", "empty", "cents") if p in about]):
        return f"a JSON file has no {extra[0]}"
    if about.get("fixed"):
        if set(about["fixed"]) != set(theirs.values()):
            return f"fixed must give the first and last place of each: {', '.join(theirs.values())}"
        try:
            old.fixed_width("", about["fixed"])
        except old.Bad as e:
            return str(e)
    elif ending in (".txt", ".dat") and not about.get("separator"):
        return f"{ending} says nothing about its kind. Write separator: comma, semicolon, tab or pipe, or fixed: with the places of each column"
    try:
        old.day_pattern(about.get("dates") or "YYYY-MM-DD")
    except old.Bad as e:
        return str(e)
    return None


def written(v, col, kind, about):
    """One value as it stands in the file."""
    if v in (None, ""):
        return about.get("empty", "")
    if col in about.get("change", {}):
        v = about["change"][col].get(str(v), v)
        if kind not in ("date", *NUMBERS):
            return v
    if kind == "date" and re.fullmatch(r"\d{8}", str(v)):
        return (about.get("dates") or "YYYY-MM-DD").replace("YYYY", v[:4]).replace("MM", v[4:6]).replace("DD", v[6:])
    if kind in NUMBERS and re.fullmatch(r"-?\d+(\.\d+)?", str(v)):
        n = Decimal(str(v))
        text = f"{n:.2f}" if kind == "money" else f"{n:.0f}" if n == int(n) else f"{n.normalize():f}"
        return text.replace(".", "") if col in about.get("cents", []) else text.replace(".", ",") if about.get("decimal") == "comma" else text
    return str(v)


def text_of(rows, columns, about, name):
    """The whole file as text. rows: our values, in the order of columns, which are (ours, theirs, kind)."""
    made = [[written(v, col, kind, about) for v, (col, _t, kind) in zip(row, columns)] for row in rows]
    if name.lower().endswith(".json"):
        number = lambda v, kind: None if v == "" else (int(v) if re.fullmatch(r"-?\d+", v) else float(v)) if kind in NUMBERS and re.fullmatch(r"-?\d+(\.\d+)?", v) else v  # noqa: E731
        lines = [json.dumps({t: number(v, kind) for v, (_c, t, kind) in zip(row, columns)}, ensure_ascii=False) for row in made]
        return "[\n" + ",\n".join(" " + x for x in lines) + "\n]\n"
    if about.get("fixed"):
        spans = {t: tuple(int(n) for n in about["fixed"][t].split("-")) for _c, t, _k in columns}
        out = []
        for n, row in enumerate(made, 1):
            line = [" "] * max(b for _a, b in spans.values())
            for v, (col, t, kind) in zip(row, columns):
                a, b = spans[t]
                if len(v) > (wide := b - a + 1):
                    raise Refused(f"Row {n} of {name}: {t} has {wide} places, and {v} needs {len(v)}. Nothing is cut off")
                line[a - 1:b] = v.zfill(wide) if col in about.get("cents", []) and v else v.rjust(wide) if kind in NUMBERS else v.ljust(wide)
            out.append("".join(line))
        return "".join(x + "\r\n" for x in out)
    out = io.StringIO()
    csv.writer(out, delimiter=old.SEPARATORS[about.get("separator") or {".tsv": "tab", ".psv": "pipe"}.get(Path(name).suffix.lower(), "comma")]).writerows([[t for _c, t, _k in columns], *made])
    return out.getvalue()


def prove(path, rows, columns, about):
    """Read the file as another program would, and compare. Returns the first difference as a sentence, or None."""
    try:
        heads, back = old.read(path, about)
    except old.Bad as e:
        return str(e)
    if len(back) != len(rows):
        return f"it has {len(back)} rows, and there are {len(rows)}"
    if back and heads != [t for _c, t, _k in columns]:
        return f"its columns are {', '.join(heads)}"
    dates, comma = old.day_pattern(about.get("dates") or "YYYY-MM-DD"), about.get("decimal") == "comma"
    for (line, got), row in zip(back, rows):
        for g, v, (col, t, kind) in zip(got, row, columns):
            v, g = "" if v is None else str(v), "" if g == about.get("empty", "") else g
            if col in about.get("change", {}) and v in about["change"][col]:
                same = g == about["change"][col][v]
            else:
                if col in about.get("cents", []) and re.fullmatch(r"-?\d+", g):
                    g = str(Decimal(g) / 100)
                    same = v != "" and Decimal(g) == Decimal(v)
                elif g and kind in ("date", *NUMBERS):
                    g = old.turned(g, kind, dates, comma)
                    same = g is not None and v != "" and (g.replace("-", "") == v if kind == "date" else Decimal(g) == Decimal(v))
                else:
                    same = g == v
            if not same:
                return f"{line}: {t} is {g or 'empty'}, and it should be {v or 'empty'}"
    return None


def rows_in(n):
    return f"File with {n} row{'' if n == 1 else 's'}"


class Files:
    """The files of one form. They are made and proved first, and get their names only when the tables are written."""

    def __init__(self, folder):
        self.folder, self.made = Path(folder), []

    def add(self, name, rows, columns, about):
        if not NAME.fullmatch(name):                    # a box can be part of it
            raise Refused(f"{name} cannot be the name of a file")
        text = text_of(rows, columns, about, name)
        try:
            data = text.encode(about.get("encoding") or "utf-8")
        except UnicodeEncodeError as e:
            raise Refused(f"{name}: {about['encoding']} has no letter {text[e.start]}, in {' '.join(text[max(0, e.start - 15):e.start + 15].split())}") from None
        self.folder.mkdir(parents=True, exist_ok=True)
        # the reader goes by the ending, so the file waits under a name that keeps it
        part = self.folder / f"part-{len(self.made)}-{name}"
        self.made.append((part, name, len(rows)))
        part.write_bytes(data)
        if wrong := prove(part, rows, columns, about):
            raise Refused(f"{name} would not say the same as the tables: {wrong}")

    def finish(self):
        """An older file is never written over: the new one gets a number."""
        out = []
        for part, name, n in self.made:
            path, i = self.folder / name, 1
            while path.exists():
                i += 1
                path = self.folder / f"{Path(name).stem}-{i}{Path(name).suffix}"
            part.rename(path)
            out.append(f"{rows_in(n)}: {path}")
        self.made = []
        return out

    def drop(self):
        for part, _name, _n in self.made:
            part.unlink(missing_ok=True)
