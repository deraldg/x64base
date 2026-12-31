# @dottalk.file v1
# subsystem: gui
# layer: tool
# owns: reading a customer's old file for a solution: look at it, map it to our columns, prove that all of it came in
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# invoked_by: solution.py, for a kept table with an import part, and for --look
"""The rows of a kept table can come from an old file: delimited text, fixed-width text, JSON or SQLite. The old file is only read.

Working out what such a file holds is the real work, so nothing is guessed and nothing is dropped in silence. A column nobody mapped, a line of
another length, a day that is no day, a file with more rows than the customer said: each is named, with its line.

This only reads and maps. The engine makes and loads the tables, as for every other solution, and solution.py reads them back and compares every value.
"""
from __future__ import annotations

import csv
import datetime as dt
import io
import json
import re
import sqlite3
from pathlib import Path

SEPARATORS = {"comma": ",", "semicolon": ";", "tab": "\t", "pipe": "|"}
ENCODINGS = ("utf-8", "windows-1252", "cp437", "cp850")
PARTS = ("file", "rows", "columns", "left out", "table", "fixed", "separator", "encoding", "dates", "decimal", "empty", "change", "cents", "number", "totals")
KINDS = {".csv": "delimited", ".tsv": "delimited", ".psv": "delimited", ".json": "json", ".ndjson": "json", ".jsonl": "json", ".db": "sqlite", ".sqlite": "sqlite", ".sqlite3": "sqlite"}
LINE_END = re.compile(r"\r\n|\r|\n")
SAID = 8                # how many problems of one file are named; the others are counted


class Bad(Exception):
    """The file cannot be read as it is described. In a sentence."""


# ---------------------------------------------------------------- reading. Each gives the names of the columns, and (line, values as text)
def text_of(path, encoding):
    try:
        text = path.read_bytes().decode("utf-8-sig" if encoding == "utf-8" else encoding)
    except UnicodeDecodeError as e:
        line = path.read_bytes()[:e.start].count(b"\n") + 1
        raise Bad(f"line {line} is not {encoding}. Older Windows files are often encoding: windows-1252, and DOS files cp437 or cp850") from None
    if "\0" in text:
        raise Bad("this is not a text file")
    return text


def delimited(text, sep):
    read = csv.reader(io.StringIO(text, newline=""), delimiter=sep, strict=True)
    try:
        heads = [h.strip() for h in next(read, [])]
        if not any(heads):
            raise Bad("the first line must hold the names of the columns")
        if len(heads) == 1 and (other := next((n for n, c in SEPARATORS.items() if c in heads[0]), None)):
            raise Bad(f"the first line has no {next(n for n, c in SEPARATORS.items() if c == sep)} in it, but it has a {other}. Write separator: {other}")
        if twice := {h for h in heads if heads.count(h) > 1}:
            raise Bad(f"two columns have the same name: {', '.join(sorted(twice)) or 'an empty one'}")
        rows, before = [], read.line_num
        for row in read:
            line, before = before + 1, read.line_num
            if not any(v.strip() for v in row):
                continue
            if len(row) != len(heads):
                raise Bad(f"line {line} has {len(row)} values, and the first line names {len(heads)} columns")
            rows.append((f"line {line}", [v.strip() for v in row]))
    except csv.Error as e:
        raise Bad(f"line {read.line_num}: {e}") from None
    return heads, rows


def fixed_width(text, pieces):
    spans = {}
    for name, where in pieces.items():
        m = re.fullmatch(r"(\d+)-(\d+)", where) if isinstance(where, str) else None
        if not m or not 1 <= int(m[1]) <= int(m[2]):
            raise Bad(f"fixed, {name}: write the first and last place, such as 1-8")
        spans[name] = (int(m[1]) - 1, int(m[2]))
    order = sorted(spans.items(), key=lambda s: s[1])
    for (a, one), (b, two) in zip(order, order[1:]):
        if two[0] < one[1]:
            raise Bad(f"fixed: {a} and {b} overlap")
    rows = []
    for n, line in enumerate(LINE_END.split(text), 1):
        if not line.strip(" \x1a"):             # \x1a ends a DOS file
            continue
        rest = list(line.rstrip("\x1a"))
        for a, b in spans.values():
            rest[a:b] = " " * len(rest[a:b])
        if at := next((i for i, c in enumerate(rest, 1) if c != " "), 0):
            raise Bad(f"line {n} holds something at place {at}, where fixed names no column: {''.join(rest).strip()[:30]}")
        rows.append((f"line {n}", [line[a:b].strip(" \x1a") for a, b in spans.values()]))
    return list(spans), rows


