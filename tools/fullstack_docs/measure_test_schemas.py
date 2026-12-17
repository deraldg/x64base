#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: tool
# owns: the measured counts of the test, benchmark and teaching schemas
#       (labtalk/registries/test_schemas_v1.json) and the full drill-down schema catalog
#       (labtalk/registries/schema_catalog_v1.json) that the website's /schemas page shows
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

THE SCHEMA CATALOG (DQ-0040, 2026-12-16). The same run also writes
schema_catalog_v1.json: every family on the /schemas page, each with its tables and,
per table, its fields (name, type, width, decimals), rows, indexes and relations, so
every card can drill down to a detail page. Two kinds of family:
  schemas:   the rows of test_schemas.yaml (testing, sample, development), measured
             as above, plus per-table detail from the same data and, where the row
             names one, a DDL schema_json_v1 folder (`ddl_dir:`) for indexes and
             relations.
  catalogs:  the house's own system tables, taken from the register
             labtalk/registries/dogfood_tables.csv by GROUP. Tables are found the way
             PASS.SCHEMA.CHECK finds them (tools/passes/schema_audit.py, DATA_DIR
             pins), so this tool and the audit can never disagree about which file
             is which table. Owner ruling 2026-12-16: "all catalogs but security" --
             the identity group is REFUSED here, whatever the yaml says.
