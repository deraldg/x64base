#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: passes
# layer: tool
# owns: the size comparison behind PASS.BLOAT (same rows, same indexes, one engine at a time)
# project: project.x64base.runtime
# lane: AIF-193
# owner: member.derald
# status: candidate
# entry: python tools/passes/bloat_compare.py ENGINE --sf 1 --bundle DIR --work DIR
# invoked_by: a person or an agent; PASS.BLOAT (bloat_audit.py) reads its results from bloat_reference.csv
"""bloat_compare.py -- how much disk the same rows and the same indexes take in each engine.

Loads the TPC-H-derived bundle's own pipe feed (8 tables) into ONE engine, records the size,
then builds the bundle's own 15 single-column indexes (tpch_bundle.TAGS) and records it again:

    rows_bytes    space used by the tables alone
    index_bytes   space the indexes add
    disk_bytes    the database file(s) as the file system sees them, rows and indexes together

Engines: sqlite, duckdb, mssql, lmdb, access, x64base. Run them as separate processes, in
parallel if you like; each prints one JSON object and writes <work>/<engine>_<sf>.json.

COLUMN TYPES. I = 4-byte integer (LMDB, SQL Server, Access LONG), N15.2 = exact decimal
(SQL Server DECIMAL(15,2), Access CURRENCY, SQLite NUMERIC, LMDB 8-byte integer cents),
D = the engine's date type (SQLite has none: ISO text), Cn = variable-length text.
x64base: the bundle's own schema (I, N(17,2), D, fixed-width C). No engine gets compression
switched on; DuckDB always compresses columns and SQL Server's PAGE compression is reported apart.

SAFETY. Only reads the bundle. Everything is written under --work, except SQL Server, which
needs a database on the server: a new one named BLOAT_SCRATCH_<sf>_<pid>, dropped at the end.
Data is TPC-H-derived (DuckDB dbgen); these are not TPC-H results.
"""
from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent


def load_bundle(bundle: Path):
    sys.path.insert(0, str(bundle / "scripts"))
    import tpch_bundle as tb
    return tb


def cols_of(tb, name):
    return [c.split() for c in tb.TABLES[name]]


def feed_rows(src: Path, name: str):
    with open(src / "feed" / f"{name}.psv", encoding="utf-8", newline="") as fh:
        next(fh)
        for line in fh:
            yield line.rstrip("\r\n").split("|")


def n_indexes(tb) -> int:
    return sum(len(v) for v in tb.TAGS.values())


# ---------------------------------------------------------------- sqlite
def run_sqlite(tb, src, work, a):
    import sqlite3
    db = work / "tpch.sqlite"
    db.unlink(missing_ok=True)
    cn = sqlite3.connect(db, isolation_level=None)
    cn.execute("PRAGMA journal_mode=OFF")
    cn.execute("PRAGMA synchronous=OFF")
    ty = lambda t: "INTEGER" if t == "I" else "TEXT" if t == "D" else "NUMERIC" if t[0] == "N" else "TEXT"
    rows = 0
    for name in tb.TABLES:
        cols = cols_of(tb, name)
        cn.execute(f"CREATE TABLE {name} (" + ", ".join(f"{c} {ty(t)} NOT NULL" for c, t in cols) + ")")
        cn.execute("BEGIN")
        cn.executemany(f"INSERT INTO {name} VALUES ({','.join('?' * len(cols))})", feed_rows(src, name))
        cn.execute("COMMIT")
        rows += cn.execute(f"SELECT COUNT(*) FROM {name}").fetchone()[0]
    r = db.stat().st_size
    for name, tags in tb.TAGS.items():
        for t in tags:
            cn.execute(f"CREATE INDEX ix_{t} ON {name} ({t})")
    cn.close()
    total = db.stat().st_size
    return {"version": sqlite3.sqlite_version, "rows": rows, "rows_bytes": r, "index_bytes": total - r,
            "disk_bytes": total}


