#!/usr/bin/env python3
"""Read Microsoft's Northwind install script and write the x64base schema and seed files.

The one input is source/instnwnd.sql, Microsoft's own file, byte for byte (MIT; see
LICENSE.md). SQL Server runs that file as it is. Every other engine needs it translated,
and this module holds the two translations, kept apart on purpose:

  parse()          reads the T-SQL into Python values. It feeds the schemas and the
                   CSV seed files that DDL CREATE and IMPORTSQL load into x64base.
  load_sqlite()    gives the INSERT statements to SQLite nearly as written, so SQLite's own
                   parser reads the values, not ours. scripts/northwind_verify.py compares
                   the two readings, so a mistake in parse() cannot hide.

Type mapping (declared type, never inference): see X64_TYPE. The two image columns
(Categories.Picture, Employees.Photo) are left out of every engine but SQL Server.

  python scripts/northwind_source.py            write schemas, feeds, contract, build script
  python scripts/northwind_source.py --check    exit 1 if any of them is out of date
"""
from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import io
import json
import re
import sys
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
SOURCE = BUNDLE / "source" / "instnwnd.sql"
SOURCE_SHA256 = "3cc62b3fca6d244a47dbde698b809331e4f85988a0685b2b370717d431e94871"
SOURCE_URL = ("https://github.com/microsoft/sql-server-samples/blob/master/"
              "samples/databases/northwind-pubs/instnwnd.sql")
NULL_TOKEN = r"\N"

# The one table whose name has a space. x64base opens a table by its file name.
X64_NAME = {"Order Details": "OrderDetails"}


def x64_name(table: str) -> str:
    return X64_NAME.get(table, table)


def x64_type(declared: str) -> dict | None:
    """x64 field type for a T-SQL declared type; None for a column that is left out."""
    m = re.match(r"n(?:var)?char \((\d+)\)$", declared)
    if m:
        return {"type": "C", "length": int(m.group(1))}
    return {
        "int": {"type": "I"},
        "smallint": {"type": "I"},
        "bit": {"type": "L"},
        "money": {"type": "N", "length": 20, "decimals": 4},
        "real": {"type": "B", "length": 8, "decimals": 2},
        "datetime": {"type": "T"},
        "ntext": {"type": "M"},
        "image": None,
    }[declared]


def source_text() -> str:
    raw = SOURCE.read_bytes()
    got = hashlib.sha256(raw).hexdigest()
    if got != SOURCE_SHA256:
        raise SystemExit(f"{SOURCE.name} is not Microsoft's file: sha256 {got}, expected {SOURCE_SHA256}")
    return raw.decode("utf-8-sig")


# --- the T-SQL reader -------------------------------------------------------

_VALUE = re.compile(r"\s*(?:N?'((?:[^']|'')*)'|(NULL)\b|0x([0-9A-Fa-f]*)|(-?\d+(?:\.\d+)?))\s*(,|\))")
_INSERT = re.compile(r'(?im)^insert\s+(?:into\s+)?("[^"]+"|\w+)\s*(\([^)]*\))?\s*values\s*\(')


def _unquote(name: str) -> str:
    return name.strip().strip('"[]')


def _tables(sql: str) -> dict[str, dict]:
    tables: dict[str, dict] = {}
    for m in re.finditer(r'(?im)^CREATE TABLE\s+(?:\[dbo\]\.)?("[^"]+"|\[[^\]]+\])\s*\((.*?)^\)',
                         sql, re.S | re.M):
        name, body = _unquote(m.group(1)), m.group(2)
        cols = []
        for c in re.finditer(r'(?m)^\s*\(?\s*("\w+"|\[\w+\])\s+("\w+"|\[\w+\]|\w+)\s*(\(\d+\))?'
                             r'\s*(?:IDENTITY \(1, 1\))?\s*(NOT NULL|NULL)', body):
            base = _unquote(c.group(2)).lower()
            cols.append({"name": _unquote(c.group(1)), "declared": base + (f" {c.group(3)}" if c.group(3) else ""),
                         "notnull": c.group(4) == "NOT NULL"})
        tables[name] = {"columns": cols, "primary_key": _key(body), "foreign_keys": _fks(body), "rows": []}
    # The five tables Microsoft added later get their keys from ALTER TABLE.
    for m in re.finditer(r"(?ims)^ALTER TABLE (\w+)\s+ADD CONSTRAINT(.*?)^GO", sql):
        tables[m.group(1)]["primary_key"] += _key(m.group(2))
        tables[m.group(1)]["foreign_keys"] += _fks(m.group(2))
    return tables


