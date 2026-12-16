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
support", then "ddl" and "why are you not dogfooding our own system").
Every table operation is an engine command, and the load is the engine's own
DDL:

    profile + schema   IMPORTSQL SCHEMA <src> DELIM COMMA   (or --schema FILE)
    create + load      DDL CREATE DBF X64 <stage>/<T>.dbf FROM <schema.json>
                           SEED CSV <src> EMIT SIDECARS
    read back          EXPORT TO <file> MEMO TEXT  (block reads, RowSource)

The schema is schema_json_v1, and each field carries "source_name", the
column's header in the source file. EMIT SIDECARS writes <T>.ddl.json (the
fields with their source_name), <T>.load.json (the source's SHA-256 and byte
count, rows written) and <T>.schema.copy.json beside the table. Those sidecars
are the record of where a table came from; csv-out --original-names reads the
headers back from <T>.ddl.json. (Until 2026-12-16 this module kept the same
facts in two x64 tables of its own, FMTMAP and FMTSRC; DDL already had the
place for them, so they were retired.)

What this module adds is only what the engine does not do (rulings F-a, F-d,
F-i):

  * BUILD IN STAGING, PUBLISH AFTER VERIFY (F-i). The table is built in
    <dest>/.xfmt_staging/<T>_<stamp>_*/. It is moved into <dest> only after
    the engine's own EXPORT ... MEMO TEXT of the staged table matches the
    source, cell by cell, under the written CSV equivalence rule (README.md),
    and the SHA-256 the engine recorded matches the file this module checked.
    A failed run publishes nothing and leaves the staging folder for
    inspection.
  * THE ORACLE. The source and the read-back file are compared with Python's
    csv module: an independent reader, used only to CHECK, never to load.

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
    source_name: str = ""

    def schema_entry(self) -> dict:
        e = {"name": self.name, "type": self.type}
        if self.type in ("C", "N", "F"):
            e["length"] = self.length
        if self.type in ("N", "F"):
            e["decimals"] = self.decimals
        if self.source_name:
            e["source_name"] = self.source_name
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


def _fields_from_schema_doc(doc: dict) -> list[Field]:
    return [Field(f["name"], f["type"].upper(), int(f.get("length", 0)),
                  int(f.get("decimals", 0)), str(f.get("source_name", "")))
            for f in doc["fields"]]


def _generated_schema(table: str, fields: list[Field]) -> dict:
    return {
        "version": "1.0", "name": table, "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [f.schema_entry() for f in fields],
    }


