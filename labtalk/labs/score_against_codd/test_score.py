"""Tests for Score the Database Against Codd: python -m unittest discover -s labtalk/labs/score_against_codd -p "test_*.py"

They type the lesson's own commands, read from the lesson, and check what it says you will see.
They need a built DotTalk++: name it in DOTTALKPP, or let the tests find the staged copy in dottalkpp/bin. Without one
they are skipped, and say so. The step with pydottalk is checked when Python can import it. All tables go to a
temporary folder.

    python test_score.py transcript     print the whole lesson as it runs, for a proof
"""
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE))
import shed  # noqa: E402

LESSON = ROOT / "labtalk/lessons/student/score_against_codd_v0.md"
DATA = ROOT / "dottalkpp/data"
STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)


def has_pydottalk():
    sys.path[:0] = [str(p) for p in shed.MODULES]
    try:
        import pydottalk  # noqa: F401
    except ImportError:
        return False
    return True


def lesson_commands():
    """(step, command) for every line in the command blocks, from the setup to the last step."""
    text = LESSON.read_text(encoding="ascii")
    text = text[text.index("## Data / Command Setup"):text.index("## Expected Observations")]
    step, commands, inside = 0, [], False
    for line in text.splitlines():
        if line.startswith("```"):
            inside = not inside
        elif inside:
            commands.append((step, line))
        elif found := re.match(r"\*\*(\d+)\.", line):
            step = int(found[1])
    return commands


class Session:
    """One DotTalk++ that stays open, so that other programs can run between two commands."""

    def __init__(self, folder):
        self.folder, self.count = folder, 0
        self.engine = subprocess.Popen([ENGINE], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, cwd=DATA)
        self.type("ECHO READY")

    def type(self, line):
        self.count += 1
        mark = f"@@{self.count}@@"
        self.engine.stdin.write(f"{line}\nECHO {mark}\n")
        self.engine.stdin.flush()
        printed = []
        for answer in self.engine.stdout:
            if mark in answer:
                return "".join(printed)
            printed.append(answer)
        raise AssertionError(f"DotTalk++ stopped at: {line}\n{''.join(printed)}")

    def close(self):
        self.engine.communicate("QUIT\n", timeout=60)
        return self.engine.returncode

    def run(self, line):
        """One line of the lesson, with the temporary folder in place of the one it names."""
        if line.startswith("python shed.py "):
            code = f"import pathlib, shed; shed.{line.split()[2]}({'' if 'sqlite' in line else f'pathlib.Path({str(self.folder)!r})'})"
            done = subprocess.run([sys.executable, "-c", code], cwd=HERE, capture_output=True, text=True, timeout=60)
            return done.stdout + done.stderr
        if line.startswith("DOTSCRIPT "):
            text = (HERE / line.rsplit("/", 1)[1]).read_text(encoding="ascii")
            return "".join(self.run(part) for part in text.splitlines() if part and not part.startswith("*"))
        return self.type(line.replace("&_DATA/tmp/codd/shed", self.folder.as_posix()))


