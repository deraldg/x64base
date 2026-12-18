# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: SQLite in and out for x64 tables through engine commands, with publish-after-verify
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt sqlite-in | sqlite-out
# invoked_by: manual; tools/xfmt/test_xfmt_sqlite.py
"""SQLite <-> x64 table, milestone M3 step S5 of the data formats lane (AIF-206).

THE ENGINE DOES THE WORK (plan section 4a, rulings S-a..S-f). One table per
call (S-a), with the engine's SQLite commands from steps S2..S4:

    schema         DDL SCHEMA FROM SQLITE <db> TABLE <t> TO <schema.json>  (or --schema)
    create + load  DDL CREATE DBF X64 <stage>/<T>.dbf FROM <schema.json>
                       SEED SQLITE <db> TABLE <t> EMIT SIDECARS
    read back      EXPORT TO <file> NDJSON          (block reads, memo text)
    write out      EXPORT TO <db> SQLITE TABLE <t> [REPLACE]

Python adds only: build in staging and publish after verify (F-i), and the
oracle -- Python's own sqlite3 module, opened read-only -- with the SQLite
equivalence rule (README.md). sqlite-out exports into a staging database
first and verifies it; only then does the engine write the real target
(a new file is moved into place; an existing database gets the table from
a second engine EXPORT, which is all or nothing on its own, ruling S-e).
"""
from __future__ import annotations

import base64
import datetime as _dt
import json
import re
import shutil
import sqlite3
from decimal import Decimal, InvalidOperation
from pathlib import Path

from . import engine
from .csvfmt import (FIELD_NAME_MAX, MISMATCH_LIMIT, ConvertError, Result, _check_table_name,
                     _drop_staging, _existing, _fields_from_schema_doc, _new_staging, _sha256,
                     _stamp, _write_schema)
from .engine import EngineError

_MISSING = object()
_PLAIN_SQL_NAME = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")


def _norm(name: str) -> str:
    """A column name normalized the way the engine normalizes a header."""
    n = "".join(c if c.isalnum() else "_" for c in name.upper())
    return "F_" + n if n[:1].isdigit() else n


def _open_ro(db: Path) -> sqlite3.Connection:
    con = sqlite3.connect(f"{db.resolve().as_uri()}?mode=ro", uri=True)
    con.text_factory = lambda b: b.decode("utf-8", errors="surrogateescape")
    return con


def _oracle_rows(db: Path, table: str) -> tuple[list[str], list[tuple]]:
    """The source rows by Python's sqlite3 module (the independent check), in
    the order the engine reads them: rowid order when the table has a rowid."""
    con = _open_ro(db)
    try:
        q = f'"{table.replace(chr(34), chr(34) * 2)}"'
        try:
            cur = con.execute(f"SELECT * FROM {q} ORDER BY rowid")
        except sqlite3.OperationalError:
            cur = con.execute(f"SELECT * FROM {q}")
        cols = [d[0] for d in cur.description]
        return cols, cur.fetchall()
    finally:
        con.close()


def _ndjson(path: Path) -> list[dict]:
    load = lambda s: json.loads(s, parse_float=Decimal, parse_int=Decimal)  # noqa: E731
    return [load(ln) for ln in path.read_text(encoding="utf-8").splitlines() if ln.strip()]


# --------------------------------------------- the SQLite equivalence rule

def _utc_stamp(text: str) -> str | None:
    """An ISO date or datetime as the engine stores it in a T field (UTC,
    YYYYMMDDhhmmss; a bare date YYYYMMDD), or None if it is not ISO."""
    s = text.strip()
    if re.fullmatch(r"\d{4}-\d{2}-\d{2}", s):
        return s.replace("-", "")
    try:
        d = _dt.datetime.fromisoformat(s.replace("Z", "+00:00"))
    except ValueError:
        return None
    if d.tzinfo is not None:
        d = d.astimezone(_dt.timezone.utc)
    return d.strftime("%Y%m%d%H%M%S")


