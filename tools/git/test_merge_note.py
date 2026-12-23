#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: coordination
# layer: test
# owns: offline tests for tools/git/merge_note.py: the note's wording, the measured spec line, and that pr_queue.py reads its Depends-on line
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python tools/git/test_merge_note.py
# invoked_by: by hand
"""Offline tests for merge_note.py: no GitHub, no engine. Stdlib only:

    python tools/git/test_merge_note.py
"""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import merge_note as mn  # noqa: E402
import pr_queue as pq  # noqa: E402

ENTRY = '    {\n        "%s",\n        "x.dts",\n        "Summary.",\n        false,\n        false\n    },\n'


def table(*names, old=False):
    head, tail = (("constexpr std::array<RegressionSpec, %d> kRegressionSpecs{{\n" % len(names), "\n}};\n")
                  if old else ("constexpr RegressionSpec kRegressionSpecs[] = {\n", "\n};\n"))
    return head + "".join(ENTRY % n for n in names) + tail


class RenderTests(unittest.TestCase):
    def test_nothing_first(self):
        self.assertEqual(mn.render("ArcticTalk", "no", []),
                         "**Safe to merge:** yes, once the checks are green\n- Project: ArcticTalk\n"
                         "- Adds a regression spec: no\n- Depends-on: nothing")

    def test_queue_reads_the_note(self):
        note = mn.render("x64base", "no", [744, 728, 744])
        self.assertIn("yes, after #728, #744", note)
        self.assertEqual(pq.declared_depends(note), [728, 744])
        self.assertEqual(pq.declared_depends(mn.render("x64base", "no", [])), [])

    def test_not_yet_wins(self):
        note = mn.render("x64base", "no", [728], "waiting for a Windows run")
        self.assertTrue(note.startswith("**Safe to merge:** not yet: waiting for a Windows run\n"))
        self.assertEqual(pq.declared_depends(note), [728])


class SpecTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.run_git("init", "-q")

    def tearDown(self):
        self.tmp.cleanup()

    def run_git(self, *args):
        subprocess.run(["git", "-C", str(self.root), "-c", "user.name=t", "-c", "user.email=t@t",
                        "-c", "core.hooksPath=/dev/null", *args], check=True, capture_output=True)

    def commit(self, text):
        path = self.root / mn.ri.REG_CPP
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding="utf-8")
        self.run_git("add", "-A")
        self.run_git("commit", "-q", "-m", "x")
        return mn.git(self.root, "rev-parse", "HEAD").strip()

    def test_added_spec_is_named(self):
        # the lane was cut before the compiler counted the table, and ends after it
        a = mn.specs_at(self.root, self.commit(table("A", "B", old=True)))
        b = mn.specs_at(self.root, self.commit(table("A", "NEW", "B")))
        self.assertEqual(a, ["A", "B"])
        self.assertEqual(mn.spec_line(a, b), "yes, NEW")
        self.assertEqual(mn.spec_line(b, b), "no")

    def test_unreadable_table_is_an_error_not_a_no(self):
        with self.assertRaises(RuntimeError):
            mn.specs_at(self.root, self.commit("int main() {}\n"))

    def test_tree_without_the_engine(self):
        (self.root / "page.mdx").write_text("x")
        self.run_git("add", "-A")
        self.run_git("commit", "-q", "-m", "x")
        self.assertEqual(mn.specs_at(self.root, "HEAD"), [])


if __name__ == "__main__":
    unittest.main()