# ---------------------------------------------------------------- duckdb
def run_duckdb(tb, src, work, a):
    import duckdb
    db = work / "tpch.duckdb"
    db.unlink(missing_ok=True)
    cn = duckdb.connect(str(db))
    ty = lambda t: "INTEGER" if t == "I" else "DATE" if t == "D" else "DECIMAL(15,2)" if t[0] == "N" else "VARCHAR"
    rows = 0
    for name in tb.TABLES:
        spec = "{" + ", ".join(f"'{c}': '{ty(t)}'" for c, t in cols_of(tb, name)) + "}"
        feed = str(src / "feed" / f"{name}.psv").replace("'", "''")
        cn.execute(f"CREATE TABLE {name} AS SELECT * FROM read_csv('{feed}', delim='|', header=true, "
                   f"quote='', escape='', columns={spec})")
        rows += cn.execute(f"SELECT COUNT(*) FROM {name}").fetchone()[0]
    cn.execute("CHECKPOINT")
    cn.close()
    r = db.stat().st_size
    cn = duckdb.connect(str(db))
    for name, tags in tb.TAGS.items():
        for t in tags:
            cn.execute(f"CREATE INDEX ix_{t} ON {name} ({t})")
    cn.execute("CHECKPOINT")
    cn.close()
    total = db.stat().st_size
    return {"version": duckdb.__version__, "rows": rows, "rows_bytes": r, "index_bytes": total - r,
            "disk_bytes": total}


# ---------------------------------------------------------------- sql server
def run_mssql(tb, src, work, a):
    import pyodbc
    cs = f"DRIVER={{ODBC Driver 18 for SQL Server}};SERVER={a.server};Trusted_Connection=yes;TrustServerCertificate=yes;"
    name_db = f"BLOAT_SCRATCH_{tb.tag_of(a.sf)}_{os.getpid()}"
    master = pyodbc.connect(cs + "DATABASE=master", autocommit=True)
    master.execute(f"CREATE DATABASE [{name_db}]")
    try:
        master.execute(f"ALTER DATABASE [{name_db}] SET RECOVERY SIMPLE")
        cn = pyodbc.connect(cs + f"DATABASE={name_db}", autocommit=True)
        cur = cn.cursor()
        ty = lambda t: "INT" if t == "I" else "DATE" if t == "D" else "DECIMAL(15,2)" if t[0] == "N" else f"VARCHAR({t[1:]})"
        rows = 0
        for name in tb.TABLES:
            cur.execute(f"CREATE TABLE dbo.{name} (" + ", ".join(f"{c} {ty(t)} NOT NULL" for c, t in cols_of(tb, name)) + ")")
            feed = str((src / "feed" / f"{name}.psv").resolve()).replace("'", "''")
            cur.execute(f"BULK INSERT dbo.{name} FROM '{feed}' WITH (FIRSTROW=2, FIELDTERMINATOR='|', "
                        f"ROWTERMINATOR='0x0a', CODEPAGE='65001', TABLOCK)")
            rows += cur.execute(f"SELECT COUNT_BIG(*) FROM dbo.{name}").fetchone()[0]
        for name, tags in tb.TAGS.items():
            for t in tags:
                cur.execute(f"CREATE INDEX ix_{t} ON dbo.{name} ({t})")

        def used():
            q = ("SELECT SUM(CASE WHEN index_id<2 THEN used_page_count ELSE 0 END), "
                 "SUM(CASE WHEN index_id>=2 THEN used_page_count ELSE 0 END) FROM sys.dm_db_partition_stats s "
                 "JOIN sys.tables t ON t.object_id=s.object_id")
            return [int(v) * 8192 for v in cur.execute(q).fetchone()]
        r, i = used()
        disk = cur.execute("SELECT CAST(SUM(CAST(size AS BIGINT)) AS BIGINT)*8192 FROM sys.database_files WHERE type=0").fetchone()[0]
        ver = cur.execute("SELECT CAST(SERVERPROPERTY('ProductVersion') AS VARCHAR(40))+' '+CAST(SERVERPROPERTY('Edition') AS VARCHAR(80))").fetchone()[0]
        extra = {}
        if a.page_compression:
            for name in tb.TABLES:
                cur.execute(f"ALTER TABLE dbo.{name} REBUILD WITH (DATA_COMPRESSION=PAGE)")
                cur.execute(f"ALTER INDEX ALL ON dbo.{name} REBUILD WITH (DATA_COMPRESSION=PAGE)")
            pr, pi = used()
            extra = {"page_rows_bytes": pr, "page_index_bytes": pi}
        cn.close()
        return {"version": ver, "rows": rows, "rows_bytes": r, "index_bytes": i, "disk_bytes": int(disk), **extra}
    finally:
        # the name carries this process id: only the database created above can match
        master.execute(f"ALTER DATABASE [{name_db}] SET SINGLE_USER WITH ROLLBACK IMMEDIATE")
        master.execute(f"DROP DATABASE [{name_db}]")
        master.close()


