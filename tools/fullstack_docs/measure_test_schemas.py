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

THE ENGINE AS THE SOURCE (metadata viewer M2a, DQ-0092, 2026-12-17 PT). With
--engine <dottalkpp exe>, per-table detail for x64/DBF tables comes from the
engine itself: one `DESCRIBE DATABASE <dir> AS JSON` per folder, run as a
dottalkpp script with the data root as the working folder (read-only). The
engine adds what a header cannot say: CDX tags and the field each one is on,
the LMDB environment, the primary key and DDL relations. The house reader
tools/fullstack_docs/dbfread.py stays as the independent CROSS-CHECK (owner
2026-12-17 PT: "keep it"): every engine table is compared with its header
(field names, types, widths, decimals, row count) and any difference is
printed and stored on the table as `cross_check`; --check fails on one.
Without --engine the old header-only detail is written, byte for byte as
before. Zip and SQLite families never use the engine.
"""
from __future__ import annotations

import argparse
import json
import re
import sqlite3
import struct
import subprocess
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


# Mirror of dottalk::is_engine_scratch_table (include/dottalk/scratch_sidecar.hpp):
# a stem ending in one of these markers, compared case-insensitively.
ENGINE_SCRATCH_MARKERS = (".__fldbak", ".__fldtmp")


def is_engine_scratch_table(path: Path) -> bool:
    return path.stem.lower().endswith(ENGINE_SCRATCH_MARKERS)


class Engine:
    """DESCRIBE DATABASE through the engine, one run per folder, cached."""

    def __init__(self, exe: Path, data: Path):
        self.exe, self.data = exe, data
        self.cache: dict[str, dict] = {}
        self.differences: list[str] = []
        self.failures: list[str] = []

    def database(self, rel_dir: str) -> dict:
        key = rel_dir.replace("\\", "/").strip("/")
        if key not in self.cache:
            with tempfile.TemporaryDirectory() as tmp:
                script = Path(tmp) / "describe_database.dts"
                script.write_text(f"DESCRIBE DATABASE {key} AS JSON\n", encoding="ascii")
                r = subprocess.run([str(self.exe), "--script", str(script)], cwd=str(self.data),
                                   capture_output=True, text=True, encoding="utf-8", errors="replace",
                                   timeout=600)
            out = r.stdout
            m_data = re.search(r"^\s*DATA\s*[:=]\s*(.+?)\s*$", out, re.M)
            if m_data and Path(m_data.group(1)).resolve() != self.data.resolve():
                # The engine takes its DATA root from where its exe lives (<bin>/../data),
                # not from the working folder: a build-tree exe looks in the wrong place.
                raise ValueError(f"engine: {self.exe} uses DATA {m_data.group(1)}, not {self.data.resolve()}; "
                                 "pass the staged runtime exe (dottalkpp/bin/dottalkpp[.exe]) as --engine")
            doc = None
            for at in [i for i in range(len(out)) if out.startswith("{", i)][:50]:
                try:
                    cand, _ = json.JSONDecoder().raw_decode(out[at:])
                except ValueError:
                    continue
                if isinstance(cand, dict) and "tables" in cand:
                    doc = cand
                    break
            if doc is None:
                # One folder the engine cannot describe must not stop the harvest: its tables
                # fall back to header detail, each is counted as a cross-check difference, and
                # the engine's own last lines are printed so the cause is visible.
                tail = [ln.strip() for ln in (out + "\n" + (r.stderr or "")).splitlines() if ln.strip()][-12:]
                self.failures.append(f"DESCRIBE DATABASE {key} printed no JSON (exit {r.returncode}); "
                                     f"engine said: " + " | ".join(t[:160] for t in tail))
                doc = {"tables": []}
            self.cache[key] = {str(t.get("name", "")).upper(): t for t in doc.get("tables") or []}
        return self.cache[key]

    def detail(self, path: Path, name: str | None = None) -> dict:
        """One table's detail from the engine, cross-checked against its header."""
        rel = path.parent.resolve().relative_to(self.data.resolve()).as_posix()
        t = self.database(rel).get(path.stem.upper())
        head = dbf_detail(path, name)
        if t is None and is_engine_scratch_table(path):
            # The engine leaves its own FIELDMGR backups out of every listing
            # (include/dottalk/scratch_sidecar.hpp), so this is agreement.
            head["detail_source"] = "dbfread"
            head["note"] = "engine scratch table (FIELDMGR backup or temp); DESCRIBE DATABASE skips it"
            return head
        if t is None:
            head["detail_source"] = "dbfread"
            head["note"] = "DESCRIBE DATABASE did not list this table; header detail shown"
            self.differences.append(f"{rel}/{path.name}: not listed by DESCRIBE DATABASE")
            return head
        idx = []
        for ix in t.get("indexes") or []:
            env = ix.get("lmdb_env") or {}
            for tag in ix.get("tags") or []:
                idx.append({"name": str(tag.get("name", "")), "on": str(tag.get("field") or ""),
                            "unique": bool(tag.get("unique")), "container": str(ix.get("container", "")),
                            "format": str(ix.get("format", "")), "lmdb": bool(env.get("present"))})
        rel_items = (t.get("relations") or {}).get("items") or []
        row = {"name": name or path.stem, "rows": int(t.get("records") or 0),
               "fields": [[str(f.get("name", "")), str(f.get("type", "")), int(f.get("length") or 0),
                           int(f.get("decimals") or 0)] for f in t.get("fields") or []],
               "indexes": idx,
               "relations": [{"parent": str(r.get("parent", r.get("parent_table", ""))),
                              "child": str(r.get("child", r.get("child_table", ""))),
                              "on": r.get("on") or []} for r in rel_items if isinstance(r, dict)],
               "detail_source": "engine"}
        if t.get("flavor"):
            row["flavor"] = str(t["flavor"])
        if t.get("primary_key"):
            row["primary_key"] = list(t["primary_key"])
        display = stored_display(t.get("fields") or [])
        if display:
            row["display"] = display
        rules = t.get("rules") or {}
        if rules.get("bindings"):
            row["rules"] = {"source": str(rules.get("source", "")),
                            "bindings": list(rules["bindings"]),
                            "definitions": list(rules.get("definitions") or [])}
        diffs = []
        if head.get("fields_error"):
            diffs.append(f"header unreadable by dbfread.py: {head['fields_error']}")
        elif [[f[0].upper()] + f[1:] for f in head["fields"]] != [[f[0].upper()] + f[1:] for f in row["fields"]]:
            diffs.append(f"fields differ: header {head['fields']} engine {row['fields']}")
        if head["rows"] != row["rows"]:
            diffs.append(f"rows differ: header {head['rows']} engine {row['rows']}")
        if diffs:
            row["cross_check"] = diffs
            self.differences += [f"{rel}/{path.name}: {d[:200]}" for d in diffs]
        return row


