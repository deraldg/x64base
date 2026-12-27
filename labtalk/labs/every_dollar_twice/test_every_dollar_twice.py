"""Tests for Every Dollar Twice: python -m unittest discover -s labtalk/labs/every_dollar_twice -p "test_*.py"

The first class needs only Python. The second runs the lesson in DotTalk++: name the program in the DOTTALKPP
environment variable, or let the tests find the staged copy in dottalkpp/bin. Without it they are skipped, and say so.
Everything is written to temporary folders.
"""
import contextlib
import io
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import unittest
from decimal import Decimal

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path[:0] = [str(HERE), str(HERE.parent / "the_card_that_came_back")]
import deck  # noqa: E402
import post  # noqa: E402

STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)
LESSON = ROOT / "labtalk/lessons/student/every_dollar_twice_v0.md"
OWED = {n: Decimal(int(old)) / 100 for n, _, old in deck.SOLDIERS}
for _, _, instruction, number, _, _, amount in deck.FORMS:
    OWED[number] += Decimal(int(amount)) / 100 * (1 if instruction.startswith("ADD") else -1)


def pay_files(folder, **wrong):
    """The three files of a balanced pay run, worked out from the paper forms. wrong: (old, new) text for a file."""
    totals = {}
    for form, *_, amount in deck.FORMS:
        count, total = totals.get(form, (0, 0))
        totals[form] = (count + 1, total + int(amount))
    files = {"soldiers": ["NUMBER,NAME,OLD_PAY,NEW_PAY"] + [f"{n},{name},{int(old) / 100:.2f},{OWED[n]:.2f}" for n, name, old in deck.SOLDIERS],
             "changes": ["FORM,LINE,NUMBER,INSTR,STARTS,AMOUNT"] + [f"{form},{line},{n},{instr},19{date},{int(amount) / 100:.2f}" for form, line, instr, n, _, date, amount in deck.FORMS],
             "forms": ["FORM,LINES,TOTAL"] + [f"{form},{count},{total / 100:.2f}" for form, (count, total) in totals.items()]}
    for name, lines in files.items():
        text = "\n".join(lines) + "\n"
        if name in wrong:
            assert wrong[name][0] in text
            text = text.replace(*wrong[name], 1)
        (folder / f"pay_{name}.csv").write_text(text, encoding="ascii")


def run_post(folder):
    with contextlib.redirect_stdout(io.StringIO()) as said:
        post.main(folder, folder / "books")
    return said.getvalue()


class ThePostingProgram(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.folder = pathlib.Path(home.name)

    def test_every_entry_adds_up_to_zero(self):
        pay_files(self.folder)
        self.assertIn("11 entries with 36 lines", run_post(self.folder))
        sums = {}
        for line in post.table(self.folder / "books/entry_lines.csv"):
            sums[line["ENTRY"]] = sums.get(line["ENTRY"], 0) + Decimal(line["AMOUNT"])
        self.assertEqual(set(sums), {"OPENING"} | {f"{f[0]}-{f[1]}" for f in deck.FORMS})
        self.assertEqual(set(sums.values()), {0})

    def test_a_batch_that_is_not_right_is_not_posted(self):
        for wrong, reason in (({"changes": (",140.00", ",410.00")}, "form 00022"), ({"changes": ("00023,2", "00099,2")}, "form 00023"),
                              ({"soldiers": ("1023.00", "1024.00")}, "soldier 100608"), ({"forms": ("00023,2,260.00\n", "")}, "no paper form for 00023")):
            with self.subTest(reason):
                pay_files(self.folder, **wrong)
                with self.assertRaisesRegex(ValueError, reason):
                    run_post(self.folder)
                self.assertFalse((self.folder / "books").exists())


@unittest.skipUnless(ENGINE, "DotTalk++ not found: set DOTTALKPP to the program")
class TheBooks(unittest.TestCase):
    """The lesson's own script and its own commands, read from the page, so that the page and the test cannot differ."""

    @classmethod
    def setUpClass(cls):
        home = tempfile.TemporaryDirectory()
        cls.addClassCleanup(home.cleanup)
        folder = pathlib.Path(home.name)
        pay_files(folder)
        run_post(folder)
        script = (HERE / "pay_books.dts").read_text(encoding="ascii").replace("&_DATA/tmp/pay_history/books", (folder / "books").as_posix())
        student = LESSON.read_text(encoding="ascii").split("## Student Path")[1].split("## Expected")[0]
        steps = re.split(r"^\*\*(\d)\. ", student, flags=re.M)
        lines = [line for line in script.splitlines() if line and not line.startswith("*")]
        for step, text in zip(steps[1::2], steps[2::2]):
            commands = [c for block in re.findall(r"```text\n(.*?)```", text, flags=re.S) for c in block.splitlines()]
            for count, command in enumerate(commands, 1):
                lines += [f"ECHO STEP {step}.{count} BEGINS", command]
        run = subprocess.run([ENGINE], input="\n".join([*lines, "QUIT", ""]), cwd=ROOT / "dottalkpp/data", capture_output=True, text=True, timeout=120)
        cls.start, *parts = re.split(r"STEP (\d\.\d+) BEGINS", run.stdout)
        cls.said = dict(zip(parts[::2], parts[1::2]))

    def rows(self, step):
        """The records of an answer, without the line of names."""
        return [line.split(" | ") for line in self.said[step].splitlines() if re.match(r"[-\w. ]+( \| [-\w. ]+)+$", line)][1:]

    def test_the_books_balance_and_say_why_a_soldier_is_paid_this_much(self):
        self.assertIn("36 | 0.00", self.start)
        owed = [Decimal(row[4]) for row in self.rows("3.1") if row[3] == "Owed to soldiers"]
        self.assertEqual(sorted(owed), [-913, -160, 50])
        self.assertEqual(-sum(owed), OWED["100608"])

    def test_the_totals_by_account_agree_with_the_paper_forms(self):
        forms = {}
        for _, _, instruction, _, _, _, amount in deck.FORMS:
            forms[instruction] = forms.get(instruction, 0) + Decimal(int(amount)) / 100
        books = {row[0]: Decimal(row[2]) for row in self.rows("4.1")}
        self.assertEqual(books, {"225000": -sum(OWED.values()), "226000": -forms["DEDFAM"], "227000": -forms["DEDBND"],
                                 "620000": Decimal(sum(int(old) for _, _, old in deck.SOLDIERS)) / 100,
                                 "624000": forms["ADDHSG"], "625000": forms["ADDFOD"], "628000": forms["ADDTRV"]})

    def test_half_an_entry_is_found_and_a_whole_one_for_the_wrong_soldier_is_not(self):
        self.assertEqual(self.rows("5.3"), [["00024-1", "125.00"]])
        self.assertEqual((self.rows("5.5"), self.rows("6.3")), ([], []))
        for step in ("5.5", "6.3"):
            self.assertIn("0 row(s) selected", self.said[step])
        self.assertIn("-1148.00", self.said["6.4"])

    def test_the_mistake_is_put_right_and_stays_to_be_read(self):
        self.assertIn("ONE decision", self.said["7.6"])
        self.assertEqual(self.rows("7.8"), [["100608", "-1098.00"], ["100672", f"{-OWED['100672']:.2f}"]])
        self.assertIn("refused -- 23000: ENTRIES ENTRY = 00024-2 is still used by 2 record(s) of ENTRY_LINES", self.said["8.1"])
        self.assertIn("refused -- 23000: ACCOUNTS ACCOUNT = 227000 is still used by", self.said["8.2"])


if __name__ == "__main__":
    unittest.main()