Nothing about a table is typed: names, fields and counts come from the files.
"""
from __future__ import annotations

import argparse
import json
import sqlite3
import struct
import sys
import zipfile
from pathlib import Path

import tempfile

import yaml

ROOT = Path(__file__).resolve().parents[2]
REGISTRY = ROOT / "labtalk" / "registries" / "test_schemas.yaml"
OUT = ROOT / "labtalk" / "registries" / "test_schemas_v1.json"
CATALOG_OUT = ROOT / "labtalk" / "registries" / "schema_catalog_v1.json"
CATEGORIES = ("testing", "sample", "development", "system")
SECURITY_GROUPS = {"identity"}          # owner ruling 2026-12-16: never on the public page

sys.path.insert(0, str(ROOT / "tools" / "fullstack_docs"))
sys.path.insert(0, str(ROOT / "tools" / "passes"))
import dbfread  # noqa: E402  the one shared x64/DBF reader
import schema_audit  # noqa: E402  the register and where each house table lives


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


# ---------------------------------------------------------------- drill-down detail

def dbf_detail(path: Path, name: str | None = None) -> dict:
    """One table from its own header: fields and the header row count."""
    raw = path.read_bytes()
    row = {"name": name or path.stem, "rows": dbf_records(raw[:8]), "fields": [], "indexes": [], "relations": []}
    try:
        tab = dbfread.read(path)
        row["fields"] = [[f.name, f.type, f.width, getattr(f, "decimals", 0) or 0] for f in tab.fields]
    except Exception as e:            # an unreadable header is shown, never hidden
        row["fields_error"] = f"{type(e).__name__}: {e}"[:160]
    return row


def ddl_tables(d: Path) -> dict[str, dict]:
    """TABLE (upper) -> {fields, indexes, relations} from DDL schema_json_v1 files."""
    out: dict[str, dict] = {}
    for f in sorted(d.glob("*.json")):
        try:
            doc = json.loads(f.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            continue
        if not isinstance(doc, dict):
            continue
        name = str(doc.get("table") or doc.get("name") or f.name.split(".")[0])
        if name.upper() in out:                 # two files for one table (a fixture's bad twin): keep both
            name = f"{name} ({f.name})"
        if not isinstance(doc.get("fields"), list):     # e.g. a deliberately bad fixture: shown, not hidden
            out[name.upper()] = {"name": name, "fields": [], "indexes": [], "relations": [],
                                 "note": f"{f.name} has no fields list"}
            continue
        out[name.upper()] = {
            "name": name,
            "fields": [[str(x.get("name", "")), str(x.get("type", "")), int(x.get("length") or 0),
                        int(x.get("decimals") or 0)] for x in doc["fields"] if isinstance(x, dict)],
            "indexes": [{"name": str(i.get("name", "")), "on": i.get("order") or i.get("expr") or "",
                         "unique": bool(i.get("unique"))} for i in doc.get("indexes") or [] if isinstance(i, dict)],
            "relations": [{"parent": str(r.get("parent_table", "")), "child": str(r.get("child_table", "")),
                           "on": [[str(o.get("parent", "")), str(o.get("child", ""))] for o in r.get("on") or []
                                  if isinstance(o, dict)]}
                          for r in doc.get("relations") or [] if isinstance(r, dict)],
        }
    return out


def sqlite_detail(f: Path) -> list[dict]:
    con = sqlite3.connect(f"file:{f.as_posix()}?mode=ro", uri=True)
    try:
        out = []
        for name, kind in con.execute("SELECT name, type FROM sqlite_master WHERE type IN ('table','view') "
                                      "AND name NOT LIKE 'sqlite_%' ORDER BY type, name"):
            q = name.replace('"', '""')
            row = {"name": name, "kind": kind,
                   "fields": [[c[1], c[2] or "", 0, 0] for c in con.execute(f'PRAGMA table_info("{q}")')],
                   "indexes": [], "relations": []}
            if kind == "table":
                row["rows"] = con.execute(f'SELECT count(*) FROM "{q}"').fetchone()[0]
                for il in con.execute(f'PRAGMA index_list("{q}")'):
                    iq = il[1].replace('"', '""')
                    cols = [c[2] for c in con.execute(f'PRAGMA index_info("{iq}")')]
                    row["indexes"].append({"name": il[1], "on": cols, "unique": bool(il[2])})
                fks: dict[int, dict] = {}
                for fk in con.execute(f'PRAGMA foreign_key_list("{q}")'):
                    r = fks.setdefault(fk[0], {"parent": fk[2], "child": name, "on": []})
                    r["on"].append([fk[4] or "", fk[3]])
                row["relations"] = list(fks.values())
            out.append(row)
        return out
    finally:
        con.close()


def schema_tables(spec: dict, data: Path) -> list[dict]:
    """Per-table detail for one test_schemas.yaml row, from the same data it is counted from."""
    if spec.get("detail") is False:
        return []
    tables: list[dict] = []
    if "dbf_dir" in spec:
        d = data / spec["dbf_dir"]
        tables = [dbf_detail(f) for f in sorted(d.iterdir()) if f.suffix.lower() == ".dbf"]
    if "dbf_file" in spec:
        tables = [dbf_detail(data / spec["dbf_file"])]
    if "sqlite" in spec:
        tables = sqlite_detail(data / spec["sqlite"])
    if "zip_dbf" in spec:
        with zipfile.ZipFile(data / spec["zip_dbf"]) as z, tempfile.TemporaryDirectory() as tmp:
            for n in sorted(x for x in z.namelist() if x.lower().endswith(".dbf")):
                p = Path(tmp) / Path(n).name
                p.write_bytes(z.read(n))
                tables.append(dbf_detail(p))
    ddl_dir = spec.get("ddl_dir") or spec.get("repo_ddl_glob")
    if ddl_dir:
        base = ROOT if (spec.get("repo_ddl_glob") and not spec.get("ddl_dir")) or str(ddl_dir).startswith(
            ("labtalk/", "dottalkpp/")) else data
        ddl = ddl_tables(base / ddl_dir)
        if not tables:
            tables = [dict(v, **{"from": "ddl"}) for v in ddl.values()]
        else:
            for t in tables:
                key = t["name"].upper()
                hit = ddl.get(key) or next((v for k, v in ddl.items() if key.endswith("_" + k) or k.endswith("_" + key)), None)
                if hit:
                    t["indexes"] = t["indexes"] or hit["indexes"]
                    t["relations"] = t["relations"] or hit["relations"]
    return tables


def catalog_family(c: dict, register: list[dict], root: Path,
                   disk: dict[str, Path] | None = None) -> dict:
    groups = [g for g in c.get("register_groups") or []]
    bad = sorted(set(groups) & SECURITY_GROUPS)
    if bad:
        raise ValueError(f"catalog {c.get('id')}: group(s) {bad} are security catalogs and are never published")
    rows = [r for r in register if r["GROUP"] in groups]
    if not rows:
        raise KeyError(f"catalog {c.get('id')}: no register rows in groups {groups}")
    if disk is None:
        disk = schema_audit.on_disk([root], {r["TABLE"].upper(): r.get("DATA_DIR", "") for r in register})
    tables, total = [], 0
    for r in rows:
        t = r["TABLE"].upper()
        if t in disk:
            row = dbf_detail(disk[t], r["TABLE"])
            row["where"] = disk[t].relative_to(root).as_posix()
            total += row["rows"]
        else:
            row = {"name": r["TABLE"], "fields": [], "indexes": [], "relations": [],
                   "where": "", "note": "not on the measuring machine (declared or per-database)"}
        row["lane"], row["schema_doc"], row["seed"] = r["LANE"], r["SCHEMA_DOC"], r["SEED"]
        if r.get("NOTE"):
            row["about"] = r["NOTE"]
        tables.append(row)
    return {"measured": {"tables": len(rows), "rows": total,
                         "rows_note": "DBF header counts of the tables found on the measuring machine"},
            "measured_from": {"register_groups": groups}, "tables": tables}


MATRIX = ROOT / "tools" / "fullstack_docs" / "website_section_matrix_v1.csv"


def site_routes() -> set[str]:
    """Every page route the website section matrix knows; empty if the matrix is absent."""
    import csv
    if not MATRIX.is_file():
        return set()
    with MATRIX.open(encoding="utf-8", newline="") as fh:
        return {r["route"].strip("/") for r in csv.DictReader(fh) if r.get("route")}


def family_head(s: dict, kind: str) -> dict:
    cat = s.get("category", "")
    if cat not in CATEGORIES:
        raise KeyError(f"{s.get('id')}: category must be one of {CATEGORIES}, got {cat!r}")
    return {"id": s["id"], "kind": kind, "category": cat, "name": s.get("name", ""),
            "purpose": s.get("purpose", ""), "licence": s.get("licence", ""), "credit": s.get("credit", ""),
            "lives": s.get("lives", ""), "engines": list(s.get("engines") or []), "links": list(s.get("links") or [])}


def build_catalog(data: Path) -> dict:
    reg = yaml.safe_load(REGISTRY.read_text(encoding="utf-8"))
    root = data.resolve().parents[1]
    register = schema_audit.read_register(ROOT)
    fams = []
    for s in reg["schemas"]:
        f = family_head(s, "schema")
        f["measured"] = measure(s.get("measure") or {}, data)
        f["measured_from"] = dict(s.get("measure") or {})
        f["tables"] = schema_tables(s.get("measure") or {}, data)
        fams.append(f)
    claimed: dict[str, str] = {}
    # One walk of the data tree for every catalog: the walk is the slow part
    # (15 walks over a network mount did not finish in 3 minutes, 2026-12-16).
    pinned = {r["TABLE"].upper(): r.get("DATA_DIR", "") for r in register}
    disk = schema_audit.on_disk([root], pinned)
    for c in reg.get("catalogs") or []:
        for g in c.get("register_groups") or []:
            if g in claimed:
                raise KeyError(f"register group {g!r} is claimed by both {claimed[g]} and {c.get('id')}")
            claimed[g] = c.get("id", "")
        f = family_head(c, "catalog")
        f.update(catalog_family(c, register, root, disk))
        fams.append(f)
    unclaimed = sorted({r["GROUP"] for r in register} - set(claimed) - SECURITY_GROUPS)
    if unclaimed:
        raise KeyError(f"register group(s) {unclaimed} are in dogfood_tables.csv but no catalog in "
                       f"test_schemas.yaml claims them (add them to a catalog's register_groups)")
    routes = site_routes()
    for f in fams:
        for ln in f["links"]:
            href = str(ln.get("href", ""))
            if routes and href.split("#")[0].strip("/") not in routes:
                raise KeyError(f"{f['id']}: link {href!r} is not a page in the website section matrix")
    ids = [f["id"] for f in fams]
    dup = sorted({i for i in ids if ids.count(i) > 1})
    if dup:
        raise KeyError(f"duplicate family id {dup}")
    return {"schema": "x64base.schema_catalog.v1",
            "source": ["labtalk/registries/test_schemas.yaml", "labtalk/registries/dogfood_tables.csv"],
            "tool": "tools/fullstack_docs/measure_test_schemas.py",
            "data_root": "dottalkpp/data",
            "field_columns": ["name", "type", "width", "decimals"],
            "excluded_groups": sorted(SECURITY_GROUPS),
            "categories": list(CATEGORIES),
            "families": fams}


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
        cat = build_catalog(data)
    except (OSError, KeyError, ValueError, yaml.YAMLError, sqlite3.Error, zipfile.BadZipFile) as e:
        print(f"test-schemas: cannot measure: {e}", file=sys.stderr)
        return 2
    text = json.dumps(doc, indent=2) + "\n"
    cat_text = json.dumps(cat, indent=1) + "\n"
    for s in doc["schemas"]:
        m = s["measured"]
        print(f"  {s['id']:24s} tables={m.get('tables', '-')}"
              f"{' views=' + str(m['views']) if 'views' in m else ''} rows={m.get('rows', '-')}")
    if a.write:
        OUT.write_text(text, encoding="utf-8", newline="\n")
        CATALOG_OUT.write_text(cat_text, encoding="utf-8", newline="\n")
        print(f"test-schemas: wrote {OUT.relative_to(ROOT).as_posix()} ({len(doc['schemas'])} schemas)")
        print(f"test-schemas: wrote {CATALOG_OUT.relative_to(ROOT).as_posix()} ({len(cat['families'])} families, "
              f"{sum(len(f['tables']) for f in cat['families'])} tables)")
        return 0
    old = OUT.read_text(encoding="utf-8") if OUT.is_file() else ""
    old_cat = CATALOG_OUT.read_text(encoding="utf-8") if CATALOG_OUT.is_file() else ""
    if old != text or old_cat != cat_text:
        which = [n for n, a, b in ((OUT.name, old, text), (CATALOG_OUT.name, old_cat, cat_text)) if a != b]
        print(f"test-schemas: DRIFT -- {', '.join(which)} differ(s) from a fresh measurement")
        return 1
    print("test-schemas: IN SYNC")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
