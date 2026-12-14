#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the measured counts of the test, benchmark and teaching schemas
#       (labtalk/registries/test_schemas_v1.json) that the website's /schemas page shows
# project: project.x64base.runtime
# lane: full_stack_documentation
# owner: member.derald
# status: review-needed
"""Measure the test and benchmark schemas and write test_schemas_v1.json.

labtalk/registries/test_schemas.yaml says what each schema is for, its licence and
credit, and where its data lives. This tool adds the counts, read from the data itself,
never typed: DBF header record counts, SQLite catalogs, zip entries, DDL files and feed
lines. The JSON it writes is what the site's scripts/derive-test-schemas-authority.mjs
carries to public/artifacts/test-schemas-v1.json.

Much of the data is runtime data that git does not track (the benchmark bundles), so the
tool takes the data root of a checkout that has it. Reads only.

    python tools/fullstack_docs/measure_test_schemas.py --data-root D:\\code\\ccode\\dottalkpp\\data --write
    python tools/fullstack_docs/measure_test_schemas.py --data-root <data> --check

--check re-measures and exits 1 if any count differs from the committed JSON (or a
schema's data is missing), without writing. Exit 2: the registry or data root unreadable.

A DBF header's record count includes deleted records; the JSON says so.
"""
from __future__ import annotations

import argparse
import json
import sqlite3
import struct
import sys
import zipfile
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[2]
REGISTRY = ROOT / "labtalk" / "registries" / "test_schemas.yaml"
OUT = ROOT / "labtalk" / "registries" / "test_schemas_v1.json"


def dbf_records(raw: bytes) -> int:
    return struct.unpack_from("<I", raw, 4)[0]


def measure(spec: dict, data: Path) -> dict:
    m: dict = {}
    if "dbf_dir" in spec:
        d = data / spec["dbf_dir"]
        # one case-insensitive test: a glob for *.dbf and *.DBF matches the same file
        # twice on Windows, where globbing ignores case
        files = sorted(f for f in d.iterdir() if f.suffix.lower() == ".dbf")
        if not files:
            raise FileNotFoundError(d)
        m["tables"] = len(files)
        m["rows"] = sum(dbf_records(f.read_bytes()[:8]) for f in files)
        m["rows_note"] = "DBF header counts, deleted records included"
    if "dbf_file" in spec:
        f = data / spec["dbf_file"]
        m["tables"] = 1
        m["rows"] = dbf_records(f.read_bytes()[:8])
        m["rows_note"] = "DBF header count, deleted records included"
    if "sqlite" in spec:
        f = data / spec["sqlite"]
        if not f.is_file():
            raise FileNotFoundError(f)
        con = sqlite3.connect(f"file:{f.as_posix()}?mode=ro", uri=True)
        try:
            tabs = [r[0] for r in con.execute(
                "SELECT name FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'")]
            m["tables"] = len(tabs)
            m["views"] = con.execute("SELECT count(*) FROM sqlite_master WHERE type='view'").fetchone()[0]
            m["rows"] = sum(con.execute(f'SELECT count(*) FROM "{t}"').fetchone()[0] for t in tabs)
            m["rows_note"] = "SQLite COUNT(*) over the tables"
        finally:
            con.close()
    if "zip_dbf" in spec:
        f = data / spec["zip_dbf"]
        with zipfile.ZipFile(f) as z:
            names = [n for n in z.namelist() if n.lower().endswith(".dbf")]
            m["tables"] = len(names)
            m["rows"] = sum(dbf_records(z.read(n)[:8]) for n in names)
        m["rows_note"] = "DBF header counts inside the zip, deleted records included"
    if "repo_ddl_glob" in spec:
        d = ROOT / spec["repo_ddl_glob"]
        files = sorted(d.glob("*.json"))
        if not files:
            raise FileNotFoundError(d)
        m["tables"] = len(files)
    if "repo_feed_dir" in spec:
        d = ROOT / spec["repo_feed_dir"]
        total = 0
        for f in sorted(d.glob("*.psv")):
            lines = [ln for ln in f.read_text(encoding="utf-8").splitlines() if ln.strip()]
            total += max(len(lines) - 1, 0)
        m["rows"] = total
        m["rows_note"] = "feed lines, one header per file excluded"
    return m


def build(data: Path) -> dict:
    reg = yaml.safe_load(REGISTRY.read_text(encoding="utf-8"))
    out = []
    for s in reg["schemas"]:
        row = {k: s.get(k, "") for k in ("id", "name", "purpose", "licence", "credit", "lives")}
        row["measured"] = measure(s.get("measure") or {}, data)
        row["measured_from"] = {k: v for k, v in (s.get("measure") or {}).items()}
        out.append(row)
    return {"schema": "x64base.test_schemas.v1",
            "source": "labtalk/registries/test_schemas.yaml",
            "tool": "tools/fullstack_docs/measure_test_schemas.py",
            "data_root": "dottalkpp/data",
            "schemas": out}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--data-root", required=True, help="dottalkpp/data of a checkout that has the data")
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--check", action="store_true")
    a = ap.parse_args(argv)
    data = Path(a.data_root)
    try:
        doc = build(data)
    except (OSError, KeyError, yaml.YAMLError, sqlite3.Error, zipfile.BadZipFile) as e:
        print(f"test-schemas: cannot measure: {e}", file=sys.stderr)
        return 2
    text = json.dumps(doc, indent=2) + "\n"
    for s in doc["schemas"]:
        m = s["measured"]
        print(f"  {s['id']:24s} tables={m.get('tables', '-')}"
              f"{' views=' + str(m['views']) if 'views' in m else ''} rows={m.get('rows', '-')}")
    if a.write:
        OUT.write_text(text, encoding="utf-8", newline="\n")
        print(f"test-schemas: wrote {OUT.relative_to(ROOT).as_posix()} ({len(doc['schemas'])} schemas)")
        return 0
    old = OUT.read_text(encoding="utf-8") if OUT.is_file() else ""
    if old != text:
        print("test-schemas: DRIFT -- the committed JSON differs from a fresh measurement")
        return 1
    print("test-schemas: IN SYNC")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
