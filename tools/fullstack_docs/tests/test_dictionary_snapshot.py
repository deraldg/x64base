#!/usr/bin/env python3
"""Tests for dictionary_snapshot.py (metadata viewer M2b, DQ-0103, 2026-12-18 PT).

No engine: the layouts are what DESCRIBE DATABASE datadict AS JSON reports for the
six live DATA_DICTIONARY_* tables (measured on Grimwood 2026-12-17 PT).
"""
from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import dictionary_snapshot as D  # noqa: E402


def f(name, ty, n=0, dec=0):
    return {"name": name, "type": ty, "length": n, "decimals": dec}


LIVE = {
    "DATA_DICTIONARY_RUNS": {"fields": [f("RUN_RECORD_ID", "C", 64), f("RUN_KIND_CODE", "C", 64),
                                        f("RUN_STATUS_CODE", "C", 64), f("RUN_PROFILE_CODE", "C", 32),
                                        f("RUN_DETAIL_TEXT", "M", 8)]},
    "DATA_DICTIONARY_OBJECTS": {"fields": [f("CATALOG_OBJECT_ID", "C", 32), f("CATALOG_OBJECT_TYPE", "C", 64),
                                           f("CATALOG_OBJECT_NAME", "C", 128), f("CATALOG_OWNER_NAME", "C", 128),
                                           f("CATALOG_STATUS_CODE", "C", 64), f("CATALOG_PROFILE_CODE", "C", 32),
                                           f("SOURCE_ARTIFACT_ID", "C", 64)]},
    "DATA_DICTIONARY_OBJECT_ATTRIBUTES": {"fields": [f("CATALOG_ATTRIBUTE_ID", "C", 32), f("CATALOG_OBJECT_ID", "C", 32),
                                                     f("CATALOG_ATTRIBUTE_NAME", "C", 128),
                                                     f("CATALOG_ATTRIBUTE_VALUE", "C", 254),
                                                     f("CATALOG_ATTRIBUTE_DETAIL", "M", 8),
                                                     f("EVIDENCE_RECORD_ID", "C", 64)]},
    "DATA_DICTIONARY_RELATION_EDGES": {"fields": [f("RELATION_EDGE_ID", "C", 32), f("RELATION_FROM_OBJECT_ID", "C", 32),
                                                  f("RELATION_TO_OBJECT_ID", "C", 32), f("RELATION_EDGE_TYPE", "C", 64),
                                                  f("EVIDENCE_RECORD_ID", "C", 64)]},
    "DATA_DICTIONARY_EVIDENCE_RECORDS": {"fields": [f("EVIDENCE_RECORD_ID", "C", 64), f("CATALOG_OBJECT_ID", "C", 32),
                                                    f("SOURCE_ARTIFACT_ID", "C", 64), f("EVIDENCE_KIND_CODE", "C", 64),
                                                    f("EVIDENCE_CONFIDENCE_CODE", "C", 32),
                                                    f("EVIDENCE_DETAIL_TEXT", "M", 8)]},
    "DATA_DICTIONARY_GATE_RECORDS": {"fields": [f("GATE_RECORD_ID", "C", 64), f("RUN_RECORD_ID", "C", 64),
                                                f("GATE_NAME", "C", 128), f("GATE_STATUS_CODE", "C", 64),
                                                f("GATE_DETAIL_TEXT", "M", 8)]},
}

CATALOG = {"families": [{
    "id": "schema.demo", "kind": "schema", "category": "sample", "name": "Demo", "measured_from": {"dbf_dir": "d"},
    "tables": [
        {"name": "PARENT", "rows": 2, "detail_source": "engine",
         "fields": [["ID", "N", 6, 0], ["AMT", "N", 8, 2]],
         "indexes": [{"name": "ID", "on": "ID", "unique": True, "container": "PARENT.cdx", "format": "CDX",
                      "lmdb": False}],
         "relations": []},
        {"name": "CHILD", "rows": 1, "detail_source": "engine",
         "fields": [["PID", "N", 6, 0], ["NOTE", "C", 300, 0]], "indexes": [],
         "relations": [{"parent": "PARENT", "child": "CHILD", "on": [["ID", "PID"]]}]},
    ]}]}


