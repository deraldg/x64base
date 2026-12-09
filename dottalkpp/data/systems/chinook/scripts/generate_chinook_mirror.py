#!/usr/bin/env python3
"""Generate the Chinook SQLite -> x64base mirror (feeds, schemas, build script).

Modelled on tools/cascade_erp/generate_dual_schema_contract.py, which is
Cascade-specific (prefix and paths hard-coded). Differences, on purpose:
  * declared types drive the x64 type: INTEGER -> I, NUMERIC(p,s) -> N(p+2,s),
    DATETIME -> T (fed as the ISO text SQLite holds; IMPORTSQL converts), NVARCHAR(n) -> C(n); never value inference.
  * columns that are not NOT NULL are declared "nullable": true, and the feed
    carries SQLite NULL as the token \\N so IMPORTSQL FILE ... NULL AS \\N can
    store a real NULL (IMPORT stores a blank).
  * feeds are pipe-delimited (Chinook text contains commas, never a pipe --
    checked, and the generator refuses if that changes).
SQLite stays authoritative and is opened read-only; its hash is checked.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import re
import sqlite3
from pathlib import Path

NULL_TOKEN = r"\N"


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def q(name: str) -> str:
    return '"' + name.replace('"', '""') + '"'


def x64_field(col) -> dict:
    name, declared, notnull, pk = col[1], (col[2] or "").upper(), bool(col[3]), int(col[5])
    f: dict = {"name": name}
    m = re.match(r"(?:N?VARCHAR|N?CHAR)\((\d+)\)", declared)
    if declared == "INTEGER":
        f["type"] = "I"
    elif declared.startswith("NUMERIC"):
        p, s = map(int, re.findall(r"\d+", declared))
        f.update(type="N", length=p + 2, decimals=s)
    elif declared == "DATETIME":
        f["type"] = "T"
    elif m:
        f.update(type="C", length=min(254, int(m.group(1))))
    else:
        raise ValueError(f"unmapped declared type {declared!r} on {name}")
    f["required"] = notnull or pk > 0
    if not f["required"]:
        f["nullable"] = True
    return f


def cell(v, declared: str = "") -> str:
    if v is None:
        return NULL_TOKEN
    s = str(v)
    # DATETIME cells go out exactly as SQLite holds them ("2009-01-01 00:00:00").
    # IMPORTSQL FILE converts ISO text for a T field itself since 60be24363
    # (finding F2 fixed), so the feed is a faithful copy, not a pre-converted one.
    if "|" in s or "\n" in s or "\r" in s:
        raise ValueError(f"value not pipe-safe: {s!r}")
    return s


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sqlite", type=Path, required=True)
    ap.add_argument("--root", type=Path, required=True, help="systems/chinook folder")
    a = ap.parse_args()
    before = sha256(a.sqlite)
    conn = sqlite3.connect(a.sqlite.resolve().as_uri() + "?mode=ro", uri=True)
    tables = [r[0] for r in conn.execute(
        "SELECT name FROM sqlite_schema WHERE type='table' AND name NOT LIKE 'sqlite_%' ORDER BY name")]
    feeds, schemas = a.root / "feed", a.root / "schemas"
    feeds.mkdir(parents=True, exist_ok=True)
    schemas.mkdir(parents=True, exist_ok=True)
    contract = {"source_sha256": before, "sqlite_version": sqlite3.sqlite_version, "tables": {}}
    for t in tables:
        cols = conn.execute(f"PRAGMA table_info({q(t)})").fetchall()
        fks = conn.execute(f"PRAGMA foreign_key_list({q(t)})").fetchall()
        pk = [c[1] for c in sorted(cols, key=lambda c: c[5]) if c[5]]
        idx = []
        for il in conn.execute(f"PRAGMA index_list({q(t)})").fetchall():
            idx.append({"name": il[1], "unique": bool(il[2]), "origin": il[3],
                        "columns": [r[2] for r in conn.execute(f"PRAGMA index_info({q(il[1])})")]})
        fields = [x64_field(c) for c in cols]
        rows = conn.execute(f"SELECT * FROM {q(t)} ORDER BY rowid").fetchall()
        with (feeds / f"{t}.psv").open("w", encoding="utf-8", newline="\n") as fh:
            fh.write("|".join(c[1] for c in cols) + "\n")
            for r in rows:
                fh.write("|".join(cell(v, c[2]) for v, c in zip(r, cols)) + "\n")
        doc = {
            "version": "1.0", "name": t, "table": t, "encoding": "UTF-8",
            "date_policy": "ISO", "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
            "fields": fields,
            "relations": [
                {"name": f"fk_{t}_{fk[0]}", "parent_table": fk[2], "child_table": t,
                 "cardinality": "N:1", "enforce": "SOFT",
                 "nullable_fk": "DISALLOW" if next(c for c in cols if c[1] == fk[3])[3] else "ALLOW",
                 "on": [{"parent": fk[4], "child": fk[3]}]}
                for fk in fks],
            "x-chinook": {"sqlite_primary_key": pk, "sqlite_indexes": idx},
        }
        (schemas / f"{t}.schema.json").write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        contract["tables"][t] = {"rows": len(rows), "primary_key": pk,
                                 "foreign_keys": [{"from": f[3], "parent": f[2], "to": f[4]} for f in fks],
                                 "indexes": idx}
    conn.close()
    if sha256(a.sqlite) != before:
        raise RuntimeError("source changed during read-only generation")
    (a.root / "chinook_contract.json").write_text(json.dumps(contract, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({t: v["rows"] for t, v in contract["tables"].items()}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