def _write_schema(path: Path, doc: dict) -> None:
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
    #    Every field gets "source_name" = its header in the source (the
    #    caller's schema may already carry it; then it must match).
    if schema is None:
        t = engine.run([f"IMPORTSQL SCHEMA {engine.engine_path(staged_src)} DELIM COMMA"],
                       staging, "schema")
        fields = _parse_schema_report(t.text)
        if len(fields) != len(headers):
            raise ConvertError(f"the schema has {len(fields)} fields and the source "
                               f"{len(headers)} columns")
        for f, h in zip(fields, headers):
            f.source_name = h
        doc = _generated_schema(table, fields)
    else:
        doc = json.loads(Path(schema).read_text(encoding="utf-8"))
        if len(doc.get("fields", [])) != len(headers):
            raise ConvertError(f"the schema has {len(doc.get('fields', []))} fields and the "
                               f"source {len(headers)} columns")
        for f, h in zip(doc["fields"], headers):
            given = f.get("source_name")
            if given is not None and given != h:
                raise ConvertError(f"schema field {f.get('name')} has source_name {given!r} "
                                   f"but the source column is {h!r}")
            f["source_name"] = h
        fields = _fields_from_schema_doc(doc)
    for f in fields:
        if len(f.name.encode("utf-8")) > FIELD_NAME_MAX:
            raise ConvertError(f"field name over {FIELD_NAME_MAX} bytes: {f.name[:40]}...")
    schema_path = staging / f"{table}.schema.json"
    _write_schema(schema_path, doc)

    # 2. create and load in one engine command (DDL SEED CSV, which runs
    #    IMPORTSQL FILE and writes the sidecars), then read back. SEED CSV
    #    reads the caller's own file, so <T>.load.json names it; a path with
    #    a space (which IMPORTSQL FILE cannot read) falls back to the staged
    #    copy. Either way the engine's SHA-256 must equal the staged copy's.
    seed_src = source if " " not in str(source) else staged_src
    dbf = staging / f"{table}.dbf"
    readback = staging / "readback.csv"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM {engine.engine_path(schema_path)} "
        f"SEED CSV {engine.engine_path(seed_src)} EMIT SIDECARS",
        f"USE {engine.engine_path(dbf)}",
        f"EXPORT TO {engine.engine_path(readback)} MEMO TEXT",
    ], staging, "load")
    try:
        t.require("DDL CREATE DBF: OK", "DDL CREATE ... SEED CSV")
        t.require("Rows imported:", "DDL SEED CSV (IMPORTSQL FILE)")
        t.require("Exported ", "EXPORT ... MEMO TEXT")
    except EngineError as exc:
        raise ConvertError(f"{exc}\nNothing was published; staging kept at {staging}")
    m = re.search(r"source_sha256 = ([0-9a-f]{64})", t.text)
    if not m or m.group(1) != src_hash:
        raise ConvertError(f"the engine recorded source SHA-256 {m.group(1) if m else 'none'}, "
                           f"the file checked here is {src_hash} (the source changed during the "
                           f"run?)\nNothing was published; staging kept at {staging}")

    # 3. verify with the oracle (F-i).
    rows, problems = _verify(staged_src, readback, fields)
    if problems:
        raise ConvertError("the staged table does not match the source:\n  "
                           + "\n  ".join(problems)
                           + f"\nNothing was published; staging kept at {staging}")

    # 4. publish: the table's files and its DDL sidecars move into dest. The
    #    schema written for the run stays in staging; <T>.schema.copy.json is
    #    the engine's copy of it.
    if clash:
        replaced = staging / "replaced"
        replaced.mkdir()
        for p in clash:
            shutil.move(str(p), str(replaced / p.name))
    built = [p for p in staging.iterdir()
             if p.is_file() and p.name.lower().startswith(table.lower() + ".")
             and p.name.lower() != f"{table.lower()}.schema.json"]
    for p in built:
        shutil.move(str(p), str(dest / p.name))
    result = Result(table, dest / f"{table}.dbf", rows, fields, src_hash, staging)
    if not keep_staging:
        _drop_staging(staging)
    return result


# --------------------------------------------------------------- CSV out

def _original_names(dbf: Path) -> list[str] | None:
    """The source headers DDL recorded for this table: <T>.ddl.json fields[]
    source_name, in field order. None when there is no such sidecar or a field
    has no source_name."""
    want = f"{dbf.stem.lower()}.ddl.json"
    side = next((p for p in dbf.parent.iterdir() if p.name.lower() == want), None)
    if side is None:
        return None
    doc = json.loads(side.read_text(encoding="utf-8"))
    names = [f.get("source_name") for f in doc.get("fields", [])]
    if not names or any(not n for n in names):
        return None
    return names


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
        names = _original_names(dbf)
        if names is None:
            raise ConvertError(f"no {dbf.stem}.ddl.json with a source_name for every field "
                               f"beside {dbf}; export without --original-names. "
                               f"Staging kept at {staging}")
        data = tmp.read_bytes()
        nl = data.find(b"\n")                       # field names hold no line break
        engine_header = data[:nl].decode("utf-8").split(",")
        if len(engine_header) != len(names):
            raise ConvertError(f"{dbf.stem}.ddl.json lists {len(names)} names, the table has "
                               f"{len(engine_header)} fields")
        with (staging / "header.csv").open("w", encoding="utf-8", newline="") as f:
            csv.writer(f, lineterminator="\n").writerow(names)
        tmp.write_bytes((staging / "header.csv").read_bytes() + data[nl + 1:])

    shutil.move(str(tmp), str(out))
    if not keep_staging:
        _drop_staging(staging)
    return rows
