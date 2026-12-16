# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: CSV in and out for x64 tables through engine commands, with publish-after-verify
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt csv-in | csv-out
# invoked_by: manual; tools/xfmt/test_xfmt_csv.py
"""CSV <-> x64 table, milestone M1 of the data formats lane (AIF-206).

THE ENGINE DOES THE WORK (owner, 2026-12-15 PT: "you know we have csv
support"). Every table operation is an engine command:

    profile + schema   IMPORTSQL SCHEMA <src> DELIM COMMA   (or --schema FILE)
    create             DDL CREATE DBF X64 <stage>/<T>.dbf FROM <schema.json>
    load               IMPORTSQL FILE <src> TO <T> DELIM COMMA
    read back          EXPORT TO <file> MEMO TEXT  (block reads, RowSource)
    catalog rows       IMPORT into FMTMAP / FMTSRC (created by DDL from schemas/)

What this module adds is only what the engine does not do (rulings F-a, F-d,
F-i, F-k):

  * BUILD IN STAGING, PUBLISH AFTER VERIFY (F-i). The table is built in
    <dest>/.xfmt_staging/<T>_<stamp>/. It is moved into <dest> only after the
    engine's own EXPORT ... MEMO TEXT of the staged table matches the source,
    cell by cell, under the written CSV equivalence rule (README.md). A failed
    run publishes nothing and leaves the staging folder for inspection.
  * THE ORACLE. The source and the read-back file are compared with Python's
    csv module: an independent reader, used only to CHECK, never to load.
  * FMTMAP / FMTSRC (F-a, F-k). Every column's original header is kept in
    FMTMAP beside the x64 field name the engine gave it; FMTSRC records the
    source file's SHA-256, name, size and row count.

Refused, not changed: a value the equivalence rule does not cover (for
example "007" landing in N as 7). Pass --schema with a C field to keep it.
"""
from __future__ import annotations

import csv
import datetime as _dt
import hashlib
import json
import re
import shutil
import tempfile
from dataclasses import dataclass, field
from decimal import Decimal, InvalidOperation
from pathlib import Path

from . import engine
from .engine import EngineError

SCHEMA_DIR = Path(__file__).resolve().parent / "schemas"
TABLE_NAME_MAX = 192          # DOTTALK_X64_TABLE_NAME_MAX (PR 281)
FIELD_NAME_MAX = 256
_NAME_RE = re.compile(r"^[A-Za-z][A-Za-z0-9_]*$")
_SCHEMA_LINE = re.compile(r"^\s+(\S+)\s+([CNDLMFIBYT])(?:\((\d+)(?:,(\d+))?\))?\s*$")
_CANON_NUMBER = re.compile(r"^-?(0|[1-9][0-9]*)(\.[0-9]+)?$")
_ISO_DATE = re.compile(r"^(\d{4})-(\d{2})-(\d{2})$")
_TRUE = {"T", "TRUE", "Y", "YES", "1"}
_FALSE = {"F", "FALSE", "N", "NO", "0"}
MISMATCH_LIMIT = 10
csv.field_size_limit(2**31 - 1)   # memo cells are not bounded by csv's 128 KiB default


class ConvertError(RuntimeError):
    """A refused conversion. Nothing was published."""


@dataclass
class Field:
    name: str
    type: str
    length: int = 0
    decimals: int = 0

    def schema_entry(self) -> dict:
        e = {"name": self.name, "type": self.type}
        if self.type in ("C", "N", "F"):
            e["length"] = self.length
        if self.type in ("N", "F"):
            e["decimals"] = self.decimals
        return e


@dataclass
class Result:
    table: str
    dest_dbf: Path
    rows: int
    fields: list[Field]
    source_hash: str
    staging: Path
    notes: list[str] = field(default_factory=list)


# ----------------------------------------------------------------- helpers

def _stamp() -> str:
    return _dt.datetime.now().strftime("%Y%m%d_%H%M%S")


def _sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def _oracle_rows(path: Path) -> list[list[str]]:
    """Parse a CSV with Python's csv module (the independent check). A UTF-8
    BOM is dropped and blank lines are skipped, as the engine does."""
    with path.open("r", encoding="utf-8-sig", newline="") as f:
        return [row for row in csv.reader(f) if row]


def _check_table_name(name: str) -> None:
    if not _NAME_RE.match(name):
        raise ConvertError(f"table name '{name}' must start with a letter and hold only "
                           "letters, digits and underscores")
    if len(name.encode("utf-8")) > TABLE_NAME_MAX:
        raise ConvertError(f"table name is over {TABLE_NAME_MAX} bytes")


