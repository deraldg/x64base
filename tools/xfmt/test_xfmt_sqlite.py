#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: tools
# layer: harness
# owns: the M3 SQLite round-trip fixture and checks for tools/xfmt
# project: project.x64base.runtime
# lane: data_formats
# owner: member.derald
# status: candidate
# entry: python -m tools.xfmt.test_xfmt_sqlite   (run from the clone root)
# invoked_by: manual; Windows check script
"""M3 SQLite round trip (step S5), AIF-206 data formats lane.

Every case runs in a fresh temp folder; nothing in the tree is touched. The
fixture databases are built here with Python's sqlite3 module (no binary in
the tree); the engine reads and writes them with its own commands.

  XS_T1  sqlite-in of a typed table (a spaced key column, UTF-8 and a quote,
         NUMERIC(10,2), DATE, DATETIME with a +02:00 offset, BOOLEAN, a line
         break in a memo, DOUBLE, NULLs): verified against the source
  XS_T2  sqlite-out of that table to a new database gives the source rows back
         (same values; the datetime in UTC)
  XS_T3  the DDL sidecars: source_name "Person ID", load.json type SQLITE,
         the table and the source SHA-256
  XS_T4  a 70,000-byte memo round-trips
  XS_T5  a BLOB column (W since DQ-0084 B3) round-trips byte for byte, in and out
  XS_T6  sqlite-out onto an existing table is refused without --replace and
         leaves the database byte for byte; with --replace it is replaced
  XS_T7  sqlite-out adds a second table to an existing database, the first
         one untouched
  XS_T8  --schema with fields not declared NULL: a SQLite NULL is stored
         blank (ruling S-c) and the verify step accepts it
  XS_T9  --schema that narrows NUMERIC 12.5 into N(4,0): the engine stores 13,
         the verify step refuses it, nothing published

Prints one XS_ line per case and a final verdict; exit 0 only when all pass.
SKIPPED (exit 0) when no engine is found.
"""
from __future__ import annotations

import hashlib
import json
import sqlite3
import sys
import tempfile
from pathlib import Path

from . import engine
from .csvfmt import ConvertError
from .sqlitefmt import sqlite_in, sqlite_out


def make_db(path: Path, sql: list[str]) -> None:
    con = sqlite3.connect(path)
    try:
        for s in sql:
            con.execute(s)
        con.commit()
    finally:
        con.close()


def rows(path: Path, query: str) -> list[tuple]:
    con = sqlite3.connect(f"{path.resolve().as_uri()}?mode=ro", uri=True)
    try:
        return con.execute(query).fetchall()
    finally:
        con.close()


