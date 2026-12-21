#!/usr/bin/env python3
"""Compare every row and value of the x64 tables with Microsoft's script.

  python scripts/northwind_verify.py                      the bundle's own tables
  python scripts/northwind_verify.py --dbf FOLDER         tables that came by another road
  python scripts/northwind_verify.py --dbf FOLDER --short-names

The x64 side is read back by the engine (SQLSEL). The other side is SQLite, which read the
INSERT statements in source/instnwnd.sql with its own parser (northwind_source.load_sqlite).

--dbf is for a second road to the same tables: for example a FoxPro copy of Northwind, opened
and written with COPY TO <name> AS X64. FoxPro table headers hold ten letters of a field name,
hence --short-names. Such a copy may really hold different data, so read the differences.
Exit code: 0 everything equal, 1 differences, 2 the tables could not be read.
"""
from __future__ import annotations

import argparse
import sqlite3
import sys
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(BUNDLE / "conformance"))
import northwind_conformance as nc             # noqa: E402  (engine reader and value rules)
import northwind_source as src                 # noqa: E402

KIND = {"int": "number", "smallint": "number", "bit": "number", "money": "number", "real": "number",
        "datetime": "date"}


def main() -> int:
    ap = argparse.ArgumentParser(description="Every x64 value against Microsoft's Northwind script.")
    ap.add_argument("--dbf", type=Path, help="folder of tables to check (default: this bundle's dbf/)")
    ap.add_argument("--short-names", action="store_true", help="field names are cut to ten letters")
    ap.add_argument("--skip", default="", help="comma list of tables to leave out, such as Employees,Suppliers")
    ap.add_argument("--engine", help="path of the dottalkpp program")
    a = ap.parse_args()

    con = sqlite3.connect(":memory:")
    src.load_sqlite(con)
    skip = a.skip.lower().split(",")
    tables = {t: i for t, i in src.parse().items() if src.x64_name(t).lower() not in skip}
    lines, wanted = [f"SET PATH DBF {(a.dbf or BUNDLE / 'dbf').resolve().as_posix()}"], []
    if not a.dbf:
        lines += ["SET PATH INDEXES systems/northwind/indexes", "SET PATH LMDB systems/northwind/lmdb"]
    for i, (table, info) in enumerate(tables.items(), 1):
        cols = [c for c in info["columns"] if src.x64_type(c["declared"])]
        names = [c["name"][:10] if a.short_names else c["name"] for c in cols]
        lines += [f"SELECT {i}", f"USE {src.x64_name(table)}"]
        wanted.append((table, cols, len(info["primary_key"]),
                       f"SQLSEL {', '.join(names)} FROM {src.x64_name(table)}"))
    try:
        blocks, _ = nc.run_engine(nc.find_engine(a.engine), lines, [(w[0].replace(" ", ""), w[3]) for w in wanted])
    except nc.Skip as why:
        print(f"could not run: {why}")
        return 2

    bad = unread = values = total = 0
    for table, cols, _, _ in wanted:
        got = nc.x64_rows(blocks[table.replace(" ", "")])
        want = con.execute("SELECT " + ", ".join(f'"{c["name"]}"' for c in cols) + f' FROM "{table}"').fetchall()
        if isinstance(got, str):
            print(f"{table:22} NOT READ: {got}")
            unread += 1
            continue
        kinds = [KIND.get(c["declared"], "text") for c in cols]
        want, got = nc.align(want, kinds), nc.align(got, kinds)
        key = [c["name"] for c in cols]
        pk = [key.index(k) for k in tables[table]["primary_key"]]
        w_by = {tuple(r[i] for i in pk): r for r in want}
        g_by = {tuple(r[i] for i in pk): r for r in got}
        off = [(k, cols[i]["name"], g_by[k][i], w_by[k][i]) for k in w_by.keys() & g_by.keys()
               for i in range(len(cols)) if not nc.same(w_by[k][i], g_by[k][i])]
        missing, extra = w_by.keys() - g_by.keys(), g_by.keys() - w_by.keys()
        twice = len(got) - len(g_by)
        total += len(got)
        values += len(got) * len(cols)
        ok = not (off or missing or extra or twice)
        bad += not ok
        print(f"{table:22} {len(got):5} rows  " + ("equal" if ok else
              f"{len(off)} value(s) differ, {len(missing)} row(s) missing, {len(extra)} extra, {twice} repeated"))
        for k, col, g, w in sorted(off, key=str)[:3]:
            print(f"{'':22}   {col} of {'/'.join(map(str, k))}: {g!s} here, {w!s} in the script")
    print(f"{len(wanted) - unread} tables, {total} rows, {values} values read; "
          + ("everything equal" if not bad and not unread else f"{bad} table(s) differ, {unread} not read"))
    return 2 if unread else 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
