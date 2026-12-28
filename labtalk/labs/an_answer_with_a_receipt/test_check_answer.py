"""Tests for An Answer With a Receipt: python -m unittest discover -s labtalk/labs/an_answer_with_a_receipt -p "test_*.py"

They need GnuCOBOL (cobc) and a built DotTalk++. Name DotTalk++ in the DOTTALKPP environment variable, or let the
tests find the staged copy in dottalkpp/bin. Without both they are skipped, and say so.
The books are made in a temporary folder. No AI is asked.
"""
import contextlib
import copy
import io
import json
import os
import pathlib
import shutil
import sys
import tempfile
import unittest
from unittest import mock

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import check_answer  # noqa: E402
from check_answer import run_job  # noqa: E402

READY = shutil.which("cobc") and (os.environ.get("DOTTALKPP") or any(p.exists() for p in run_job.STAGED))


@unittest.skipUnless(READY, "GnuCOBOL (cobc) or DotTalk++ (set DOTTALKPP to the program) not found")
class TheCheck(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        home = tempfile.TemporaryDirectory()
        cls.addClassCleanup(home.cleanup)
        patch = mock.patch.object(run_job, "OUT", pathlib.Path(home.name) / "cloud")
        patch.start()
        cls.addClassCleanup(patch.stop)
        with contextlib.redirect_stdout(io.StringIO()):
            run_job.main(run_job.HERE / "cards.txt")
        cls.right = json.loads((HERE / "answer_1.json").read_text(encoding="ascii"))

    def wrong(self, answer):
        return [line for good, line in check_answer.check(answer) if good is False]

    def sample(self, number):
        return self.wrong(json.loads((HERE / f"answer_{number}.json").read_text(encoding="ascii")))

    def test_the_four_answers_get_what_the_lesson_says(self):
        self.assertEqual(self.sample(1), [])
        self.assertEqual(self.sample(2), ["The two changes added to the pay: it says 1123.00, the books say -1023.00"])
        self.assertEqual(self.sample(3), ["Housing money, form 00024 line 1: it says 110.00, the books say nothing usable", "entry 00024-1: there is no such entry"])
        self.assertEqual(self.sample(4), [])  # wrong, and every number is shown: a person has to read it

    def test_an_amount_without_a_claim_is_found(self):
        answer = copy.deepcopy(self.right)
        answer["answer"] += " Next month it will be 1,098.00."
        self.assertEqual(self.wrong(answer), ["1,098.00 stands in the answer, and no claim shows it"])
        self.assertTrue(self.wrong(dict(answer, claims=[])))

    def test_only_one_plain_select_is_ever_run(self):
        for sql in ("DELETE FROM ENTRIES", "SELECT AMOUNT FROM ENTRY_LINES\nERASE ENTRIES CONFIRM", "SELECT 1; DELETE FROM ENTRIES", "SELECT &_DATA", ""):
            answer = copy.deepcopy(self.right)
            answer["claims"][1]["sql"] = sql
            with self.subTest(sql), mock.patch.object(check_answer, "run_queries") as run:
                self.assertRegex(self.wrong(answer)[0], "nothing was run")
                run.assert_not_called()

    def test_a_query_must_give_one_value(self):
        for sql in ("SELECT AMOUNT FROM ENTRY_LINES WHERE NUMBER = '100608'", "SELECT ENTRY, AMOUNT FROM ENTRY_LINES WHERE NUMBER = '100608' AND ACCOUNT = '628000'",
                    "SELECT NOTHING FROM NOWHERE"):
            answer = copy.deepcopy(self.right)
            answer["claims"][1]["sql"] = sql
            with self.subTest(sql):
                self.assertEqual(self.wrong(answer), ["Travel money paid back: it says 160.00, the books say nothing usable"])

    def test_the_ai_sees_one_soldier_and_the_books_stay_as_they_were(self):
        before = {p: p.read_bytes() for p in run_job.OUT.rglob("*") if p.is_file()}
        paper = check_answer.ask()
        self.assertIn("00023-2, 19830315, ADDTRV, 225000, -160.00", paper)
        for hidden in ("SPRUCE", "100672", "00022-3"):
            self.assertNotIn(hidden, paper)
        self.sample(1)
        self.assertEqual({p: p.read_bytes() for p in run_job.OUT.rglob("*") if p.is_file()}, before)


if __name__ == "__main__":
    unittest.main()
