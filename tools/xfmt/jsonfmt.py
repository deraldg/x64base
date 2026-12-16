# @dottalk.file v1
# subsystem: tools
# layer: tool
# owns: JSON / NDJSON in and out for x64 tables through engine commands, with publish-after-verify
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt json-in | json-out
# invoked_by: manual; tools/xfmt/test_xfmt_json.py
"""JSON / NDJSON <-> x64 table, milestone M2 of the data formats lane (AIF-206).

THE ENGINE DOES THE WORK (owner card "Engine EXPORT/IMPORT JSON",
2026-12-16 PT). The same shape as csvfmt, with the engine's JSON commands:

    profile + schema   IMPORTSQL SCHEMA <src> FORMAT JSON|NDJSON  (or --schema)
    create + load      DDL CREATE DBF X64 <stage>/<T>.dbf FROM <schema.json>
                           SEED JSON|NDJSON <src> EMIT SIDECARS
    read back          EXPORT TO <file> NDJSON   (block reads, memo text)

Python adds only: the schema's "source_name" per field (the source key) and
"nullable": true for a key that is ever null; build in staging and publish
after verify (F-i); the oracle (Python's json module, decimals kept as
Decimal) and the JSON equivalence rule (README.md); and, for json-out
--original-names, putting the source keys back from <T>.ddl.json.
"""
from __future__ import annotations

import json
import re
import shutil
from decimal import Decimal
from pathlib import Path

from . import engine
from .csvfmt import (FIELD_NAME_MAX, MISMATCH_LIMIT, ConvertError, Field, Result,
                     _check_table_name, _drop_staging, _existing, _fields_from_schema_doc,
                     _generated_schema, _new_staging, _parse_schema_report, _sha256, _stamp,
                     _write_schema)
from .engine import EngineError

_ISO_DATE = re.compile(r"^(\d{4})-(\d{2})-(\d{2})$")
_MISSING = object()


def _norm(name: str) -> str:
    """A key normalized the way the engine normalizes a header."""
    return "".join(c if c.isalnum() else "_" for c in name.upper())


def _fmt(path: Path, given: str | None) -> str:
    if given:
        return given.upper()
    return "NDJSON" if path.suffix.lower() in (".ndjson", ".jsonl") else "JSON"


def _oracle_records(path: Path, fmt: str) -> list[dict]:
    """Parse with Python's json module (the independent check). Numbers are
    kept as Decimal so 12.50 is compared as a number, not a float."""
    text = path.read_text(encoding="utf-8-sig")
    load = lambda s: json.loads(s, parse_float=Decimal, parse_int=Decimal)  # noqa: E731
    if fmt == "NDJSON":
        recs = [load(ln) for ln in text.splitlines() if ln.strip()]
    else:
        recs = load(text)
        if not isinstance(recs, list):
            raise ConvertError("FORMAT JSON expects one array of objects")
    for r in recs:
        if not isinstance(r, dict):
            raise ConvertError("every record must be a JSON object")
    return recs


# ------------------------------------------------ the JSON equivalence rule

def _same(ftype: str, src, out) -> bool:
    """True when the read-back value `out` (from EXPORT NDJSON) is the source
    value `src` under the written JSON equivalence rule (README.md)."""
    if src is None or out is None:                  # rule 1: null is NULL
        return src is None and out is None
    if ftype in ("C", "V", "M"):                    # rule 2/3: text
        s = "" if src is _MISSING else src
        o = "" if out is _MISSING else out
        if not isinstance(s, str) or not isinstance(o, str):
            return False
        s = s.replace("\r\n", "\n")
        return s == o if ftype == "M" else s.rstrip(" ") == o
    if src is _MISSING or out is _MISSING:          # rule 4: blank stays blank
        return src is _MISSING and out is _MISSING
    if ftype in ("N", "F", "I", "B", "Y"):          # rule 5: numbers by value
        return isinstance(src, Decimal) and isinstance(out, Decimal) and src == out
    if ftype == "L":                                # rule 6: booleans
        return isinstance(src, bool) and src is out
    if ftype == "D":                                # rule 7: ISO date
        return isinstance(src, str) and bool(_ISO_DATE.match(src)) and src == out
    return src == out


