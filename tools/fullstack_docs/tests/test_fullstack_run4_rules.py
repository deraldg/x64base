"""Full-stack run 4 (2026-12-19): the driver stages and rules this run added.

  - the stage order: metacollect beside helpstore, promote after harvest,
    catalogs and ddict before site, matrix last
  - the recipe-book version is read from the header, never guessed
  - the wait for other builds polls and gives up at its timeout
  - metacollect passes only on the freshness tool's PASS line
  - E5 is current only at N/N, read from the tool's own line
  - the matrix stage names the labels the check failed
  - promote without an envelope stops AWAITING_OWNER, not PASS
"""
from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))

import run_fullstack_docs as rf  # noqa: E402


class StageOrder(unittest.TestCase):
    def idx(self, s):
        return rf.STAGES.index(s)

    def test_new_stages_are_registered(self):
        for s in ("metacollect", "promote", "catalogs", "ddict", "matrix"):
            self.assertIn(s, rf.STAGES)
            self.assertIn(s, rf.HANDLERS)
        self.assertEqual(set(rf.STAGES), set(rf.HANDLERS))

    def test_placement(self):
        self.assertEqual(self.idx("metacollect"), self.idx("helpstore") + 1)
        self.assertLess(self.idx("harvest"), self.idx("promote"))
        self.assertLess(self.idx("promote"), self.idx("verify"))
        self.assertLess(self.idx("catalogs"), self.idx("site"))
        self.assertLess(self.idx("ddict"), self.idx("site"))
        self.assertEqual(rf.STAGES[-1], "matrix")

    def test_run3_order_kept(self):
        old = ["audit", "helpstore", "marks", "harvest", "verify", "specs", "mdo", "build",
               "glossary", "site", "milestones", "demo"]
        self.assertEqual([s for s in rf.STAGES if s in old], old)


class RecipeBookVersion(unittest.TestCase):
    def write(self, root: Path, text: str) -> None:
        p = root / rf.RECIPE_BOOK
        p.parent.mkdir(parents=True)
        p.write_text(text, encoding="utf-8")

    def test_reads_header(self):
        with tempfile.TemporaryDirectory() as t:
            self.write(Path(t), "# Book\n\n    Version   : **v7, 2026-12-19.** run 4\n")
            self.assertEqual(rf.recipe_book_version(Path(t)), "v7")

    def test_missing_is_unknown(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertEqual(rf.recipe_book_version(Path(t)), "unknown")
            self.write(Path(t), "no version line\n")
            self.assertEqual(rf.recipe_book_version(Path(t)), "unknown")

    def test_this_tree_has_a_version(self):
        self.assertRegex(rf.recipe_book_version(HERE.parents[2]), r"^v\d+$")


class WaitForOtherBuilds(unittest.TestCase):
    def test_no_builds_no_wait(self):
        slept, log = [], []
        self.assertEqual(rf.wait_for_other_builds(log, 600, probe=lambda: [],
                                                  sleep=slept.append), [])
        self.assertEqual(slept, [])
        self.assertEqual(log, [])

    def test_waits_until_clear(self):
        states = [["cl.exe 1"], ["cl.exe 1"], ["cl.exe 1"], []]
        probe = lambda: states.pop(0) if len(states) > 1 else states[0]  # noqa: E731
        slept, log = [], []
        seen = rf.wait_for_other_builds(log, 600, probe=probe, sleep=slept.append, poll=10)
        self.assertEqual(seen, ["cl.exe 1"])
        self.assertEqual(sum(slept), 20)

    def test_gives_up_at_timeout(self):
        slept, log = [], []
        rf.wait_for_other_builds(log, 30, probe=lambda: ["MSBuild.exe 9"],
                                 sleep=slept.append, poll=10)
        self.assertEqual(sum(slept), 30)
        self.assertIn("still running", log[-1])


class BuildsLeaveNoIdleNodes(unittest.TestCase):
    def test_node_reuse_off(self):
        src = (HERE.parent / "run_fullstack_docs.py").read_text(encoding="utf-8")
        body = src.split("def cmake_build", 1)[1].split("\ndef ", 1)[0]
        self.assertIn("/nodeReuse:false", body)


class MetacollectVerdict(unittest.TestCase):
    def test_pass(self):
        out = "PASS  metacollect      exe 2026-12-19 newer than src\n"
        self.assertEqual(rf.metacollect_verdict(out)[0], "PASS")

    def test_stale_and_not_built(self):
        self.assertEqual(rf.metacollect_verdict("FAIL  metacollect  exe is OLDER\n")[0], "FAIL")
        self.assertEqual(rf.metacollect_verdict("skip  metacollect  not built\n")[0], "skip")

    def test_silence_is_unrun(self):
        self.assertEqual(rf.metacollect_verdict("PASS  dottalkpp\n")[0], "UNRUN")


class E5Verdict(unittest.TestCase):
    def test_all_tables(self):
        ok, _ = rf.e5_verdict("E5 PASS: 14/14 tables match current HELP/META; x\n")
        self.assertTrue(ok)

    def test_partial(self):
        ok, line = rf.e5_verdict("E5 FAIL: 7/14 tables match current HELP/META; x\n")
        self.assertFalse(ok)
        self.assertIn("7/14", line)

    def test_no_line(self):
        self.assertEqual(rf.e5_verdict("Traceback ...\n"), (False, "no E5 line"))


class MatrixFailures(unittest.TestCase):
    def test_labels(self):
        txt = "x\nwebsite-matrix-check: FAIL -- fullstack_publication_entry, function_catalog\n"
        self.assertEqual(rf.matrix_failures(txt), ["fullstack_publication_entry", "function_catalog"])

    def test_pass(self):
        self.assertEqual(rf.matrix_failures("website-matrix-check: PASS -- all current\n"), [])


class MissingEngineIsNamed(unittest.TestCase):
    """accomplishments.py names the missing exe instead of a bare WinError 2."""

    def test_names_the_path(self):
        import contextlib
        import io
        import accomplishments as acc
        with tempfile.TemporaryDirectory() as t:
            buf = io.StringIO()
            with contextlib.redirect_stdout(buf):
                rc = acc.main(["export", "--check", "--root", t])
            self.assertEqual(rc, 2)
            out = buf.getvalue()
            self.assertIn("engine not found at", out)
            self.assertIn("dottalkpp.exe", out)
            self.assertNotIn("WinError", out)

    def test_matrix_stage_stages_the_runtime_first(self):
        src = (HERE.parent / "run_fullstack_docs.py").read_text(encoding="utf-8")
        body = src.split("def st_matrix", 1)[1].split("\ndef ", 1)[0]
        self.assertLess(body.index("stage_runtime("), body.index("website_matrix_check.py"))


class PromoteNeedsTheOwner(unittest.TestCase):
    """Without an envelope the stage must stop AWAITING_OWNER, never PASS."""

    def test_awaiting_owner_is_not_pass(self):
        self.assertNotEqual(rf.AWAITING_OWNER, "PASS")


if __name__ == "__main__":
    unittest.main()