@unittest.skipUnless(ENGINE, "no DotTalk++ found: set DOTTALKPP to the program")
class TheLesson(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        home = tempfile.TemporaryDirectory()
        cls.addClassCleanup(home.cleanup)
        cls.python = has_pydottalk()
        session = Session(pathlib.Path(home.name) / "shed")
        cls.addClassCleanup(session.close)
        cls.answers = [(step, line, session.run(line)) for step, line in lesson_commands()]

    def said(self, step, start):
        """What the lines of one step that begin like this printed."""
        found = [answer for at, line, answer in self.answers if at == step and line.startswith(start)]
        self.assertTrue(found, f"the lesson has no {start!r} in step {step}")
        return found

    def rows(self, printed):
        return [row for row in printed.splitlines() if " | " in row][1:]

    def names(self, printed):
        return re.findall(r"^(?:ASH NORA|BEECH OMAR|CHERRY LENA|ELM PETER)$", printed, re.M)

    def test_1_two_ways_to_the_second_member(self):
        self.assertIn("BEECH OMAR", self.said(1, "? NAME")[0])
        self.assertIn("2", self.said(1, "? RECNO()")[0])
        self.assertEqual(self.names(self.said(1, "SQLSEL")[0]), ["BEECH OMAR"])

    def test_2_unknown_is_not_equal_and_not_different(self):
        self.assertEqual([self.names(a) for a in self.said(2, "SQLSEL")], [[], ["BEECH OMAR"], ["CHERRY LENA", "ELM PETER"]])

    def test_3_the_rule_is_a_row(self):
        rule, command = self.said(3, "SQLSEL")
        self.assertEqual(self.rows(rule), ["LOANS | MEMBERS | UK_MEMBERS | HARD"])
        self.assertEqual(self.rows(command), ["FKEY | command"])

    def test_4_sql_does_not_make_tables(self):
        self.assertIn("SQLSEL: that is not a statement", self.said(4, "SQLSEL CREATE")[0])

    def test_5_an_index_changes_the_first_record_and_not_the_answer(self):
        before, after = self.said(5, "SQLSEL")
        self.assertEqual(self.rows(before), ["L01 | LADDER", "L03 | SAW"])
        self.assertEqual(self.rows(after), self.rows(before))
        self.assertNotIn("CDX seek", before)
        self.assertIn("WHERE access path -- CDX seek", after)
        first, second = self.said(5, "? LOAN")
        self.assertIn("L01", first)
        self.assertIn("L02", second)

    def test_6_a_view_hides_the_split_and_takes_no_change(self):
        before, after = self.said(6, "SQLSEL SELECT")
        self.assertEqual(self.rows(before), ["ASH NORA | 555-0101", "CHERRY LENA | 555-0103"])
        self.assertEqual(self.rows(after), self.rows(before))
        self.assertIn("'RIVERTON' is a view, and a view is read-only.", self.said(6, "SQLSEL UPDATE RIVERTON")[0])

    def test_7_many_rows_change_at_once(self):
        self.assertEqual(self.rows(self.said(7, "SQLSEL SELECT")[0]), ["L01 | 8", "L02 | 3", "L03 | 11", "L04 | 5"])
        self.assertIn("INSERT requires a VALUES clause", self.said(7, "SQLSEL INSERT")[0])

    def test_8_both_languages_keep_the_rule(self):
        for start in ("SQLSEL INSERT", "REPLACE"):
            self.assertIn("23000: MEMBER = M99 names no record of MEMBERS", self.said(8, start)[0])
        self.assertIn("M01", self.said(8, "? MEMBER")[0])

    def test_8_the_back_door_breaks_two_rules(self):
        if not self.python:
            self.skipTest("no pydottalk for this Python")
        everything, by_index = self.said(8, "SQLSEL SELECT")
        self.assertIn("L99 | M99 | GHOST SAW", self.rows(everything))
        self.assertIn("CDX seek", by_index)
        self.assertEqual(self.rows(by_index), [])
        inspected, repaired = self.said(8, "FKEY VALIDATE")
        self.assertIn("record 5: MEMBER = M99", inspected)
        self.assertIn("FKEY VALIDATE: PASS", repaired)

    def test_9_the_row_in_the_catalog_is_the_rule(self):
        with_the_rule_off, with_the_rule_on = self.said(9, "SQLSEL INSERT")
        self.assertIn("INSERT affected 1 row", with_the_rule_off)
        self.assertIn("FKEY VALIDATE: FAILED", self.said(9, "FKEY VALIDATE")[0])
        self.assertIn("23000: MEMBER = M99 names no record of MEMBERS", with_the_rule_on)

    def test_10_sqlite_has_its_own_weak_points(self):
        answer = self.said(10, "python")[0]
        self.assertIn("cannot modify RIVERTON because it is a view", answer)
        self.assertRegex(answer, r"(?s)GHOST SAW'\)\s+-> done.*foreign_keys = ON.*GHOST SAW'\)\s+-> refused")


def transcript():
    with tempfile.TemporaryDirectory() as home:
        session, last = Session(pathlib.Path(home) / "shed"), None
        for step, line in lesson_commands():
            if step != last:
                print(f"\n===== {'Setup' if step == 0 else f'Step {step}'}")
                last = step
            shown = session.run(line).replace(home, "<temporary folder>").replace(str(ROOT), "<project folder>")
            print(f"\n@@{line}\n{shown.rstrip()}")
        print("\nDotTalk++ return code", session.close())


if __name__ == "__main__":
    transcript() if sys.argv[1:] == ["transcript"] else unittest.main()