def plain(v, where):
    if isinstance(v, (dict, list)):
        raise Bad(f"{where} holds a list or a group inside a value. Only plain rows can be read")
    if isinstance(v, bytes):
        raise Bad(f"{where} holds a picture or other bytes, which cannot be brought in")
    return "" if v is None else ("Y" if v else "N") if isinstance(v, bool) else f"{v:.10f}".rstrip("0").rstrip(".") if isinstance(v, float) else str(v).strip()


def from_json(text):
    try:
        many = json.loads(text) if text.lstrip().startswith("[") else [json.loads(x) for x in text.splitlines() if x.strip()]
    except json.JSONDecodeError as e:
        raise Bad(f"line {e.lineno}: this is not JSON: {e.msg}") from None
    if not all(isinstance(r, dict) for r in many):
        raise Bad("must be a list of rows, each with names and values")
    heads = list(dict.fromkeys(k for r in many for k in r))
    return heads, [(f"row {n}", [plain(r.get(h), f"row {n}, {h}") for h in heads]) for n, r in enumerate(many, 1)]


def from_sqlite(path, table):
    conn = sqlite3.connect(f"{path.resolve().as_uri()}?mode=ro", uri=True)
    try:
        tables = [r[0] for r in conn.execute("SELECT name FROM sqlite_master WHERE type IN ('table', 'view') AND name NOT LIKE 'sqlite_%' ORDER BY name")]
        if table not in tables:
            raise Bad(f"{'has no table ' + table if table else 'needs table: which one'}. It holds {', '.join(tables) or 'none'}")
        found = conn.execute('SELECT * FROM "' + table.replace('"', '""') + '"')
        heads = [d[0] for d in found.description]
        return heads, [(f"row {n}", [plain(v, f"row {n}, {h}") for h, v in zip(heads, r)]) for n, r in enumerate(found, 1)]
    except sqlite3.Error as e:
        raise Bad(f"SQLite cannot read it: {e}") from None
    finally:
        conn.close()


def read(path, spec):
    if not path.is_file():
        raise Bad(f"there is no file {path.name} there")
    kind = "fixed" if spec.get("fixed") else KINDS.get(path.suffix.lower())
    if spec.get("separator") and kind != "fixed":
        kind = "delimited"
    if kind == "sqlite":
        return from_sqlite(path, spec.get("table") or "")
    if not kind:
        raise Bad(f"{path.suffix or path.name} says nothing about its kind. Write separator: comma, semicolon, tab or pipe, or fixed: with the places of each column")
    text = text_of(path, spec.get("encoding") or "utf-8")
    if kind == "json":
        return from_json(text)
    if kind == "fixed":
        return fixed_width(text, spec["fixed"])
    sep = spec.get("separator") or {".tsv": "tab", ".psv": "pipe"}.get(path.suffix.lower(), "comma")
    return delimited(text, SEPARATORS[sep])


# ---------------------------------------------------------------- one value
def day_pattern(form):
    """MM/DD/YYYY as a pattern. Without marks between them, each part has all its digits."""
    if sorted(re.findall(r"YYYY|MM|DD", form)) != ["DD", "MM", "YYYY"] or re.search(r"[A-Za-z0-9]", re.sub(r"YYYY|MM|DD", "", form)):
        raise Bad("dates: write it with YYYY, MM and DD, such as MM/DD/YYYY. A year of two digits does not say its century")
    short = r"\d{2}" if re.search(r"(YYYY|MM|DD)(YYYY|MM|DD)", form) else r"\d{1,2}"
    return re.compile(re.escape(form).replace("YYYY", r"(?P<y>\d{4})").replace("MM", f"(?P<m>{short})").replace("DD", f"(?P<d>{short})"))


