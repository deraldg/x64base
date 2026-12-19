#!/usr/bin/env python3
"""Tests for measure_test_schemas.py's schema catalog (DQ-0040, 2026-12-16).

No engine: DDL files, a tiny dBASE III table and a SQLite file are written into a
temp folder. The catalog side is tested against an in-memory register.
"""
from __future__ import annotations

import json
import sqlite3
import struct
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import measure_test_schemas as M  # noqa: E402


def tiny_dbf(path: Path, fields: list[str], rows: int = 0) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    hdr_len = 32 + 32 * len(fields) + 1
    rec_len = 1 + 8 * len(fields)
    out = bytearray(struct.pack("<BBBBIHH20x", 0x03, 126, 12, 16, rows, hdr_len, rec_len))
    for f in fields:
        out += struct.pack("<11sc4xBB14x", f.encode("ascii"), b"C", 8, 0)
    out += b"\r"
    out += (b" " + b"x" * 8 * len(fields)) * rows
    out += b"\x1a"
    path.write_bytes(bytes(out))


def reg_row(table: str, group: str, data_dir: str = "") -> dict:
    return {"TABLE": table, "GROUP": group, "LANE": "AIF-1", "SEED": "s.dts",
            "SCHEMA_DOC": "docs/x.md", "NOTE": "", "DATA_DIR": data_dir}