def _verify(src_recs: list[dict], out_recs: list[dict], fields: list[Field]) -> list[str]:
    problems: list[str] = []
    if len(src_recs) != len(out_recs):
        return [f"record count: source {len(src_recs)}, table {len(out_recs)}"]
    by_norm = {_norm(f.source_name or f.name): f for f in fields}
    for r, (s, o) in enumerate(zip(src_recs, out_recs), start=1):
        for key in s:
            if _norm(key) not in by_norm:
                problems.append(f"record {r}: source key {key!r} has no field")
        for f in fields:
            sv = next((v for k, v in s.items() if _norm(k) == _norm(f.source_name or f.name)), _MISSING)
            ov = o.get(f.name, _MISSING)
            if not _same(f.type, sv, ov):
                problems.append(f"record {r}, field {f.name} ({f.type}): source {str(sv)[:40]!r} "
                                f"read back {str(ov)[:40]!r}")
        if len(problems) >= MISMATCH_LIMIT:
            problems.append("(stopped after the first mismatches)")
            break
    return problems


# --------------------------------------------------------------- JSON in

def json_in(source: Path, table: str, dest: Path, schema: Path | None = None,
            fmt: str | None = None, overwrite: bool = False,
            keep_staging: bool = False) -> Result:
    source, dest = Path(source).resolve(), Path(dest).resolve()
    fmt = _fmt(source, fmt)
    if fmt not in ("JSON", "NDJSON"):
        raise ConvertError(f"format must be JSON or NDJSON, not {fmt}")
    _check_table_name(table)
    if not source.is_file():
        raise ConvertError(f"source not found: {source}")
    dest.mkdir(parents=True, exist_ok=True)
    clash = _existing(dest, table)
    if clash and not overwrite:
        raise ConvertError(f"{table} already exists in {dest} ({', '.join(p.name for p in clash)}); "
                           "pass --overwrite to replace it")

    staging = _new_staging(dest / ".xfmt_staging", f"{table}_{_stamp()}_")
    staged_src = staging / f"source.{fmt.lower()}"
    shutil.copy2(source, staged_src)
    src_hash = _sha256(staged_src)
    src_recs = _oracle_records(staged_src, fmt)
    if not src_recs:
        raise ConvertError("the source has no records")
    keys: list[str] = []
    nullable: set[str] = set()
    for rec in src_recs:
        for k, v in rec.items():
            if k not in keys:
                keys.append(k)
            if v is None:
                nullable.add(_norm(k))

    # 1. schema: the engine's profile (columns = keys in first-seen order), or
    #    the caller's. Each field gets source_name = its key; a key that is
    #    ever null makes the field nullable (JSON null is NULL).
    if schema is None:
        t = engine.run([f"IMPORTSQL SCHEMA {engine.engine_path(staged_src)} FORMAT {fmt}"],
                       staging, "schema")
        fields = _parse_schema_report(t.text)
        if len(fields) != len(keys):
            raise ConvertError(f"the schema has {len(fields)} fields and the source {len(keys)} keys")
        for f, k in zip(fields, keys):
            f.source_name = k
        doc = _generated_schema(table, fields)
        for entry in doc["fields"]:
            if _norm(entry["source_name"]) in nullable:
                entry["nullable"] = True
    else:
        doc = json.loads(Path(schema).read_text(encoding="utf-8"))
        by_norm = {_norm(k): k for k in keys}
        for entry in doc.get("fields", []):
            given = entry.get("source_name")
            key = by_norm.get(_norm(given)) if given else by_norm.get(_norm(entry["name"]))
            if given is not None and key != given:
                raise ConvertError(f"schema field {entry.get('name')} has source_name {given!r}, "
                                   "which is not a key of the source")
            if key is not None:
                entry["source_name"] = key
        fields = _fields_from_schema_doc(doc)
    for f in fields:
        if len(f.name.encode("utf-8")) > FIELD_NAME_MAX:
            raise ConvertError(f"field name over {FIELD_NAME_MAX} bytes: {f.name[:40]}...")
    schema_path = staging / f"{table}.schema.json"
    _write_schema(schema_path, doc)

    # 2. create + load (DDL SEED), read back (EXPORT NDJSON).
    seed_src = source if " " not in str(source) else staged_src
    dbf = staging / f"{table}.dbf"
    readback = staging / "readback.ndjson"
    t = engine.run([
        f"DDL CREATE DBF X64 {engine.engine_path(dbf)} FROM {engine.engine_path(schema_path)} "
        f"SEED {fmt} {engine.engine_path(seed_src)} EMIT SIDECARS",
        f"USE {engine.engine_path(dbf)}",
        f"EXPORT TO {engine.engine_path(readback)} NDJSON",
    ], staging, "load")
    try:
        t.require("DDL CREATE DBF: OK", f"DDL CREATE ... SEED {fmt}")
        t.require("Rows imported:", f"DDL SEED {fmt} (IMPORTSQL FILE)")
        t.require("Exported ", "EXPORT ... NDJSON")
    except EngineError as exc:
        raise ConvertError(f"{exc}\nNothing was published; staging kept at {staging}")
    m = re.search(r"source_sha256 = ([0-9a-f]{64})", t.text)
    if not m or m.group(1) != src_hash:
        raise ConvertError(f"the engine recorded source SHA-256 {m.group(1) if m else 'none'}, "
                           f"the file checked here is {src_hash}\nNothing was published; "
                           f"staging kept at {staging}")

    # 3. verify with the oracle (F-i).
    problems = _verify(src_recs, _oracle_records(readback, "NDJSON"), fields)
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
    result = Result(table, dest / f"{table}.dbf", len(src_recs), fields, src_hash, staging)
    if not keep_staging:
        _drop_staging(staging)
    return result


