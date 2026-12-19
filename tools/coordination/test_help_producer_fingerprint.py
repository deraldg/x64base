"""Tests for the HELP-producer content fingerprint and its use in help_build_order_check.

Run: $py12 -m unittest tools.coordination.test_help_producer_fingerprint -v
"""
import io
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import time
import unittest
from contextlib import redirect_stdout

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import help_producer_fingerprint as hpf  # noqa: E402
import help_build_order_check as hboc  # noqa: E402

ROOT = HERE.parents[1]


class Tree:
    """A minimal repo: mined sources, a built exe, a help store."""

    def __init__(self, base: pathlib.Path):
        self.root = base
        self.help = base / "dottalkpp/data/help"
        self.exe = base / "build/src/Release/dottalkpp.exe"
        self.write("src/cli/cmd_a.cpp", b"// @dottalk.usage v1\nint a;\n")
        self.write("include/dotref.hpp", b"#pragma once\n")
        self.write("bindings/odbc/b.h", b"int b;\n")
        self.write("src/tests/ignored.cpp", b"not mined\n")
        self.write("src/notes.md", b"not a source\n")
        self.build_exe()
        self.build_store()

    def write(self, rel, data, when=None):
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
        if when is not None:
            os.utime(p, (when, when))
        return p

    def build_exe(self, when=None):
        self.write("build/src/Release/dottalkpp.exe", b"MZ\0exe", when or time.time() + 10)

    def build_store(self, when=None):
        t = when or time.time() + 20
        for n in ("COMMANDS.dbf", "CMD_ARGS.dbf", "HELP_LINE.dbf", "HELP_TOPIC.dbf"):
            self.write("dottalkpp/data/help/" + n, b"\x03\0" + n.encode(), t)
        self.write("dottalkpp/data/help/commands.dbt", b"\0memo", t)


class FingerprintTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="hpf-test-")
        self.t = Tree(pathlib.Path(self.tmp.name))

    def tearDown(self):
        self.tmp.cleanup()

    def test_selection_follows_the_miner(self):
        rels = [p.relative_to(self.t.root).as_posix() for p in hpf.mined_files(self.t.root)]
        self.assertEqual(["bindings/odbc/b.h", "include/dotref.hpp", "src/cli/cmd_a.cpp"], rels)

    def test_skip_lists_match_the_miner_source(self):
        """The Python selection is a copy of helpdata_source_miner.cpp; pin it."""
        cpp = (ROOT / "src/help/helpdata_source_miner.cpp").read_text(encoding="utf-8", errors="replace")
        block = cpp[cpp.index("is_skipped_dir"):cpp.index("return skip.count")]
        self.assertEqual(hpf.SKIP_DIRS, set(re.findall(r'"([^"]+)"', block)))
        ext = cpp[cpp.index("has_source_extension"):cpp.index("is_skipped_dir")]
        self.assertEqual(hpf.SOURCE_EXT, set(re.findall(r'"(\.[A-Z]+)"', ext)))

    def test_mined_roots_match_the_run_driver(self):
        """The driver's CMDHELP BUILD roots and the fingerprint's walk must agree."""
        drv = (ROOT / "tools/fullstack_docs/run_fullstack_docs.py").read_text(encoding="utf-8")
        roots = re.search(r"^HELP_ROOTS = \[([^\]]*)\]", drv, re.M).group(1)
        self.assertEqual(list(hpf.MINED_ROOTS), re.findall(r'"([^"]+)"', roots))

    def test_no_record_is_none(self):
        self.assertEqual("NONE", hpf.compare(self.t.root, self.t.help)[0])

    def test_relink_with_no_source_change_matches(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.build_exe(time.time() + 60)  # relinked after the store
        self.assertEqual("MATCH", hpf.compare(self.t.root, self.t.help)[0])

    def test_crlf_checkout_matches(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.write("src/cli/cmd_a.cpp", b"// @dottalk.usage v1\r\nint a;\r\n")
        self.assertEqual("MATCH", hpf.compare(self.t.root, self.t.help)[0])

    def test_source_edit_differs(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.write("src/cli/cmd_a.cpp", b"// @dottalk.usage v1\nint a2;\n")
        verdict, detail = hpf.compare(self.t.root, self.t.help)
        self.assertEqual("DIFFER", verdict)
        self.assertIn("inputs changed", detail)

    def test_new_mined_file_differs_and_unmined_does_not(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.write("src/tests/another.cpp", b"still not mined\n")
        self.t.write("docs/x.cpp", b"outside the roots\n")
        self.assertEqual("MATCH", hpf.compare(self.t.root, self.t.help)[0])
        self.t.write("include/new.hpp", b"int n;\n")
        self.assertEqual("DIFFER", hpf.compare(self.t.root, self.t.help)[0])

    def test_store_edit_after_stamp_differs(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.write("dottalkpp/data/help/HELP_LINE.dbf", b"\x03\0changed")
        verdict, detail = hpf.compare(self.t.root, self.t.help)
        self.assertEqual("DIFFER", verdict)
        self.assertIn("store changed", detail)

    def test_stamp_refuses_a_store_that_names_its_build_folder(self):
        t = time.time() + 20
        leak = (self.t.root.as_posix() + "/src/cli/cmd_a.cpp:3 pattern=x").encode()
        self.t.write("dottalkpp/data/help/HELP_LINE.dbf", b"\x03\0" + leak, t)
        with self.assertRaisesRegex(ValueError, "names its build folder"):
            hpf.stamp(self.t.root, self.t.help, self.t.exe)

    def test_relative_source_locations_stamp(self):
        t = time.time() + 20
        self.t.write("dottalkpp/data/help/HELP_LINE.dbf",
                     b"\x03\0../../src/cli/cmd_a.cpp:3 pattern=x", t)
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.assertEqual("MATCH", hpf.compare(self.t.root, self.t.help)[0])

    def test_driver_passes_roots_relative_to_the_data_folder(self):
        drv = (ROOT / "tools/fullstack_docs/run_fullstack_docs.py").read_text(encoding="utf-8")
        self.assertIn('roots = " ".join("../../" + r for r in HELP_ROOTS)', drv)

    def test_stamp_refuses_a_store_older_than_the_exe(self):
        self.t.build_exe(time.time() + 100)
        with self.assertRaisesRegex(ValueError, "predates the exe"):
            hpf.stamp(self.t.root, self.t.help, self.t.exe)

    def test_stamp_refuses_an_exe_older_than_a_source(self):
        self.t.write("src/cli/cmd_a.cpp", b"int later;\n", time.time() + 200)
        with self.assertRaisesRegex(ValueError, "newer than the exe"):
            hpf.stamp(self.t.root, self.t.help, self.t.exe)


@unittest.skipUnless(shutil.which("git"), "git not on PATH")
class TrackedOnlyTests(unittest.TestCase):
    """Inside a git work tree only tracked files are inputs (run 4, 2026-12-19)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="hpf-git-")
        self.t = Tree(pathlib.Path(self.tmp.name))
        git = lambda *a: subprocess.run(["git", "-C", str(self.t.root), *a], check=True,
                                        capture_output=True)
        git("init", "-q")
        git("add", "src", "include", "bindings")
        self.git = git

    def tearDown(self):
        self.tmp.cleanup()

    def test_untracked_source_is_not_an_input(self):
        before = hpf.inputs_fingerprint(self.t.root)
        self.t.write("src/cli/scratch_local.cpp", b"// @dottalk.usage v1\nint scratch;\n")
        self.assertEqual(before, hpf.inputs_fingerprint(self.t.root))
        # The same file counts once it is tracked.
        self.git("add", "src/cli/scratch_local.cpp")
        after = hpf.inputs_fingerprint(self.t.root)
        self.assertNotEqual(before, after)
        self.assertEqual(before[1] + 1, after[1])

    def test_edit_to_a_tracked_file_still_differs(self):
        before = hpf.inputs_fingerprint(self.t.root)
        self.t.write("src/cli/cmd_a.cpp", b"// @dottalk.usage v1\nint a2;\n")
        self.assertNotEqual(before, hpf.inputs_fingerprint(self.t.root))

    def test_outside_a_work_tree_every_file_counts(self):
        self.t.write("src/cli/scratch_local.cpp", b"int scratch;\n")
        self.assertEqual(4, len(hpf.mined_files(self.t.root, tracked=None)))
        self.assertEqual(3, len(hpf.mined_files(self.t.root)))

class BuildOrderCheckTests(unittest.TestCase):
    """help_build_order_check uses the content verdict first, the clock otherwise."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="hboc-test-")
        self.t = Tree(pathlib.Path(self.tmp.name))
        self.saved = (hboc.ROOT, hboc.HELP)
        hboc.ROOT, hboc.HELP = self.t.root, self.t.help

    def tearDown(self):
        hboc.ROOT, hboc.HELP = self.saved
        self.tmp.cleanup()

    def run_check(self):
        rep = hboc.Report()
        hboc.check_store_after_exe(rep, self.t.exe.stat().st_mtime)
        return rep.rows

    def test_relink_fails_by_clock_without_a_record(self):
        self.t.build_exe(time.time() + 60)
        rows = self.run_check()
        self.assertEqual(("FAIL", "store newer than exe"), rows[0][:2])

    def test_relink_passes_by_content_with_a_record(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.build_exe(time.time() + 60)
        rows = self.run_check()
        self.assertEqual(("PASS", "store current (content)"), rows[0][:2])
        self.assertIn("relinked", rows[0][2])

    def test_changed_source_fails_by_content_even_when_the_clock_is_fine(self):
        hpf.stamp(self.t.root, self.t.help, self.t.exe)
        self.t.write("src/cli/cmd_a.cpp", b"int changed;\n")
        rows = self.run_check()
        self.assertEqual(("FAIL", "store current (content)"), rows[0][:2])


if __name__ == "__main__":
    unittest.main()
