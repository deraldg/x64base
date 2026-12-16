#!/usr/bin/env python3
"""S/4-style SQLite -> x64base mirror: IMPORTSQL feeds, schema JSON, contract, build/open scripts.

    python -I s4style_feeds.py --root <data root>/systems/s4style_erp/sf0_01 --rel systems/s4style_erp/sf0_01

Same route as the Chinook bundle (systems/chinook/scripts/generate_chinook_mirror.py):
  * the declared column type drives the x64 type (VARCHAR(n) -> C(n), NUMERIC(p,s) -> N(p+2,s),
    DATE -> D fed as ISO text, INTEGER -> I); never value inference;
  * nullable columns carry SQLite NULL as \\N for IMPORTSQL FILE ... NULL AS \\N;
  * feeds are pipe-delimited; the script refuses any value holding a pipe or newline;
  * no schema declares a PRIMARY key: IMPORTSQL FILE refuses to import into one, so source
    keys load as ordinary data columns, and CDX tags carry the key lookups.
CDX ADDTAG takes field names only, so each table gets one tag per key field that starts a
primary or foreign key (composite keys are reached through their leading field).
The SQLite file is opened read-only and its hash is checked before and after.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import sqlite3
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from s4style_schema import T, ORDER  # noqa: E402

NULL = r"\N"
NAME = "s4style_erp.sqlite"



def key_width(typ):
    """Stored key width of a declared column type (N(p,s) is stored as p+2 chars)."""
    if typ[0] == "C": return int(typ[1:])
    if typ[0] == "N": return int(typ[1:].split(".")[0]) + 2
    return 8  # D (YYYYMMDD) and I

def lmdb_mapsize_mib(rows, key_widths):
    """Per-table LMDB map size from the expected row count (Derald 2026-12-09).
    One LMDB env backs the whole CDX container, so every tag shares it. Each entry costs
    key width + 8 (record number) + 16 (LMDB node/page overhead); x2 headroom covers half-full
    B-tree pages and later appends; +1 MiB for the env's meta pages. BUILDLMDB's floor is 8 MiB.
    On Windows data.mdb takes the full map size on disk, so this is the disk cost per table."""
    need = sum(rows * (w + 8 + 16) for w in key_widths) * 2 + (1 << 20)
    return max(8, -(-need // (1 << 20)))


def sha256(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def x64_field(name, typ, nullable):
    f = {"name": name}
    if typ == "D":
        f["type"] = "D"
    elif typ == "I":
        f["type"] = "I"
    elif typ[0] == "C":
        f.update(type="C", length=int(typ[1:]))
    else:
        p, s = map(int, typ[1:].split("."))
        f.update(type="N", length=p + 2, decimals=s)
    f["required"] = not nullable
    if nullable:
        f["nullable"] = True
    return f


def tags_for(t):
    tags = [t["pk"][0]]
    for cols, _p, _pc in t["fks"]:
        tags.append(cols[0])
    return list(dict.fromkeys(tags))


def fmt(v, typ):
    if v is None:
        return NULL
    if typ[0] == "N":
        return f"{float(v):.{int(typ.split('.')[1])}f}"
    if typ == "I":
        return str(int(v))
    s = str(v)
    if "|" in s or "\n" in s or "\r" in s:
        raise ValueError(f"value not pipe-safe: {s!r}")
    return s


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--root", type=Path, required=True, help="the scale-factor folder (holds sqlite/)")
    ap.add_argument("--rel", required=True, help="that folder relative to the data root, forward slashes")
    a = ap.parse_args()
    src = a.root / "sqlite" / NAME
    before = sha256(src)
    conn = sqlite3.connect(src.resolve().as_uri() + "?mode=ro", uri=True)
    meta = dict(conn.execute("SELECT key, value FROM s4style_meta"))
    feeds, schemas, scripts = a.root / "feed", a.root / "schemas", a.root / "scripts"
    for d in (feeds, schemas, scripts):
        d.mkdir(parents=True, exist_ok=True)
    contract = {"source": f"sqlite/{NAME}", "source_sha256": before, "generator": meta, "tables": {}}
    for name in ORDER:
        t = T[name]
        cols = [c[0] for c in t["cols"]]
        types = [c[1] for c in t["cols"]]
        n = 0
        with (feeds / f"{name}.psv").open("w", encoding="utf-8", newline="\n") as fh:
            fh.write("|".join(cols) + "\n")
            order = ", ".join(f'"{k}"' for k in t["pk"])
            for row in conn.execute(f'SELECT {", ".join(chr(34) + c + chr(34) for c in cols)} FROM "{name}" ORDER BY {order}'):
                fh.write("|".join(fmt(v, ty) for v, ty in zip(row, types)) + "\n")
                n += 1
        doc = {
            "version": "1.0", "name": name, "table": name, "encoding": "UTF-8",
            "date_policy": "ISO", "null_policy": "EMPTY_AS_NULL", "logical_policy": "TF",
            "fields": [x64_field(c, ty, nul) for c, ty, nul, _d in t["cols"]],
            "relations": [
                {"name": f"fk_{name}_{i}", "parent_table": p, "child_table": name, "cardinality": "N:1",
                 "enforce": "SOFT",
                 "nullable_fk": "ALLOW" if any(c[2] for c in t["cols"] if c[0] in cs) else "DISALLOW",
                 "on": [{"parent": pc, "child": cc} for pc, cc in zip(pcs, cs)]}
                for i, (cs, p, pcs) in enumerate(t["fks"])],
            "x-s4style": {"module": t["module"], "kind": t["kind"], "description": t["desc"],
                          "source_primary_key": t["pk"],
                          "field_descriptions": {c: dsc for c, _t, _n, dsc in t["cols"]}},
        }
        (schemas / f"{name}.schema.json").write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")
        contract["tables"][name] = {"rows": n, "module": t["module"], "kind": t["kind"], "primary_key": t["pk"],
                                    "foreign_keys": [{"from": cs, "parent": p, "to": pcs} for cs, p, pcs in t["fks"]],
                                    "tags": tags_for(t)}
        tw = {cn: ty for cn, ty, _n, _d in t["cols"]}
        contract["tables"][name]["lmdb_mapsize_mib"] = lmdb_mapsize_mib(
            n, [key_width(tw[g]) for g in contract["tables"][name]["tags"]])
    conn.close()
    if sha256(src) != before:
        raise RuntimeError("source changed during read-only generation")
    content = hashlib.sha256()
    for name in ORDER:
        content.update(name.encode() + b"\0")
        content.update(bytes.fromhex(sha256(feeds / f"{name}.psv")))
        contract["tables"][name]["feed_sha256"] = sha256(feeds / f"{name}.psv")
    # The SQLite file hash depends on the SQLite build; the feed digest does not, so the
    # feed digest is the reproducibility check across machines.
    contract["feeds_sha256"] = content.hexdigest()
    (a.root / "s4style_contract.json").write_text(json.dumps(contract, indent=2) + "\n", encoding="utf-8")

    rel = a.rel.rstrip("/")
    L = [f"* build.dts -- generated by s4style_feeds.py; SQLite ({rel}/sqlite/{NAME}) is authoritative.",
         f"* S/4-style ERP test schema, SF {meta['sf']}, seed {meta['seed']}. Run from the data root.",
         "SET TALK ON", f"SET PATH DBF {rel}/dbf", f"SET PATH INDEXES {rel}/indexes", f"SET PATH LMDB {rel}/lmdb",
         "* A relative DDL CREATE output lands under the TMP slot, so TMP points at the",
         "* bundle's dbf folder for the build and goes back at the end: no absolute paths.",
         f"SET PATH TMP {rel}/dbf", "ECHO S4STYLE BUILD BEGIN"]
    for name, v in contract["tables"].items():
        L += [f"ECHO S4STYLE TABLE {name} EXPECT_ROWS {v['rows']} TAGS {','.join(v['tags'])}",
              f"DDL VALIDATE {rel}/schemas/{name}.schema.json USING schemas/schema_json_v1.schema.json",
              f"DDL CREATE DBF X64 {name}.dbf FROM {rel}/schemas/{name}.schema.json OVERWRITE EMIT SIDECARS",
              f"USE {name}",
              f"IMPORTSQL FILE {rel}/feed/{name}.psv TO {name} DELIM PIPE NULL AS " + "\\N",
              "COUNT", "CDX CREATE"] + [f"CDX ADDTAG {g}" for g in v["tags"]] + [f"BUILDLMDB MAPSIZE {v['lmdb_mapsize_mib']}M YES", "USE"]
    L += ["SET PATH TMP tmp", "ECHO S4STYLE BUILD END"]
    (scripts / "build.dts").write_text("\n".join(L) + "\n", encoding="utf-8")

    O = [f"* open.dts -- open every S/4-style table with its leading-key order. Run from the data root.",
         "SET TALK ON", f"SET PATH DBF {rel}/dbf", f"SET PATH INDEXES {rel}/indexes", f"SET PATH LMDB {rel}/lmdb",
         "ECHO === S4STYLE (x64base) ==="]
    for i, (name, v) in enumerate(contract["tables"].items(), 1):
        O += [f"SELECT {i}", f"USE {name}", f"SET ORDER TO TAG {v['tags'][0]}"]
    O += [f"ECHO === S4STYLE ready: {len(contract['tables'])} areas ==="]
    (scripts / "open.dts").write_text("\n".join(O) + "\n", encoding="utf-8")
    print(json.dumps({"tables": len(contract["tables"]), "rows": sum(v["rows"] for v in contract["tables"].values())}))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
