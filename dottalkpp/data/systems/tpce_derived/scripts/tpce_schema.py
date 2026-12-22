"""TPC-E-derived schema: reads the 33 DotTalk++ DDL schema files in ../schemas (the single source).

Each <table>.schema.json is a DotTalk++ schema_json_v1 file, written from the public TPC-E
specification (clause 2.2): fields in specification order, the CDX index tags the read-only
transactions look up ("indexes", built physically by build.dts), and the specification's foreign
keys ("relations"). The "x-tpce-derived" block adds the primary key, the specification group and
the column order of EGenLoader's flat file ("flat_columns"; "not_loaded" lists columns the V1
bundle skips: NEWS_ITEM.NI_ITEM, a LOB of up to 100,000 bytes).

Field types: N with 0 decimals and length 15 holds identifiers (IDENT_T / TRADE_T), C text,
N decimal, D date, T date and time (values are cut to whole seconds on both sides at load: ruling
E9 finding, 2026-12-12; x64 has kept milliseconds since 2026-12-22, DQ-0250), L boolean.

TPC-E is a trademark of the Transaction Processing Performance Council. This file holds no TPC code.
"""
from __future__ import annotations

import json
from pathlib import Path

SCHEMAS = Path(__file__).resolve().parents[1] / "schemas"
GROUP_ORDER = ("customer", "broker", "market", "dimension")
GROUPS = {"customer": 9, "broker": 9, "market": 11, "dimension": 4}


def _load():
    docs = {}
    for p in sorted(SCHEMAS.glob("*.schema.json")):
        d = json.loads(p.read_text(encoding="utf-8"))
        docs[d["table"]] = d
    order = sorted(docs, key=lambda t: (GROUP_ORDER.index(docs[t]["x-tpce-derived"]["group"]), t))
    return {t: docs[t] for t in order}


DOCS = _load()
TABLES = list(DOCS)


def schema_path(table) -> Path:
    return SCHEMAS / f"{table}.schema.json"


def fields(table):
    return DOCS[table]["fields"]


def flat_cols(table):
    return DOCS[table]["x-tpce-derived"]["flat_columns"]


def tags(table):
    return [ix["order"][0] for ix in DOCS[table].get("indexes", [])]


def field(table, name):
    for f in fields(table):
        if f["name"] == name:
            return f
    return None


def duck_type(f):
    t = f["type"]
    if t == "C":
        return "VARCHAR"
    if t == "N":
        return f"DECIMAL({f['length'] - 2},{f['decimals']})" if f.get("decimals") else "BIGINT"
    return {"D": "DATE", "T": "TIMESTAMP", "L": "BOOLEAN"}[t]


def key_width(f):
    t = f["type"]
    if t in ("C", "N"):
        return f["length"]
    return 14 if t == "T" else 8


assert sum(GROUPS.values()) == len(TABLES) == 33, len(TABLES)
for _t in TABLES:
    assert DOCS[_t]["x-tpce-derived"]["group"] in GROUPS
assert [sum(1 for t in TABLES if DOCS[t]["x-tpce-derived"]["group"] == g) for g in GROUP_ORDER] == \
    [GROUPS[g] for g in GROUP_ORDER]