def _same(f: dict, src, out) -> bool:
    """True when the read-back value `out` (from EXPORT NDJSON: null, a missing
    key for a blank number/date/logical, text, Decimal, bool) is the SQLite
    value `src` under the SQLite equivalence rule (README.md)."""
    t = f["type"].upper()
    if src is None:                                   # rule 1: NULL
        if f.get("nullable"):
            return out is None
        return out is _MISSING or out == ""           # S-c: stored blank
    if out is None:
        return False
    if isinstance(src, bytes):                        # rule 8: BLOB (W) as {"base64": ...}
        if t != "W" or not isinstance(out, dict) or set(out) != {"base64"}:
            return False
        try:
            return base64.b64decode(out["base64"], validate=True) == src
        except (ValueError, TypeError):
            return False
    if t in ("C", "V", "M"):                          # rule 2: text
        s = str(src) if not isinstance(src, str) else src
        o = "" if out is _MISSING else out
        return isinstance(o, str) and (s == o if t == "M" else s.rstrip(" ") == o)
    if isinstance(src, str) and src.strip() == "":   # rule 3: empty text -> blank
        return out is _MISSING or out == ""
    if t in ("N", "F", "Y", "I", "B"):               # rule 4: numbers by value
        if out is _MISSING or not isinstance(out, Decimal):
            return False
        if t == "B":
            return float(src) == float(out)
        try:
            want = Decimal(str(src).strip())
        except InvalidOperation:
            return False
        return want == out                            # 12.5 == 12.50; 12.5 != 13 (narrowed)
    if t == "L":                                      # rule 5: 1/0 and words
        word = str(src).strip().upper()
        want = True if word in ("1", "T", "TRUE", "Y", "YES") else \
            False if word in ("0", "F", "FALSE", "N", "NO") else None
        return want is not None and out is want
    if t == "D":                                      # rule 6: ISO date
        return isinstance(src, str) and out == src.strip()
    if t == "T":                                      # rule 7: UTC stamp
        stamp = _utc_stamp(str(src))
        if stamp is None or not isinstance(out, str):
            return False
        full = lambda x: x + "000000" if len(x) == 8 else x  # noqa: E731
        return full(out) == full(stamp)
    return str(src) == str(out)


def _verify(cols: list[str], rows: list[tuple], out_recs: list[dict], doc: dict) -> list[str]:
    if len(rows) != len(out_recs):
        return [f"row count: source {len(rows)}, table {len(out_recs)}"]
    fields = doc["fields"]
    by_norm = {_norm(f.get("source_name") or f["name"]): f for f in fields}
    problems: list[str] = []
    missing = [c for c in cols if _norm(c) not in by_norm]
    if missing:
        return [f"source column {c!r} has no field" for c in missing]
    for r, (row, o) in enumerate(zip(rows, out_recs), start=1):
        for c, sv in zip(cols, row):
            f = by_norm[_norm(c)]
            ov = o.get(f["name"], _MISSING)
            if not _same(f, sv, ov):
                problems.append(f"row {r}, field {f['name']} ({f['type']}): source {str(sv)[:40]!r} "
                                f"read back {'(blank)' if ov is _MISSING else str(ov)[:40]!r}")
        if len(problems) >= MISMATCH_LIMIT:
            problems.append("(stopped after the first mismatches)")
            break
    return problems


# --------------------------------------------------------------- SQLite in

