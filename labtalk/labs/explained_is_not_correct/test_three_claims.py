#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: labtalk
# layer: test
# owns: offline tests for three_claims.py
# project: project.labtalk.campus
# owner: member.derald
# status: candidate
# entry: python labtalk/labs/explained_is_not_correct/test_three_claims.py
# invoked_by: by hand
"""The readings are what the lesson says they are, and a verdict follows the repository, not a constant."""
import contextlib
import io
import tempfile
import unittest
from pathlib import Path

import three_claims as tc


class ThreeClaims(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.repo = Path(tmp.name)
        tc.make_repo(self.repo)

    def held(self):
        return [c["held"] for c in tc.claims(self.repo)]

    def test_two_explanations_fail_and_one_holds(self):
        self.assertEqual(self.held(), [False, False, True])

    def test_the_first_readings_are_true(self):
        a, b, c = tc.claims(self.repo)
        self.assertEqual((a["reading"], c["reading"]), ("", ""))
        self.assertEqual([x.split(":")[1] for x in b["reading"].splitlines()], ["2", "5", "6"])
        self.assertIn("report.txt", a["answer"])

    def test_without_the_new_file_the_first_explanation_holds(self):
        (self.repo / "report.txt").unlink()
        self.assertEqual(self.held(), [True, False, True])

    def test_with_dark_first_the_second_explanation_holds(self):
        page = self.repo / "page.html"
        lines = page.read_text().splitlines()
        lines[4], lines[5] = lines[5], lines[4]
        page.write_text("\n".join(lines) + "\n")
        self.assertEqual(self.held(), [False, True, True])

    def test_without_the_rule_the_third_explanation_fails(self):
        (self.repo / ".gitignore").write_text("")
        self.assertEqual(self.held(), [False, False, False])

    def test_the_answer_shows_only_on_request(self):
        def run(*args):
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                self.assertEqual(tc.main(list(args)), 0)
            return out.getvalue()
        self.assertNotIn("hold", run())
        self.assertEqual(run("--check").count("did NOT hold"), 2)


if __name__ == "__main__":
    unittest.main()