# -------------------------------------------------------------- JSON out

def _dump_value(v) -> str:
    if v is None:
        return "null"
    if v is True:
        return "true"
    if v is False:
        return "false"
    if isinstance(v, Decimal):
        return str(v)                                 # the engine's own number text
    return json.dumps(v, ensure_ascii=False)


def json_out(dbf: Path, out: Path, fmt: str | None = None, original_names: bool = False,
             keep_staging: bool = False) -> int:
    dbf, out = Path(dbf).resolve(), Path(out).resolve()
    fmt = _fmt(out, fmt)
    if not dbf.is_file():
        raise ConvertError(f"table not found: {dbf}")
    out.parent.mkdir(parents=True, exist_ok=True)
    staging = _new_staging(out.parent / ".xfmt_staging", f"out_{dbf.stem}_{_stamp()}_")
    tmp = staging / f"export.{fmt.lower()}"
    t = engine.run([f"USE {engine.engine_path(dbf)}",
                    f"EXPORT TO {engine.engine_path(tmp)} {fmt}"], staging, "export")
    m = re.search(r"Exported (\d+) records", t.text)
    if not m or not tmp.is_file():
        refusal = next((ln for ln in t.text.splitlines() if "refused" in ln), t.tail(5))
        raise ConvertError(f"EXPORT ... {fmt} refused: {refusal.strip()}\n"
                           f"Nothing was written to {out}; staging kept at {staging}")
    rows = int(m.group(1))

    if original_names:
        side = next((p for p in dbf.parent.iterdir()
                     if p.name.lower() == f"{dbf.stem.lower()}.ddl.json"), None)
        doc = json.loads(side.read_text(encoding="utf-8")) if side else {}
        rename = {f["name"]: f.get("source_name") for f in doc.get("fields", [])}
        if not rename or not all(rename.values()):
            raise ConvertError(f"no {dbf.stem}.ddl.json with a source_name for every field "
                               f"beside {dbf}; export without --original-names. "
                               f"Staging kept at {staging}")
        recs = _oracle_records(tmp, fmt)
        lines = ["{" + ",".join(json.dumps(rename.get(k, k), ensure_ascii=False) + ":" +
                                _dump_value(v) for k, v in r.items()) + "}" for r in recs]
        text = ("\n".join(lines) + "\n") if fmt == "NDJSON" else \
            ("[\n" + ",\n".join(lines) + ("\n" if lines else "") + "]\n")
        tmp.write_text(text, encoding="utf-8", newline="\n")

    shutil.move(str(tmp), str(out))
    if not keep_staging:
        _drop_staging(staging)
    return rows
