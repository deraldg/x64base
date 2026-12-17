"""Tests for tools/datasets/pack_datasets.py (DQ-0042)."""
from __future__ import annotations

import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import pack_datasets as P  # noqa: E402


def touch(p: Path, data: bytes = b"x") -> None:
    p.parent.mkdir(parents=True, exist_ok=True)
    p.write_bytes(data)


SPEC = {"id": "schema.demo_bundle", "name": "Demo", "purpose": "test", "licence": "MIT (Someone)",
        "credit": "Derived, not a TPC result.",
        "download": {"root": "systems/demo", "include": ["README.md", "scripts/**", "sf/**"],
                     "exclude": ["sf/lmdb/**"], "regenerate": "run_demo.ps1"}}


class Select(unittest.TestCase):
    def test_include_exclude_and_always_excluded(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            for rel in ("README.md", "other.md", "scripts/gen.py", "scripts/__pycache__/gen.pyc",
                        "sf/dbf/A.dbf", "sf/dbf/A.dbf.lock", "sf/lmdb/A/data.mdb", "sf/feed/a.psv"):
                touch(root / rel)
            got = [p.relative_to(root).as_posix() for p in P.select(root, SPEC["download"]["include"],
                                                                    SPEC["download"]["exclude"])]
            self.assertEqual(["README.md", "scripts/gen.py", "sf/dbf/A.dbf", "sf/feed/a.psv"], got)


class Pack(unittest.TestCase):
    def test_zip_carries_notice_files_and_sha(self):
        with tempfile.TemporaryDirectory() as d:
            data = Path(d) / "data"
            root = data / "systems" / "demo"
            touch(root / "README.md", b"readme")
            touch(root / "sf" / "dbf" / "A.dbf", b"\x30" * 100)
            touch(root / "sf" / "lmdb" / "A" / "data.mdb", b"big")
            z, n, raw = P.pack(SPEC, data, Path(d) / "out", "20261216")
            self.assertEqual("x64base-dataset-demo-bundle-20261216.zip", z.name)
            self.assertEqual((2, 106), (n, raw))
            with zipfile.ZipFile(z) as zf:
                names = zf.namelist()
                note = zf.read(P.NOTICE).decode()
            self.assertEqual([P.NOTICE, "README.md", "sf/dbf/A.dbf"], names)
            self.assertIn("Licence: MIT (Someone)", note)
            self.assertIn("Derived, not a TPC result.", note)
            self.assertIn("run_demo.ps1", note)
            sha = (z.parent / (z.name + ".sha256")).read_text().split()
            self.assertEqual([P.sha256(z), z.name], sha)

    def test_refuses_without_licence(self):
        bad = dict(SPEC, licence="")
        orig = P.REGISTRY
        with tempfile.TemporaryDirectory() as d:
            import yaml
            reg = Path(d) / "r.yaml"
            reg.write_text(yaml.safe_dump({"schemas": [bad]}), encoding="utf-8")
            P.REGISTRY = reg
            try:
                with self.assertRaises(SystemExit):
                    P.families()
            finally:
                P.REGISTRY = orig

    def test_real_registry_blocks_are_complete(self):
        fams = P.families()
        self.assertEqual({"schema.s4style_erp", "schema.tpch_derived", "schema.tpcds_derived",
                          "schema.tpcc_derived"}, {s["id"] for s in fams})
        self.assertNotIn("schema.tpce_derived", {s["id"] for s in fams})


if __name__ == "__main__":
    unittest.main()
