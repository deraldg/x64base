#!/usr/bin/env python3
"""Tests for tools/passes/schema_audit.py (AIF-193, PASS.SCHEMA.CHECK).

Builds a throwaway git repo with a register, a declared table, an on-disk
table (when a dottalkpp binary is present to make one) and docs.
Run: python -m unittest tools/passes/tests/test_schema_audit.py
"""
from __future__ import annotations

import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "passes"))
import schema_audit as sa  # noqa: E402

HEAD = ",".join(sa.REGISTER_COLS)


def git(cwd: Path, *args: str) -> None:
    subprocess.run(["git", "-C", str(cwd), "-c", "user.email=t@t", "-c", "user.name=t", *args],
                   check=True, capture_output=True)


def engine_exe() -> Path | None:
    for c in (os.environ.get("DOTTALKPP_EXE"), REPO / "dottalkpp" / "bin" / "dottalkpp.exe"):
        if c and Path(c).is_file():
            return Path(c)
    return None


def tiny_dbf(path: Path, fields: list[str]) -> None:
    """A minimal dBASE III table (C(8) fields, no rows): enough for the header reader."""
    import struct
    path.parent.mkdir(parents=True, exist_ok=True)
    hdr_len = 32 + 32 * len(fields) + 1
    rec_len = 1 + 8 * len(fields)
    out = bytearray(struct.pack("<BBBBIHH20x", 0x03, 126, 12, 16, 0, hdr_len, rec_len))
    for f in fields:
        out += struct.pack("<11sc4xBB14x", f.encode("ascii"), b"C", 8, 0)
    out += b"\r\x1a"
    path.write_bytes(bytes(out))


class Tree:
    def __init__(self, d: str):
        self.root = Path(d)
        git(self.root, "init", "-q")
        (self.root / "dottalkpp" / "data" / "scripts").mkdir(parents=True)
        (self.root / "docs").mkdir()
        (self.root / sa.REGISTER_REL).parent.mkdir(parents=True)

    def write(self, rel: str, text: str) -> None:
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")

    def commit(self) -> None:
        git(self.root, "add", "-A")
        git(self.root, "commit", "-qm", "x", "--no-verify")