def sha(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


class Run:
    def __init__(self) -> None:
        self.results: list[tuple[str, bool, str]] = []

    def check(self, name: str, ok: bool, detail: str = "") -> None:
        self.results.append((name, ok, detail))
        print(f"{name}: {'PASS' if ok else 'FAIL'}" + (f" -- {detail}" if detail else ""))


def main() -> int:
    try:
        engine.engine_exe()
    except engine.EngineError as exc:
        print(f"XFMT SQLITE: SKIPPED -- {exc}")
        return 0
    root = Path(tempfile.mkdtemp(prefix="xfmt-sqlite-test-"))
    dest = root / "dest"
    out_dir = root / "out"
    out_dir.mkdir(parents=True)
    run = Run()
    print(f"work folder: {root}")

    src = root / "src.sqlite"
    big = "0123456789" * 7000
    make_db(src, [
        'CREATE TABLE people("Person ID" INTEGER NOT NULL PRIMARY KEY, name VARCHAR(30), '
        'amt NUMERIC(10,2), born DATE, seen DATETIME, ok BOOLEAN, notes TEXT, score DOUBLE)',
        "INSERT INTO people VALUES (1, 'caf\u00e9 \"q\" \u65e5\u672c', 12.50, '2001-02-03', "
        "'2009-01-01 10:20:30+02:00', 1, 'line one' || char(10) || 'line two', 2.5)",
        "INSERT INTO people VALUES (2, NULL, NULL, NULL, NULL, 0, NULL, NULL)",
        "INSERT INTO people VALUES (3, 'Smith, Jane', 7, '1999-12-31', '2020-06-30 23:59:59', "
        "NULL, '', -1.25)",
        "CREATE TABLE bigmemo(id INTEGER, body TEXT)",
        f"INSERT INTO bigmemo VALUES (1, '{big}' || char(10) || 'end')",
        "CREATE TABLE has_blob(id INTEGER, data BLOB)",
        "INSERT INTO has_blob VALUES (1, x'00ff')",
        "CREATE TABLE strict_people(\"Person ID\" INTEGER, name VARCHAR(30))",
        "INSERT INTO strict_people VALUES (1, NULL)",
        "INSERT INTO strict_people VALUES (2, 'Ann')",
    ])

    # T1 sqlite-in, verified by the converter's own oracle step
    try:
        r = sqlite_in(src, "people", "XSP", dest)
        run.check("XS_T1_sqlite_in_verified", r.rows == 3 and (dest / "XSP.dbf").is_file(),
                  f"{r.rows} rows")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T1_sqlite_in_verified", False, str(exc)[:300])

    # T2 sqlite-out to a new database gives the source rows back
    o2 = out_dir / "round.sqlite"
    try:
        n = sqlite_out(dest / "XSP.dbf", o2, "people")
        got = rows(o2, "SELECT * FROM people ORDER BY rowid")
        want = [
            (1, "caf\u00e9 \"q\" \u65e5\u672c", 12.5, "2001-02-03", "2009-01-01 08:20:30", 1,
             "line one\nline two", 2.5),
            (2, None, None, None, None, 0, None, None),
            (3, "Smith, Jane", 7, "1999-12-31", "2020-06-30 23:59:59", None, "", -1.25),
        ]
        run.check("XS_T2_sqlite_out_round_trip", n == 3 and got == want,
                  "" if got == want else f"got {got} want {want}")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T2_sqlite_out_round_trip", False, str(exc)[:300])

    # T3 sidecars
    try:
        ddl = json.loads((dest / "XSP.ddl.json").read_text(encoding="utf-8"))
        loadj = json.loads((dest / "XSP.load.json").read_text(encoding="utf-8"))
        src_names = [f.get("source_name") for f in ddl["fields"]]
        ok = (src_names[0] == "Person ID" and loadj["source"]["type"] == "SQLITE" and
              loadj["source"].get("table") == "people" and
              loadj["source"]["sha256"] == sha(src))
        run.check("XS_T3_ddl_sidecars", ok, "" if ok else f"{src_names} {loadj.get('source')}")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T3_ddl_sidecars", False, str(exc)[:300])

    # T4 a 70,000-byte memo, in and out
    try:
        sqlite_in(src, "bigmemo", "XSB", dest)
        o4 = out_dir / "big.sqlite"
        sqlite_out(dest / "XSB.dbf", o4, "bigmemo")
        body = rows(o4, "SELECT body FROM bigmemo")[0][0]
        run.check("XS_T4_big_memo", body == big + "\nend", f"{len(body)} bytes")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T4_big_memo", False, str(exc)[:300])

    # T5 a BLOB column maps to W and round-trips (DQ-0084 B3, ruling B-m)
    try:
        sqlite_in(src, "has_blob", "XSX", dest)
        o5 = out_dir / "blob.sqlite"
        sqlite_out(dest / "XSX.dbf", o5, "has_blob")
        got = rows(o5, "SELECT id, data FROM has_blob")
        run.check("XS_T5_blob_round_trip", got == [(1, b"\x00\xff")], repr(got)[:160])
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T5_blob_round_trip", False, str(exc)[:300])

    # T6 no silent replace; --replace replaces
    try:
        before = sha(o2)
        try:
            sqlite_out(dest / "XSP.dbf", o2, "people")
            refused = False
        except ConvertError:
            refused = True
        same = sha(o2) == before
        n = sqlite_out(dest / "XSP.dbf", o2, "people", replace=True)
        cnt = rows(o2, "SELECT count(*) FROM people")[0][0]
        run.check("XS_T6_no_silent_replace", refused and same and n == 3 and cnt == 3,
                  f"refused={refused} unchanged={same} rows_after_replace={cnt}")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T6_no_silent_replace", False, str(exc)[:300])

    # T7 a second table into an existing database
    try:
        sqlite_out(dest / "XSB.dbf", o2, "bigmemo")
        names = sorted(r[0] for r in rows(o2, "SELECT name FROM sqlite_schema WHERE type='table'"))
        cnt = rows(o2, "SELECT count(*) FROM people")[0][0]
        run.check("XS_T7_second_table", names == ["bigmemo", "people"] and cnt == 3, f"{names}")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T7_second_table", False, str(exc)[:300])

    # T8 --schema without NULL: NULL stored blank, verified
    sch = root / "strict.schema.json"
    sch.write_text(json.dumps({
        "version": "1.0", "name": "XSS", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "PERSON_ID", "type": "I", "source_name": "Person ID"},
                   {"name": "NAME", "type": "C", "length": 30, "source_name": "name"}]}),
        encoding="utf-8")
    try:
        r = sqlite_in(src, "strict_people", "XSS", dest, schema=sch)
        o8 = out_dir / "strict.sqlite"
        sqlite_out(dest / "XSS.dbf", o8, "s")
        got = rows(o8, "SELECT * FROM s ORDER BY rowid")
        run.check("XS_T8_null_stored_blank", r.rows == 2 and got == [(1, ""), (2, "Ann")], f"{got}")
    except Exception as exc:  # noqa: BLE001
        run.check("XS_T8_null_stored_blank", False, str(exc)[:300])

    # T9 a narrowing schema is caught by the verify step
    sch9 = root / "narrow.schema.json"
    sch9.write_text(json.dumps({
        "version": "1.0", "name": "XSN", "encoding": "UTF-8", "date_policy": "ISO",
        "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF",
        "fields": [{"name": "PERSON_ID", "type": "I", "source_name": "Person ID"},
                   {"name": "AMT", "type": "N", "length": 4, "decimals": 0, "source_name": "amt"}]}),
        encoding="utf-8")
    narrow = root / "narrow.sqlite"
    make_db(narrow, ['CREATE TABLE t("Person ID" INTEGER, amt NUMERIC(10,2))',
                     "INSERT INTO t VALUES (1, 12.5)"])
    try:
        sqlite_in(narrow, "t", "XSN", dest, schema=sch9)
        run.check("XS_T9_narrowing_refused", False, "accepted 12.5 stored as 13")
    except ConvertError as exc:
        run.check("XS_T9_narrowing_refused",
                  not (dest / "XSN.dbf").exists() and "read back '13'" in str(exc),
                  str(exc).splitlines()[1][:160] if len(str(exc).splitlines()) > 1 else str(exc)[:160])

    passed = sum(1 for _, ok, _ in run.results if ok)
    total = len(run.results)
    verdict = "PASS" if passed == total else "FAIL"
    print(f"XFMT SQLITE: {verdict} -- {passed}/{total} cases (work folder kept: {root})")
    return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