class Detail(unittest.TestCase):
    def test_ddl_tables_reads_fields_indexes_relations_and_keeps_a_bad_file(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d)
            (p / "A.schema.json").write_text(json.dumps({
                "table": "A", "fields": [{"name": "ID", "type": "N", "length": 6}],
                "indexes": [{"name": "ID", "order": ["ID"], "unique": True}],
                "relations": [{"parent_table": "B", "child_table": "A", "on": [{"parent": "ID", "child": "ID"}]}]}))
            (p / "BAD.schema.json").write_text(json.dumps({"table": "BAD"}))
            got = M.ddl_tables(p)
            self.assertEqual(got["A"]["fields"], [["ID", "N", 6, 0]])
            self.assertEqual(got["A"]["indexes"][0]["unique"], True)
            self.assertEqual(got["A"]["relations"][0]["on"], [["ID", "ID"]])
            self.assertEqual(got["BAD"]["fields"], [])
            self.assertIn("no fields list", got["BAD"]["note"])

    def test_dbf_detail_reads_the_header(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "T.dbf"
            tiny_dbf(f, ["ALPHA", "BETA"], rows=2)
            got = M.dbf_detail(f)
            self.assertEqual(got["rows"], 2)
            self.assertEqual([x[0] for x in got["fields"]], ["ALPHA", "BETA"])

    def test_sqlite_detail_has_tables_views_indexes_and_foreign_keys(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "x.sqlite"
            con = sqlite3.connect(f)
            con.executescript("CREATE TABLE p(id INTEGER PRIMARY KEY, name TEXT UNIQUE);"
                              "CREATE TABLE c(id INTEGER, pid INTEGER REFERENCES p(id));"
                              "CREATE VIEW v AS SELECT * FROM c; INSERT INTO c VALUES (1, 1);")
            con.close()
            got = {t["name"]: t for t in M.sqlite_detail(f)}
            self.assertEqual(got["v"]["kind"], "view")
            self.assertEqual(got["c"]["rows"], 1)
            self.assertEqual(got["c"]["relations"][0]["parent"], "p")
            self.assertTrue(any(i["unique"] for i in got["p"]["indexes"]))
            # M4: the authority's primary key, so a diff against the x64 copy can say it was lost.
            self.assertEqual(got["p"]["primary_key"], ["id"])
            self.assertNotIn("primary_key", got["c"])

    def test_sqlite_detail_lists_generated_columns(self):
        # M4c: table_info leaves a generated column out; the x64 copy stores it.
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "g.sqlite"
            con = sqlite3.connect(f)
            con.executescript("CREATE TABLE l(q REAL, p REAL, total REAL GENERATED ALWAYS AS (q * p) STORED);")
            con.close()
            got = {t["name"]: t for t in M.sqlite_detail(f)}
            self.assertEqual([x[0] for x in got["l"]["fields"]], ["q", "p", "total"])


class Catalogs(unittest.TestCase):
    def test_security_group_is_refused(self):
        with self.assertRaises(ValueError):
            M.catalog_family({"id": "catalog.x", "register_groups": ["identity"]},
                             [reg_row("SYSUSER", "identity")], Path("."))

    def test_pinned_table_is_found_with_its_fields(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            tiny_dbf(root / "dottalkpp" / "data" / "sys" / "GROUPS.dbf", ["GRP_KEY"], rows=3)
            fam = M.catalog_family({"id": "catalog.x", "register_groups": ["g"]},
                                   [reg_row("GROUPS", "g", "sys"), reg_row("SYSNONE", "g")], root)
            by = {t["name"]: t for t in fam["tables"]}
            self.assertEqual(by["GROUPS"]["where"], "dottalkpp/data/sys/GROUPS.dbf")
            self.assertEqual(by["GROUPS"]["rows"], 3)
            self.assertEqual(by["SYSNONE"]["fields"], [])
            self.assertEqual(fam["measured"]["tables"], 2)

    def test_real_registry_claims_every_register_group_and_links_are_real_pages(self):
        """The committed yaml: every non-security register group is in exactly one catalog,
        and every link is a page the section matrix knows."""
        import yaml
        reg = yaml.safe_load(M.REGISTRY.read_text(encoding="utf-8"))
        groups = [g for c in reg["catalogs"] for g in c["register_groups"]]
        self.assertEqual(len(groups), len(set(groups)))
        self.assertFalse(set(groups) & M.SECURITY_GROUPS)
        register = {r["GROUP"] for r in M.schema_audit.read_register(M.ROOT)}
        self.assertEqual(register - set(groups) - M.SECURITY_GROUPS, set())
        routes = M.site_routes()
        for s in reg["schemas"] + reg["catalogs"]:
            self.assertIn(s["category"], M.CATEGORIES, s["id"])
            for ln in s.get("links") or []:
                self.assertIn(ln["href"].split("#")[0].strip("/"), routes, s["id"])


def num_dbf(path: Path) -> None:
    """ID C(8) and AMT N(8,2): a header whose decimals byte is not zero."""
    path.parent.mkdir(parents=True, exist_ok=True)
    out = bytearray(struct.pack("<BBBBIHH20x", 0x03, 126, 12, 17, 1, 32 + 64 + 1, 17))
    out += struct.pack("<11sc4xBB14x", b"ID", b"C", 8, 0)
    out += struct.pack("<11sc4xBB14x", b"AMT", b"N", 8, 2)
    out += b"\r" + b" " + b"A1      " + b"   12.50" + b"\x1a"
    path.write_bytes(bytes(out))


class EngineDetail(unittest.TestCase):
    """M2a (DQ-0092): engine detail, cross-checked by dbfread.py. No engine is run:
    Engine.database is replaced by the JSON DESCRIBE DATABASE would print."""

    def engine(self, data: Path, tables: list[dict]) -> M.Engine:
        e = M.Engine(Path("dottalkpp"), data)
        e.database = lambda rel: {t["name"].upper(): t for t in tables}
        return e

    def test_dbfread_reads_decimals(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "N.dbf"
            num_dbf(f)
            self.assertEqual(M.dbf_detail(f)["fields"], [["ID", "C", 8, 0], ["AMT", "N", 8, 2]])

    def test_engine_detail_carries_tags_and_agrees_with_the_header(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "N.dbf")
            e = self.engine(data, [{"name": "N", "records": 1, "flavor": "dbase",
                                    "fields": [{"name": "ID", "type": "C", "length": 8, "decimals": 0},
                                               {"name": "AMT", "type": "N", "length": 8, "decimals": 2}],
                                    "indexes": [{"container": "N.cdx", "format": "CDX",
                                                 "tags": [{"name": "ID", "field": "ID", "unique": True}],
                                                 "lmdb_env": {"present": True}}],
                                    "relations": {"items": []}, "primary_key": ["ID"]}])
            got = e.detail(data / "dbf" / "N.dbf")
            self.assertEqual(got["detail_source"], "engine")
            self.assertEqual(got["indexes"], [{"name": "ID", "on": "ID", "unique": True, "container": "N.cdx",
                                               "format": "CDX", "lmdb": True}])
            self.assertEqual(got["primary_key"], ["ID"])
            self.assertNotIn("cross_check", got)
            self.assertEqual(e.differences, [])

    def test_engine_detail_keeps_stored_display_and_rules_only(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "N.dbf")
            derived = {"caption": {"value": "ID", "prov": "default:name"},
                       "format": {"value": "", "prov": "none"},
                       "hidden": {"value": False, "prov": "default:shown"},
                       "help": {"value": "", "prov": "none"}}
            stored = {"caption": {"value": "Amount", "prov": "domain:MONEY", "msgid": "AmtCap"},
                      "format": {"value": "999.99", "prov": "stored"},
                      "hidden": {"value": False, "prov": "default:shown"},
                      "help": {"value": "In dollars", "prov": "stored"}, "domain": "MONEY"}
            rules = {"source": "schemas (SYSRULE/SYSRULEBIND)",
                     "bindings": [{"field": "AMT", "rule": "POS", "unique": False}],
                     "definitions": [{"name": "POS", "defined_in": "schemas", "descr": "", "required": True,
                                      "min": "0"}]}
            e = self.engine(data, [{"name": "N", "records": 1,
                                    "fields": [dict({"name": "ID", "type": "C", "length": 8, "decimals": 0}, **derived),
                                               dict({"name": "AMT", "type": "N", "length": 8, "decimals": 2}, **stored)],
                                    "rules": rules}])
            got = e.detail(data / "dbf" / "N.dbf")
            self.assertEqual(got["display"], {"AMT": {"caption": "Amount", "msgid": "AmtCap", "format": "999.99",
                                                      "help": "In dollars", "domain": "MONEY",
                                                      "prov": {"caption": "domain:MONEY", "format": "stored",
                                                               "help": "stored"}}})
            self.assertEqual(got["rules"], rules)
            plain = self.engine(data, [{"name": "N", "records": 1,
                                        "fields": [dict({"name": "ID", "type": "C", "length": 8, "decimals": 0},
                                                        **derived),
                                                   {"name": "AMT", "type": "N", "length": 8, "decimals": 2}],
                                        "rules": {"source": "none", "bindings": [], "definitions": []}}])
            got = plain.detail(data / "dbf" / "N.dbf")
            self.assertNotIn("display", got)
            self.assertNotIn("rules", got)

    def test_a_disagreement_is_recorded_not_hidden(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "N.dbf")
            e = self.engine(data, [{"name": "N", "records": 3,
                                    "fields": [{"name": "ID", "type": "C", "length": 8, "decimals": 0},
                                               {"name": "AMT", "type": "N", "length": 8, "decimals": 0}]}])
            got = e.detail(data / "dbf" / "N.dbf")
            self.assertEqual(len(got["cross_check"]), 2)          # fields and rows
            self.assertEqual(len(e.differences), 2)

    def test_a_table_the_engine_does_not_list_falls_back_and_is_counted(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "N.dbf")
            got = self.engine(data, []).detail(data / "dbf" / "N.dbf")
            self.assertEqual(got["detail_source"], "dbfread")

    def test_an_engine_scratch_table_is_not_a_difference(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "FMGRTST.__fldbak.dbf")
            e = self.engine(data, [])
            got = e.detail(data / "dbf" / "FMGRTST.__fldbak.dbf")
            self.assertEqual(got["detail_source"], "dbfread")
            self.assertIn("scratch", got["note"])
            self.assertEqual(e.differences, [])
            self.assertTrue(M.is_engine_scratch_table(Path("X.__FLDTMP.DBF")))
            self.assertFalse(M.is_engine_scratch_table(Path("FLDBAK.dbf")))

    def test_a_folder_the_engine_cannot_describe_falls_back_and_says_why(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d)
            num_dbf(data / "dbf" / "N.dbf")
            fake = data / "fake_engine.py"
            fake.write_text("print('DESCRIBE DATABASE: refused, something went wrong')\n")
            e = M.Engine(Path(sys.executable), data)
            real_run = M.subprocess.run
            M.subprocess.run = lambda args, **kw: real_run([sys.executable, str(fake)], **kw)
            try:
                got = e.detail(data / "dbf" / "N.dbf")
            finally:
                M.subprocess.run = real_run
            self.assertEqual(got["detail_source"], "dbfread")
            self.assertEqual(len(e.failures), 1)
            self.assertIn("refused, something went wrong", e.failures[0])

    def test_without_engine_the_detail_has_no_new_keys(self):
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "N.dbf"
            num_dbf(f)
            M.ENGINE = None
            self.assertNotIn("detail_source", M.table_detail(f))


if __name__ == "__main__":
    unittest.main()