class Audit(unittest.TestCase):
    def test_declared_table_must_be_registered(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write("dottalkpp/data/scripts/seed.dts", "CREATE X64 SYSNEWTHING ( A C(4) )\n")
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\n")
            t.commit()
            res = sa.audit(t.root)
            self.assertEqual([x["table"] for x in res["tables"]], ["SYSNEWTHING"])
            self.assertEqual([f["key"] for f in res["findings"]], ["PASS.SCHEMA.CHECK:SYSNEWTHING:unregistered"])
            self.assertEqual(sa.check(t.root)[0], "REVIEW")

    def test_registered_with_seed_and_doc_is_ok(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write("dottalkpp/data/scripts/seed.dts", "CREATE X64 SYSNEWTHING ( A C(4) )\n")
            t.write("docs/new.md", "SYSNEWTHING holds A.\n")
            t.write(sa.REGISTER_REL.as_posix(),
                    HEAD + "\nSYSNEWTHING,g,AIF-1,dottalkpp/data/scripts/seed.dts,docs/new.md,\n")
            t.commit()
            v, metric, summary, finds = sa.check(t.root)
            self.assertEqual((v, metric, finds), ("OK", 0.0, []))

    def test_missing_seed_and_doc_are_gaps(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\nSYSX,g,AIF-1,nope.dts,docs/none.md,\n")
            t.commit()
            kinds = sorted(f["key"].rsplit(":", 1)[1] for f in sa.audit(t.root)["findings"])
            self.assertEqual(kinds, ["doc", "seed"])

    def test_doc_must_name_the_table(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write("s.dts", "")
            t.write("docs/other.md", "talks about SYSXY only\n")    # SYSX is not a whole word here
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\nSYSX,g,AIF-1,s.dts,docs/other.md,\n")
            t.commit()
            self.assertEqual([f["key"] for f in sa.audit(t.root)["findings"]], ["PASS.SCHEMA.CHECK:SYSX:doc"])

    def test_generated_catalog_is_never_a_schema_doc(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write("s.dts", "")
            t.write(sa.CATALOG_REL.as_posix(), "SYSX\n")
            t.write(sa.REGISTER_REL.as_posix(), HEAD + f"\nSYSX,g,AIF-1,s.dts,{sa.CATALOG_REL.as_posix()},\n")
            t.commit()
            self.assertIn("PASS.SCHEMA.CHECK:SYSX:doc", [f["key"] for f in sa.audit(t.root)["findings"]])

    def test_duplicate_register_row_refused(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\nSYSX,g,,,,\nsysx,g,,,,\n")
            with self.assertRaises(ValueError):
                sa.audit(t.root)

    def test_pinned_name_is_found_only_in_its_data_dir(self):
        """DQ-0041: a house table whose name does not start SYS (WORKSPACES, DD*) is
        found on disk only in the DATA_DIR the register pins it to."""
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            data = t.root / "dottalkpp" / "data"
            tiny_dbf(data / "sys" / "WORKSPACES.dbf", ["WS_ID", "WS_NAME"])
            tiny_dbf(data / "dbf" / "GROUPS.dbf", ["SAMPLE"])          # a sample table, same name
            tiny_dbf(data / "metadata" / "OTHERS.dbf", ["X"])          # neither SYS nor registered
            t.write("s.dts", "")
            t.write("docs/ws.md", "WORKSPACES has WS_ID.\nGROUPS has GRP_KEY.\n")
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\nWORKSPACES,g,AIF-1,s.dts,docs/ws.md,,sys\n"
                    "GROUPS,g,AIF-1,s.dts,docs/ws.md,,sys\n")
            t.commit()
            res = sa.audit(t.root)
            by = {x["table"]: x for x in res["tables"]}
            self.assertEqual(sorted(by), ["GROUPS", "WORKSPACES"])
            self.assertTrue(by["WORKSPACES"]["on_disk"].endswith("dottalkpp/data/sys/WORKSPACES.dbf"))
            self.assertEqual(by["WORKSPACES"]["fields"], ["WS_ID", "WS_NAME"])
            self.assertIn("fields", by["WORKSPACES"]["gaps"])          # WS_NAME is not in the doc
            self.assertEqual(by["GROUPS"]["on_disk"], "")              # dbf/GROUPS.dbf is not it
            self.assertEqual(by["GROUPS"]["gaps"], ["no-table"])

    def test_skipped_paths(self):
        for rel in ("tmp/SYSA.dbf", "metadata/identity_verify/SYSA.dbf", "_pre_x_backup_1/SYSA.dbf",
                    "datadict_backups/SYSA.dbf"):
            self.assertTrue(sa.skipped(Path(rel)), rel)
        self.assertFalse(sa.skipped(Path("metadata/identity/SYSA.dbf")))

    def test_real_register_parses(self):
        rows = sa.read_register(REPO)
        self.assertGreater(len(rows), 40)


@unittest.skipUnless(engine_exe(), "no dottalkpp binary")
class FieldCoverage(unittest.TestCase):
    def test_every_on_disk_field_must_be_in_the_doc_and_shallowest_copy_wins(self):
        with tempfile.TemporaryDirectory() as d:
            t = Tree(d)
            data = t.root / "dottalkpp" / "data"
            for sub in ("metadata", "data/metadata"):            # real one, and a stray nested copy
                (data / sub).mkdir(parents=True, exist_ok=True)
                script = data / "mk.dts"
                cols = "ALPHA C(4), BETA N(6)" if sub == "metadata" else "ALPHA C(4), GAMMA N(6)"
                # ABSOLUTE path: the engine takes its data root from dottalkpp/bin/../data
                # before the working directory, so a relative SETPATH wrote SYSFC into the
                # REAL data root on Grimwood and this assert failed (2026-12-16; the same
                # trap PR 313 fixed in run_passes.py).
                target = (data / sub).resolve().as_posix()
                script.write_text(f"SET TALK OFF\r\nSETPATH DBF {target}\r\nSELECT 0\r\n"
                                  f"CREATE X64 SYSFC ( {cols} )\r\nUSE\r\nQUIT\r\n", encoding="ascii")
                subprocess.run([str(engine_exe()), "--script", str(script)], cwd=data,
                               capture_output=True, timeout=120, check=False)
            self.assertTrue((data / "metadata" / "SYSFC.dbf").is_file())
            t.write("s.dts", "")
            t.write("docs/fc.md", "SYSFC has ALPHA.\n")
            t.write(sa.REGISTER_REL.as_posix(), HEAD + "\nSYSFC,g,AIF-1,s.dts,docs/fc.md,\n")
            t.commit()
            res = sa.audit(t.root)
            info = res["tables"][0]
            self.assertTrue(info["on_disk"].endswith("dottalkpp/data/metadata/SYSFC.dbf"))
            self.assertEqual(info["fields"], ["ALPHA", "BETA"])
            self.assertIn("BETA", res["findings"][0]["text"])
            self.assertEqual(res["findings"][0]["key"], "PASS.SCHEMA.CHECK:SYSFC:fields")
            text = sa.render_catalog(res, t.root)
            self.assertIn("| BETA | N | 6 | 0 |", text)
            self.assertNotIn(d.replace("\\", "/"), text)                # no machine paths


if __name__ == "__main__":
    unittest.main()
