#!/usr/bin/env python3
# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: proof that solution.py names a mistake in a solution, and that a broken rule turns its cases red
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: experimental
# entry: python test_solution.py [--engine <dottalkpp>]
# invoked_by: manual
"""Each test breaks the book shelf in one way and looks for the words that say so."""
import contextlib
import io
import shutil
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import solution  # noqa: E402

SHELF = (HERE / "book_shelf" / "solution.yaml").read_text(encoding="utf-8")
ENGINE = Path(sys.argv.pop(sys.argv.index("--engine") + 1)).resolve() if "--engine" in sys.argv else None
if ENGINE:
    sys.argv.remove("--engine")
TRIAL = HERE / "zz_test_only"


def broken(old, new):
    assert SHELF.count(old) >= 1, f"the book shelf no longer has: {old}"
    return SHELF.replace(old, new, 1)


class Case(unittest.TestCase):
    def setUp(self):
        TRIAL.mkdir()               # stops when someone has such a folder: it would be removed below
        self.addCleanup(shutil.rmtree, TRIAL)

    def read(self, text):
        (TRIAL / "solution.yaml").write_text(text, encoding="utf-8")
        return solution.Solution(TRIAL / "solution.yaml")


class Mistakes(Case):
    """What is wrong in the file is named, in a sentence, before anything is made."""

    def test_the_example_is_right(self):
        self.assertEqual(self.read(SHELF).problems, [])

    def test_each_mistake_is_named(self):
        back = "SET BACK = {DAY} WHERE LOAN = {LOAN}"
        for old, new, words in (
                ("  DAYS: 14", "\tDAYS: 14", "line 13"),
                ("  MOST: 2", "  MOST: 2\n  MOST: 3", "MOST is there twice"),
                ("output:", "outputs:", "no such part"),
                ("from BOOKS", "from BOKS", "no other table BOKS"),
                ("Reader, from READERS", "Reader, from LOANS", "no other table LOANS"),
                ("[3, B002, R001", "[3, B009, R001", "B009, which is not in BOOKS"),
                ("[B002, Hatchet", "[B001, Hatchet", "B001 is there twice"),
                ("today-9,", "2026-02-30,", "not a day"),
                ("AUTHOR: [text 30, Author]", "ORDER: [text 30, Author]", "ORDER cannot be a name"),
                ("WHERE BOOK = {BOOK} AND BACK", "WHERE BOOK = {BOK} AND BACK", "{BOK} is nothing here"),
                (back, "SET BACK = {DAY}", "needs a WHERE"),
                (back, back + "; DELETE FROM LOANS", "without ;"),
                ("UPDATE LOANS", "DROP LOANS", "must be an INSERT"),
                ("choose: OUT_NOW", "choose: OUTNOW", "no OUTNOW"),
                ("because: already out", "becaus: already out", "becaus"),
                ("{see: OUT, rows: 3}", "{see: OUTT, rows: 3}", "no output OUTT"),
                ("output:\n", "output:\n  X: hello\n", "X: must hold names")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new)).problems))


@unittest.skipUnless(ENGINE, "give --engine <dottalkpp> to run these")
class Cases(Case):
    """The cases can fail: a case that never goes wrong proves nothing."""

    def wrong(self, text):
        s = self.read(text)
        self.assertEqual(s.problems, [])
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            n = solution.try_cases(s, solution.make(s, TRIAL / "app", ENGINE), ENGINE)
        return n, out.getvalue()

    def test_the_example_goes_as_expected(self):
        n, said = self.wrong(SHELF)
        self.assertEqual(n, 0, said)
        self.assertEqual(said.count("ok    case"), 12)

    def test_a_rule_one_off_is_caught(self):
        n, said = self.wrong(broken("COUNT(*) >= {MOST}", "COUNT(*) > {MOST}"))
        self.assertIn("WRONG case 7", said)

    def test_a_rule_taken_out_is_caught(self):
        n, said = self.wrong(broken("WHERE LOAN = {LOAN} AND LENT > {DAY}", "WHERE LOAN = {LOAN} AND LENT > {DAY} AND LOAN = 0"))
        self.assertIn("WRONG case 8", said)

    def test_a_wrong_list_is_caught(self):
        n, said = self.wrong(broken("< CURRENT_DATE THEN 'LATE'", "> CURRENT_DATE THEN 'LATE'"))
        self.assertIn("STATE is ok", said)

    def test_the_engines_reason_is_shown(self):
        n, said = self.wrong(broken("b.TITLE AS TITLE, COUNT", "b.TITEL AS TITLE, COUNT"))
        self.assertIn("'b.TITEL' was not found", said)

    def test_what_is_typed_stays_a_value(self):
        nasty = "'); DELETE FROM BOOKS; --"
        form = "  RETURN:\n    title: Book came back"
        text = broken(form, "  ADD:\n    title: New book\n    boxes:\n      BOOK: {ask: Number, type: text}\n      TITLE: {ask: Title, type: text}\n" + form)
        text = text.replace("process:\n", "process:\n  ADD:\n    do:\n      - INSERT INTO BOOKS (BOOK, TITLE, AUTHOR) VALUES ({BOOK}, {TITLE}, 'x')\n    say: \"{TITLE} is new\"\n")
        text += (f'  - {{do: ADD, with: {{BOOK: B007, TITLE: "{nasty}"}}, get: done}}\n'
                 f'  - {{see: POPULAR, where: {{BOOK: B007}}, shows: {{TITLE: "{nasty}"}}}}\n'
                 "  - {see: POPULAR, rows: 7}\n"
                 "  - {do: ADD, with: {BOOK: B007, TITLE: Again}, get: refused, because: already one}\n"
                 "  - {do: ADD, with: {BOOK: B00008, TITLE: Long}, get: refused, because: can be 4 letters}\n")
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)


if __name__ == "__main__":
    unittest.main()
