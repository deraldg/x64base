#!/usr/bin/env python3
"""Writes the DDICT DIFF / ANOMALIES fixture (metadata viewer M4, DQ-0094, 2026-12-19 PT).

Two harvest snapshots, a/ and b/, as dictionary_snapshot.build_graph writes them
(six DATA_DICTIONARY_* schemas + seed CSVs each). The layouts are the DDICT FROM
fixture's, so both fixtures load the same way. Rerun after a build_graph change:
    python dottalkpp/data/systems/ddict_diff_fixture/make_fixture.py
"""
from __future__ import annotations

import csv
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(ROOT / "tools" / "fullstack_docs"))
import dictionary_snapshot as D  # noqa: E402

LAYOUTS = {t: json.loads((HERE.parent / "ddict_from_fixture" / "source" / f"{t}.schema.json").read_text())
           for t in D.TABLES}


def demo(amt_width: int, extra: bool, flavor: str) -> list[dict]:
    parent = {"name": "DDDPARENT", "kind": "table", "rows": 2, "detail_source": "engine", "flavor": flavor,
              "fields": [["ID", "N", 6, 0], ["AMT", "N", amt_width, 2]] + ([["CODE", "C", 4, 0]] if extra else []),
              "indexes": [{"name": "ID", "on": "ID", "unique": True, "container": "DDDPARENT.cdx", "format": "CDX"}],
              "relations": []}
    child = {"name": "DDDCHILD", "kind": "table", "rows": 1, "detail_source": "engine", "flavor": flavor,
             "fields": [["PID", "N", 6, 0]] + ([] if extra else [["NOTE", "C", 30, 0]]),
             "indexes": [],
             "relations": [{"parent": "DDDPARENT", "child": "DDDCHILD", "on": [["ID", "PID"]]}]
             + ([{"parent": "DDDGONE", "child": "DDDCHILD", "on": [["ID", "PID"]]}] if extra else [])}
    return [parent, child]


def snapshot(name: str, families: list[dict]) -> None:
    g = D.build_graph({"families": families}, D.layouts_from(LAYOUTS), f"HARVEST_DDD_{name.upper()}", 0)
    out = HERE / "source" / name
    out.mkdir(parents=True, exist_ok=True)
    for t in D.TABLES:
        (out / f"{t}.schema.json").write_text(json.dumps(LAYOUTS[t], indent=1) + "\n", encoding="utf-8")
        with (out / f"{t}.csv").open("w", encoding="utf-8", newline="") as fh:
            w = csv.DictWriter(fh, fieldnames=[f["name"] for f in LAYOUTS[t]["fields"]], lineterminator="\n")
            w.writeheader()
            w.writerows(g.rows[t])


def fam(fid: str, dbf_dir: str, tables: list[dict]) -> dict:
    return {"id": fid, "kind": "schema", "category": "testing", "name": "DDICT DIFF demo",
            "measured_from": {"dbf_dir": dbf_dir}, "tables": tables}


if __name__ == "__main__":
    # a: the demo family and an x32 copy of it (DIFF FAMILY); b: the demo family a day later.
    snapshot("a", [fam("schema.ddd_demo", "dbf/x64", demo(8, False, "x64")),
                   fam("schema.ddd_x32", "dbf/x32", demo(8, False, "x32"))])
    snapshot("b", [fam("schema.ddd_demo", "dbf/x64", demo(10, True, "x64")),
                   fam("schema.ddd_vfp", "dbf/vfp", demo(10, True, "x64"))])
    print("wrote", HERE / "source")