def _names(block: str) -> list[str]:
    return [a or b for a, b in re.findall(r'"([^"]+)"|\[([^\]]+)\]', block)]


def _key(block: str) -> list[str]:
    m = re.search(r"PRIMARY KEY\s+(?:NON)?CLUSTERED\s*\((.*?)\)", block, re.S | re.I)
    return _names(m.group(1)) if m else []


def _fks(block: str) -> list[dict]:
    out = []
    for m in re.finditer(r'FOREIGN KEY\s*\((.*?)\)\s*REFERENCES\s+(?:"dbo"|\[dbo\])\.("[^"]+"|\[[^\]]+\])\s*\((.*?)\)',
                         block, re.S | re.I):
        out.append({"from": _names(m.group(1)), "parent": _unquote(m.group(2)), "to": _names(m.group(3))})
    return out


def parse() -> dict[str, dict]:
    """{table: {columns, primary_key, foreign_keys, rows}}; row values are str, bytes or None."""
    sql = source_text()
    tables = _tables(sql)
    for m in _INSERT.finditer(sql):
        t = tables[_unquote(m.group(1))]
        names = re.findall(r'"(\w+)"', m.group(2) or "") or [c["name"] for c in t["columns"]]
        values, pos = [], m.end()
        while True:
            v = _VALUE.match(sql, pos)
            if not v:
                raise SystemExit(f"cannot read a value at offset {pos}: {sql[pos:pos + 60]!r}")
            text, null, hexa, num, end = v.groups()
            values.append(None if null else bytes.fromhex(hexa) if hexa is not None
                          else text.replace("''", "'") if text is not None else num)
            pos = v.end()
            if end == ")":
                break
        if len(values) != len(names):
            raise SystemExit(f"{m.group(1)}: {len(values)} values for {len(names)} columns")
        row = dict(zip(names, values))
        t["rows"].append([row.get(c["name"]) for c in t["columns"]])
    return tables


def iso(mdy: str) -> str:
    """'7/4/1996' (the script says SET DATEFORMAT mdy) -> '1996-07-04 00:00:00'."""
    return dt.datetime.strptime(mdy, "%m/%d/%Y").strftime("%Y-%m-%d 00:00:00")


# --- the other engines -------------------------------------------------------

def create_sql(table: str, info: dict) -> str:
    """CREATE TABLE for DuckDB and PostgreSQL: Microsoft's types, in their spelling."""
    spell = {"money": "DECIMAL(19,4)", "datetime": "TIMESTAMP", "ntext": "TEXT", "bit": "SMALLINT"}
    cols = [f'"{c["name"]}" ' + spell.get(c["declared"], c["declared"].lstrip("n").replace(" ", "")) +
            (" NOT NULL" if c["notnull"] else "") for c in info["columns"] if x64_type(c["declared"])]
    return f'CREATE TABLE "{table}" (' + ", ".join(cols) + ")"


def load_sqlite(conn) -> None:
    """Run Microsoft's INSERT statements in SQLite, changing only the spelling SQLite lacks:
    INSERT -> INSERT INTO, N'text' -> 'text', 0xHEX -> X'HEX'. Then: dates to ISO text,
    and the image columns dropped, as in the other engines."""
    sql = source_text()
    tables = _tables(sql)
    for name, info in tables.items():
        cols = ", ".join(f'"{c["name"]}"' + (" REAL" if c["declared"] in ("money", "real") else
                                             " INTEGER" if c["declared"] in ("int", "smallint", "bit") else " TEXT")
                         for c in info["columns"])
        conn.execute(f'CREATE TABLE "{name}" ({cols})')
    starts = [m.start() for m in _INSERT.finditer(sql)]
    for i, start in enumerate(starts):
        chunk = sql[start:starts[i + 1] if i + 1 < len(starts) else len(sql)]
        chunk = re.split(r"(?im)^\s*go\s*$", chunk)[0].strip()
        chunk = re.sub(r"(?i)^insert\s+(?!into)", "INSERT INTO ", chunk)
        chunk = re.sub(r"([(,\s])N'", r"\1'", chunk)
        chunk = re.sub(r"0x([0-9A-Fa-f]+)", r"X'\1'", chunk)
        conn.execute(chunk)
    for name, info in tables.items():
        for c in info["columns"]:
            col = f'"{c["name"]}"'
            if c["declared"] == "datetime":
                conn.create_function("mdy_iso", 1, lambda v: None if v is None else iso(v))
                conn.execute(f'UPDATE "{name}" SET {col} = mdy_iso({col})')
            elif c["declared"] == "image":
                conn.execute(f'ALTER TABLE "{name}" DROP COLUMN {col}')
    conn.commit()


