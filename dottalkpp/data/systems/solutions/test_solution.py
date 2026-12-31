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
import sqlite3
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import solution  # noqa: E402

SHELF = (HERE / "book_shelf" / "solution.yaml").read_text(encoding="utf-8")
ART = (HERE / "art_room" / "solution.yaml").read_text(encoding="utf-8")
SEEDS = (HERE / "seed_club" / "solution.yaml").read_text(encoding="utf-8")
OLD = (HERE / "old_library" / "solution.yaml").read_text(encoding="utf-8")
# the same rules as SQL, which a file may hold too
IN_SQL = SHELF[:SHELF.index("process:")] + """process:
  LEND:
    find:
      title: SELECT TITLE FROM BOOKS WHERE BOOK = {BOOK}
      name:  SELECT NAME FROM READERS WHERE READER = {READER}
    refuse:
      - when: SELECT LOAN FROM LOANS WHERE BOOK = {BOOK} AND BACK IS NULL
        say: "{title} is already out"
      - when: SELECT READER FROM LOANS WHERE READER = {READER} AND BACK IS NULL GROUP BY READER HAVING COUNT(*) >= {MOST}
        say: "{name} already has {MOST} books, and that is the most"
    do:
      - INSERT INTO LOANS (LOAN, BOOK, READER, LENT) VALUES ({new LOANS.LOAN}, {BOOK}, {READER}, {DAY})
    say: "{name} has {title} for {DAYS} days"
  RETURN:
    refuse:
      - when: SELECT LOAN FROM LOANS WHERE LOAN = {LOAN} AND BACK IS NOT NULL
        say: That loan is already back
      - when: SELECT LOAN FROM LOANS WHERE LOAN = {LOAN} AND LENT > {DAY}
        say: It cannot come back before it was lent
    do:
      - UPDATE LOANS SET BACK = {DAY} WHERE LOAN = {LOAN}
    say: Loan {LOAN} is back

""" + SHELF[SHELF.index("# ---- OUTPUT"):]
ENGINE = Path(sys.argv.pop(sys.argv.index("--engine") + 1)).resolve() if "--engine" in sys.argv else None
if ENGINE:
    sys.argv.remove("--engine")
TRIAL = HERE / "zz_test_only"


def broken(old, new, text=IN_SQL):
    assert text.count(old) >= 1, f"the example no longer has: {old}"
    return text.replace(old, new, 1)


class Case(unittest.TestCase):
    def setUp(self):
        TRIAL.mkdir()               # stops when someone has such a folder: it would be removed below
        self.addCleanup(shutil.rmtree, TRIAL)
        shutil.copytree(HERE / "old_library" / "old", TRIAL / "old")

    def read(self, text):
        (TRIAL / "solution.yaml").write_text(text, encoding="utf-8")
        return solution.Solution(TRIAL / "solution.yaml")