def sqlite_in(source: Path, src_table: str, table: str, dest: Path,
              schema: Path | None = None, overwrite: bool = False,
              keep_staging: bool = False) -> Result:
    source, dest = Path(source).resolve(), Path(dest).resolve()
    _check_table_name(table)
    if not source.is_file():
        raise ConvertError(f"source not found: {source}")
    if not _PLAIN_SQL_NAME.match(src_table):
        raise ConvertError(f"SQLite table name {src_table!r}: engine commands take a plain "
                           "name (letters, digits, underscore)")
    dest.mkdir(parents=True, exist_ok=True)
    clash = _existing(dest, table)
    if clash and not overwrite:
        raise ConvertError(f"{table} already exists in {dest} ({', '.join(p.name for p in clash)}); "
                           "pass --overwrite to replace it")

    staging = _new_staging(dest / ".xfmt_staging", f"{table}_{_stamp()}_")
    staged_src = staging / "source.sqlite"
    shutil.copy2(source, staged_src)                  # a fixed copy: the oracle and the
    src_hash = _sha256(staged_src)                    # engine read the same bytes
    cols, rows = _oracle_rows(staged_src, src_table)

    # 1. schema: the engine's (S2), or the caller's.
    schema_path = staging / f"{table}.schema.json"
    if schema is None:
        t = engine.run([f"DDL SCHEMA FROM SQLITE {engine.engine_path(staged_src)} TABLE {src_table} "
                        f"TO {engine.engine_path(schema_path)} OVERWRITE"], staging, "schema")
        if "DDL SCHEMA: OK" not in t.text:
            lines = [ln.strip() for ln in t.text.splitlines()]
            start = next((i for i, ln in enumerate(lines) if ln.endswith("DDL SCHEMA: REFUSED")), None)
            detail = "\n  ".join(lines[start:start + 8]) if start is not None else t.tail(8)
            raise ConvertError(f"DDL SCHEMA FROM SQLITE refused the source:\n  {detail}\n"
                               f"Nothing was published; staging kept at {staging}")
        doc = json.loads(schema_path.read_text(encoding="utf-8"))
    else:
        doc = json.loads(Path(schema).read_text(encoding="utf-8"))
        _write_schema(schema_path, doc)
    for f in doc.get("fields", []):
        if len(f["name"].encode("utf-8")) > FIELD_NAME_MAX:
            raise ConvertError(f"field name over {FIELD_NAME_MAX} bytes: {f['name'][:40]}...")

    # 2. create + load (DDL SEED SQLITE), read back (EXPORT NDJSON).
    dbf = staging / f"{table}.dbf"
    readback = staging / "readback.ndjson"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM {engine.engine_path(schema_path)} "
        f"SEED SQLITE {engine.engine_path(staged_src)} TABLE {src_table} EMIT SIDECARS",
        f"USE {engine.engine_path(dbf)}",
        f"EXPORT TO {engine.engine_path(readback)} NDJSON",
    ], staging, "load")
    try:
        t.require("DDL CREATE DBF: OK", "DDL CREATE ... SEED SQLITE")
        t.require("Rows imported:", "DDL SEED SQLITE (IMPORTSQL FILE ... FORMAT SQLITE)")
        t.require("Exported ", "EXPORT ... NDJSON")
    except EngineError as exc:
        refusal = next((ln.strip() for ln in t.text.splitlines()
                        if "Nothing was imported" in ln or "refused" in ln.lower()), "")
        raise ConvertError(f"{refusal or exc}\nNothing was published; staging kept at {staging}")
    m = re.search(r"source_sha256 = ([0-9a-f]{64})", t.text)
    if not m or m.group(1) != src_hash:
        raise ConvertError(f"the engine recorded source SHA-256 {m.group(1) if m else 'none'}, "
                           f"the file checked here is {src_hash}\nNothing was published; "
                           f"staging kept at {staging}")

    # 3. verify with the oracle (F-i).
    problems = _verify(cols, rows, _ndjson(readback), doc)
    if problems:
        raise ConvertError("the staged table does not match the source:\n  "
                           + "\n  ".join(problems)
                           + f"\nNothing was published; staging kept at {staging}")

    # 4. publish.
    if clash:
        replaced = staging / "replaced"
        replaced.mkdir()
        for p in clash:
            shutil.move(str(p), str(replaced / p.name))
    for p in [p for p in staging.iterdir()
              if p.is_file() and p.name.lower().startswith(table.lower() + ".")
              and p.name.lower() != f"{table.lower()}.schema.json"]:
        shutil.move(str(p), str(dest / p.name))
    result = Result(table, dest / f"{table}.dbf", len(rows), _fields_from_schema_doc(doc),
                    src_hash, staging)
    if not keep_staging:
        _drop_staging(staging)
    return result


# -------------------------------------------------------------- SQLite out