# --- the generated files ----------------------------------------------------

def feed_cell(v, declared: str) -> str:
    if v is None:
        return NULL_TOKEN
    if declared == "datetime":
        return iso(v)
    if v == NULL_TOKEN:
        raise SystemExit(f"value is the NULL token itself: {v!r}")
    return v


def csv_text(rows: list[list[str]]) -> str:
    out = io.StringIO()
    csv.writer(out, lineterminator="\n").writerows(rows)      # quoted: addresses hold line breaks
    return out.getvalue()


def schema_doc(table: str, info: dict) -> dict:
    fields = []
    for c in info["columns"]:
        t = x64_type(c["declared"])
        if t is None:
            continue
        f = {"name": c["name"], **t, "required": c["notnull"]}
        if not c["notnull"]:
            f["nullable"] = True
        fields.append(f)
    notnull = {c["name"]: c["notnull"] for c in info["columns"]}
    name = x64_name(table)
    return {
        "version": "1.0", "name": name, "table": name, "encoding": "UTF-8",
        "date_policy": "ISO", "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
        "fields": fields,
        "relations": [
            {"name": f"fk_{name}_{i}", "parent_table": x64_name(fk["parent"]), "child_table": name,
             "cardinality": "N:1", "enforce": "SOFT",
             "nullable_fk": "DISALLOW" if all(notnull[c] for c in fk["from"]) else "ALLOW",
             "on": [{"parent": p, "child": c} for p, c in zip(fk["to"], fk["from"])]}
            for i, fk in enumerate(info["foreign_keys"])],
        "x-northwind": {"source_table": table, "primary_key": info["primary_key"],
                        "left_out": [c["name"] for c in info["columns"] if x64_type(c["declared"]) is None]},
    }


def build_script(tables: dict[str, dict]) -> str:
    L = ["* northwind_build.dts -- generated by scripts/northwind_source.py; source/instnwnd.sql is authoritative.",
         "* Run from the data root:  DOTSCRIPT systems/northwind/scripts/northwind_build.dts",
         "SET TALK ON", "SET PATH DBF systems/northwind/dbf", "SET PATH INDEXES systems/northwind/indexes",
         "SET PATH LMDB systems/northwind/lmdb",
         "* DDL CREATE writes a relative output under the TMP slot, so TMP points at dbf/ for the build.",
         "SET PATH TMP systems/northwind/dbf", "ECHO NORTHWIND BUILD BEGIN"]
    for table, info in tables.items():
        t, pk = x64_name(table), info["primary_key"]
        tags = list(dict.fromkeys(pk + [c for fk in info["foreign_keys"] for c in fk["from"]]))
        L += [f"ECHO NORTHWIND TABLE {t} EXPECT_ROWS {len(info['rows'])} TAGS {','.join(tags)}",
              f"DDL CREATE DBF X64 {t}.dbf FROM systems/northwind/schemas/{t}.schema.json OVERWRITE EMIT SIDECARS",
              f"USE {t}"]
        if info["rows"]:
            L.append(f"IMPORTSQL FILE systems/northwind/feed/{t}.csv TO {t} DELIM COMMA NULL AS {NULL_TOKEN}")
        L.append("COUNT")
        # Whole-number keys are stamped after the load. A text key (CustomerID, TerritoryID,
        # CustomerTypeID) carries meaning, and APPEND would mint a number into it, so it stays
        # an indexed data column. x64 has no multi-field key yet (DQ-0149).
        if len(pk) == 1 and next(c for c in info["columns"] if c["name"] == pk[0])["declared"] == "int":
            L += [f"SET UNIQUE FIELD {pk[0]} PRIMARY", f"VALIDATE UNIQUE FIELD {pk[0]}"]
        L += ["CDX CREATE"] + [f"CDX ADDTAG {g}" for g in tags] + ["BUILDLMDB YES", "USE"]
    return "\n".join(L + ["SET PATH TMP tmp", "ECHO NORTHWIND BUILD END"]) + "\n"


