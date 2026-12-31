# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: handing rows of a solution over in a file others can open
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution_words.py (is the step written right) and solution_work.py (write the file)
"""The word export. It is import the other way round, with the same words for the shape of a file: separated text, lines of fixed lengths, or JSON.

The engine writes the file: map_file turns the step into a map file, as solution_import.py does for an old file, and EXPORT MAP writes by it. A file
goes to another program, where nobody sees what is wrong with it. So the engine cuts nothing off to make it fit, and reads each row back by the
map before it writes it. One that would come back different refuses the form, and there is no file.
"""
from __future__ import annotations

import re
from pathlib import Path

import solution_import as old
from company_kit.steps import Refused

SHAPE = ("fixed", "separator", "encoding", "dates", "decimal", "empty", "change", "cents")
NAME = re.compile(r"[A-Za-z0-9_][\w .-]*", re.A)
KINDS = (".csv", ".tsv", ".psv", ".txt", ".dat", ".json")
DATA = Path(__file__).resolve().parents[2]              # where the engine runs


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
    for col, codes in about.get("change", {}).items():
        if len(set(codes.values())) < len(codes):
            return f"change, {col}: two of our values become the same word, so nobody could tell them apart in the file"
        if any("=" in v for v in codes.values()):
            return f"change, {col}: write their value without the sign ="
    if any("\n" in w for w in (*theirs.values(), about.get("empty", ""), *(w for codes in about.get("change", {}).values() for c in codes.items() for w in c))):
        return "columns, empty and change hold plain words, each on one line"
    if ending == ".json" and (extra := [p for p in ("fixed", "separator", "encoding", "decimal", "empty", "cents") if p in about]):
        return f"a JSON file has no {extra[0]}"
    if about.get("fixed"):
        if set(about["fixed"]) != set(theirs.values()):
            return f"fixed must give the first and last place of each: {', '.join(theirs.values())}"
        if bad := next((n for n in about["fixed"] if re.search(r"[\s,]", n)), None):
            return f"fixed, {bad}: a name here is one word"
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


def map_file(about, columns, name):
    """The map file for EXPORT MAP, as text. columns: (ours, theirs, kind). shape_of has looked at the rest."""
    ending, theirs = Path(name).suffix.lower(), {c: t for c, t, _kind in columns}
    cents = [c for c in about.get("cents", []) if c in theirs]
    form = "SDF" if about.get("fixed") else "JSON" if ending == ".json" else (about.get("separator") or {".tsv": "tab", ".psv": "pipe"}.get(ending, "csv")).upper().replace("COMMA", "CSV")
    money = ", ".join(f"{c} 2" for c, _t, kind in columns if kind == "money" and c not in cents)
    return old.map_text(f"The shape of {name}, for EXPORT MAP", form, (
        ("PLACES", ", ".join(f"{n} {at}" for n, at in about.get("fixed", {}).items())), ("ENCODING", about.get("encoding", "")), ("DATES", about.get("dates")),
        ("DECIMAL", about.get("decimal", "").upper()), ("DECIMALS", money), ("CENTS", ", ".join(cents)), ("EMPTY", old.quoted(about["empty"]) if about.get("empty") else "")),
        theirs, {col: {b: a for a, b in codes.items()} for col, codes in about.get("change", {}).items() if col in theirs})


def rows_in(n):
    return f"File with {n} row{'' if n == 1 else 's'}"


class Files:
    """The files of one form. The engine makes them first, and they get their names only when the tables are written."""

    def __init__(self, folder, data):
        self.folder, self.data, self.made = Path(folder), data, []

    def add(self, name, map_text, select, noted):
        """noted: the statements of the form so far. The file is written as if they were done, and they are rolled back. Returns how many rows it has."""
        if not NAME.fullmatch(name):                    # a box can be part of it
            raise Refused(f"{name} cannot be the name of a file")
        self.folder.mkdir(parents=True, exist_ok=True)
        part = self.folder / f"part-{len(self.made)}-{name}"
        by = part.with_name(part.name + ".map")
        there = lambda p: (p.resolve().relative_to(DATA) if p.resolve().is_relative_to(DATA) else p.resolve()).as_posix()  # noqa: E731
        by.write_text(map_text, encoding="utf-8", newline="\n")
        self.made.append((part, name, 0))
        try:
            said = self.data.run([*(["BEGIN", *noted] if noted else []), f'EXPORT MAP "{there(by)}" TO "{there(part)}" {select.replace(chr(10), " ")}', *(["ROLLBACK"] if noted else [])], None)
        finally:
            by.unlink()
        done = next((line.replace(there(part), "") for line in said if there(part) in line and "MAP refused" not in line), "")
        if not part.is_file() or not (n := re.search(r"\d+", done)):
            why = re.search(r"EXPORT: MAP refused: (.*)\. Nothing was exported\.", "\n".join(said))
            if not why or "gave no answer" in why[1]:
                raise RuntimeError(f"the engine did not write {name}:\n" + "\n".join(said[-8:]))
            raise Refused(f"{name}: {why[1]}")
        self.made[-1] = (part, name, int(n[0]))
        return int(n[0])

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