def sqlite_out(dbf: Path, out: Path, table: str, replace: bool = False,
               keep_staging: bool = False) -> int:
    dbf, out = Path(dbf).resolve(), Path(out).resolve()
    if not dbf.is_file():
        raise ConvertError(f"table not found: {dbf}")
    if not _PLAIN_SQL_NAME.match(table):
        raise ConvertError(f"SQLite table name {table!r}: use letters, digits and underscore")
    out.parent.mkdir(parents=True, exist_ok=True)
    if out.is_file() and not replace:
        con = _open_ro(out)
        try:
            hit = con.execute("SELECT type FROM sqlite_schema WHERE name = ? COLLATE NOCASE",
                              (table,)).fetchone()
        finally:
            con.close()
        if hit:
            raise ConvertError(f"{out} already has a {hit[0]} named {table}; pass --replace "
                               "to replace a table")

    # 1. export into a staging database, read the table back as NDJSON in the
    #    same engine session, and describe the exported table with S2.
    staging = _new_staging(out.parent / ".xfmt_staging", f"out_{dbf.stem}_{_stamp()}_")
    stage_db = staging / "export.sqlite"
    readback = staging / "table.ndjson"
    schema_path = staging / "exported.schema.json"
    t = engine.run([f"USE {engine.engine_path(dbf)}",
                    f"EXPORT TO {engine.engine_path(stage_db)} SQLITE TABLE {table}",
                    f"EXPORT TO {engine.engine_path(readback)} NDJSON",
                    f"DDL SCHEMA FROM SQLITE {engine.engine_path(stage_db)} TABLE {table} "
                    f"TO {engine.engine_path(schema_path)} OVERWRITE"], staging, "export")
    m = re.search(r"Exported (\d+) records to .*\(SQLite table", t.text)
    if not m or not stage_db.is_file():
        refusal = next((ln.strip() for ln in t.text.splitlines() if "Nothing was exported" in ln),
                       t.tail(5))
        raise ConvertError(f"EXPORT ... SQLITE refused: {refusal}\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    rows_out = int(m.group(1))

    # 2. verify: the staged SQLite rows, read by Python's sqlite3, against the
    #    table's own NDJSON. The field rules come from the x64 side: the
    #    exported schema has the same names and types (S2 maps them back).
    if "DDL SCHEMA: OK" not in t.text:
        raise ConvertError(f"DDL SCHEMA FROM SQLITE could not describe the exported table\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    doc = json.loads(schema_path.read_text(encoding="utf-8"))
    for f in doc["fields"]:
        f["nullable"] = True                         # out direction: NULL may stand for a blank
    cols, rows = _oracle_rows(stage_db, table)
    recs = _ndjson(readback)
    problems = []
    if len(rows) != len(recs):
        problems = [f"row count: table {len(recs)}, SQLite {len(rows)}"]
    else:
        by_name = {f["name"]: f for f in doc["fields"]}
        for r, (row, o) in enumerate(zip(rows, recs), start=1):
            for c, sv in zip(cols, row):
                f = by_name.get(c)
                if f is None:
                    problems.append(f"SQLite column {c!r} has no field")
                    continue
                ov = o.get(c, _MISSING)
                ok = (sv is None and (ov is None or ov is _MISSING or ov == "")) or \
                     (sv is not None and _same(f, sv, ov))
                if not ok:
                    problems.append(f"row {r}, column {c}: SQLite {str(sv)[:40]!r} "
                                    f"table {'(blank)' if ov is _MISSING else str(ov)[:40]!r}")
            if len(problems) >= MISMATCH_LIMIT:
                break
    if problems:
        raise ConvertError("the exported SQLite table does not match the x64 table:\n  "
                           + "\n  ".join(problems)
                           + f"\nNothing was written to {out}; staging kept at {staging}")

    # 3. publish: a new file is moved into place; an existing database gets
    #    the table from the engine itself (one transaction, S-e).
    if not out.exists():
        shutil.move(str(stage_db), str(out))
    else:
        t2 = engine.run([f"USE {engine.engine_path(dbf)}",
                         f"EXPORT TO {engine.engine_path(out)} SQLITE TABLE {table}"
                         + (" REPLACE" if replace else "")], staging, "publish")
        m2 = re.search(r"Exported (\d+) records to .*\(SQLite table", t2.text)
        if not m2 or int(m2.group(1)) != rows_out:
            refusal = next((ln.strip() for ln in t2.text.splitlines()
                            if "Nothing was exported" in ln), t2.tail(5))
            raise ConvertError(f"EXPORT into {out} refused after the staged copy verified: "
                               f"{refusal}\n{out} is unchanged; staging kept at {staging}")
    if not keep_staging:
        _drop_staging(staging)
    return rows_out