class OldFiles(Case):
    """A customer's old file: what is odd in it is named, with its line, and what comes in is what was there."""

    def change(self, name, old, new):
        was = (HERE / "old_library" / "old" / name).read_bytes()
        assert old in was
        (TRIAL / "old" / name).write_bytes(was.replace(old, new, 1))

    def test_the_rows_that_come_in(self):
        s = self.read(OLD)
        self.assertEqual(s.rows["MEMBERS"][2], ["1003", "Cora Example", "2005-01-07", "1250", "child"])
        self.assertEqual(s.rows["MEMBERS"][3][3], "")
        self.assertEqual(s.rows["MEMBERS"][4][1], 'Eva "Evie" Example')
        self.assertEqual(s.rows["BOOKS"][0], ["000012", "Charlotte's Web", "E. B. White", "1999-04-12", "12.99"])
        self.assertEqual(s.rows["LOANS"][1], ["2", "1002", "000040", "2025-12-01", ""])

    def test_what_is_wrong_in_the_solution_is_named(self):
        for old, new, words in (
                ("      left out: [Remarks]           # agreed with the customer: nobody needs them\n", "", "also has Remarks"),
                ("[Remarks]", "[Remark]", "has no column Remark. It has Nr"),
                ("rows: 5 ", "rows: 6 ", "the customer says 6 rows, and old/members.csv has 5"),
                ("      rows: 6\n", "", "needs rows"),
                ("OWES: 1254.25}", "OWES: 1254.26}", "adds up to 1254.25"),
                ("dates: MM/DD/YYYY", "dates: DD/MM/YYYY", "line 2: Joined is 03/14/2019, and that is no day as DD/MM/YYYY"),
                ("dates: MM/DD/YYYY", "dates: MM/DD/YY", "does not say its century"),
                ("empty: [n/a]", "empty: [none]", "line 5: Owes is n/a, and that is no money amount"),
                ("separator: semicolon\n", "separator: comma\n", "Write separator: semicolon"),
                ("NAME:   [text 30, Name]", "NAME:   [text 11, Name]", "line 4: NAME holds at most 11"),
                ("BOUGHT: [date, Bought, may be empty]", "BOUGHT: [date, Bought]", "line 4: BOUGHT is empty"),
                ("price: 65-71", "price: 66-71", "line 1 holds something at place 65"),
                ("title: 7-36", "title: 6-36", "number and title overlap"),
                ("      number: LOAN  ", "      # number: LOAN  ", "nothing fills LOAN"),
                ("number: LOAN", "number: BOOK", "number gives each row the next number"),
                ("file: old/loans.json", "file: ../loans.json", "in the folder of the solution"),
                ("file: old/loans.json", "file: old/loan.json", "there is no file loan.json"),
                ("    import:\n      file: old/loans.json", "    rows: [[1, 1001, B, today, today]]\n    import:\n      file: old/loans.json", "has rows and import")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, OLD)).problems))

    def test_what_is_wrong_in_the_file_is_named(self):
        for name, old, new, words in (
                ("members.csv", b"1002;Ben", b"1002;Ben;", "line 3 has 7 values"),
                ("members.csv", b"1002;Ben", b"1001;Ben", "the key 1001 is there twice"),
                ("members.csv", b"Ben", b"B\xe9n", "line 3 is not utf-8"),
                ("members.csv", b"$3.50", b"3,50", "line 3: Owes is 3,50"),
                ("BOOKS.DAT", b"20010220", b"20010230", "line 2: bought is 20010230"),
                ("BOOKS.DAT", b"0000899", b"0000899 X", "line 2 holds something at place 73"),
                ("loans.json", b'"book": "000013"', b'"book": "000014"', "BOOK 000014, which is not in BOOKS"),
                ("loans.json", b'"in": null}', b'"in": null, "fine": 2}', "also has fine"),
                ("loans.json", b'"in": null}', b'"in": [1]}', "row 2, in holds a list")):
            with self.subTest(words):
                shutil.copytree(HERE / "old_library" / "old", TRIAL / "old", dirs_exist_ok=True)
                self.change(name, old, new)
                self.assertIn(words, "\n".join(self.read(OLD).problems))

    def test_a_habit_on_every_line_is_said_a_few_times(self):
        lines = ["Nr;Full name;Joined;Owes;Kind;Remarks"] + [f"{n};Ana;2020-01-01;1;A;" for n in range(1, 101)]
        (TRIAL / "old" / "members.csv").write_text("\n".join(lines), encoding="utf-8")
        found = [p for p in self.read(OLD.replace("rows: 5 ", "rows: 100 ").replace("      totals: {OWES: 1254.25}\n", "")).problems if p.startswith("kept, MEMBERS")]
        self.assertEqual(len(found), 9)
        self.assertIn("and 92 more like these", found[-1])

    def test_sqlite_and_old_letters(self):
        conn = sqlite3.connect(TRIAL / "old" / "old.db")
        conn.execute("CREATE TABLE Leden (nr INTEGER, naam TEXT, sinds TEXT, open REAL)")
        conn.executemany("INSERT INTO Leden VALUES (?, ?, ?, ?)", [(1, "Jos\u00e9", "2020-01-02 00:00:00", 0.1 + 0.2), (2, "Zo\u00eb", "2021-03-04", None)])
        conn.commit()
        conn.close()
        a, b = OLD.index("    import:\n      file: old/members.csv"), OLD.index("  BOOKS:\n    about")
        there = "    import: {file: old/old.db, table: Leden, rows: 2, number: MEMBER, columns: {NAME: naam, JOINED: sinds, OWES: open, KIND: nr}, change: {KIND: {'1': adult, '2': child}}}\n"
        s = self.read(OLD[:a] + there + OLD[b:])
        self.assertEqual(s.rows["MEMBERS"], [["1", "Jos\u00e9", "2020-01-02", "0.3", "adult"], ["2", "Zo\u00eb", "2021-03-04", "", "child"]])
        self.assertIn("It holds Leden", "\n".join(self.read(OLD[:a] + there.replace("table: Leden, ", "") + OLD[b:]).problems))
        self.change("members.csv", b"Ben", b"B\xe9n")
        s = self.read(OLD.replace("separator: semicolon", "separator: semicolon\n      encoding: windows-1252"))
        self.assertEqual((s.problems, s.rows["MEMBERS"][1][1]), ([], "B\u00e9n Example"))

    def test_the_first_look(self):
        for name, spec, words in (
                ("members.csv", {"separator": "semicolon"}, ("5 rows, 6 columns", "03/14/2019", "money or number, but n/a")),
                ("BOOKS.DAT", {}, ("all 71 letters", "empty in every line: 28, 29")),
                ("loans.json", {}, ("digits with a 0 in front",))):
            with self.subTest(name), contextlib.redirect_stdout(io.StringIO()) as out:
                solution.solution_import.look(TRIAL / "old" / name, spec)
                for w in words:
                    self.assertIn(w, out.getvalue())