# ---------------------------------------------------------------- lmdb as the store
def run_lmdb(tb, src, work, a):
    """LMDB has no tables or types, so a packed record is chosen here: key = 4-byte row number,
    value = 4-byte ints, 8-byte cents, 4-byte dates, length-prefixed text. Indexes are
    DUPSORT|DUPFIXED|INTEGERKEY|INTEGERDUP databases, 4-byte key -> 4-byte row number."""
    import ctypes as C
    dll = C.CDLL(str(a.lmdb_dll))

    class Val(C.Structure):
        _fields_ = [("n", C.c_size_t), ("p", C.c_char_p)]
    P = C.c_void_p
    dll.mdb_env_set_mapsize.argtypes = [P, C.c_size_t]
    dll.mdb_env_set_maxdbs.argtypes = [P, C.c_uint]
    dll.mdb_env_open.argtypes = [P, C.c_char_p, C.c_uint, C.c_int]
    dll.mdb_txn_begin.argtypes = [P, P, C.c_uint, C.POINTER(P)]
    dll.mdb_txn_commit.argtypes = [P]
    dll.mdb_dbi_open.argtypes = [P, C.c_char_p, C.c_uint, C.POINTER(C.c_uint)]
    dll.mdb_put.argtypes = [P, C.c_uint, C.POINTER(Val), C.POINTER(Val), C.c_uint]
    dll.mdb_env_copy2.argtypes = [P, C.c_char_p, C.c_uint]
    dll.mdb_env_close.argtypes = [P]
    dll.mdb_env_close.restype = None

    def ok(rc):
        if rc:
            raise RuntimeError(f"lmdb rc {rc}")
    INTEGERKEY, DUPSORT, DUPFIXED, INTEGERDUP, CREATE, APPEND, APPENDDUP = 0x08, 0x04, 0x10, 0x20, 0x40000, 0x20000, 0x40000
    envdir, out = work / "lmdb_env", work / "lmdb_compact"
    for d in (envdir, out):
        shutil.rmtree(d, ignore_errors=True)
        d.mkdir(parents=True)
    env = P()
    ok(dll.mdb_env_create(C.byref(env)))
    ok(dll.mdb_env_set_mapsize(env, int(a.lmdb_map_mb) << 20))
    ok(dll.mdb_env_set_maxdbs(env, 64))
    ok(dll.mdb_env_open(env, str(envdir).encode(), 0x10000 | 0x80000, 0o644))  # NOSYNC|WRITEMAP

    def bulk(dbname, flags, pairs, put):
        txn, dbi = P(), C.c_uint()
        ok(dll.mdb_txn_begin(env, None, 0, C.byref(txn)))
        ok(dll.mdb_dbi_open(txn, dbname.encode(), flags | CREATE, C.byref(dbi)))
        k, v = Val(), Val()
        kr, vr, mput = C.byref(k), C.byref(v), dll.mdb_put
        n = 0
        for kb, vb in pairs:
            k.n, k.p, v.n, v.p = len(kb), kb, len(vb), vb
            rc = mput(txn, dbi, kr, vr, put)
            if rc:
                raise RuntimeError(f"lmdb put rc {rc}")
            n += 1
        ok(dll.mdb_txn_commit(txn))
        return n
    u32 = struct.Struct("<I").pack
    epoch = dt.date(1970, 1, 1)
    dates: dict[str, int] = {}

    def day(s):
        d = dates.get(s)
        if d is None:
            d = dates[s] = (dt.date.fromisoformat(s) - epoch).days
        return d
    rows = 0
    keys: dict[str, list] = {}
    for name in tb.TABLES:
        cols = cols_of(tb, name)
        fixed = [(i, t[0]) for i, (_, t) in enumerate(cols) if t[0] in "IDN"]
        text = [i for i, (_, t) in enumerate(cols) if t[0] == "C"]
        pack = struct.Struct("<" + "".join("q" if t == "N" else "i" for _, t in fixed)).pack
        tagcols = [([c for c, _ in cols].index(t), t) for t in tb.TAGS[name]]
        for _, t in tagcols:
            keys[t] = []

        def pairs():
            for n, r in enumerate(feed_rows(src, name)):
                for i, t in tagcols:
                    keys[t].append((int(r[i]) << 32) | n)
                body = pack(*[int(r[i]) if t == "I" else day(r[i]) if t == "D" else round(float(r[i]) * 100)
                              for i, t in fixed])
                yield u32(n), body + b"".join([bytes((len(s),)) + s for s in [r[i].encode() for i in text]])
        rows += bulk(name, INTEGERKEY, pairs(), APPEND)
    r = lmdb_used(envdir / "data.mdb")["used"]
    for t, ks in keys.items():
        ks.sort()
        bulk("ix_" + t, INTEGERKEY | DUPSORT | DUPFIXED | INTEGERDUP,
             ((u32(x >> 32), u32(x & 0xFFFFFFFF)) for x in ks), APPENDDUP)
        ks.clear()
    total = lmdb_used(envdir / "data.mdb")["used"]
    ok(dll.mdb_env_copy2(env, str(out).encode(), 1))
    dll.mdb_env_close(env)
    return {"version": "0.9 (the engine's lmdb.dll)", "rows": rows, "rows_bytes": r, "index_bytes": total - r,
            "disk_bytes": (out / "data.mdb").stat().st_size, "note": "disk_bytes = compacted copy"}