def turned(v, kind, dates, comma):
    """A value of the old file as our kind, or None when it is none."""
    if kind == "date":
        m = dates.fullmatch(re.sub(r"[ T]00:00(:00(\.0+)?)?$", "", v))
        try:
            return f"{dt.date(int(m['y']), int(m['m']), int(m['d'])):%Y-%m-%d}" if m else None
        except ValueError:
            return None
    if kind in ("whole", "number", "money"):
        thousands, point = (".", ",") if comma else (",", ".")
        v = re.sub(r"^(-?)[$\u20ac\u00a3] ?", r"\1", v)
        if not re.fullmatch(rf"-?(\d+|\d{{1,3}}({re.escape(thousands)}\d{{3}})+)?({re.escape(point)}\d+)?", v) or not re.search(r"\d", v):
            return None
        whole, _p, part = v.replace(thousands, "").replace(point, ".").partition(".")
        part = part.rstrip("0")
        if len(part) > {"whole": 0, "number": 3, "money": 2}[kind]:
            return None
        whole = re.sub(r"^(-?)0*(?=\d)", r"\1", whole if whole not in ("", "-") else whole + "0")       # 0012 is 12, so that keys meet
        return ("0" if whole == "-0" and not part else whole) + (f".{part}" if part else "")
    return v


# ---------------------------------------------------------------- a kept table
def bring_in(s, table, cols, spec, where, folder):
    """The rows of the old file in the order of our columns, and where each came from. Every problem goes to s."""
    say = lambda what: s.say(where, what)  # noqa: E731
    s.only(spec, PARTS, where)
    ours, name = {c[0]: c for c in cols}, spec.get("file")
    if not isinstance(name, str) or re.match(r"[/\\]|[A-Za-z]:", name) or ".." in Path(name).parts:
        say("file must name a file in the folder of the solution, such as old/books.csv")
        return [], []
    for part, allowed in (("encoding", ENCODINGS), ("separator", tuple(SEPARATORS)), ("decimal", ("point", "comma"))):
        if spec.get(part) and spec[part] not in allowed:
            say(f"{part} can be {', '.join(allowed)}")
            return [], []
    columns, change, totals = (s.part(spec, part, where) for part in ("columns", "change", "totals"))
    s.part(spec, "fixed", where)
    leave, empty, cents = (s.part(spec, part, where, list) for part in ("left out", "empty", "cents"))
    try:
        dates = day_pattern(spec.get("dates") or "YYYY-MM-DD")
        heads, rows = read(folder / name, spec)
    except Bad as e:
        say(f"{name}: {e}")
        return [], []
    before, number = len(s.problems), spec.get("number")
    for col in (*columns, *change, *totals, *cents, *([number] if number else [])):
        if col not in ours:
            say(f"{table} has no column {col}")
    for theirs in (*columns.values(), *leave):
        if theirs not in heads:
            say(f"{name} has no column {theirs}. It has {', '.join(heads)}")
    if number and (number in columns or number != cols[0][0] or cols[0][1] != "whole"):
        say(f"number gives each row the next number, so it must be the key {cols[0][0]}, a whole number that columns does not name")
    if lost := [h for h in heads if h not in columns.values() and h not in leave]:
        say(f"{name} also has {', '.join(lost)}. Give each a column, or name it under left out")
    if missing := [c[0] for c in cols if c[0] not in columns and c[0] != number and "may be empty" not in c[4]]:
        say(f"nothing fills {', '.join(missing)}. Name their column, or let ours be empty")
    if not str(spec.get("rows", "")).isdigit():
        say(f"needs rows: how many the customer says there are. {name} has {len(rows)}")
    elif int(spec["rows"]) != len(rows):
        say(f"the customer says {spec['rows']} rows, and {name} has {len(rows)}")
    for col, codes in change.items():
        if not isinstance(codes, dict) or not all(isinstance(v, str) for v in codes.values()):
            say(f"change, {col}: write the old value and the new one, such as {{A: active}}")
    if len(s.problems) > before:
        return [], []
    out, lines, at = [], [], {h: i for i, h in enumerate(heads)}
    for n, (line, values) in enumerate(rows, 1):
        row = []
        for col, kind, _typ, _cap, _more in cols:
            v = values[at[columns[col]]] if col in columns else str(n) if col == number else ""
            v = change.get(col, {}).get(v, v)
            v = "" if v in empty else v
            if col in cents and v:                      # 0001299 is 12.99: old files leave the point out
                v = f"{v[:-2] or 0}.{v[-2:]}" if re.fullmatch(r"\d{2,}", v) else f"{v} (cents)"
            if v and (new := turned(v, kind, dates, spec.get("decimal") == "comma")) is None:
                say(f"{line}: {columns.get(col, col)} is {v}, and that is no {'day as ' + (spec.get('dates') or 'YYYY-MM-DD') if kind == 'date' else kind + (' amount' if kind == 'money' else '' if kind == 'number' else ' number')}")
                row.append(None)
                continue
            row.append(new if v else "")
        if None not in row:
            out.append(row)
            lines.append(line)
    for col, want in totals.items():
        i = list(ours).index(col)
        want_n = turned(want, "money", dates, False) if ours[col][1] in ("whole", "number", "money") else None
        if want_n is None:
            say(f"totals, {col}: write the sum the customer has for a column of numbers, such as 4310.50")
        elif len(out) == len(rows) and abs(sum(float(r[i] or 0) for r in out) - float(want_n)) > 0.004:
            say(f"the customer's total of {col} is {want_n}, and {name} adds up to {sum(float(r[i] or 0) for r in out):.2f}")
    return out, lines


