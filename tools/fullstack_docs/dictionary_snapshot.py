#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: fullstack_docs
# layer: generator
# owns: the dated x64 data-dictionary snapshot of the schema harvest
#       (dottalkpp/data/datadict/harvest/<date>/DATA_DICTIONARY_*.dbf), metadata viewer M2b
# project: project.x64base.runtime
# lane: self_describing_objects
# owner: member.derald
# status: experimental
# entry: python tools/fullstack_docs/measure_test_schemas.py --data-root <data> --write --engine <dottalkpp> --dictionary-snapshot
# invoked_by: tools/fullstack_docs/measure_test_schemas.py
"""Write the schema harvest as a dated snapshot of the x64 long-name data dictionary.

Metadata viewer M2b (DQ-0103). Owner rulings 2026-12-17/18 PT: the harvest lands in
the x64 long-name DATA_DICTIONARY_* layout ("x64 long-name"), and each run builds its
own dated folder ("New dated snapshot folder"); the live dictionary in
dottalkpp/data/datadict, its DD096 rows and its git-tracked files are never touched.

DOGFOOD, NOT A SIDE WRITER. Nothing here writes a DBF. The six table LAYOUTS are read
from the live DATA_DICTIONARY_* tables through the engine (DESCRIBE DATABASE datadict
AS JSON) and turned into schema_json_v1 files; the ROWS are written as CSV; the engine
loads them with its own writer:

    DDL CREATE DBF X64 <snapshot>/<T>.dbf FROM <T>.schema.json EMIT SIDECARS SEED CSV <T>.csv

THE GRAPH. The x64 dictionary is a general object graph, so metadata needs no new tables:
    objects     SCHEMA_FAMILY, CATALOG_TABLE, CATALOG_FIELD, CATALOG_TAG (the live
                dictionary's own type names, so DDICT FIELDS/TAGS <table> work on a
                snapshot: a field's or tag's owner is its table name)
    attributes  per object: category, kind, rows, where, flavor, primary key, ordinal,
                type, width, decimals, tag field, unique, container, LMDB present;
                stored display (display_caption/_msgid/_format/_hidden/_help/_domain,
                display_prov) and the bound rule (rule, rule_unique, rule_overrides,
                rule_definition) per field, rules_source per table (M3b)
    edges       HAS_TABLE, HAS_FIELD, HAS_INDEX_TAG, TAG_ON_FIELD, REFERENCES (one per
                foreign key: its columns are part of the edge ID)
    evidence    one row per family: where its detail came from
    runs        one row per harvest
    gates       one row: the engine-vs-dbfread.py cross-check
IDs follow the house form (OBJ_/ATTR_/EDGE_/EVID_ + 20 hex), hashed from the family,
table and name, so the same object has the same ID in every snapshot (M4 diffs on it).
A display or rule attribute longer than its column goes whole into the DETAIL memo;
any other value longer than its column is cut and counted, never silently.
"""
from __future__ import annotations

import csv
import datetime as _dt
import hashlib
import json
import subprocess
import tempfile
from pathlib import Path

TABLES = ("DATA_DICTIONARY_RUNS", "DATA_DICTIONARY_OBJECTS", "DATA_DICTIONARY_OBJECT_ATTRIBUTES",
          "DATA_DICTIONARY_RELATION_EDGES", "DATA_DICTIONARY_EVIDENCE_RECORDS",
          "DATA_DICTIONARY_GATE_RECORDS")
LIVE_DIR = "datadict"
SNAPSHOT_ROOT = "datadict/harvest"


def hid(prefix: str, *parts: str) -> str:
    return prefix + hashlib.sha1("|".join(parts).encode("utf-8")).hexdigest()[:20].upper()


def layouts_from(tables: dict[str, dict]) -> dict[str, list[dict]]:
    """TABLE -> schema_json_v1 fields, from DESCRIBE DATABASE of the live dictionary."""
    out, missing = {}, []
    for t in TABLES:
        d = tables.get(t)
        if not d or not d.get("fields"):
            missing.append(t)
            continue
        fields = []
        for f in d["fields"]:
            ty = str(f.get("type", "C"))
            fd = {"name": str(f["name"]), "type": ty}
            if ty not in ("M", "D", "L", "T"):
                fd["length"] = int(f.get("length") or 1)
            if ty in ("N", "F"):
                fd["decimals"] = int(f.get("decimals") or 0)
            fields.append(fd)
        out[t] = fields
    if missing:
        raise ValueError(f"dictionary snapshot: the live {LIVE_DIR} folder has no layout for {', '.join(missing)} "
                         "(DESCRIBE DATABASE did not list it)")
    return out


