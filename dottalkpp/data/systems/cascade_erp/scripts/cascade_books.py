#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: cascade_erp
# layer: tool
# owns: writing one step of Cascade, its papers and its entry in the ledger, in one commit through GLPOST
# project: project.x64base.runtime
# lane: AIF-105
# owner: member.derald
# status: experimental
# invoked_by: cascade_today.py; cascade_purchasing.py; cascade_sales.py; cascade_production.py; cascade_materials.py
"""One step of Cascade: the papers, the shelf and the ledger, all of it or none of it.

script() writes a step as DotScript. It locks the tables, looks that nothing changed since, puts the changes in the buffers and calls GLPOST
(cascade_erp_gl.dts). GLPOST checks the entry and the period, and its GROUPCOMMIT saves everything that waits as one group.
cascade_today.py runs that script in its own way. write_step() runs it in the program a V2 form has open, and reads the rows again afterwards.
"""
from __future__ import annotations

import re
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from company_kit.steps import NOW, Refused, literal  # noqa: E402


def text(v):
    """A value as DotScript writes it. What somebody typed goes through typed() first."""
    if v is NOW:
        return str(v)
    if isinstance(v, str):
        if '"' in v or "\n" in v or "$" in v:
            raise Refused(f"{v}: this text cannot be stored")
        return f'"{v}"'
    return repr(int(v)) if v == int(v) else repr(round(v, 6))


def holds(field, v):
    """True in DotScript when the field of the row it stands on has this value. An empty number counts as 0."""
    if v is NOW:
        return f"NOT EMPTY({field})"
    if not isinstance(v, str) and not v:
        return f"({field} = 0 OR EMPTY({field}))"
    return f"ALLTRIM({field}) = {text(v or '')}" if isinstance(v, str) else f"{field} = {text(v)}"


def script(step, day, lasts, keys):
    """A step as DotScript, in three parts: put it in the buffers, save it, and let go of the tables. lasts: the key of the last row of each
    table that gets new rows, which the keys in the step were counted from, and keys the name of each key. The first part also says how many fields it must have stored."""
    tables = sorted({t for t, *_ in step.sets} | {t for t, _row in step.new})
    put = ["DOTSCRIPT systems/cascade_erp/scripts/cascade_erp_gl.dts", "VAR opened = GLOPEN()", 'VAR why = ""', 'VAR said = ""',
           'IF $opened <> "OPEN"', '  VAR why = $opened', 'ENDIF', *(f"USE CASCADE_{t} IN FREE" for t in tables), "VAR g = ERROR_GEN()"]
    for t in tables:
        put += [f"SELECT CASCADE_{t}", "LOCK TABLE", "TABLE BUFFER ON PERSISTENT"]
    put += ["IF ERROR_GEN() > $g", '  VAR why = "REFUSED: another program is using the tables; try again"', "ENDIF"]
    bad = lambda test, why: [f"IF NOT ({test})", f'  VAR why = "REFUSED: {why}"', "ENDIF"]  # noqa: E731
    for t, last in lasts.items():
        put += [f"SELECT CASCADE_{t}", "GO BOTTOM", *bad(f"{keys[t]} = {last}", "somebody else did something in between; look again")]
    fields = 0
    for t, key, n, changes in step.sets:
        if changes:
            put += [f"SELECT CASCADE_{t}", f"LOCATE FOR {key} = {n}", *bad(" AND ".join(["FOUND()", *(holds(f, "" if was is None and isinstance(now, str) else was) for f, (was, now) in changes.items())]),
                    "somebody else changed this in between; look again"), *(f"REPLACE {f} WITH {text(now)}" for f, (_was, now) in changes.items())]
            fields += len(changes)
    for t, row in step.new:
        put += [f"SELECT CASCADE_{t}", "APPEND", *(f"REPLACE {f} WITH {text(v)}" for f, v in row.items()), *bad(" AND ".join(holds(f, v) for f, v in row.items()), "a value did not store; nothing was saved")]
        fields += len(row)
    save = ["GROUPCOMMIT", 'VAR said = "SAVED"']
    if step.entry:
        module, ref, about, lines = step.entry
        side = lambda way: ", ".join(text(max(way * c, 0) / 100) for _a, c in lines)  # noqa: E731
        firm = getattr(step, "company", None)      # the steps of V1's Today list have none
        post = f"GLPOSTFOR({firm}, " if firm else "GLPOST("
        save = [f"VAR a = {{{', '.join(str(a) for a, _c in lines)}}}", f"VAR d = {{{side(1)}}}", f"VAR c = {{{side(-1)}}}", f'VAR said = {post}"{day}", "{module}", "{ref}", "{about}", $a, $d, $c, {len(lines)})']
    free = [x for t in tables for x in (f"SELECT CASCADE_{t}", "ROLLBACK", "TABLE OFF", "UNLOCK ALL")]      # whatever still waits is dropped. After a commit nothing does
    return put, fields, save, free