def open_script(tables: dict[str, dict]) -> str:
    L = ["* northwind_open.dts -- generated by scripts/northwind_source.py; opens all 13 tables with their indexes.",
         "* Run from the data root:  DOTSCRIPT systems/northwind/scripts/northwind_open.dts",
         "* On a fresh clone run systems/northwind/scripts/northwind_lmdb.dts once first.",
         "SET PATH DBF systems/northwind/dbf", "SET PATH INDEXES systems/northwind/indexes",
         "SET PATH LMDB systems/northwind/lmdb"]
    for i, table in enumerate(tables, 1):
        L += [f"SELECT {i}", f"USE {x64_name(table)}"]
    return "\n".join(L + [f"ECHO NORTHWIND ready: {len(tables)} tables"]) + "\n"


def lmdb_script(tables: dict[str, dict]) -> str:
    L = ["* northwind_lmdb.dts -- generated by scripts/northwind_source.py; run it once on a fresh clone.",
         "* The tables ship in the tree; this makes the search files (lmdb/) that do not. It changes no table.",
         "* Run from the data root:  DOTSCRIPT systems/northwind/scripts/northwind_lmdb.dts",
         "SET PATH DBF systems/northwind/dbf", "SET PATH INDEXES systems/northwind/indexes",
         "SET PATH LMDB systems/northwind/lmdb"]
    for table in tables:
        L += [f"USE {x64_name(table)}", "BUILDLMDB YES", "USE"]
    return "\n".join(L + ["ECHO NORTHWIND LMDB END"]) + "\n"


def generated() -> dict[str, str]:
    tables = parse()
    files = {"scripts/northwind_build.dts": build_script(tables), "scripts/northwind_open.dts": open_script(tables),
             "scripts/northwind_lmdb.dts": lmdb_script(tables)}
    contract = {"source": SOURCE_URL, "source_sha256": SOURCE_SHA256, "tables": {}}
    for table, info in tables.items():
        t = x64_name(table)
        keep = [i for i, c in enumerate(info["columns"]) if x64_type(c["declared"])]
        cols = [info["columns"][i] for i in keep]
        files[f"schemas/{t}.schema.json"] = json.dumps(schema_doc(table, info), indent=2) + "\n"
        files[f"feed/{t}.csv"] = csv_text(
            [[c["name"] for c in cols]] +
            [[feed_cell(r[i], info["columns"][i]["declared"]) for i in keep] for r in info["rows"]])
        contract["tables"][t] = {
            "source_table": table, "rows": len(info["rows"]), "primary_key": info["primary_key"],
            "foreign_keys": info["foreign_keys"],
            "columns": {c["name"]: c["declared"] + (" NOT NULL" if c["notnull"] else "") for c in info["columns"]},
            "left_out": [c["name"] for c in info["columns"] if x64_type(c["declared"]) is None]}
    files["northwind_contract.json"] = json.dumps(contract, indent=2) + "\n"
    return files


def main() -> int:
    ap = argparse.ArgumentParser(description="Microsoft's Northwind script -> x64base schemas and seed files.")
    ap.add_argument("--check", action="store_true", help="write nothing; exit 1 if a generated file is out of date")
    a = ap.parse_args()
    stale = []
    for rel, text in generated().items():
        p = BUNDLE / rel
        # Compare text, not bytes: a Windows checkout may hold CRLF.
        if a.check:
            if not p.is_file() or p.read_text(encoding="utf-8").replace("\r\n", "\n") != text:
                stale.append(rel)
        else:
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8", newline="\n")
    if stale:
        print("out of date: " + ", ".join(stale))
        return 1
    c = json.loads((BUNDLE / "northwind_contract.json").read_text(encoding="utf-8"))["tables"]
    print(f"{len(c)} tables, {sum(v['rows'] for v in c.values())} rows: " +
          ", ".join(f"{t} {v['rows']}" for t, v in c.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