class Mistakes(Case):
    """What is wrong in the file is named, in a sentence, before anything is made."""

    def test_the_examples_are_right(self):
        for text in (SHELF, IN_SQL, ART, SEEDS, OLD):
            self.assertEqual(self.read(text).problems, [])
        self.assertEqual(self.read(SHELF).checks, self.read(IN_SQL).checks)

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
                ("pick: OUT_NOW", "pick: OUTNOW", "no OUTNOW"),
                ("because: already out", "becaus: already out", "becaus"),
                ("{see: OUT, rows: 3}", "{see: OUTT, rows: 3}", "no output OUTT"),
                ("output:\n", "output:\n  X: hello\n", "X: must hold names")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new)).problems))


    def test_each_wrong_word_is_named(self):
        for old, new, words in (
                ("- find:  {title: BOOKS.TITLE, name", "- fnd:  {title: BOOKS.TITLE, name", "there is no such word"),
                ("- find:  {title: BOOKS.TITLE, name", "- approve:  {title: BOOKS.TITLE, name", "not built yet"),
                ("title: BOOKS.TITLE, name", "title: BOOKS.TITEL, name", "BOOKS has no column TITEL"),
                ("title: BOOKS.TITLE, name", "title: BOKS.TITLE, name", "BOKS is no kept table"),
                ("title: BOOKS.TITLE, name", "Title: BOOKS.TITLE, name", "small letters"),
                ("title: BOOKS.TITLE, name", "title: LOANS.BACK, name", "needs where: which row of LOANS"),
                ('else: "{title} is already out"', 'else: "{titel} is already out"', "{titel} is nothing here"),
                (', else: "{title} is already out"', "", "needs else"),
                ("{none in: LOANS, where: {BOOK", "{none in: LOANS, were: {BOOK", "does not know were"),
                ('{BOOK: "{BOOK}", BACK: empty}, else: "{title}', '{BOOK: "{BOOK}", BCK: empty}, else: "{title}', "no column BCK"),
                ('fewer than: "{MOST}"', "fewer than: many", "many must be in { }"),
                ('LENT: "{DAY}"}', 'LENT: "{BOOK}"}', "LENT is date, and {BOOK} is text"),
                (', LENT: "{DAY}"}', "}", "also needs LENT"),
                ("LOAN: new", "LOAN: empty", "LOAN may not be empty"),
                ('BACK: "{DAY}"}', 'BACK: "{DAY} + {LOAN} * {DAY}"}', "with a day you can"),
                ('BACK: "{DAY}"}', 'BACK: "{DAY}", LOAN: 7}', "a key stays"),
                ('"{DAY} at least {lent}"', '"{DAY} at least {LOAN}"', "the left side is date and the right side is whole"),
                ('"{DAY} at least {lent}"', '"{DAY} >= {lent}"', "write two sides"),
                ('"{DAY} at least {lent}"', '"__import__(1) at least {lent}"', "cannot be worked out"),
                ("    - say:   Loan {LOAN} is back", "", "has no say"),
                ("    - say:   Loan {LOAN} is back", "    - say:   Loan {LOAN} is back\n    - remove: {in: LOANS}", "say is the last step")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, SHELF)).problems))
        for old, new, words in (
                ("first by: USE_BY,", "", "needs first by or last by"),
                ("spent: SALES.AMOUNT", "spent: SALES.STATE", "only numbers can be added up"),
                ('after: "{spent} + {amount}"', 'after: "{spent} + {name}"', "a text cannot be calculated"),
                ("then: WAITS, else: OK}", "then: WAITS}", "write state as"),
                ("column: JARS", "column: ROOM", "only an amount can be transferred"),
                (", else: There are not that many jars", "", "needs else"),
                ('JARS: "JARS - {QTY}"', 'JARS: "JARS - {price}"', "JARS is whole")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, ART)).problems))
        for old, new, words in (
                ("for each: LINES", "for each: LINE", "LINE is no kept table"),
                ("words: {line: LINE, seed: SEED, qty: QTY}", "words: {line: LINE, seed: SEED}", "{qty} is nothing here"),
                ("qty: QTY}", "qty: QTY, more: QTY}", "two words have the same column"),
                ("column: PACKETS", "column: USE_BY", "only an amount can be split"),
                ("words: {bag: BAG}", "words: {bag: BAG, name: SEED}", "name is there already"),
                ("words: {bag: BAG}", "words: {bag: BAG, left: PACKETS}", "PACKETS needs no word"),
                ("- find:  {amount: ORDERS.AMOUNT}", "- calculate: {amount: \"{qty} + 1\"}", "{qty} is nothing here"),
                ("BAG: \"{bag}\", QTY", "BAG: \"{bags}\", QTY", "SEND, step 4, repeat, step 2, split, step 2, store: {bags} is nothing here"),
                ("          - save: {in: ORDERS, AMOUNT", "          - say: done\n          - save: {in: ORDERS, AMOUNT", "say is the last step"),
                ("    where: {ORDER_NO: \"{ORDER_NO}\"}\n        words", "    were: {ORDER_NO: \"{ORDER_NO}\"}\n        words", "does not know were")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, SEEDS)).problems))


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
        for text, cases in (SHELF, 12), (IN_SQL, 12), (ART, 19), (SEEDS, 17), (OLD, 9):
            n, said = self.wrong(text)
            self.assertEqual(n, 0, said)
            self.assertEqual(said.count("ok    case"), cases)

    def test_a_wrong_word_is_caught(self):
        for text, old, new, words in (
                (SHELF, "fewer than:", "at most:", "WRONG case 7"),
                (SHELF, "{DAY} at least {lent}", "{DAY} is not {lent}", "WRONG case 8"),
                (ART, "first by: USE_BY", "last by: USE_BY", "WRONG case 2"),
                (ART, 'JARS: "at least {QTY}", ', "", "WRONG case 4"),
                (ART, "{after} more than {limit}", "{spent} more than {limit}", "WRONG case 8"),
                (ART, "JARS - {QTY}", "JARS + {QTY}", "WRONG case 2"),
                (SEEDS, "first by: USE_BY", "last by: USE_BY", "WRONG case 2"),
                (SEEDS, "PACKETS - {part}", "PACKETS - {part} + {part}", "WRONG case 8"),
                (SEEDS, ', USE_BY: "at least today"', "", "WRONG case 13")):
            with self.subTest(new):
                self.assertIn(words, self.wrong(broken(old, new, text))[1])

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
        # the same with the word store
        a, b = text.index("    do:\n      - INSERT INTO BOOKS"), text.index("  LEND:\n    find:")
        words = text[:a] + "    - store: {in: BOOKS, BOOK: \"{BOOK}\", TITLE: \"{TITLE}\", AUTHOR: x; y's}\n    - say: \"{TITLE} is new\"\n" + text[b:]
        n, said = self.wrong(words)
        self.assertEqual(n, 0, said)

    def test_a_value_that_came_in_wrong_is_caught(self):
        """The rows are changed between the old file and the engine, by one cent and by one letter."""
        for t, at, new in ("BOOKS", 4, "12.98"), ("MEMBERS", 1, "Ana Exampel"):
            s, out = self.read(OLD), io.StringIO()
            right, s.rows[t][0][at] = s.rows[t][0][at], new
            maker = solution.make(s, TRIAL / "app", ENGINE)
            s.rows[t][0][at] = right
            with contextlib.redirect_stdout(out):
                self.assertGreater(solution.try_cases(s, maker, ENGINE), 0)
            self.assertIn(f"WRONG {t} came in", out.getvalue())

    def test_a_form_can_go_through_only_so_many_rows(self):
        rows = "".join(f"      - [{n}, 3, PEAS, 1]\n" for n in range(5, 506))
        text = SEEDS.replace("      - [4, 2, PEAS, 2]\n", "      - [4, 2, PEAS, 2]\n" + rows).replace("because: has no lines", "because: can go through 500")
        self.assertIn("ok    case 11", self.wrong(text)[1])

    def test_a_key_that_is_not_there(self):
        text = SHELF.replace("READER: {ask: Reader, pick: ALL_READERS}", "READER: {ask: Reader, type: text}").replace(", name: READERS.NAME", "").replace("{name}", "R")
        text += "  - {do: LEND, with: {BOOK: B001, READER: R077}, get: refused, because: There is no READER R077 in READERS}\n"
        text = text.replace("because: already out", "because: out").replace("{NAME: Cora Example, ", "{")
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)


if __name__ == "__main__":
    unittest.main()