def _existing(dest: Path, table: str) -> list[Path]:
    want = table.lower() + "."
    return [p for p in dest.iterdir() if p.is_file() and p.name.lower().startswith(want)]


def _parse_schema_report(text: str) -> list[Field]:
    if "SCHEMA: OK" not in text:
        tail = "\n".join(text.splitlines()[-15:])
        raise ConvertError("IMPORTSQL SCHEMA refused the source:\n" + tail)
    lines = text.splitlines()
    try:
        start = next(i for i, ln in enumerate(lines) if ln.strip() == "Proposed DBF Schema")
    except StopIteration:
        raise ConvertError("IMPORTSQL SCHEMA printed no schema")
    fields: list[Field] = []
    for ln in lines[start + 1:]:
        if not ln.strip():
            if fields:
                break
            continue
        m = _SCHEMA_LINE.match(ln)
        if not m:
            break
        fields.append(Field(m.group(1), m.group(2),
                            int(m.group(3) or 0), int(m.group(4) or 0)))
    if not fields:
        raise ConvertError("IMPORTSQL SCHEMA listed no fields")
    return fields


def _fields_from_schema_file(path: Path) -> list[Field]:
    doc = json.loads(path.read_text(encoding="utf-8"))
    return [Field(f["name"], f["type"].upper(), int(f.get("length", 0)),
                  int(f.get("decimals", 0))) for f in doc["fields"]]


def _write_schema(path: Path, table: str, fields: list[Field]) -> None:
    doc = {
        "version": "1.0", "name": table, "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [f.schema_entry() for f in fields],
    }
    path.write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8", newline="\n")


def _new_staging(parent: Path, prefix: str) -> Path:
    parent.mkdir(parents=True, exist_ok=True)
    return Path(tempfile.mkdtemp(prefix=prefix, dir=parent))


def _drop_staging(staging: Path) -> None:
    """A run that succeeded removes its own staging folder, and the shared
    .xfmt_staging parent when nothing else is in it."""
    shutil.rmtree(staging, ignore_errors=True)
    try:
        staging.parent.rmdir()
    except OSError:
        pass


# ------------------------------------------------- the CSV equivalence rule

def _same(ftype: str, src: str, out: str) -> bool:
    """True when the read-back value `out` is the source value `src` under the
    written CSV equivalence rule (README.md, 'CSV equivalence rule')."""
    src = src.replace("\r\n", "\n")                 # rule 1: CRLF -> LF
    if ftype == "M":
        return src == out                           # rule 2: memo text exact
    if ftype in ("C", "V"):
        return src.rstrip(" ") == out               # rule 3: C drops trailing spaces
    if src.strip() == "":
        return out.strip() in ("", "F") if ftype == "L" else out.strip() == ""
    if ftype in ("N", "F", "I", "B", "Y"):          # rule 4: canonical numbers only
        if not _CANON_NUMBER.match(src):
            return False
        try:
            return Decimal(src) == Decimal(out.strip())
        except InvalidOperation:
            return False
    if ftype == "D":                                # rule 5: ISO or compact date
        m = _ISO_DATE.match(src)
        compact = "".join(m.groups()) if m else src
        return compact == out.strip()
    if ftype == "L":                                # rule 6: logical spellings
        u = src.strip().upper()
        if u in _TRUE:
            return out.strip() == "T"
        if u in _FALSE:
            return out.strip() == "F"
        return False
    return src == out


def _verify(source: Path, readback: Path, fields: list[Field]) -> tuple[int, list[str]]:
    src_rows = _oracle_rows(source)
    out_rows = _oracle_rows(readback)
    problems: list[str] = []
    if not src_rows:
        return 0, ["the source has no header line"]
    src_data, out_data = src_rows[1:], out_rows[1:] if out_rows else []
    if len(src_data) != len(out_data):
        problems.append(f"row count: source {len(src_data)}, table {len(out_data)}")
        return len(out_data), problems
    width = len(fields)
    for r, (s, o) in enumerate(zip(src_data, out_data), start=1):
        if len(s) != width or len(o) != width:
            problems.append(f"row {r}: {len(s)} source cells, {len(o)} read back, {width} fields")
        else:
            for c, f in enumerate(fields):
                if not _same(f.type, s[c], o[c]):
                    problems.append(f"row {r}, field {f.name} ({f.type}): source {s[c][:40]!r} "
                                    f"read back {o[c][:40]!r}")
        if len(problems) >= MISMATCH_LIMIT:
            problems.append("(stopped after the first mismatches)")
            break
    return len(out_data), problems


# --------------------------------------------------------------- CSV in