def lmdb_used(path: Path) -> dict:
    sys.path.insert(0, str(HERE))
    from bloat_audit import lmdb_usage
    return lmdb_usage(path)


# ---------------------------------------------------------------- access
def run_access(tb, src, work, a):
    """Starts from the .accdb tpch_access.py built (same rows, same 15 indexes): compact a copy, then
    drop the indexes in a second copy and compact that, through DAO. Needs the 64-bit ACE engine."""
    ps = work / "compact.ps1"
    ps.write_text(r'''param($Src,$Full,$Tmp,$Rows)
$ErrorActionPreference='Stop'
$e=New-Object -ComObject DAO.DBEngine.120
$e.SetOption(62,20000000)
$e.CompactDatabase($Src,$Full)
Copy-Item $Full $Tmp
$d=$e.OpenDatabase($Tmp,$true)
$n=0;$cnt=0
foreach($t in @($d.TableDefs)){ if($t.Name -like 'MSys*'){continue}
  $cnt+=$t.RecordCount
  foreach($i in @($t.Indexes|%{$_.Name})){ $t.Indexes.Delete($i); $n++ } }
$d.Close()
$e.CompactDatabase($Tmp,$Rows)
"$n $cnt $($e.Version)"
''', encoding="utf-8")
    full, tmp, rowsdb = work / "full.accdb", work / "tmp.accdb", work / "rows.accdb"
    for f in (full, tmp, rowsdb):
        f.unlink(missing_ok=True)
    r = subprocess.run([a.pwsh, "-NoProfile", "-File", str(ps), str(a.accdb), str(full), str(tmp), str(rowsdb)],
                       capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError((r.stderr or r.stdout)[-600:])
    dropped, rows, ver = r.stdout.split()
    tmp.unlink()
    assert int(dropped) == n_indexes(tb), f"dropped {dropped} indexes, expected {n_indexes(tb)}"
    rb, fb = rowsdb.stat().st_size, full.stat().st_size
    return {"version": f"ACE DAO {ver}", "rows": int(rows), "rows_bytes": rb, "index_bytes": fb - rb, "disk_bytes": fb,
            "as_built_bytes": Path(a.accdb).stat().st_size}


# ---------------------------------------------------------------- x64base
def run_x64base(tb, src, work, a):
    """Rows: the bundle's .dbf files. Indexes: rebuilt on a scratch copy by --exe with the map sizes
    the bundle's own build.dts asks for, so the figure is the current builder's."""
    import re
    d = work / "x64"
    shutil.rmtree(d, ignore_errors=True)
    for s in ("dbf", "indexes", "lmdb"):
        (d / s).mkdir(parents=True)
    for name in tb.TABLES:
        shutil.copy2(src / "dbf" / f"{name}.dbf", d / "dbf")
    maps = {}
    cur = None
    for line in (src / "scripts" / "build.dts").read_text(encoding="utf-8").splitlines():
        if m := re.match(r"USE (\w+)", line):
            cur = m[1]
        elif m := re.match(r"BUILDLMDB (.*)", line):
            maps[cur] = m[1]
    out = ["SET TALK ON"] + [f"SET PATH {k} {(d / v).as_posix()}" for k, v in
                             (("DBF", "dbf"), ("INDEXES", "indexes"), ("LMDB", "lmdb"), ("TMP", "dbf"))]
    for name, tags in tb.TAGS.items():
        out += [f"USE {name}", "COUNT", "CDX CREATE"] + [f"CDX ADDTAG {t}" for t in tags] + \
               [f"BUILDLMDB {a.x64_map or maps[name]}", "USE"]
    script = d / "build.dts"
    script.write_text("\n".join(out + ["QUIT"]) + "\n", encoding="utf-8")
    r = subprocess.run([str(a.exe), "--script", str(script)], cwd=a.data_root, capture_output=True, text=True,
                       encoding="utf-8", errors="replace", stdin=subprocess.DEVNULL)
    (d / "build.log").write_text(r.stdout + r.stderr, encoding="utf-8")
    dbf = sum(f.stat().st_size for f in (d / "dbf").glob("*.dbf"))
    envs = {p.parent.name: lmdb_used(p) for p in (d / "lmdb").rglob("data.mdb")}
    side = sum(f.stat().st_size for f in (d / "indexes").iterdir())
    # every tag must hold every row: a tag BUILDLMDB could not fit is a wrong (small) answer
    contract = json.loads((src / "tpch_contract.json").read_text(encoding="utf-8"))["tables"]
    for name, tags in tb.TAGS.items():
        got = {k.lower(): v["entries"] for k, v in envs.get(f"{name}.cdx.d", {}).get("tags", {}).items()}
        for t in tags:
            if got.get(t) != contract[name]["rows"]:
                raise RuntimeError(f"tag {t}: {got.get(t)} entries, expected {contract[name]['rows']}; see {d / 'build.log'}")
    rows = sum(contract[n]["rows"] for n in tb.TABLES)
    used, file = sum(e["used"] for e in envs.values()), sum(e["file"] for e in envs.values())
    return {"version": "exe sha256 " + hashlib.sha256(Path(a.exe).read_bytes()).hexdigest()[:12],
            "rows": rows, "rows_bytes": dbf, "index_bytes": used + side, "disk_bytes": dbf + file + side,
            "index_disk_bytes": file + side, "envs": envs}


ENGINES = {"sqlite": run_sqlite, "duckdb": run_duckdb, "mssql": run_mssql, "lmdb": run_lmdb,
           "access": run_access, "x64base": run_x64base}


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("engine", choices=list(ENGINES))
    ap.add_argument("--sf", default="1")
    ap.add_argument("--bundle", type=Path, required=True, help="dottalkpp/data/systems/tpch_derived with the feed built")
    ap.add_argument("--work", type=Path, required=True)
    ap.add_argument("--server", default="localhost", help="mssql: server name (Windows sign-in)")
    ap.add_argument("--page-compression", action="store_true", help="mssql: also measure PAGE compression")
    ap.add_argument("--lmdb-dll", type=Path)
    ap.add_argument("--lmdb-map-mb", type=int, default=4096)
    ap.add_argument("--accdb", type=Path, help="access: the .accdb tpch_access.py built")
    ap.add_argument("--pwsh", default=r"C:\Program Files\PowerShell\7\pwsh.exe")
    ap.add_argument("--exe", type=Path, help="x64base: a staged dottalkpp.exe")
    ap.add_argument("--data-root", type=Path, help="x64base: working folder for the engine")
    ap.add_argument("--x64-map", default="", help="x64base: BUILDLMDB words instead of build.dts's own")
    a = ap.parse_args(argv)
    tb = load_bundle(a.bundle)
    src = a.bundle / tb.tag_of(a.sf)
    work = a.work.resolve() / f"{a.engine}_{tb.tag_of(a.sf)}"
    work.mkdir(parents=True, exist_ok=True)
    t = time.perf_counter()
    res = {"engine": a.engine, "sf": a.sf, "measured": dt.date.today().isoformat(), **ENGINES[a.engine](tb, src, work, a)}
    res["seconds"] = round(time.perf_counter() - t, 1)
    want = sum(x["rows"] for x in json.loads((src / "tpch_contract.json").read_text(encoding="utf-8"))["tables"].values())
    res["rows_ok"] = res["rows"] == want
    (a.work / f"{a.engine}_{tb.tag_of(a.sf)}.json").write_text(json.dumps(res, indent=1), encoding="utf-8")
    print(json.dumps({k: v for k, v in res.items() if k != "envs"}))
    return 0 if res["rows_ok"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
