"""Tests for A Machine You Never See: python -m unittest discover -s labtalk/labs/a_machine_you_never_see -p "test_*.py"

They need GnuCOBOL (cobc) and a built DotTalk++. Name DotTalk++ in the DOTTALKPP environment variable, or let the
tests find the staged copy in dottalkpp/bin. Without both, all but the first are skipped, and say so.
Everything is written to temporary folders.
"""
import contextlib
import hashlib
import io
import os
import pathlib
import shutil
import sys
import tempfile
import unittest
from unittest import mock

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "the_card_that_came_back")]
import deck  # noqa: E402
import run_job  # noqa: E402

LESSON = HERE.parents[1] / "lessons/student/a_machine_you_never_see_v0.md"
READY = shutil.which("cobc") and (os.environ.get("DOTTALKPP") or any(p.exists() for p in run_job.STAGED))


class TheDeck(unittest.TestCase):
    def test_the_cards_we_send_are_the_paper_forms(self):
        cards = [line.ljust(80) for line in (HERE / "cards.txt").read_text(encoding="ascii").splitlines()]
        self.assertEqual(cards, [deck.control_card()] + [deck.punch(*line) for line in deck.FORMS])


@unittest.skipUnless(READY, "GnuCOBOL (cobc) or DotTalk++ (set DOTTALKPP to the program) not found")
class TheJob(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.home = pathlib.Path(home.name)
        self.out = self.home / "cloud"
        patch = mock.patch.object(run_job, "OUT", self.out)
        patch.start()
        self.addCleanup(patch.stop)

    def run_cards(self, change=("", ""), **env):
        cards = self.home / "cards.txt"
        text = (HERE / "cards.txt").read_text(encoding="ascii")
        self.assertIn(change[0], text)
        cards.write_text(text.replace(*change, 1), encoding="ascii")
        with contextlib.redirect_stdout(io.StringIO()) as said, mock.patch.dict(os.environ, env):
            run_job.main(cards)
        return said.getvalue()

    def test_the_same_cards_give_the_same_answer_and_it_is_the_one_in_the_lesson(self):
        self.run_cards()
        first = (self.out / "answer.txt").read_bytes()
        self.run_cards()
        self.assertEqual((self.out / "answer.txt").read_bytes(), first)
        self.assertIn(b"\n  -1023.00\n", first)
        self.assertIn(hashlib.sha256(first).hexdigest(), LESSON.read_text(encoding="ascii"))

    def test_the_answer_names_no_computer_and_the_other_paper_does(self):
        self.run_cards(GITHUB_ACTIONS="true", GITHUB_SHA="abc123", GITHUB_RUN_ID="42", RUNNER_NAME="Runner 7")
        answer, machine = ((self.out / name).read_text(encoding="ascii") for name in ("answer.txt", "machine.txt"))
        for word in ("abc123", "Runner 7", "/runs/42"):
            self.assertIn(word, machine)
            self.assertNotIn(word, answer)
        self.assertNotRegex(answer, r"[/\\]")

    def test_two_figures_changed_places_and_nothing_is_posted(self):
        with self.assertRaisesRegex(ValueError, "holds the batch"):
            self.run_cards(("0014000", "0041000"))
        self.assertTrue((self.out / "machine.txt").exists())
        self.assertFalse((self.out / "answer.txt").exists() or (self.out / "books").exists())


if __name__ == "__main__":
    unittest.main()