def csv_in(source: Path, table: str, dest: Path, schema: Path | None = None,
           overwrite: bool = False, keep_staging: bool = False) -> Result:
    source, dest = Path(source).resolve(), Path(dest).resolve()
    _check_table_name(table)
    if not source.is_file():
        raise ConvertError(f"source not found: {source}")
    dest.mkdir(parents=True, exist_ok=True)
    clash = _existing(dest, table)
    if clash and not overwrite:
        raise ConvertError(f"{table} already exists in {dest} ({', '.join(p.name for p in clash)}); "
                           "pass --overwrite to replace it")

    staging = _new_staging(dest / ".xfmt_staging", f"{table}_{_stamp()}_")
    staged_src = staging / "source.csv"
    shutil.copy2(source, staged_src)                 # the engine reads a stable copy
    src_hash = _sha256(staged_src)
    src_rows = _oracle_rows(staged_src)
    if not src_rows:
        raise ConvertError("the source is empty")
    headers = src_rows[0]

    # 1. schema: the engine's profile, or the caller's schema_json_v1 file.
    if schema is None:
        t = engine.run([f"IMPORTSQL SCHEMA {engine.engine_path(staged_src)} DELIM COMMA"],
                       staging, "schema")
        fields = _parse_schema_report(t.text)
    else:
        fields = _fields_from_schema_file(Path(schema))
    if len(fields) != len(headers):
        raise ConvertError(f"the schema has {len(fields)} fields and the source {len(headers)} columns")
    for f in fields:
        if len(f.name.encode("utf-8")) > FIELD_NAME_MAX:
            raise ConvertError(f"field name over {FIELD_NAME_MAX} bytes: {f.name[:40]}...")
    schema_path = staging / f"{table}.schema.json"
    _write_schema(schema_path, table, fields)

    # 2. create, load and read back, all engine commands.
    dbf = staging / f"{table}.dbf"
    readback = staging / "readback.csv"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM {engine.engine_path(schema_path)}",
        f"USE {engine.engine_path(dbf)}",
        f"IMPORTSQL FILE {engine.engine_path(staged_src)} TO {table} DELIM COMMA",
        f"EXPORT TO {engine.engine_path(readback)} MEMO TEXT",
    ], staging, "load")
    try:
        t.require("DDL CREATE DBF: OK", "DDL CREATE")
        t.require("IMPORT: OK", "IMPORTSQL FILE")
        t.require("Exported ", "EXPORT ... MEMO TEXT")
    except EngineError as exc:
        raise ConvertError(f"{exc}\nNothing was published; staging kept at {staging}")

    # 3. verify with the oracle (F-i).
    rows, problems = _verify(staged_src, readback, fields)
    if problems:
        raise ConvertError("the staged table does not match the source:\n  "
                           + "\n  ".join(problems)
                           + f"\nNothing was published; staging kept at {staging}")

    # 4. publish: the table's files move into dest.
    if clash:
        replaced = staging / "replaced"
        replaced.mkdir()
        for p in clash:
            shutil.move(str(p), str(replaced / p.name))
    built = [p for p in staging.iterdir()
             if p.is_file() and p.name.lower().startswith(table.lower() + ".")
             and not p.name.lower().endswith(".schema.json")]
    for p in built:
        shutil.move(str(p), str(dest / p.name))
    result = Result(table, dest / f"{table}.dbf", rows, fields, src_hash, staging)

    # 5. catalog rows (FMTMAP, FMTSRC). The table is already valid here; a
    #    catalog failure is reported, and the staging folder kept.
    try:
        _record_catalog(dest, staging, table, headers, fields, source, src_hash, rows)
    except (ConvertError, EngineError) as exc:
        result.notes.append(f"published, but the FMTMAP/FMTSRC rows were not written: {exc}")
        return result

    if not keep_staging:
        _drop_staging(staging)
    return result


def _ensure_catalog(dest: Path, staging: Path, name: str) -> Path:
    dbf = dest / f"{name}.dbf"
    if not any(p.name.lower() == f"{name.lower()}.dbf" for p in dest.iterdir()):
        t = engine.run([f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM "
                        f"{engine.engine_path(SCHEMA_DIR / f'{name}.schema.json')}"],
                       staging, f"create_{name.lower()}")
        try:
            t.require("DDL CREATE DBF: OK", f"DDL CREATE {name}")
        except EngineError as exc:
            raise ConvertError(str(exc))
    return dbf


