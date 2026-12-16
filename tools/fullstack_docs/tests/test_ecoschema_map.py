# @dottalk.file v1
# subsystem: tools
# layer: test
# owns: self-checks for ecoschema_map.py: proof->subsystem mapping rules and the cross-drive output path
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python -m pytest tools/fullstack_docs/tests/test_ecoschema_map.py
"""Self-checks for tools/fullstack_docs/ecoschema_map.py.

Two defects found 2026-12-14 while regenerating the /eco/ page:
  - the summary line crashed (ValueError) when --out sat on another drive;
  - the proof join read only `source`, so records whose engine files are
    listed under `related` never reached a subsystem.
"""
import os
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

import ecoschema_map as m  # noqa: E402

NAMES = {"cli", "xbase", "xindex", "gui", "bbs"}


class MapProofTest(unittest.TestCase):
    def test_source_path_wins(self):
        p = {"id": "proof.gui.x", "source": "D:/code/ccode/src/cli/cmd_x.cpp",
             "related": ["src/xbase/a.cpp"]}
        self.assertEqual(m.map_proof(p, NAMES), ("source", ["cli"]))

    def test_relative_source_path(self):
        p = {"id": "proof.any.x", "source": "src/xindex/lmdb_backend.cpp"}
        self.assertEqual(m.map_proof(p, NAMES), ("source", ["xindex"]))

    def test_id_segment(self):
        p = {"id": "proof.x64base.bbs.store", "source": "docs/x.md"}
        self.assertEqual(m.map_proof(p, NAMES), ("id", ["bbs"]))

    def test_related_paths_name_every_subsystem_once(self):
        p = {"id": "proof.engine.y", "source": "labtalk/proofs/runs/r.txt",
             "related": ["D:/code/ccode/src/cli/a.cpp",
                         "D:\\code\\ccode\\include\\xbase\\b.hpp",
                         "D:/code/ccode/src/cli/c.cpp",
                         "docs/maintenance/LANE.md"]}
        self.assertEqual(m.map_proof(p, NAMES), ("related", ["cli", "xbase"]))

    def test_no_evidence_stays_unmapped(self):
        # Outside src/ (bindings/odbc at the repo root), a bare top-level
        # header, and a document: none is a subsystem directory.
        p = {"id": "proof.x64base.odbc.z", "source": "docs/x.md",
             "related": ["bindings/odbc/tests/t.cpp", "include/xbase.hpp",
                         "commit 396d8e92c (ODBC-014)"]}
        self.assertEqual(m.map_proof(p, NAMES), ("", []))

    def test_unknown_directory_is_not_a_subsystem(self):
        p = {"id": "proof.q", "related": ["src/nosuchdir/a.cpp"]}
        self.assertEqual(m.map_proof(p, NAMES), ("", []))


ROOTS = [{"path": "src", "name": "dir"}, {"path": "include", "name": "dir"},
         {"path": "bindings", "name": "root/dir"}]


class RootsTest(unittest.TestCase):
    def test_bindings_root_is_namespaced(self):
        names = NAMES | {"bindings/odbc"}
        p = {"id": "proof.x64base.odbc.conn", "source": "labtalk/proofs/runs/x.txt",
             "related": ["D:/code/ccode/bindings/odbc/tests/connection_test.cpp"]}
        self.assertEqual(m.map_proof(p, names, ROOTS), ("related", ["bindings/odbc"]))

    def test_leftmost_root_wins(self):
        names = NAMES | {"bindings/odbc"}
        p = {"id": "proof.q", "source": "bindings/odbc/include/session.hpp"}
        self.assertEqual(m.map_proof(p, names, ROOTS), ("source", ["bindings/odbc"]))

    def test_cli_roots(self):
        self.assertEqual(m.load_roots(["src", "bindings", "gui=dir"]),
                         [{"path": "src", "name": "dir"},
                          {"path": "bindings", "name": "root/dir"},
                          {"path": "gui", "name": "dir"}])
        with self.assertRaises(SystemExit):
            m.load_roots(["src=flat"])

    def test_roots_file_is_the_default(self):
        roots = m.load_roots()
        self.assertEqual(roots[:2], ROOTS[:2])
        self.assertIn({"path": "bindings", "name": "root/dir"}, roots)