def typed(v, what):
    """Text somebody typed, when DotScript can hold it between quotes as it is."""
    if not re.fullmatch(r"[\w .,/#'()+-]*", v) or not v.isascii():
        raise Refused(f"{what} can have letters, digits, spaces and . , / # ' ( ) + - in it")
    return v


class Step:
    """What a step changes, the rows it adds, and its entry: (module, reference, description, [(account, cents)]), a debit plus and a credit minus."""

    def __init__(self):
        self.sets, self.new, self.entry = [], [], None
        self.company = None                 # whose books the entry is in. None: these tables have no companies
        self.placed = False                 # True: it says itself which bins and lots change

    def change(self, table, key, n, **to):
        """Each field as (the value it has now, the value it gets)."""
        self.sets.append((table, key, n, {f: pair for f, pair in to.items() if pair[0] != pair[1]}))

    def add(self, table, **row):
        self.new.append((table, {f: v for f, v in row.items() if v is not None}))


def write_step(data, step, day):
    """data: the form's AppEngine. When the form is only tried, the step is put in the buffers and dropped again. Returns what GLPOST said."""
    for row in getattr(data, "log_rows", lambda _words: [])(" ".join(str(v) for _t, row in step.new for v in row.values())):       # who did it (cascade_rights.py)
        step.add("Step_Log", **row)
    getattr(data, "writes", lambda _tables: None)({t for t, *_ in step.sets} | {t for t, _row in step.new} | ({"GL_Entries", "GL_Journal"} if step.entry else set()))
    put, fields, save, free = script(step, day.isoformat(), {}, {})
    same = lambda row: " AND ".join(f"{f} = {literal(v)}" for f, v in row.items() if v is not NOW)  # noqa: E731
    rows = {f"SELECT COUNT(*) FROM CASCADE_{t} WHERE {same(row)}": sum(r == (t, row) for r in step.new) for t, row in step.new}
    had = {q: int(data.ask(q)[0][0]) for q in rows}

    def part(lines, name):
        """Lines that belong together go in a file: an IF may not be typed line by line."""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "part.dts"
            path.write_text("\n".join([*lines, f'? "==said==" + ${name}']) + "\n", encoding="utf-8")
            out = data.run([f"DOTSCRIPT {path.as_posix()}"], None)
        return out, next((x.partition("==said==")[2].strip() for x in reversed(out) if "==said==" in x), None)

    data.run(["SET MODE NATIVE", "CLOSE ALL"], None)
    said = ""
    try:
        out, why = part(put, "why")
        if why == "" and sum("REPLACE: buffered field" in x for x in out) != fields:
            why = "REFUSED: a value did not store; nothing was saved"
        if why == "" and not data.only_try:
            data.wrote = True               # from here on, nobody can say that nothing was written until it is looked at
            out, said = part(save, "said")
        part(free, "why")
    finally:
        data.run(["CLOSE ALL", *(x for area, t in enumerate(data.tables, 1) for x in (f"SELECT {area}", f"USE {t}")), "SET MODE SQL"], None)
    if why is None:
        raise RuntimeError("the program did not answer, and nothing was saved:\n" + "\n".join(out[-8:]))
    if data.only_try and not why:
        return ""
    stored = all(int(data.ask(q)[0][0]) == had[q] + n for q, n in rows.items()) and all(
        data.ask(f"SELECT COUNT(*) FROM CASCADE_{t} WHERE {key} = {n} AND {same({f: now for f, (_was, now) in to.items()})}") == [["1"]] for t, key, n, to in step.sets if to)
    if (why or said or "").startswith("REFUSED"):
        if stored:
            raise RuntimeError(f"the ledger refused this, and the tables have it: {why or said}")
        data.wrote = False
        no = (why or said).partition(":")[2].strip()
        raise Refused(no[:1].upper() + no[1:])
    if not said or not stored:
        raise RuntimeError("the program did not confirm this step, and " + ("the tables have it" if stored else "the tables do not have all of it") + ":\n" + "\n".join(out[-8:]))
    return said