def _record_catalog(dest: Path, staging: Path, table: str, headers: list[str],
                    fields: list[Field], source: Path, src_hash: str, rows: int) -> None:
    now = _dt.datetime.now().strftime("%Y-%m-%dT%H:%M:%S")
    map_dbf = _ensure_catalog(dest, staging, "FMTMAP")
    src_dbf = _ensure_catalog(dest, staging, "FMTSRC")
    map_csv, src_csv = staging / "fmtmap_rows.csv", staging / "fmtsrc_rows.csv"
    with map_csv.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["TABLENAME", "FIELDNAME", "FIELDTYPE", "SRCORDER", "SRCNAME",
                    "FORMAT", "SRCHASH", "MAPPED"])
        for i, (h, fd) in enumerate(zip(headers, fields), start=1):
            w.writerow([table, fd.name, fd.type, i, h, "csv", src_hash, now])
    with src_csv.open("w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["SRCHASH", "FORMAT", "SRCFILE", "SRCBYTES", "TABLENAME", "ROWS", "LOADED"])
        w.writerow([src_hash, "csv", str(source), source.stat().st_size, table, rows, now])
    t = engine.run([
        f"USE {engine.engine_path(map_dbf)}",
        f"IMPORT {engine.engine_path(map_csv)}",
        f"USE {engine.engine_path(src_dbf)}",
        f"IMPORT {engine.engine_path(src_csv)}",
    ], staging, "catalog")
    imported = re.findall(r"Imported (\d+) records", t.text)
    if imported != [str(len(fields)), "1"]:
        raise ConvertError(f"catalog IMPORT reported {imported}; expected "
                           f"[{len(fields)}, 1]\n{t.tail()}")


# --------------------------------------------------------------- CSV out

def _original_names(dbf: Path, staging: Path, table: str) -> list[str] | None:
    map_dbf = next((p for p in dbf.parent.iterdir()
                    if p.name.lower() == "fmtmap.dbf"), None)
    if map_dbf is None:
        return None
    out = staging / "fmtmap.csv"
    t = engine.run([f"USE {engine.engine_path(map_dbf)}",
                    f"EXPORT TO {engine.engine_path(out)} MEMO TEXT"], staging, "fmtmap")
    t.require("Exported ", "EXPORT FMTMAP")
    rows = _oracle_rows(out)
    if not rows:
        return None
    col = {name: i for i, name in enumerate(rows[0])}
    mine = [r for r in rows[1:] if r[col["TABLENAME"]].strip().upper() == table.upper()]
    if not mine:
        return None
    latest = max(r[col["MAPPED"]] for r in mine)
    mine = sorted((r for r in mine if r[col["MAPPED"]] == latest),
                  key=lambda r: int(r[col["SRCORDER"]]))
    return [r[col["SRCNAME"]] for r in mine]


def csv_out(dbf: Path, out: Path, original_names: bool = False,
            keep_staging: bool = False) -> int:
    dbf, out = Path(dbf).resolve(), Path(out).resolve()
    if not dbf.is_file():
        raise ConvertError(f"table not found: {dbf}")
    out.parent.mkdir(parents=True, exist_ok=True)
    staging = _new_staging(out.parent / ".xfmt_staging", f"out_{dbf.stem}_{_stamp()}_")
    tmp = staging / "export.csv"
    t = engine.run([f"USE {engine.engine_path(dbf)}",
                    f"EXPORT TO {engine.engine_path(tmp)} MEMO TEXT"], staging, "export")
    m = re.search(r"Exported (\d+) records", t.text)
    if not m or not tmp.is_file():
        refusal = next((ln for ln in t.text.splitlines() if "refused" in ln), t.tail(5))
        raise ConvertError(f"EXPORT ... MEMO TEXT refused: {refusal.strip()}\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    rows = int(m.group(1))

    if original_names:
        names = _original_names(dbf, staging, dbf.stem)
        if names is None:
            raise ConvertError(f"no FMTMAP rows for {dbf.stem} beside {dbf}; "
                               f"export without --original-names. Staging kept at {staging}")
        data = tmp.read_bytes()
        nl = data.find(b"\n")                       # field names hold no line break
        engine_header = data[:nl].decode("utf-8").split(",")
        if len(engine_header) != len(names):
            raise ConvertError(f"FMTMAP lists {len(names)} names, the table has "
                               f"{len(engine_header)} fields")
        with (staging / "header.csv").open("w", encoding="utf-8", newline="") as f:
            csv.writer(f, lineterminator="\n").writerow(names)
        tmp.write_bytes((staging / "header.csv").read_bytes() + data[nl + 1:])

    shutil.move(str(tmp), str(out))
    if not keep_staging:
        _drop_staging(staging)
    return rows