class Graph:
    def __init__(self, run_id: str, layouts: dict[str, list[dict]]):
        self.run_id, self.layouts = run_id, layouts
        self.rows: dict[str, list[dict]] = {t: [] for t in TABLES}
        self.cut = 0
        self._seen: set[str] = set()

    def add(self, table: str, **vals) -> None:
        widths = {f["name"]: f.get("length") for f in self.layouts[table]}
        row = {}
        for name in widths:
            v = vals.get(name, "")
            v = "" if v is None else str(v)
            w = widths[name]
            if w and len(v) > w:
                v, self.cut = v[:w], self.cut + 1
            row[name] = v
        self.rows[table].append(row)

    def obj(self, oid: str, kind: str, name: str, owner: str, profile: str) -> None:
        if oid in self._seen:
            return
        self._seen.add(oid)
        self.add("DATA_DICTIONARY_OBJECTS", CATALOG_OBJECT_ID=oid, CATALOG_OBJECT_TYPE=kind,
                 CATALOG_OBJECT_NAME=name, CATALOG_OWNER_NAME=owner, CATALOG_STATUS_CODE="HARVESTED",
                 CATALOG_PROFILE_CODE=profile, SOURCE_ARTIFACT_ID=self.run_id)

    def attr(self, oid: str, name: str, value, evid: str, memo: bool = False) -> None:
        if value is None or value == "" or value == []:
            return
        if isinstance(value, bool):
            value = "T" if value else "F"
        elif isinstance(value, (list, tuple)):
            value = ",".join(str(x) for x in value)
        value = str(value)
        # memo=True: a value longer than the VALUE column (a help text, a rule
        # definition) goes whole into the DETAIL memo instead of being cut;
        # readers take the memo when VALUE is empty (DDICT, the Workbench
        # Metadata page). Every other long value is still cut and counted.
        width = next((f.get("length") for f in self.layouts["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]
                      if f["name"] == "CATALOG_ATTRIBUTE_VALUE"), None)
        detail = ""
        if memo and width and len(value) > width and any(f["name"] == "CATALOG_ATTRIBUTE_DETAIL"
                                                for f in self.layouts["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]):
            value, detail = "", value
        self.add("DATA_DICTIONARY_OBJECT_ATTRIBUTES", CATALOG_ATTRIBUTE_ID=hid("ATTR_", oid, name),
                 CATALOG_OBJECT_ID=oid, CATALOG_ATTRIBUTE_NAME=name, CATALOG_ATTRIBUTE_VALUE=value,
                 CATALOG_ATTRIBUTE_DETAIL=detail, EVIDENCE_RECORD_ID=evid)

    def edge(self, a: str, b: str, kind: str, evid: str, *key: str) -> None:
        # key tells apart two edges of one kind between the same two objects:
        # two foreign keys from a child to one parent (DDICT flagged these as
        # duplicate identities, 2026-12-18 PT).
        eid = hid("EDGE_", a, kind, b, *key)
        if eid in self._seen:
            return
        self._seen.add(eid)
        self.add("DATA_DICTIONARY_RELATION_EDGES", RELATION_EDGE_ID=eid,
                 RELATION_FROM_OBJECT_ID=a, RELATION_TO_OBJECT_ID=b, RELATION_EDGE_TYPE=kind,
                 EVIDENCE_RECORD_ID=evid)


def build_graph(catalog: dict, layouts: dict[str, list[dict]], run_id: str,
                cross_check_differences: int | None) -> Graph:
    g = Graph(run_id, layouts)
    g.add("DATA_DICTIONARY_RUNS", RUN_RECORD_ID=run_id, RUN_KIND_CODE="METADATA_HARVEST",
          RUN_STATUS_CODE="HARVESTED", RUN_PROFILE_CODE="ENGINE")
    gate = ("NOT_RUN" if cross_check_differences is None
            else "PASS" if cross_check_differences == 0 else f"REVIEW_{cross_check_differences}_DIFFERENCES")
    g.add("DATA_DICTIONARY_GATE_RECORDS", GATE_RECORD_ID=hid("GATE_", run_id, "cross_check"),
          RUN_RECORD_ID=run_id, GATE_NAME="engine_vs_dbfread_cross_check", GATE_STATUS_CODE=gate)
    for fam in catalog.get("families") or []:
        fid = str(fam["id"])
        fo = hid("OBJ_", fid)
        mf0 = fam.get("measured_from") or {}
        fb0 = ("sqlite" if "sqlite" in mf0 else "zip_header" if "zip_dbf" in mf0
               else "ddl_json" if "repo_ddl_glob" in mf0 else "header")
        sources = sorted({str(t.get("detail_source") or fb0) for t in fam.get("tables") or []}) or ["none"]
        evid = hid("EVID_", run_id, fid)
        g.add("DATA_DICTIONARY_EVIDENCE_RECORDS", EVIDENCE_RECORD_ID=evid, CATALOG_OBJECT_ID=fo,
              SOURCE_ARTIFACT_ID=run_id, EVIDENCE_KIND_CODE="SCHEMA_HARVEST",
              EVIDENCE_CONFIDENCE_CODE="+".join(s.upper() for s in sources))
        g.obj(fo, "SCHEMA_FAMILY", fid, str(fam.get("kind", "")), "HARVEST")
        g.attr(fo, "category", fam.get("category"), evid)
        g.attr(fo, "family_name", fam.get("name"), evid)
        g.attr(fo, "lives", fam.get("lives"), evid)
        g.attr(fo, "licence", fam.get("licence"), evid)
        g.attr(fo, "measured_from", json.dumps(fam.get("measured_from") or {}, sort_keys=True), evid)
        # M4c (DQ-0094): an x64 copy names the family it was converted from
        # (test_schemas.yaml copy_of), so DDICT DIFF COPY can pair them.
        g.attr(fo, "copy_of", fam.get("copy_of"), evid)
        mf = fam.get("measured_from") or {}
        fallback = ("SQLITE" if "sqlite" in mf else "ZIP_HEADER" if "zip_dbf" in mf
                    else "DDL_JSON" if "repo_ddl_glob" in mf else "HEADER")
        names = {str(t.get("name", "")).upper(): hid("OBJ_", fid, str(t.get("name", "")).upper())
                 for t in fam.get("tables") or []}

        def resolve(n: str) -> str:
            # A relation names its tables the way the DDL that declared it does.
            # The Cascade x64 copy's DDL keeps the SQLite names (Purchase_Orders)
            # while its files carry a prefix (CASCADE_Purchase_Orders): match the
            # same way the harvest matches DDL and display detail, by "_" suffix;
            # the shortest fit wins (ITEMS is CASCADE_ITEMS, not CASCADE_VENDOR_ITEMS),
            # and a tie stays unresolved (M4c).
            if n in names or not n:
                return n
            hits = sorted((k for k in names if k.endswith("_" + n)), key=len)
            return hits[0] if hits and (len(hits) == 1 or len(hits[0]) < len(hits[1])) else n

        for t in fam.get("tables") or []:
            tname = str(t.get("name", ""))
            to = names[tname.upper()]
            prof = str(t.get("detail_source") or fallback).upper()
            g.obj(to, "CATALOG_TABLE", tname, fid, prof)
            g.edge(fo, to, "HAS_TABLE", evid)
            for k in ("kind", "rows", "where", "flavor", "primary_key", "note"):
                g.attr(to, k, t.get(k), evid)
            # A house catalog's register line (dogfood_tables.csv): lane, seed
            # script, schema document, what it is for (M3b house catalogs).
            for k in ("lane", "seed", "schema_doc", "about"):
                g.attr(to, k, t.get(k), evid, memo=True)
            fobj = {}
            display = {str(k).upper(): v for k, v in (t.get("display") or {}).items()}
            rules = t.get("rules") or {}
            binds = {str(b.get("field", "")).upper(): b for b in rules.get("bindings") or []}
            defs = {str(d.get("name", "")).upper(): d for d in rules.get("definitions") or []}
            g.attr(to, "rules_source", rules.get("source") if binds else None, evid)
            for i, f in enumerate(t.get("fields") or [], 1):
                fname = str(f[0])
                xo = hid("OBJ_", fid, tname.upper(), "FIELD", fname.upper())
                fobj[fname.upper()] = xo
                g.obj(xo, "CATALOG_FIELD", fname, tname, prof)
                g.edge(to, xo, "HAS_FIELD", evid)
                g.attr(xo, "ordinal", i, evid)
                g.attr(xo, "type", f[1], evid)
                g.attr(xo, "width", f[2], evid)
                g.attr(xo, "decimals", f[3] if len(f) > 3 else 0, evid)
                # M3b (DQ-0093): what the database stores for this field's
                # display, and the rule bound to it, as DESCRIBE DATABASE said.
                disp = display.get(fname.upper())
                if disp:
                    for k in ("caption", "msgid", "format", "hidden", "help", "domain"):
                        g.attr(xo, "display_" + k, disp.get(k), evid, memo=True)
                    g.attr(xo, "display_prov", json.dumps(disp.get("prov") or {}, sort_keys=True), evid, memo=True)
                b = binds.get(fname.upper())
                if b:
                    g.attr(xo, "rule", b.get("rule"), evid)
                    g.attr(xo, "rule_unique", bool(b.get("unique")), evid)
                    if b.get("overrides"):
                        g.attr(xo, "rule_overrides", json.dumps(b["overrides"], sort_keys=True), evid, memo=True)
                    d = defs.get(str(b.get("rule") or "").upper())
                    if d:
                        g.attr(xo, "rule_definition", json.dumps(d, sort_keys=True), evid, memo=True)
            for ix in t.get("indexes") or []:
                iname = str(ix.get("name", ""))
                io = hid("OBJ_", fid, tname.upper(), "TAG", iname.upper(), str(ix.get("container", "")))
                g.obj(io, "CATALOG_TAG", iname, tname, prof)
                g.edge(to, io, "HAS_INDEX_TAG", evid)
                on = ix.get("on")
                g.attr(io, "on", on, evid)
                g.attr(io, "unique", bool(ix.get("unique")), evid)
                for k in ("container", "format"):
                    g.attr(io, k, ix.get(k), evid)
                if "lmdb" in ix:
                    g.attr(io, "lmdb", bool(ix["lmdb"]), evid)
                for col in ([on] if isinstance(on, str) else list(on or [])):
                    if str(col).upper() in fobj:
                        g.edge(io, fobj[str(col).upper()], "TAG_ON_FIELD", evid)
            # M4 (DQ-0094): every declared relation with its column pairs,
            # including one whose table is not in the family (no edge can
            # point at it), so the anomalies report can name it.
            declared = []
            for r in t.get("relations") or []:
                parent = resolve(str(r.get("parent", "")).upper())
                child = resolve(str(r.get("child", "") or tname).upper())
                declared.append({"parent": parent, "child": child, "on": r.get("on") or [],
                                 "missing": [n for n in (parent, child) if n not in names]})
            if declared:
                g.attr(to, "relations_on", json.dumps(declared, sort_keys=True), evid, memo=True)
            for r in t.get("relations") or []:
                parent = resolve(str(r.get("parent", "")).upper())
                child = resolve(str(r.get("child", "") or tname).upper())
                if parent in names and child in names:
                    on = r.get("on") or []
                    g.edge(names[child], names[parent], "REFERENCES", evid,
                           *(json.dumps(on, sort_keys=True),) if on else ())
    return g


def outside_snapshot(stdout: str, snap: Path) -> list[str]:
    """Paths DDL CREATE said it retired, or warned it would attach, that are not
    inside the snapshot folder. Expected: none, since both roots are scoped."""
    # write() passes an already resolved folder; resolving again here would
    # turn a POSIX test path into D:/... on Windows (Grimwood 2026-12-18 PT).
    root = str(snap).replace("\\", "/").rstrip("/").lower() + "/"
    found, warned = [], False
    for ln in stdout.splitlines():
        text = ln.strip().lstrip(". ").strip()
        path = None
        if text.startswith("DDL CREATE DBF: retired "):
            path, warned = text[len("DDL CREATE DBF: retired "):], False
        elif "files from an earlier table named" in text:
            warned = True
            continue
        elif warned and ln.startswith("  ") and not text.startswith("Remove them"):
            path = text
        else:
            warned = False
        if path and not path.replace("\\", "/").lower().startswith(root):
            found.append(path)
    return found


def write(catalog: dict, engine, data: Path, cross_check_differences: int | None,
          when: _dt.datetime | None = None, replace: bool = False) -> dict:
    """Build the dated snapshot through the engine. Returns a summary dict."""
    when = when or _dt.datetime.now()
    run_id = "HARVEST_" + when.strftime("%Y%m%d_%H%M%S")
    # Absolute on purpose: DDL CREATE DBF puts a RELATIVE output under TMP.
    snap = (data / SNAPSHOT_ROOT / when.strftime("%Y-%m-%d")).resolve()
    if snap.exists() and any(snap.iterdir()) and not replace:
        raise ValueError(f"dictionary snapshot: {snap} already exists (pass --replace-snapshot to rebuild it)")
    layouts = layouts_from(engine.database(LIVE_DIR))
    g = build_graph(catalog, layouts, run_id, cross_check_differences)
    snap.mkdir(parents=True, exist_ok=True)
    lines = []
    with tempfile.TemporaryDirectory() as tmp:
        tmpd = Path(tmp)
        for t in TABLES:
            schema = {"version": "1.0", "name": t, "table": t, "encoding": "UTF-8", "date_policy": "ISO",
                      "null_policy": "EMPTY_AS_EMPTY", "logical_policy": "TF", "fields": layouts[t]}
            (tmpd / f"{t}.schema.json").write_text(json.dumps(schema, indent=1), encoding="utf-8")
            with (tmpd / f"{t}.csv").open("w", encoding="utf-8", newline="") as fh:
                w = csv.DictWriter(fh, fieldnames=[f["name"] for f in layouts[t]], lineterminator="\n")
                w.writeheader()
                w.writerows(g.rows[t])
            # OVERWRITE only for a table this snapshot folder already holds.
            over = " OVERWRITE" if replace and (snap / (t + ".dbf")).exists() else ""
            lines.append(f"DDL CREATE DBF X64 {(snap / (t + '.dbf')).as_posix()} FROM "
                         f"{(tmpd / (t + '.schema.json')).as_posix()}{over} EMIT SIDECARS SEED CSV "
                         f"{(tmpd / (t + '.csv')).as_posix()}")
        # DDL CREATE finds a table's indexes and LMDB env BY NAME in the active
        # INDEXES and LMDB roots, and OVERWRITE retires what it finds there. The
        # snapshot tables share the live dictionary's names, so with the house
        # roots an OVERWRITE retired lmdb/DATA_DICTIONARY_*.cdx.d (Grimwood,
        # 2026-12-18 PT). Point both roots inside the snapshot folder first: the
        # engine can then only see, warn about or retire the snapshot's own files.
        scope = [f"SETPATH INDEXES {(snap / 'indexes').as_posix()}",
                 f"SETPATH LMDB {(snap / 'lmdb').as_posix()}"]
        script = tmpd / "dictionary_snapshot.dts"
        script.write_text("\n".join(scope + lines) + "\n", encoding="ascii")
        r = subprocess.run([str(engine.exe), "--script", str(script)], cwd=str(data), capture_output=True,
                           text=True, encoding="utf-8", errors="replace", timeout=1800)
    outside = outside_snapshot(r.stdout, snap)
    if outside:
        raise ValueError("dictionary snapshot: the engine reported files outside " + str(snap) + ":\n  "
                         + "\n  ".join(outside))
    ok = r.stdout.count("DDL CREATE DBF: OK")
    if ok != len(TABLES):
        tail = "\n".join(ln for ln in r.stdout.splitlines() if "DDL" in ln or "ERROR" in ln.upper())[-1500:]
        raise ValueError(f"dictionary snapshot: {ok} of {len(TABLES)} tables created in {snap}:\n{tail}")
    return {"folder": snap, "run_id": run_id, "rows": {t: len(g.rows[t]) for t in TABLES}, "cut": g.cut}