class StampTest(unittest.TestCase):
    def test_stamp_is_deterministic_and_engine_is_separate(self):
        root = m.repo_root()
        if not os.path.isfile(os.path.join(root, "labtalk/registries/proofs.yaml")):
            self.skipTest("registry not present")
        roots = m.load_roots()
        a, eng = m.stamp(root, roots)
        b, _ = m.stamp(root, roots)
        self.assertEqual(a, b)
        self.assertEqual(len(a["inputs_digest"]), 64)
        self.assertNotIn("engine", a)
        self.assertIn("commit", eng)

    def test_check_ignores_engine_block(self):
        page = ('x\n  <span class="sub" id="eco-engine">from x64base abc</span>\n'
                '<script type="application/json" id="eco-engine">{"commit": "abc"}</script>\ny\n')
        other = page.replace("abc", "def")
        self.assertEqual(m.strip_engine(page), m.strip_engine(other))
        self.assertEqual(m.strip_engine(page), "x\ny\n")


class JoinTest(unittest.TestCase):
    def test_join_records_basis_and_lists_unmapped(self):
        data = {
            "subsystems": [{"name": n} for n in NAMES],
            "declared_states": {"proven"},
            "proofs": [
                {"id": "proof.a", "state": "proven", "source": "src/cli/a.cpp"},
                {"id": "proof.b", "state": "proven", "source": "doc.md",
                 "related": ["src/xbase/b.cpp", "src/xindex/c.cpp"]},
                {"id": "proof.c", "state": "proven", "source": "doc.md"},
            ],
        }
        jn = m.join_proofs(data)
        self.assertEqual(sorted(jn["by_sub"]), ["cli", "xbase", "xindex"])
        self.assertEqual(jn["basis"][("xindex", "proof.b")], "related")
        self.assertEqual(jn["basis_count"], {"source": 1, "related": 1})
        self.assertEqual([p["id"] for p in jn["unmapped"]], ["proof.c"])


class LiveRegistryTest(unittest.TestCase):
    """The known-mappable records in the real registry must map."""

    def test_known_records_map(self):
        root = m.repo_root()
        if not os.path.isfile(os.path.join(root, "labtalk/registries/proofs.yaml")):
            self.skipTest("registry not present")
        data = m.load(root)
        names = {s["name"] for s in data["subsystems"]}
        jn = m.join_proofs(data)
        mapped = {p["id"] for v in jn["by_sub"].values() for p in v}
        ids = {p["id"] for p in data["proofs"]}
        for pid, sub in (("proof.engine.scan_limit_reports_truncation", "cli"),
                         ("proof.lmdb.mapsize_override_on_attach", "xindex")):
            if pid in ids and sub in names:
                self.assertIn(pid, mapped)
                self.assertIn(pid, {p["id"] for p in jn["by_sub"][sub]})
        # Not tuned to zero: process and ODBC-binding records stay unmapped.
        self.assertGreater(len(mapped), 34)


class DisplayPathTest(unittest.TestCase):
    def test_same_drive_is_relative(self):
        root = os.path.abspath(os.sep)
        self.assertEqual(m.display_path(os.path.join(root, "a", "b.html"), root),
                         os.path.join("a", "b.html"))

    def test_cross_drive_falls_back_to_absolute(self):
        orig = m.os.path.relpath

        def boom(path, start=None):
            raise ValueError("path is on mount 'C:', start on mount 'D:'")

        m.os.path.relpath = boom
        try:
            out = m.display_path("C:/tmp/eco.html", "D:/code/ccode")
        finally:
            m.os.path.relpath = orig
        self.assertEqual(out, os.path.abspath("C:/tmp/eco.html"))


if __name__ == "__main__":
    unittest.main()