ENGINE: Engine | None = None


def stored_display(fields: list) -> dict:
    """The display properties a database STORES for its fields (SYSDISPFLD /
    SYSDISPDOM, through DESCRIBE DATABASE), keyed by field name. A property
    the engine only derived (default width, the name as caption) is left out,
    so a table with no display catalog adds nothing to the catalog."""
    out = {}
    for f in fields:
        if not isinstance(f, dict):
            continue
        props, prov = {}, {}
        for key in ("caption", "format", "hidden", "help"):
            v = f.get(key) or {}
            p = str(v.get("prov", ""))
            if p == "stored" or p.startswith("domain:"):
                props[key] = v.get("value")
                prov[key] = p
                if key == "caption" and v.get("msgid"):
                    props["msgid"] = v["msgid"]
        if f.get("domain"):
            props["domain"] = f["domain"]
        if props:
            props["prov"] = prov
            out[str(f.get("name", ""))] = props
    return out


def table_detail(path: Path, name: str | None = None) -> dict:
    """Engine detail when --engine was given, else the header alone."""
    if ENGINE is not None:
        return ENGINE.detail(path, name)
    return dbf_detail(path, name)          # byte-identical to the header-only catalog before M2a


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
            # table_xinfo also lists generated columns (hidden 2 or 3), which
            # table_info leaves out: Cascade's Line_Total is one, and the x64
            # copy stores it as a field (M4c). hidden 1 (virtual-table hidden) stays out.
            try:
                info = [c[:6] for c in con.execute(f'PRAGMA table_xinfo("{q}")') if c[6] != 1]
            except sqlite3.Error:
                info = list(con.execute(f'PRAGMA table_info("{q}")'))
            row = {"name": name, "kind": kind,
                   "fields": [[c[1], c[2] or "", 0, 0] for c in info],
                   "indexes": [], "relations": []}
            # M4 (DQ-0094): the SQLite authority's primary key (table_info pk = its
            # position in the key), so a diff against the x64 copy can say it was lost.
            pk = [c[1] for c in sorted((c for c in info if c[5]), key=lambda c: c[5])]
            if pk:
                row["primary_key"] = pk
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
        tables = [table_detail(f) for f in sorted(d.iterdir()) if f.suffix.lower() == ".dbf"]
    if "dbf_file" in spec:
        tables = [table_detail(data / spec["dbf_file"])]
    if "sqlite" in spec:
        tables = sqlite_detail(data / spec["sqlite"])
    if "zip_dbf" in spec:
        with zipfile.ZipFile(data / spec["zip_dbf"]) as z, tempfile.TemporaryDirectory() as tmp:
            for n in sorted(x for x in z.namelist() if x.lower().endswith(".dbf")):
                p = Path(tmp) / Path(n).name
                p.write_bytes(z.read(n))
                row = dbf_detail(p)
                if ENGINE is not None:
                    row["detail_source"] = "dbfread"      # the engine cannot read inside a zip
                tables.append(row)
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
    # display_dir (M3b, DQ-0093): a family measured from elsewhere (Cascade:
    # SQLite is the authority) keeps its display catalog and rules in an x64
    # mirror database. Take the stored display properties and rule bindings
    # from that mirror through DESCRIBE DATABASE, matched by table name the way
    # the DDL detail is (CASCADE_Customers <-> Customers).
    if spec.get("display_dir") and ENGINE is not None and tables:
        try:
            mirror = ENGINE.database(str(spec["display_dir"]))
        except (OSError, ValueError, subprocess.SubprocessError) as e:
            ENGINE.failures.append(f"{spec['display_dir']}: display_dir: {e}")
            mirror = {}
        for t in tables:
            key = t["name"].upper()
            hit = mirror.get(key) or next((v for k, v in mirror.items()
                                           if k.endswith("_" + key) or key.endswith("_" + k)), None)
            if not hit:
                continue
            display = stored_display(hit.get("fields") or [])
            if display:
                t["display"] = display
            rules = hit.get("rules") or {}
            if rules.get("bindings"):
                t["rules"] = {"source": str(rules.get("source", "")), "bindings": list(rules["bindings"]),
                              "definitions": list(rules.get("definitions") or [])}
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
            row = table_detail(disk[t], r["TABLE"])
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
            "lives": s.get("lives", ""), "engines": list(s.get("engines") or []), "links": list(s.get("links") or []),
            **({"copy_of": s["copy_of"]} if s.get("copy_of") else {})}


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
    for f in fams:
        # M4c: copy_of names the family this one is an x64 copy of (a schema row).
        if f.get("copy_of") and f["copy_of"] not in {g["id"] for g in fams if g["kind"] == "schema"}:
            raise KeyError(f"{f['id']}: copy_of {f['copy_of']!r} is not a schema in test_schemas.yaml")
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
        if s.get("copy_of"):
            row["copy_of"] = s["copy_of"]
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
    ap.add_argument("--out-dir", help="with --write: write the two JSON files here instead of "
                    "labtalk/registries (a dry run that leaves the tree clean)")
    ap.add_argument("--dictionary-snapshot", action="store_true",
                    help="with --write and --engine: also write the harvest as a dated x64 data-dictionary "
                    "snapshot, dottalkpp/data/datadict/harvest/<date> (M2b, DQ-0103)")
    ap.add_argument("--replace-snapshot", action="store_true",
                    help="with --dictionary-snapshot: rebuild today's snapshot if it already exists")
    ap.add_argument("--engine", help="dottalkpp executable: per-table detail from DESCRIBE DATABASE, "
                    "cross-checked by dbfread.py (without it, header detail only)")
    a = ap.parse_args(argv)
    data = Path(a.data_root)
    global ENGINE
    if a.dictionary_snapshot and not (a.write and a.engine):
        print("test-schemas: --dictionary-snapshot needs --write and --engine", file=sys.stderr)
        return 2
    if a.engine:
        exe = Path(a.engine)
        if not exe.is_file():
            print(f"test-schemas: --engine {exe} is not a file", file=sys.stderr)
            return 2
        ENGINE = Engine(exe.resolve(), data)
    try:
        doc = build(data)
        cat = build_catalog(data)
    except (OSError, KeyError, ValueError, yaml.YAMLError, sqlite3.Error, zipfile.BadZipFile,
            subprocess.SubprocessError) as e:
        print(f"test-schemas: cannot measure: {e}", file=sys.stderr)
        return 2
    text = json.dumps(doc, indent=2) + "\n"
    cat_text = json.dumps(cat, indent=1) + "\n"
    for s in doc["schemas"]:
        m = s["measured"]
        print(f"  {s['id']:24s} tables={m.get('tables', '-')}"
              f"{' views=' + str(m['views']) if 'views' in m else ''} rows={m.get('rows', '-')}")
    if ENGINE is not None:
        n_eng = sum(1 for f in cat["families"] for t in f["tables"] if t.get("detail_source") == "engine")
        print(f"test-schemas: engine detail for {n_eng} tables from {len(ENGINE.cache)} DESCRIBE DATABASE runs; "
              f"cross-check differences: {len(ENGINE.differences)}")
        for d in ENGINE.differences:
            print(f"  CROSS-CHECK {d}")
        for fl in ENGINE.failures:
            print(f"  ENGINE-FAILED {fl}")
    if a.write:
        out, cat_out = OUT, CATALOG_OUT
        if a.out_dir:
            Path(a.out_dir).mkdir(parents=True, exist_ok=True)
            out, cat_out = Path(a.out_dir) / OUT.name, Path(a.out_dir) / CATALOG_OUT.name
        out.write_text(text, encoding="utf-8", newline="\n")
        cat_out.write_text(cat_text, encoding="utf-8", newline="\n")
        print(f"test-schemas: wrote {out.as_posix()} ({len(doc['schemas'])} schemas)")
        print(f"test-schemas: wrote {cat_out.as_posix()} ({len(cat['families'])} families, "
              f"{sum(len(f['tables']) for f in cat['families'])} tables)")
        if a.dictionary_snapshot:
            import dictionary_snapshot
            try:
                snap = dictionary_snapshot.write(cat, ENGINE, data, len(ENGINE.differences),
                                                 replace=a.replace_snapshot)
            except (OSError, ValueError, subprocess.SubprocessError) as e:
                print(f"test-schemas: dictionary snapshot FAILED: {e}", file=sys.stderr)
                return 1
            rows = ", ".join(f"{k.replace('DATA_DICTIONARY_', '')}={v}" for k, v in snap["rows"].items())
            print(f"test-schemas: dictionary snapshot {snap['run_id']} in {snap['folder'].as_posix()}: {rows}; "
                  f"values cut to column width: {snap['cut']}")
        return 0
    old = OUT.read_text(encoding="utf-8") if OUT.is_file() else ""
    old_cat = CATALOG_OUT.read_text(encoding="utf-8") if CATALOG_OUT.is_file() else ""
    if old != text or old_cat != cat_text:
        which = [n for n, a, b in ((OUT.name, old, text), (CATALOG_OUT.name, old_cat, cat_text)) if a != b]
        print(f"test-schemas: DRIFT -- {', '.join(which)} differ(s) from a fresh measurement")
        return 1
    if ENGINE is not None and ENGINE.differences:
        print("test-schemas: CROSS-CHECK -- the engine and dbfread.py disagree (listed above)")
        return 1
    print("test-schemas: IN SYNC")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