# ---------------------------------------------------------------- the first look
def seems(values):
    """What a column looks like. A person decides."""
    full = [v for v in values if v]
    odd = {v for v in full if not re.search(r"\d", v)}
    if 0 < len(odd) < 3 and len(odd) < len(set(full)) and (rest := seems([v for v in full if v not in odd])) != "text":
        return f"{rest}, but {' and '.join(sorted(odd))}"[:41]
    if not full:
        return "empty"
    if all(re.fullmatch(r"\d{4}-\d{2}-\d{2}|\d{1,2}[/.-]\d{1,2}[/.-]\d{4}", v) for v in full):
        return "date"
    if all(re.fullmatch(r"[-$]*\d[\d,]*(\.\d+)?", v) for v in full):
        if any(re.match(r"0\d", v) for v in full):
            return "text, digits with a 0 in front"
        return "money or number" if any("." in v for v in full) else "whole"
    return "text"


def look(path, spec):
    """What a file holds, for the person who has to work it out. Writes nothing."""
    path = Path(path)
    kind = KINDS.get(path.suffix.lower())
    if not path.is_file():
        raise Bad(f"there is no file {path}")
    if not kind and not spec.get("separator"):
        lines = [x for x in LINE_END.split(text_of(path, spec.get("encoding") or "utf-8")) if x.strip(" \x1a")]
        lengths = sorted({len(x) for x in lines})
        wide = min(max(lengths, default=0), 150)
        print(f"{path.name}: {len(lines)} lines, {'all ' + str(lengths[0]) if len(lengths) == 1 else f'from {lengths[0]} to {lengths[-1]}' if lengths else 'no'} letters long. The first ones:\n")
        print("  " + "".join(f"{n:>10}" for n in range(10, wide + 1, 10)) + "\n  " + ("....+....|" * 15)[:wide])
        print("\n".join("  " + x[:150] for x in lines[:8]))
        always = [i for i in range(1, wide + 1) if all(len(x) < i or x[i - 1] == " " for x in lines)]
        print(f"\n  Places that are empty in every line: {', '.join(map(str, always)) or 'none'}")
        print("  If the columns are at fixed places, name them: fixed: {NUMBER: 1-6, NAME: 7-36}. If something separates them: separator: tab")
        return
    heads, rows = read(path, spec)
    print(f"{path.name}: {len(rows)} rows, {len(heads)} columns\n")
    print(f"  {'Column':<24}{'Looks like':<42}{'Longest':>8}{'Empty':>7}{'Different':>11}  For example")
    for i, h in enumerate(heads):
        v = [r[i] for _line, r in rows]
        print(f"  {h[:23]:<24}{seems(v):<42}{max(map(len, v), default=0):>8}{sum(not x for x in v):>7}{len({x for x in v if x}):>11}  {', '.join(x[:24] for x in list(dict.fromkeys(x for x in v if x))[:3])}")
    print("\n  Looks like is a guess from the values. Ask the customer what each column means, how many rows there should be, and a total they know.")