class Layouts(unittest.TestCase):
    def test_layouts_come_from_the_live_tables(self):
        lay = D.layouts_from(LIVE)
        self.assertEqual(lay["DATA_DICTIONARY_OBJECTS"][0], {"name": "CATALOG_OBJECT_ID", "type": "C", "length": 32})
        self.assertEqual(lay["DATA_DICTIONARY_RUNS"][-1], {"name": "RUN_DETAIL_TEXT", "type": "M"})

    def test_a_missing_live_table_is_refused_by_name(self):
        live = dict(LIVE)
        del live["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]
        with self.assertRaisesRegex(ValueError, "DATA_DICTIONARY_OBJECT_ATTRIBUTES"):
            D.layouts_from(live)


class GraphRows(unittest.TestCase):
    def setUp(self):
        self.g = D.build_graph(CATALOG, D.layouts_from(LIVE), "HARVEST_20261218_093000", 0)

    def kinds(self, table, col):
        return sorted(r[col] for r in self.g.rows[table])

    def test_objects_per_family_table_field_and_tag(self):
        self.assertEqual(self.kinds("DATA_DICTIONARY_OBJECTS", "CATALOG_OBJECT_TYPE"),
                         ["CATALOG_FIELD"] * 4 + ["CATALOG_TABLE"] * 2 + ["CATALOG_TAG", "SCHEMA_FAMILY"])

    def test_edges_include_tag_on_field_and_references(self):
        self.assertEqual(self.kinds("DATA_DICTIONARY_RELATION_EDGES", "RELATION_EDGE_TYPE"),
                         ["HAS_FIELD"] * 4 + ["HAS_INDEX_TAG"] + ["HAS_TABLE"] * 2 + ["REFERENCES", "TAG_ON_FIELD"])

    def test_two_foreign_keys_to_one_parent_are_two_edges(self):
        cat = json.loads(json.dumps(CATALOG))
        cat["families"][0]["tables"][1]["relations"].append(
            {"parent": "PARENT", "child": "CHILD", "on": [["ID", "NOTE"]]})
        cat["families"][0]["tables"][1]["relations"].append(dict(cat["families"][0]["tables"][1]["relations"][0]))
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", 0)
        refs = [r["RELATION_EDGE_ID"] for r in g.rows["DATA_DICTIONARY_RELATION_EDGES"]
                if r["RELATION_EDGE_TYPE"] == "REFERENCES"]
        self.assertEqual(len(refs), 2)                     # the exact repeat is dropped
        self.assertEqual(len(set(refs)), 2)

    def test_decimals_and_unique_are_attributes(self):
        at = {(r["CATALOG_OBJECT_ID"], r["CATALOG_ATTRIBUTE_NAME"]): r["CATALOG_ATTRIBUTE_VALUE"]
              for r in self.g.rows["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]}
        amt = D.hid("OBJ_", "schema.demo", "PARENT", "FIELD", "AMT")
        self.assertEqual(at[(amt, "decimals")], "2")
        tag = D.hid("OBJ_", "schema.demo", "PARENT", "TAG", "ID", "PARENT.cdx")
        self.assertEqual(at[(tag, "unique")], "T")

    def test_ids_are_stable_and_fit_their_columns(self):
        again = D.build_graph(CATALOG, D.layouts_from(LIVE), "HARVEST_20261219_080000", 0)
        self.assertEqual([r["CATALOG_OBJECT_ID"] for r in self.g.rows["DATA_DICTIONARY_OBJECTS"]],
                         [r["CATALOG_OBJECT_ID"] for r in again.rows["DATA_DICTIONARY_OBJECTS"]])
        self.assertTrue(all(len(r["CATALOG_OBJECT_ID"]) <= 32 for r in self.g.rows["DATA_DICTIONARY_OBJECTS"]))
        self.assertEqual(self.g.cut, 0)

    def test_a_long_value_is_cut_and_counted(self):
        cat = {"families": [dict(CATALOG["families"][0], name="x" * 300)]}
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", None)
        self.assertEqual(g.cut, 1)
        self.assertEqual(g.rows["DATA_DICTIONARY_GATE_RECORDS"][0]["GATE_STATUS_CODE"], "NOT_RUN")

    def test_stored_display_and_bound_rule_are_field_attributes(self):
        cat = json.loads(json.dumps(CATALOG))
        parent = cat["families"][0]["tables"][0]
        parent["display"] = {"AMT": {"caption": "Amount", "format": "999.99", "help": "h" * 300,
                                     "prov": {"caption": "stored", "format": "stored", "help": "stored"}}}
        parent["rules"] = {"source": "schemas (SYSRULE/SYSRULEBIND)",
                           "bindings": [{"field": "AMT", "rule": "POS", "unique": True,
                                         "overrides": {"max": "99"}}],
                           "definitions": [{"name": "POS", "defined_in": "schemas", "required": True, "min": "0"}]}
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", 0)
        at = {(r["CATALOG_OBJECT_ID"], r["CATALOG_ATTRIBUTE_NAME"]): r
              for r in g.rows["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]}
        amt = D.hid("OBJ_", "schema.demo", "PARENT", "FIELD", "AMT")
        val = lambda k: at[(amt, k)]["CATALOG_ATTRIBUTE_VALUE"]
        self.assertEqual(val("display_caption"), "Amount")
        self.assertEqual(val("display_format"), "999.99")
        # Longer than VALUE: whole in the memo, not cut.
        self.assertEqual(val("display_help"), "")
        self.assertEqual(at[(amt, "display_help")]["CATALOG_ATTRIBUTE_DETAIL"], "h" * 300)
        self.assertEqual(g.cut, 0)
        self.assertEqual(val("rule"), "POS")
        self.assertEqual(val("rule_unique"), "T")
        self.assertEqual(json.loads(val("rule_overrides")), {"max": "99"})
        self.assertEqual(json.loads(val("rule_definition"))["min"], "0")
        tbl = D.hid("OBJ_", "schema.demo", "PARENT")
        self.assertEqual(at[(tbl, "rules_source")]["CATALOG_ATTRIBUTE_VALUE"], "schemas (SYSRULE/SYSRULEBIND)")
        idf = D.hid("OBJ_", "schema.demo", "PARENT", "FIELD", "ID")
        self.assertFalse(any(o == idf and k.startswith(("display_", "rule")) for o, k in at))

    def test_a_house_catalog_keeps_its_register_line(self):
        cat = {"families": [{"id": "catalog.demo", "kind": "catalog", "category": "system", "name": "Demo",
                             "measured_from": {"register_groups": ["metadata"]},
                             "tables": [{"name": "SYSCMD", "rows": 1, "fields": [["CMD", "C", 20, 0]],
                                         "lane": "metacollect", "seed": "scripts/SEED.dts",
                                         "schema_doc": "docs/" + "d" * 300 + ".md", "about": "commands"}]}]}
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", 0)
        fam = next(r for r in g.rows["DATA_DICTIONARY_OBJECTS"] if r["CATALOG_OBJECT_TYPE"] == "SCHEMA_FAMILY")
        self.assertEqual(fam["CATALOG_OWNER_NAME"], "catalog")
        at = {(r["CATALOG_OBJECT_ID"], r["CATALOG_ATTRIBUTE_NAME"]): r
              for r in g.rows["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]}
        tbl = D.hid("OBJ_", "catalog.demo", "SYSCMD")
        self.assertEqual(at[(tbl, "lane")]["CATALOG_ATTRIBUTE_VALUE"], "metacollect")
        self.assertEqual(at[(tbl, "seed")]["CATALOG_ATTRIBUTE_VALUE"], "scripts/SEED.dts")
        self.assertEqual(at[(tbl, "about")]["CATALOG_ATTRIBUTE_VALUE"], "commands")
        # A long document path goes whole into the memo, not cut.
        self.assertEqual(at[(tbl, "schema_doc")]["CATALOG_ATTRIBUTE_DETAIL"], "docs/" + "d" * 300 + ".md")
        self.assertEqual(g.cut, 0)

    def test_declared_relations_keep_columns_and_name_a_missing_table(self):
        cat = json.loads(json.dumps(CATALOG))
        cat["families"][0]["tables"][1]["relations"].append({"parent": "GONE", "child": "CHILD", "on": [["ID", "PID"]]})
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", 0)
        at = {(r["CATALOG_OBJECT_ID"], r["CATALOG_ATTRIBUTE_NAME"]): r
              for r in g.rows["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]}
        child = D.hid("OBJ_", "schema.demo", "CHILD")
        rel = json.loads(at[(child, "relations_on")]["CATALOG_ATTRIBUTE_VALUE"])
        self.assertEqual([r["parent"] for r in rel], ["PARENT", "GONE"])
        self.assertEqual(rel[0]["on"], [["ID", "PID"]])
        self.assertEqual(rel[1]["missing"], ["GONE"])
        # The dangling one gets no edge (there is no object to point at).
        refs = [e for e in g.rows["DATA_DICTIONARY_RELATION_EDGES"] if e["RELATION_EDGE_TYPE"] == "REFERENCES"]
        self.assertEqual(len(refs), 1)

    def test_a_copy_names_its_original_and_its_logical_relation_names_resolve(self):
        # M4c: the Cascade x64 copy's DDL keeps the SQLite names (Purchase_Orders)
        # while its files carry a prefix; the shortest "_" suffix fit wins.
        cat = json.loads(json.dumps(CATALOG))
        fam = cat["families"][0]
        fam["copy_of"] = "schema.orig"
        fam["tables"][0]["name"] = "X_PARENT"
        fam["tables"][1]["name"] = "X_CHILD"
        fam["tables"].append({"name": "X_OTHER_PARENT", "rows": 0, "fields": [["ID", "N", 6, 0]],
                              "indexes": [], "relations": []})
        g = D.build_graph(cat, D.layouts_from(LIVE), "HARVEST_X", 0)
        at = {(r["CATALOG_OBJECT_ID"], r["CATALOG_ATTRIBUTE_NAME"]): r
              for r in g.rows["DATA_DICTIONARY_OBJECT_ATTRIBUTES"]}
        self.assertEqual(at[(D.hid("OBJ_", "schema.demo"), "copy_of")]["CATALOG_ATTRIBUTE_VALUE"], "schema.orig")
        rel = json.loads(at[(D.hid("OBJ_", "schema.demo", "X_CHILD"), "relations_on")]["CATALOG_ATTRIBUTE_VALUE"])
        self.assertEqual((rel[0]["parent"], rel[0]["child"], rel[0]["missing"]), ("X_PARENT", "X_CHILD", []))
        refs = [e for e in g.rows["DATA_DICTIONARY_RELATION_EDGES"] if e["RELATION_EDGE_TYPE"] == "REFERENCES"]
        self.assertEqual(len(refs), 1)

    def test_one_run_one_gate_one_evidence_per_family(self):
        self.assertEqual(len(self.g.rows["DATA_DICTIONARY_RUNS"]), 1)
        self.assertEqual(self.g.rows["DATA_DICTIONARY_GATE_RECORDS"][0]["GATE_STATUS_CODE"], "PASS")
        self.assertEqual(self.g.rows["DATA_DICTIONARY_EVIDENCE_RECORDS"][0]["EVIDENCE_CONFIDENCE_CODE"], "ENGINE")


class OutsideSnapshot(unittest.TestCase):
    """2026-12-18 PT: OVERWRITE retired lmdb/DATA_DICTIONARY_*.cdx.d on Grimwood.
    The engine's own report of what it retired or would attach is checked."""
    snap = Path("/d/data/datadict/harvest/2026-12-18")

    def test_retired_inside_the_snapshot_is_fine(self):
        out = ". DDL CREATE DBF: retired /d/data/datadict/harvest/2026-12-18/lmdb/X.cdx.d\nDDL CREATE DBF: OK\n"
        self.assertEqual(D.outside_snapshot(out, self.snap), [])

    def test_retired_or_warned_outside_is_reported(self):
        out = (". DDL CREATE DBF: retired /d/data/lmdb/DATA_DICTIONARY_RUNS.cdx.d\n"
               "DDL CREATE DBF: WARNING -- files from an earlier table named X exist and USE will attach them:\n"
               "  /d/data/indexes/X.cdx\n"
               "  Remove them first (ERASE X CONFIRM), or CREATE ... OVERWRITE retires them.\n"
               "DDL CREATE DBF: OK\n")
        self.assertEqual(D.outside_snapshot(out, self.snap),
                         ["/d/data/lmdb/DATA_DICTIONARY_RUNS.cdx.d", "/d/data/indexes/X.cdx"])


if __name__ == "__main__":
    unittest.main()
