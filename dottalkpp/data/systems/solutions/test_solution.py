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
import json
import re
import os
import shutil
import socket
import sqlite3
import ssl
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path
from unittest import mock

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import solution  # noqa: E402
import solution_calendar  # noqa: E402
import solution_diagrams  # noqa: E402
import solution_work  # noqa: E402
import solution_export  # noqa: E402
import solution_paper  # noqa: E402
import solution_send  # noqa: E402

SHELF = (HERE / "book_shelf" / "solution.yaml").read_text(encoding="utf-8")
ART = (HERE / "art_room" / "solution.yaml").read_text(encoding="utf-8")
SEEDS = (HERE / "seed_club" / "solution.yaml").read_text(encoding="utf-8")
SHED = (HERE / "tool_shed" / "solution.yaml").read_text(encoding="utf-8")
PURSE = (HERE / "shared_purse" / "solution.yaml").read_text(encoding="utf-8")
TOYS = (HERE / "toy_library" / "solution.yaml").read_text(encoding="utf-8")
OLD = (HERE / "old_library" / "solution.yaml").read_text(encoding="utf-8")
CALENDAR = (HERE / "case_calendar" / "solution.yaml").read_text(encoding="utf-8")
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
  NEW_BOOK:
    do:
      - INSERT INTO BOOKS (BOOK, TITLE, AUTHOR) VALUES ({BOOK}, {TITLE}, {AUTHOR})
    say: "{TITLE} is on the shelf"
  NEW_READER:
    do:
      - INSERT INTO READERS (READER, NAME) VALUES ({READER}, {NAME})
    say: "{NAME} may borrow now"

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
    """The import part of a solution, before the engine reads the old file."""

    def test_what_is_wrong_in_the_solution_is_named(self):
        for old, new, words in (
                ("      rows: 6\n", "", "needs rows"),
                ("dates: MM/DD/YYYY", "dates: MM/DD/YY", "does not say its century"),
                ("title: 7-36", "title: 6-36", "number and title overlap"),
                ("{number: 1-6", "{the number: 1-6", "a name here is one word"),
                ("KIND: {A: adult", "KIND: {A=1: adult", "without the sign ="),
                ("      number: LOAN  ", "      # number: LOAN  ", "nothing fills LOAN"),
                ("number: LOAN", "number: BOOK", "number gives each row the next number"),
                ("file: old/loans.json", "file: ../loans.json", "in the folder of the solution"),
                ("file: old/loans.json", "file: old/loan.json", "there is no file loan.json"),
                ("    import:\n      file: old/loans.json", "    rows: [[1, 1001, B, today, today]]\n    import:\n      file: old/loans.json", "has rows and import")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, OLD)).problems))

    def test_the_first_look(self):
        for name, spec, words in (
                ("members.csv", {"separator": "semicolon"}, ("5 rows, 6 columns", "03/14/2019", "money or number, but n/a")),
                ("BOOKS.DAT", {}, ("all 71 letters", "empty in every line: 28, 29")),
                ("loans.json", {}, ("digits with a 0 in front",))):
            with self.subTest(name), contextlib.redirect_stdout(io.StringIO()) as out:
                solution.solution_import.look(TRIAL / "old" / name, spec)
                for w in words:
                    self.assertIn(w, out.getvalue())


class NewFiles(Case):
    """What export writes is what the tables hold, or there is no file. The engine writes it, by a map file."""
    COLUMNS = [["K", "Nr", "whole"], ["N", "Name", "text"], ["D", "Day", "date"], ["M", "Owes", "money"], ["Q", "Weight", "number"]]
    ROWS = ("1, 'Eva \"Evie\", Example', '20250103', 1250, 0.125", "22, 'Jos\u00e9; 007', NULL, -0.5, NULL", "3, '007', '19990412', NULL, 12")

    def setUp(self):
        super().setUp()
        if not ENGINE:
            return
        solution.run_script(ENGINE, [f"SET PATH DBF {TRIAL}", "CREATE X64 T (K N(4,0), N C(30), D D NULL, M N(9,2) NULL, Q N(8,3) NULL)", "CLOSE ALL"], TRIAL)
        self.data = solution.AppEngine({"T": {}}, solution.DATA, ENGINE, TRIAL, TRIAL, False)
        self.addCleanup(self.data.close)
        self.stored = [f"INSERT INTO T (K, N, D, M, Q) VALUES ({row})" for row in self.ROWS]        # never committed: a form's file has what the form did

    def files(self, name, select="SELECT * FROM T ORDER BY N DESC", **about):
        f = solution_export.Files(TRIAL / "out", self.data)
        try:
            f.add(name, solution_export.map_file(about, self.COLUMNS, name), select, self.stored)
            said = f.finish()[0].partition(": ")
            self.assertEqual(said[0], "File with 3 rows")
            return Path(said[2]).read_bytes().decode({"windows-1252": "cp1252"}.get(about.get("encoding"), about.get("encoding", "utf-8")))
        finally:
            f.drop()

    @unittest.skipUnless(ENGINE, "needs --engine")
    def test_each_shape(self):
        """Written out by hand, so that no program of ours says what is right."""
        fixed = {"Nr": "1-4", "Name": "5-30", "Day": "31-40", "Owes": "41-48", "Weight": "50-59"}
        jose, eva = "Jos\u00e9; 007", 'Eva "Evie", Example'
        for name, about, want in (
                ("a.csv", {}, f'Nr,Name,Day,Owes,Weight\r\n22,{jose},,-0.50,\r\n1,"Eva ""Evie"", Example",2025-01-03,1250.00,0.125\r\n3,007,1999-04-12,,12.000\r\n'),
                ("a.tsv", {}, f"Nr\tName\tDay\tOwes\tWeight\r\n22\t{jose}\t\t-0.50\t\r\n1\t{eva}\t2025-01-03\t1250.00\t0.125\r\n3\t007\t1999-04-12\t\t12.000\r\n"),
                ("a.psv", {"dates": "DD.MM.YYYY"}, f"Nr|Name|Day|Owes|Weight\r\n22|{jose}||-0.50|\r\n1|{eva}|03.01.2025|1250.00|0.125\r\n3|007|12.04.1999||12.000\r\n"),
                ("b.csv", dict(separator="semicolon", decimal="comma", encoding="windows-1252", dates="MM/DD/YYYY", empty="n/a", cents=["M"]),
                 f'Nr;Name;Day;Owes;Weight\r\n22;"{jose}";n/a;-050;n/a\r\n1;"Eva ""Evie"", Example";01/03/2025;125000;0,125\r\n3;007;04/12/1999;n/a;12,000\r\n'),
                ("a.txt", dict(fixed=fixed, encoding="cp850", dates="YYYYMMDD", cents=["M"]),
                 f"  22{jose:26}{'':10}-0000050{'':11}\r\n   1{eva:26}20250103  00125000      0.125\r\n   3{'007':26}19990412  {'':8}     12.000\r\n"),
                ("c.csv", dict(change={"N": {"007": "Bond"}}, separator="comma"), f'Nr,Name,Day,Owes,Weight\r\n22,{jose},,-0.50,\r\n1,"Eva ""Evie"", Example",2025-01-03,1250.00,0.125\r\n3,Bond,1999-04-12,,12.000\r\n')):
            with self.subTest(name):
                self.assertEqual(self.files(name, **about), want)
        got = json.loads(self.files("a.json"))
        self.assertEqual([list(r.values()) for r in got], [[22, jose, None, -0.5, None], [1, eva, "2025-01-03", 1250, 0.125], [3, "007", "1999-04-12", None, 12]])
        self.assertEqual(self.data.ask("SELECT K FROM T"), [])

    @unittest.skipUnless(ENGINE, "needs --engine")
    def test_what_cannot_be_said_is_refused_and_leaves_no_file(self):
        fixed = {"Nr": "1-1", "Name": "5-30", "Day": "31-40", "Owes": "41-48", "Weight": "50-59"}
        for name, about, words in (("a.txt", dict(fixed=fixed), "a.txt: row 1, Nr has 1 places, and '22' needs 2"),
                                   ("a.csv", dict(encoding="cp437", separator="comma", change={"N": {"007": "\u0416"}}), "has no letter for something in '\u0416'"),
                                   ("a.csv", dict(empty="007"), "N: '007' would come back as ''"),
                                   ("a.tsv", dict(change={"N": {"007": "a\tb"}}), "holds a line break or the separator"),
                                   ("../a.csv", {}, "cannot be the name of a file")):
            with self.subTest(words):
                with self.assertRaises(solution_export.Refused) as no:
                    self.files(name, **about)
                self.assertIn(words, str(no.exception))
                self.assertEqual(list((TRIAL / "out").glob("*")), [])
        with self.assertRaisesRegex(RuntimeError, "did not write a.csv"):
            self.files("a.csv", "SELECT NOPE FROM T")

    @unittest.skipUnless(ENGINE, "needs --engine")
    def test_an_older_file_stays(self):
        first = self.files("a.csv")
        self.files("a.csv", "SELECT * FROM T ORDER BY K")
        self.assertEqual(sorted(p.name for p in (TRIAL / "out").glob("*")), ["a-2.csv", "a.csv"])
        self.assertEqual((TRIAL / "out" / "a.csv").read_bytes().decode(), first)

    def test_a_wrong_step_is_named(self):
        for old, new, words in (
                ("file: out_{MEMBER}.csv", "file: out_{MEMBR}.csv", "{MEMBR} is nothing here"),
                ("file: out_{MEMBER}.csv", "file: ../out.csv", "file needs a plain name"),
                ("file: out_{MEMBER}.csv", "file: out.xlsx", "file needs a plain name that ends with .csv"),
                ("file: out_{MEMBER}.csv", "file: out.txt", ".txt says nothing about its kind"),
                ("columns: {BOOK: Book, LENT: Since}", "columns: {BOOK: Book, LET: Since}", "there is no column LET"),
                ("columns: {BOOK: Book, LENT: Since}", "columns: {BOOK: Book, LENT: Book}", "a name of its own"),
                ("        from: LOANS\n", "        from: LONS\n", "LONS is no kept table or output"),
                ("        cents: [PRICE]\n", "        cents: [TITLE]\n", "only money has cents"),
                ("        cents: [PRICE]\n", "        change: {TITLE: {Hatchet: x, Holes: x}}\n", "nobody could tell them apart"),
                ("{number: 1-6, title: 7-36, author: 37-56, bought: 57-64, price: 65-71}\n        columns: {BOOK: number", "{the number: 1-6, title: 7-36, author: 37-56, bought: 57-64, price: 65-71}\n        columns: {BOOK: the number", "a name here is one word"),
                ("price: 65-71}\n        columns", "prize: 65-71}\n        columns", "fixed must give the first and last place of each"),
                ("same as: old/BOOKS.DAT", "same as: old/BOOKS.TXT", "same as names a file")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, OLD)).problems))

    def test_the_case_calendar_needs_no_words(self):
        """It is about children. The only box for words is a name, it may stay empty, and no form repeats it. No other kept column has room for words."""
        s = self.read(CALENDAR)
        self.assertEqual(s.problems, [])
        typed = {(b, box["needed"]) for plan in s.plan.values() for b, box in plan["boxes"].items() if box["kind"] == "text" and not box["choice"]}
        self.assertEqual(typed, {("NAME", False)})
        self.assertNotIn("{NAME}", "".join(json.dumps(p["rules"]["say"]) + "".join(re.findall(r'"tell": "[^"]*"', json.dumps(p["rules"]))) for p in s.plan.values()))
        room = {(t, c[0]) for t, d in s.tables.items() for c in d["cols"] if c[1].startswith("C") and not any(c[0] in fk[0] for fk in d["fks"]) and t not in ("PEOPLE", "TREES", "CLOCK", "KINDS")}
        self.assertEqual(room, {("CASES", "NAME"), ("CHILDREN", "NAME")})

    def test_what_is_covered_stays_covered(self):
        s = self.read(CALENDAR)
        nobody, ana = (s.seen_by("SELECT c.NAME AS N FROM CHILDREN k JOIN CASES c ON c.CASE_NO = k.CASE_NO", who) for who in (None, s.row_of("P1")))
        self.assertIn("1 = 0", nobody)
        self.assertIn("PERSON = 'P1' AND NAMES = 'Y'", ana)
        self.assertRegex(ana, r"FROM \(SELECT .*CASE WHEN NAME .* FROM CHILDREN\) k JOIN \(SELECT .* FROM CASES\) c ON")
        self.assertRegex(s.seen_by("SELECT NAME FROM CASES WHERE CLOSED IS NULL", None), r"FROM CASES\) CASES WHERE CLOSED")
        for old, new, words in (
                ('  may see: {NAMES: "Y"}\n', "", "say who may see it"),
                ('may see: {NAMES: "Y"}', "may see: {SECRET: Y}", "write a text column of PEOPLE"),
                ("TREE:   [text 10, Case, from TREES]\n      OPENED: [date, Mine since]", "TREE:   [text 10, Case, from TREES]\n      OPENED: [date, Mine since, covered]", "only a text that is not the key"),
                ("{was: CASES.CLOSED, tree: CASES.TREE}\n    - check: {that: \"{was} is empty\"", "{was: CASES.CLOSED, tree: CASES.NAME}\n    - check: {that: \"{was} is empty\"", "a form can fill it, and cannot read it".replace("a form", "A form")),
                ("SELECT CASE_NO, TREE, NAME FROM CASES WHERE CLOSED IS NULL", "SELECT CASE_NO, TREE, NAME FROM TREES t, CASES WHERE CLOSED IS NULL", "with JOIN and not with a comma")):
            with self.subTest(words):
                self.assertIn(words, "\n".join(self.read(broken(old, new, CALENDAR)).problems))


class Drawings(Case):
    """What a person sees is checked by looking. This checks that the drawings keep to the file, and that anchors last."""
    def drawn(self, text):
        folder = TRIAL / "book_shelf"
        folder.mkdir(exist_ok=True)
        (folder / "solution.yaml").write_text(text, encoding="utf-8")
        s = solution.Solution(folder / "solution.yaml")
        self.assertEqual(s.problems, [])
        page = solution_diagrams.write(s).read_text(encoding="utf-8")
        return {a: (ours, dev) for a, _t, _q, ours, dev in solution_diagrams.drawings(s)}, (folder / "diagrams.md").read_text(encoding="utf-8"), page

    def test_the_kept_drawings_are_the_ones_of_the_file(self):
        for name in ("book_shelf", "art_room", "seed_club", "old_library", "tool_shed", "shared_purse", "toy_library", "case_calendar"):
            s = solution.Solution(HERE / name / "solution.yaml")
            kept = (HERE / name / "diagrams.md").read_text(encoding="utf-8")
            self.assertEqual(solution_diagrams.as_md(s, solution_diagrams.drawings(s), kept), kept, f"{name}/diagrams.md is behind: solution.py {name} --draw")

    def test_a_customer_sees_captions_and_a_developer_names(self):
        ours, dev = self.drawn(SHELF)[0]["DIAG-BOOKSHELF-LEND"]
        self.assertIn("is already out", ours)
        self.assertNotIn("LOANS", ours)
        self.assertIn("LOANS", dev)

    def test_an_anchor_stays(self):
        gone = re.sub(r"(?m)^  RETURN:\n(    .*\n)+", "", SHELF)
        gone = re.sub(r"(?m)^.*do: RETURN.*\n", "", gone)
        gone = gone.replace("buttons: [LEND, RETURN, ", "buttons: [LEND, ")
        first = self.drawn(SHELF)[1]
        _all, second, _page = self.drawn(gone)
        again = self.drawn(gone)[1]
        back = self.drawn(SHELF)[1]
        name = '<a id="DIAG-BOOKSHELF-RETURN"></a>'
        self.assertNotIn("## Retired", first)
        self.assertIn(name, second[second.index("## Retired"):])
        self.assertNotIn(name, second[:second.index("## Retired")])
        self.assertEqual((again, back), (second, first))

    def test_lines_are_kept_apart(self):
        """LOANS and WAITING both point at TOOLS and NEIGHBORS: one on each side. A plain list that forms at most add to is named in the output's box."""
        s = solution.Solution(HERE / "tool_shed" / "solution.yaml")
        drawn = {a: ours for a, _t, _q, ours, _dev in solution_diagrams.drawings(s)}
        self.assertRegex(drawn["DIAG-TOOLSHED-DATA"], r"(?m)^  LOANS ---.* TOOLS$")
        self.assertRegex(drawn["DIAG-TOOLSHED-DATA"], r"(?m)^  TOOLS ---.* WAITING$")
        self.assertNotIn("T_TOOLS -->", drawn["DIAG-TOOLSHED-FLOW"])
        self.assertIn("with Tools, Neighbors", drawn["DIAG-TOOLSHED-FLOW"])

    def test_rules_in_sql_are_drawn_too(self):
        ours, dev = self.drawn(IN_SQL)[0]["DIAG-BOOKSHELF-LEND"]
        self.assertIn("is already out", ours)
        self.assertNotIn("SELECT", ours)
        self.assertIn("SELECT", dev)

    def test_no_text_can_end_a_label(self):
        """A quote, bracket or tag in the customer's words is shown, never obeyed."""
        drawn, _md, page = self.drawn(broken("is already out", 'is <script>x</script> #quot; ""] out', SHELF).replace('else: "{title} is <script>x</script> #quot; ""] out"', "else: '{title} is <script>x</script> #quot; \"\"] out'"))
        for text in drawn["DIAG-BOOKSHELF-LEND"]:
            self.assertNotIn("<script>", text)
            for line in text.splitlines():
                self.assertIn(line.count('"'), (0, 2), line)
        self.assertNotIn("<script>x", page)


class Paper(Case):
    """What a paper says is what the rows say, and the sums are of the rows on it."""
    HEADS = dict(heads=["ITEM", "DAY", "COST", "SHOP"], columns=[["ITEM", "What", "text"], ["DAY", "Day", "date"], ["COST", "Cost", "money"]], add=["COST"], text="")
    ROWS = [["Tea & <b>", "20270102", 0.1, "North"], ["Ink", None, 0.2, "North"], ["Pen", "20270103", None, None]]

    def body(self, rows=None, **about):
        return solution_paper.words_of("</style>" + solution_paper.body_of(dict(per=None) | self.HEADS | about, rows or self.ROWS, solution_work.spoken))

    def test_rows_and_totals(self):
        """Written out by hand, so that no program of ours says what is right."""
        self.assertEqual(self.body(), "What Day Cost Tea & <b> 2027-01-02 0.10 Ink 0.20 Pen 2027-01-03 Together 0.30")
        per = dict(column="SHOP", caption="Shop", kind="text")
        self.assertEqual(self.body(per=per, text="One\n\nTwo"), "One Two What Day Cost Tea & <b> 2027-01-02 0.10 Ink 0.20 Together North 0.30 Pen 2027-01-03 Together, no shop 0.00 All together 0.30")
        self.assertEqual(self.body(add=[]), "What Day Cost Tea & <b> 2027-01-02 0.10 Ink 0.20 Pen 2027-01-03")
        self.assertNotIn("<b>", solution_paper.body_of(self.HEADS | dict(per=None), self.ROWS, solution_work.spoken))

    def test_a_paper_is_a_page_of_the_app(self):
        desk = solution_work.Desk(mock.Mock(), {}, TRIAL / "papers")
        desk.firm, desk.office.today.return_value = "A & B", "2027-01-01"
        papers = solution_paper.Papers(desk)
        papers.add("../Bills: x", "<p>one", 1)
        papers.add("Bills, x", "<p>two", 2)
        self.assertFalse((TRIAL / "papers").exists())           # nothing before the tables are written
        self.assertEqual(papers.finish()[:2], ["Paper with 1 row: ../Bills: x", "Paper with 2 rows: Bills, x"])
        self.assertEqual([p.name for p in desk.pages], ["bills-x.html", "bills-x-2.html"])
        page = desk.pages[0].read_text(encoding="utf-8")
        self.assertIn("Made by the app A &amp; B on 2027-01-01.</small>", page)
        self.assertNotIn("PSAP", page)

    def test_a_wrong_step_is_named(self):
        for old, new, words in (
                ("        title: \"Hours and", "        titel: \"Hours and", "needs title"),
                ("        from: LOG\n", "        from: LOGS\n", "LOGS is no kept table or output"),
                ("columns: [DONE, WHAT, TREE, MINUTES, MILES]", "columns: [DONE, WAT, MINUTES, MILES]", "has no column WAT"),
                ("columns: [DONE, WHAT, TREE, MINUTES, MILES]", "columns: {DONE: Day, MINUTES: \"\", MILES: Miles}", "a caption of its own after each"),
                ("columns: [DONE, WHAT, TREE, MINUTES, MILES]", "columns: [MINUTES, MILES]", "Put another one first"),
                ("columns: [DONE, WHAT, TREE, MINUTES, MILES]", "columns: [DONE, MINUTES]", "add up is a list of columns that are on the paper"),
                ("add up: [MINUTES, MILES]", "add up: [WHAT]", "only numbers can be added up"),
                ("        add up: [MINUTES, MILES]\n", "", "total per needs add up"),
                ("total per: TREE", "total per: TREES", "has no column TREES"),
                ("from: LOG\n        columns: [DONE, WHAT, TREE, MINUTES, MILES]", "from: CASES\n        columns: [OPENED, NAME]", "NAME of CASES is covered"),
                ("paper: \"Together Maple 75 18\"", "paper: \"\"", "paper is words that must be on a printed paper")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, CALENDAR)).problems))

    def test_a_covered_name_is_left_out_by_itself(self):
        s = self.read(broken("        from: LOG\n        columns: [DONE, WHAT, TREE, MINUTES, MILES]\n        where: {DONE: [\"at least {SINCE}\", \"at most {UNTIL}\"]}\n        first by: DONE\n        total per: TREE\n        add up: [MINUTES, MILES]\n", "        from: CASES\n", CALENDAR))
        self.assertEqual(s.problems, [])
        paper = next(x["paper"] for x in s.plan["SHEET"]["rules"]["steps"] if "paper" in x)
        self.assertEqual([c[0] for c in paper["columns"]], ["CASE_NO", "TREE", "OPENED", "CLOSED"])


class AtGoogle(Case):
    """The calendar at Google, against the pretend Google that the engine's own test uses (dottalkpp/tools/google/fake_google.py)."""
    ROWS = [["1", "Visit, Maple", "20270106", "15:30"], ["2", 'Report | "50%" && more & Gr\u00fc\u00dfe', "20270107", None], ["3", "Court", "20271231", "23:30"]]

    def events(self, rows=None):
        return [solution_calendar.event(k, title, day, clock, 60, "", "") for k, title, day, clock in (self.ROWS if rows is None else rows)]

    def google(self, signed_in=True):
        """A pretend Google with a client stored here, and somebody signed in."""
        sys.path.insert(0, str(HERE.parents[2] / "tools" / "google"))
        import fake_google
        import google_e2e
        httpd, state, base = fake_google.serve()
        self.addCleanup(httpd.server_close)
        self.addCleanup(httpd.shutdown)
        folder = Path(tempfile.mkdtemp(prefix="solution-"))
        self.addCleanup(shutil.rmtree, folder, True)
        env = mock.patch.dict(os.environ, {"X64BASE_GOOGLE_STATE": str(folder), "X64BASE_GOOGLE_TEST_BASE": base, "NO_PROXY": "127.0.0.1", "no_proxy": "127.0.0.1",
                                           "TZ": "America/Los_Angeles", "SOLUTION_MEMBER": "member.derald", "SOLUTION_PASSWORD": ""})
        env.start()
        self.addCleanup(env.stop)
        if not ENGINE:
            self.skipTest("needs --engine")
        said = solution_calendar.engine(ENGINE, ("member.derald", ""), ["GOOGLE STATUS"], 60)
        if "logged in as" not in said or "http client : none" in said:
            self.skipTest("member.derald has a password here, or this dottalkpp was built without an HTTP client")
        if signed_in:
            client = folder / "client.json"
            client.write_text(json.dumps({"installed": {"client_id": fake_google.CLIENT_ID, "client_secret": fake_google.CLIENT_SECRET}}), encoding="utf-8")
            lines = f"USER LOGIN member.derald\nGOOGLE CLIENT SET FROM {client}\nGOOGLE AUTH FOR CAL NOBROWSER WAIT 30\nQUIT\n"
            run = subprocess.Popen([str(ENGINE)], cwd=solution.DATA, env={**os.environ, "DOTTALK_ALLOW_HOST_COMMANDS": "1", "DOTTALK_ALLOW_NETWORK": "1"},
                                   stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding="utf-8", errors="replace")
            run.stdin.write(lines)
            run.stdin.close()
            said = ""
            for line in run.stdout:
                said += line
                if "/o/oauth2/v2/auth?" in line:
                    threading.Thread(target=google_e2e.browser, args=(line.strip(), "ok"), daemon=True).start()
            run.stdout.close()
            run.wait()
            self.assertIn("calendar permission given", said)
        return state

    def put(self, rows=None):
        calendar = solution_calendar.Calendar("case_calendar")
        calendar.add("Case calendar", self.events(rows))
        said = calendar.finish(ENGINE, TRIAL)
        self.assertEqual(list(TRIAL.glob("google-*")), [])             # the rows do not stay behind
        return said

    def test_a_row_is_an_event(self):
        """Written out by hand. A time past midnight ends the next day, and a day without a time has no end."""
        self.assertEqual([r[1:4] for r in self.events()], [["Visit, Maple", "2027-01-06 15:30", "2027-01-06 16:30"], ['Report / "50%" && more & Gr\u00fc\u00dfe', "2027-01-07", ""],
                                                           ["Court", "2027-12-31 23:30", "2028-01-01 00:30"]])
        for row, words in ((["1", "A", None, None], "A has no day"), (["1", "A", "20270106", "3:30 pm"], "is not a time such as 15:30"), (["1", "", "20270106", None], "needs a key and a title"),
                           (["1", "A" * 201, "20270106", None], "title can be 200 letters long")):
            with self.subTest(words), self.assertRaisesRegex(solution_work.Refused, words):
                self.events([row])
        with self.assertRaisesRegex(solution_work.Refused, "the same key"):
            solution_calendar.Calendar("x").add("x", self.events([self.ROWS[0], self.ROWS[0]]))

    def test_nothing_goes_without_the_switch(self):
        with mock.patch.dict(os.environ, {"SOLUTION_MEMBER": ""}), mock.patch.object(solution_calendar.subprocess, "run") as run:
            with self.assertRaisesRegex(solution_work.Refused, "not started with -Google"):
                self.put()
            run.assert_not_called()

    def test_the_password_is_not_repeated(self):
        self.assertEqual(solution_calendar.told(". USER LOGIN: no secret1 for x\nother secret1\n", ("x", "secret1")), ["USER LOGIN: no ... for x"])
        self.assertTrue(solution_calendar.wrong_login(("member.x", "a && QUIT")) and solution_calendar.wrong_login(("x y", "")))

    def test_the_calendar_follows_the_rows(self):
        google = self.google()
        self.assertEqual(self.put(), ["Google calendar Case calendar (new): 3 added, 0 changed, 0 removed, 0 already right"])
        there = next(iter(google.calendars.values()))["events"]
        self.assertEqual(sorted(e["summary"] for e in there.values() if e.get("status") != "cancelled"), ["Court", 'Report / "50%" && more & Gr\u00fc\u00dfe', "Visit, Maple"])
        self.assertEqual(self.put(), ["Google calendar Case calendar: 0 added, 0 changed, 0 removed, 3 already right"])
        moved = [["1", "Visit, Maple", "20270108", "15:30"], self.ROWS[1]]
        self.assertEqual(self.put(moved), ["Google calendar Case calendar: 0 added, 1 changed, 1 removed, 1 already right"])
        self.assertEqual(self.put([]), ["Google calendar Case calendar: 0 added, 0 changed, 2 removed, 0 already right"])

    def test_who_is_not_ready_is_told(self):
        google = self.google(signed_in=False)
        for member, words in (("member.nobody", "The login did not work"), ("member.derald", "no Google client yet")):
            with self.subTest(words), mock.patch.dict(os.environ, {"SOLUTION_MEMBER": member}), contextlib.redirect_stdout(io.StringIO()) as said:
                self.assertFalse(solution_calendar.ready(ENGINE))
                self.assertIn(words, said.getvalue())
        with self.assertRaisesRegex(RuntimeError, "not signed in"):
            self.put()
        with mock.patch.dict(os.environ, {"SOLUTION_MEMBER": "member.nobody"}), self.assertRaisesRegex(RuntimeError, "login did not work"):
            self.put()
        self.assertEqual(google.calendars, {})

    def test_who_is_ready_is_told(self):
        self.google()
        with contextlib.redirect_stdout(io.StringIO()) as said:
            self.assertTrue(solution_calendar.ready(ENGINE))
        self.assertIn("Google is ready", said.getvalue())

    def test_a_wrong_step_is_named(self):
        for old, new, words in (
                ("        title: [WHAT, TREE]\n", "", "needs title"),
                ("        key: EVENT\n", "", "needs key"),
                ("        day: DAY\n", "        day: WHAT\n", "it must be a day"),
                ("        time: CLOCK\n", "        time: EVENT\n", "a text such as 15:30"),
                ("        minutes: 60\n", "        minutes: 0\n", "from 1 to 1440"),
                ("        name: Case calendar\n", "        name: \"{x}\"\n", "what the calendar is called"),
                ("        from: AGENDA\n        key: EVENT\n        title: [WHAT, TREE]\n        day: DAY\n        time: CLOCK\n", "        from: CASES\n        title: NAME\n        day: OPENED\n", "NAME of CASES is covered"),
                ("    - say:   Your calendar at Google", "    - store: {in: TREES, TREE: Elm}\n    - say:   Your calendar at Google", "calendar goes alone: put store in another form"),
                ('calendar: "15:30 to 16:30 Visit, Maple"', 'calendar: ""', "calendar is words")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, CALENDAR)).problems))


class WhoIsWho(unittest.TestCase):
    """Who is at the keyboard, without the engine: the three ways to know, and that playing somebody is for practice only."""
    ROWS = [["P1", "Ana", "ana"], ["P2", "Ben", "SHOP\\ben"], ["P3", "Cora", None]]

    def me(self, account, practice=False, trial=False, played="", rows=None):
        desk = object.__new__(solution_work.Desk)
        desk.plan = dict(people=dict(table="PEOPLE", key="PERSON", name="NAME", account="ACCOUNT", whole=False, practice=practice))
        desk.office = mock.Mock()
        desk.office.data.ask.return_value = rows or self.ROWS
        with mock.patch.object(solution_work, "account", lambda: account), mock.patch.dict("os.environ", {"SOLUTION_AS": played}):
            return desk.me(trial)

    def test_the_account_of_the_computer_says_who(self):
        self.assertEqual(self.me(("SHOP\\Ana", "Ana"))[0], "P1")
        self.assertEqual(self.me(("SHOP\\ben", "ben")), ("P2", "By Ben (the account SHOP\\ben)"))
        for other in (("HOME\\ben", "ben"), ("x", "x"), ("", "")):       # a ben of another computer is somebody else
            with self.assertRaises(solution_work.Refused):
                self.me(other)
        with self.assertRaises(solution_work.Refused):
            self.me(("ana", "ana"), rows=[["P1", "Ana", "ana"], ["P4", "Dev", "ANA"]])

    def test_nobody_plays_somebody_in_a_real_app(self):
        self.assertEqual(self.me(("ana", "ana"), played="P2")[0], "P1")
        self.assertEqual(self.me(("ana", "ana"), played="P2", practice=True), ("P2", "By Ben (practice, no sign-in)"))
        self.assertEqual(self.me(("ana", "ana"), played="P2", trial=True)[0], "P2")
        with self.assertRaises(solution_work.Refused):
            self.me(("ana", "ana"), played="P9", practice=True)

    def test_this_computer_gives_an_account(self):
        self.assertTrue(all(solution_work.account()))


class PostOffice:
    """A mail server on this computer. It keeps what it gets, and passes nothing on. breaks: it takes a letter and hangs up without an answer."""

    def __init__(self, folder, breaks=False):
        self.got, self.breaks = [], breaks
        cert, key = Path(folder) / "cert.pem", Path(folder) / "key.pem"
        subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2", "-subj", "/CN=127.0.0.1", "-addext", "subjectAltName=IP:127.0.0.1",
                        "-keyout", str(key), "-out", str(cert)], check=True, capture_output=True)
        self.tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.tls.load_cert_chain(cert, key)
        self.door = socket.create_server(("127.0.0.1", 0))
        self.env = dict(SMTP_HOST="127.0.0.1", SMTP_PORT=str(self.door.getsockname()[1]), SMTP_USER="toys@post.house", SMTP_PASS="pretend", SSL_CERT_FILE=str(cert))
        threading.Thread(target=self.open, daemon=True).start()

    def open(self):
        while True:
            try:
                line, _from = self.door.accept()
            except OSError:
                return
            with contextlib.suppress(OSError):
                self.talk(line)
            line.close()

    def talk(self, line):
        line.sendall(b"220 pretend\r\n")
        reader, to = line.makefile("rb"), []
        for raw in iter(reader.readline, b""):
            word = raw.decode().strip()
            if word == "STARTTLS":
                line.sendall(b"220 go on\r\n")
                line = self.tls.wrap_socket(line, server_side=True)
                reader.close()
                reader = line.makefile("rb")
                with line:
                    return self.letters(line, reader, to)
            line.sendall(b"250-pretend\r\n250 STARTTLS\r\n")

    def letters(self, line, reader, to):
        for raw in iter(reader.readline, b""):
            word = raw.decode().strip()
            word = word[:4].upper() + word[4:]
            if word.startswith("EHLO"):
                line.sendall(b"250-pretend\r\n250 AUTH PLAIN\r\n")
            elif word.startswith("AUTH"):
                line.sendall(b"235 yes\r\n")
            elif word == "DATA":
                line.sendall(b"354 go on\r\n")
                text = b"".join(iter(reader.readline, b".\r\n"))
                self.got.append((to[-1], text))
                if self.breaks:
                    return
                line.sendall(b"250 kept\r\n")
            else:
                if word.startswith("RCPT"):
                    to.append(word.partition("<")[2].partition(">")[0])
                line.sendall(b"221 bye\r\n" if word == "QUIT" else b"250 ok\r\n")


class Outbox(unittest.TestCase):
    """A letter leaves only when a person says so, once, and as it was shown."""

    def setUp(self):
        kept = tempfile.TemporaryDirectory()
        self.addCleanup(kept.cleanup)
        self.app = Path(kept.name)
        self.box = self.app / "outbox"

    def put(self, to="ada@toys.house", subject="Kite is late", text="Dear Ada,\n\nbring it back, 100% & soon."):
        letters = solution_send.Letters(self.box)
        letters.add(to, subject, text)
        return letters.finish()

    def go(self, *answers, program="no such program", env=None, to_me=False):
        """What the screen showed. answers: what the person typed. Nobody types after the last."""
        typed, screen = iter(answers), io.StringIO()

        def ask(shown):
            screen.write(shown)
            if (a := next(typed, None)) is None:
                raise EOFError
            return a
        env = env if env is not None else dict(SMTP_USER="toys@post.house", SMTP_PASS="pretend")
        with contextlib.redirect_stdout(screen), mock.patch.dict(os.environ, env):
            self.assertEqual(solution_send.outbox(self.app, program, to_me, ask, lambda _shown: ""), 0)
        return screen.getvalue()

    def names(self):
        return sorted(p.relative_to(self.box).as_posix() for p in self.box.rglob("*") if p.is_file())

    def test_a_letter_waits_and_a_refused_form_leaves_none(self):
        self.assertEqual(self.put(), ["Letter 0001 to ada@toys.house waits in the outbox"])
        letters = solution_send.Letters(self.box)
        letters.add("bo@toys.house", "One more", "x")
        self.assertEqual(self.names(), ["0001.txt", "0002.draft"])
        letters.drop()
        self.assertEqual(self.names(), ["0001.txt"])
        for to in ("", "ada", "a@b", "a@toys.house,b@toys.house", "a@toys.house SUBJECT x", "a@toys.house\nQUIT", "-to@x y.house"):
            with self.subTest(to=to), self.assertRaises(solution_send.Refused):
                self.put(to)

    def test_nothing_goes_without_a_yes(self):
        for _ in range(3):
            self.put()
        with mock.patch.object(solution_send, "hand_over", side_effect=AssertionError("it was sent")):
            self.assertIn("nothing is sent", self.go())
            self.assertIn("0 sent, 3 waiting", self.go("", "no", "Y es"))
            self.assertIn("0 sent, 3 waiting", self.go("q"))
            self.assertIn("0 sent, 2 waiting", self.go("", "x", ""))
        self.assertEqual(self.names(), ["0001.txt", "0003.txt", "aside/0002.txt"])
        self.put()
        self.assertIn("0004.txt", self.names())         # a number is not used again

    def test_an_example_address_is_never_written_to(self):
        for to in ("ada@example.com", "ada@mail.example.org", "ada@toys.test", "ada@toys.EXAMPLE"):
            self.put(to)
        said = self.go("y", "y", "y", "y")
        self.assertEqual(said.count("nobody can have that address"), 4)
        self.assertNotIn("Send it?", said)

    def test_what_is_shown_is_what_goes(self):
        self.put(subject='"Big & Small" 50%\r\nBcc: x@toys.house', text="one\x1b[2Jtwo\rthree\n")
        said = self.go()
        self.assertIn("Subject: 'Big and Small' 50 percent Bcc: x@toys.house\n", said)
        self.assertNotIn("\x1b", said)
        self.assertIn("  | one [2Jtwo\n  | three", said)

    def test_no_mail_settings(self):
        self.put()
        with mock.patch.object(solution_send, "mail_settings", return_value=None):
            said = self.go("y")
        self.assertNotIn("Send it?", said)
        self.assertIn("when this computer has mail settings", said)
        self.assertEqual(self.names(), ["0001.txt"])

    def test_a_try_that_broke_off_is_not_tried_again(self):
        self.put()
        (self.box / "0001.txt").rename(self.box / "0001.sending")
        said = self.go("y")
        self.assertIn("may have gone, or not", said)
        self.assertIn("No letter waits", said)

    def office(self, **how):
        if not ENGINE or not shutil.which("openssl"):
            self.skipTest("needs --engine and openssl")
        at = PostOffice(self.app, **how)
        self.addCleanup(at.door.close)
        return at

    def sent(self, *answers, **how):
        said = self.go(*answers, program=ENGINE, **how)
        if "refused for" in said:
            self.skipTest("member.derald has a password here, and a test has none")
        return said

    def test_the_engine_sends_it_once(self):
        at = self.office()
        self.put(text="Dear Ada,\n\nbring it back, 100% & soon. Gr\u00fc\u00dfe")
        self.put("bo@toys.house", "A marble run; it's late -- $x {y} `z` \u00e9", "two")
        said = self.sent("y", "member.derald", "y", env=at.env)
        self.assertIn("2 sent, 0 waiting", said)
        self.assertEqual([to for to, _text in at.got], ["ada@toys.house", "bo@toys.house"])
        import email
        import email.policy
        first, second = (email.message_from_bytes(text, policy=email.policy.default) for _to, text in at.got)
        self.assertEqual((first["From"], first["To"], first["Subject"]), ("toys@post.house", "ada@toys.house", "Kite is late"))
        self.assertEqual(first.get_content().replace("\r", "").strip(), "Dear Ada,\n\nbring it back, 100% & soon. Gr\u00fc\u00dfe")
        self.assertEqual(second["Subject"], "A marble run; it's late -- $x {y} `z` \u00e9")
        self.assertEqual([n for n in self.names()], ["sent/0001.txt", "sent/0002.txt"])
        self.assertIn("No letter waits", self.go("y"))
        self.assertEqual(len(at.got), 2)

    def test_a_trial_goes_to_the_sender(self):
        at = self.office()
        self.put("ada@example.com")
        said = self.sent("y", "member.derald", env=at.env, to_me=True)
        self.assertIn("the letter still waits", said)
        self.assertEqual([to for to, _text in at.got], ["toys@post.house"])
        self.assertEqual(self.names(), ["0001.txt"])

    def test_who_is_not_logged_in_sends_nothing(self):
        at = self.office()
        self.put()
        said = self.go("y", "member.nobody", program=ENGINE, env=at.env)
        self.assertIn("Not sent, and it still waits", said)
        self.assertEqual((at.got, self.names()), ([], ["0001.txt"]))

    def test_no_answer_is_no_proof(self):
        at = self.office(breaks=True)
        self.put()
        said = self.sent("y", "member.derald", env=at.env)
        self.assertIn("Nobody knows whether it went", said)
        self.assertEqual((len(at.got), self.names()), (1, ["0001.sending"]))


class Mistakes(Case):
    """What is wrong in the file is named, in a sentence, before anything is made."""

    def test_the_examples_are_right(self):
        for text in (SHELF, IN_SQL, ART, SEEDS, SHED, OLD, PURSE):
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


    def test_a_yes_that_proves_nothing_is_named(self):
        """Ways in which the person who asks could also approve, or write somebody else's yes."""
        for old, new, words in (
                ("people:\n  in: PEOPLE\n  account: ACCOUNT\n  practice: yes", "#", "Add a part people"),
                ("  in: PEOPLE\n", "  in: PEPLE\n", "no kept table PEPLE"),
                ("account: ACCOUNT", "account: ACOUNT", "no text column ACOUNT"),
                ("singer, N, dev]", "singer, N, ANA]", "the account ANA belongs to two people"),
                ('WHO: "{me}"', "WHO: P2", "Only a store can fill it"),
                ('ASKED: "{today}"}', 'ASKED: "{today}", AGREED_BY: "{me}"}', "Only approve can fill it"),
                ('PAID: "{today}"}', 'PAID: "{today}", AGREED_BY: P3}', "Only approve can fill it"),
                ('PAID: "{today}"}', 'PAID: "{today}", WHO: "{me}"}', "Only a store can fill it"),
                ('- save:  {in: REQUESTS, PAID: "{today}"}', "- run: UPDATE REQUESTS SET AGREED_BY = 'P3' WHERE REQUEST = {REQUEST}", "not with SQL"),
                ("asked by: WHO", "asked by: WHAT", "WHAT must say who it was"),
                ("approved by: AGREED_BY", "approved by: WHO", "must be another column that may be empty"),
                ("on: AGREED_ON", "on: ASKED", "must be a date that may be empty"),
                ("        else: Only the board can agree\n", "", "Write both or neither"),
                ("{do: PAY, as: P3, with: {REQUEST: 2}", "{do: PAY, with: {REQUEST: 2}", "needs as: who presses the button"),
                ("{do: PAY, as: P3, with: {REQUEST: 2}", "{do: PAY, as: P7, with: {REQUEST: 2}", "starts without P7"),
                ("- find:  {job: PEOPLE.JOB", "- find:  {me: PEOPLE.JOB", "me cannot be a name here")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, PURSE)).problems))
        self.assertEqual(self.read(broken('PAID: "{today}"}', 'PAID: "{today}", AGREED_BY: empty}', PURSE)).problems, [])

    def test_a_wrong_letter_is_named(self):
        for old, new, words in (
                ('to: "{mail}"', 'to: ada at toys', "to is one mail address"),
                ('to: "{mail}"', 'to: "{due}"', "to is one mail address"),
                ('to: "{mail}"', 'to: "{nobody}"', "to is one mail address"),
                ('to: "{mail}"\n', 'to: "{mail}"\n              file: x.csv\n', "nothing can be added to it"),
                ('subject: "{toy} is late"', 'subject: "{toi} is late"', "{toi} is nothing here"),
                ('              subject: "{toy} is late"\n', "", "needs subject"),
                ("Dear {name},", "Dear {nam},", "{nam} is nothing here"),
                ("letter: \"To: ada", "get: done, letter: \"To: ada", "twice"),
                ("get: refused, because: Nobody needs a letter", "get: refused, because: Nobody needs a letter, letter: x", "letter is words that must be in a letter"),
                ("< CURRENT_DATE ORDER", "< {today} ORDER", "write CURRENT_DATE for today")):
            with self.subTest(old=old, new=new):
                self.assertRegex("\n".join(self.read(broken(old, new, TOYS)).problems), re.escape(words))

    def test_each_wrong_word_is_named(self):
        for old, new, words in (
                ("- find:  {title: BOOKS.TITLE, name", "- fnd:  {title: BOOKS.TITLE, name", "there is no such word"),
                ("- find:  {title: BOOKS.TITLE, name", "- pick:  {title: BOOKS.TITLE, name", "a person picks in a box"),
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
        for old, new, words in (
                ('if: "{line} more than 0"', 'if: "{lines} more than 0"', "{lines} is nothing here"),
                ('if: "{line} more than 0"', 'if: "{line} more than 0"\n        do: []', "does not know do beside if, then and else"),
                ('          - say:    "Keep the {tool} for {name}. {rest} more on the list."\n', "", "must both end with say, or neither. then has none"),
                ('        else:\n          - say:    The {tool} goes in the shed.\n', "", "must both end with say, or neither. else has none"),
                ('        else:\n          - say:    The {tool} goes in the shed.\n', "        else: SHED\n", "write under else a list of steps"),
                ("The {tool} goes in the shed.\n", "The {tool} goes in the shed.\n    - say: done\n", "say is the last step"),
                ("The {tool} goes in the shed.", "The {tool} goes to {name}", "RETURN: {name} is nothing here"),
                ('- save:   {in: WAITING, where: {WAIT: "{next}"}', '- save:   {in: WAITING, where: {WAIT: "{nxt}"}', "RETURN, step 6, decide, then, step 4, save")):
            with self.subTest(new):
                self.assertIn(words, "\n".join(self.read(broken(old, new, SHED)).problems))
        # a word that both ways give, of one kind, is known after them. One that only one way gives is not
        a = SHED.index('    - total: {line: WAITING'); b = SHED.index("  NEW_TOOL:\n    - store")
        rest = ('    - decide:\n        if: "{which} is T1"\n        then:\n          - calculate: {n: "1 + 1", m: "2"}\n        else:\n          - calculate: {n: "5"}\n    - say: "%s"\n')
        self.assertEqual(self.read(SHED[:a] + rest % "{n}" + SHED[b:]).problems, [])
        self.assertIn("{m} is nothing here", "\n".join(self.read(SHED[:a] + rest % "{m}" + SHED[b:]).problems))
        self.assertIn("Give it another name", "\n".join(self.read(SHED[:a] + (rest % "{n}").replace('"5"', '"1 / 2"') + SHED[b:]).problems))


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
        for text, cases in (SHELF, 16), (IN_SQL, 16), (ART, 24), (SEEDS, 23), (SHED, 19), (OLD, 16), (PURSE, 13), (TOYS, 14):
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
                (SHED, "first by: WAIT", "last by: WAIT", "WRONG case 7"),
                (SHED, '"{out} + {held} more than 0"', '"{out} more than 0"', "WRONG case 10"),
                (SHED, '"{line} more than 0"', '"{line} is 0"', "WRONG case 7"),
                (SHED, '"{listed} is 1"', '"{listed} is 5"', "WRONG case 12"),
                (PURSE, 'who: {BOARD: "Y"}', 'who: {BOARD: "not X"}', "WRONG case 4"),
                (PURSE, "{job} is treasurer", "{job} is not singer", "WRONG case 10"),
                (SEEDS, "PACKETS - {part}", "PACKETS - {part} + {part}", "WRONG case 8"),
                (SEEDS, ', USE_BY: "at least today"', "", "WRONG case 13")):
            with self.subTest(new):
                self.assertIn(words, self.wrong(broken(old, new, text))[1])

    def test_a_changed_letter_is_caught(self):
        for old, new, words in (('subject: "{toy} is late"', 'subject: "{toy} is very late"', "A letter says not"), ("          - save: {in: LOANS, where: {LOAN: \"{loan}\"}, REMINDED: \"{today}\"}\n", "", "you expected refused")):
            with self.subTest(new=new):
                n, said = self.wrong(broken(old, new, TOYS))
                self.assertGreater(n, 0)
                self.assertIn(words, said)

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
        text += (f'  - {{do: ADD, with: {{BOOK: B010, TITLE: "{nasty}"}}, get: done}}\n'
                 f'  - {{see: POPULAR, where: {{BOOK: B010}}, shows: {{TITLE: "{nasty}"}}}}\n'
                 "  - {see: POPULAR, rows: 8}\n"
                 "  - {do: ADD, with: {BOOK: B010, TITLE: Again}, get: refused, because: already one}\n"
                 "  - {do: ADD, with: {BOOK: B00008, TITLE: Long}, get: refused, because: can be 4 letters}\n")
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)
        # the same with the word store
        a, b = text.index("    do:\n      - INSERT INTO BOOKS"), text.index("  LEND:\n    find:")
        words = text[:a] + "    - store: {in: BOOKS, BOOK: \"{BOOK}\", TITLE: \"{TITLE}\", AUTHOR: x; y's}\n    - say: \"{TITLE} is new\"\n" + text[b:]
        n, said = self.wrong(words)
        self.assertEqual(n, 0, said)

    def change(self, name, old, new):
        was = (HERE / "old_library" / "old" / name).read_bytes()
        assert old in was
        (TRIAL / "old" / name).write_bytes(was.replace(old, new, 1))

    def kept(self, text, *names):
        """The rows of these tables, as the engine's own EXPORT writes them after the script of the app has made them."""
        s = self.read(text)
        self.assertEqual(s.problems, [])
        maker, copy = solution.make(s, TRIAL / "app", ENGINE), TRIAL / "copy"
        shutil.rmtree(copy, ignore_errors=True)
        dbf = copy / "dbf"
        dbf.mkdir(parents=True)
        (copy / "schemas").mkdir()
        said = solution.run_script(ENGINE, [f"SET PATH DBF {dbf}", f"SET PATH INDEXES {dbf}", f"SET PATH LMDB {copy}", f"SET PATH TMP {dbf}", f"DOTSCRIPT {maker.rel}/tables/{maker.low}_app_tables.dts",
                                            *(x for n in names for x in (f"USE {n} NOINDEX", f"EXPORT TO {copy / n}.json JSON", "CLOSE ALL"))], TRIAL)
        self.assertNotIn("REFUSED", said)
        return s, [json.loads((copy / f"{n}.json").read_text(encoding="utf-8")) for n in names]

    def test_every_value_of_the_old_files_comes_in(self):
        """Written out by hand from old/, so that no program of ours says what is right."""
        _s, (members, books, loans) = self.kept(OLD, "MEMBERS", "BOOKS", "LOANS")
        row = lambda r: [None if v in (None, "") else v for v in r.values()]  # noqa: E731
        self.assertEqual(list(map(row, members)), [[1001, "Ana Example", "2019-03-14", 0, "adult"], [1002, "Ben Example", "2021-11-02", 3.5, "adult"],
                                                   [1003, "Cora Example", "2005-01-07", 1250, "child"], [1007, "Dev Example", "2024-09-30", None, "adult"],
                                                   [1010, 'Eva "Evie" Example', "2020-12-01", 0.75, "senior"]])
        self.assertEqual(row(books[0]), ["000012", "Charlotte's Web", "E. B. White", "1999-04-12", 12.99])
        self.assertEqual([r["BOUGHT"] or None for r in books][3], None)
        self.assertEqual(list(map(row, loans)), [[1, 1001, "000012", "2025-11-03", "2025-11-20"], [2, 1002, "000040", "2025-12-01", None],
                                                 [3, 1007, "000013", "2025-12-10", None], [4, 1010, "000040", "2025-10-02", "2025-10-30"]])

    def test_an_old_file_that_does_not_fit_is_named(self):
        """The engine reads the old files and says what is wrong. Its words must reach the person."""
        for old, new, words in (
                ("      left out: [Remarks]           # agreed with the customer: nobody needs them\n", "", "also has Remarks"),
                ("[Remarks]", "[Remark]", "names Remark, which the file does not have. It has Nr"),
                ("rows: 5 ", "rows: 6 ", "says 6 rows, and the file has 5"),
                ("OWES: 1254.25}", "OWES: 1254.26}", "adds up to 1254.26, and the file has 1254.25"),
                ("dates: MM/DD/YYYY", "dates: DD/MM/YYYY", "line 2, Joined: '03/14/2019' is no day written as DD/MM/YYYY"),
                ("empty: [n/a]", "empty: [none]", "line 5, Owes: 'n/a' is no number"),
                ("separator: semicolon\n", "separator: comma\n", "the file has no column Nr. It has Nr;Full name"),
                ("NAME:   [text 30, Name]", "NAME:   [text 11, Name]", "ine 4"),
                ("BOUGHT: [date, Bought, may be empty]", "BOUGHT: [date, Bought]", "required value is blank (field BOUGHT)"),
                ("price: 65-71", "price: 66-71", "place 65")):
            with self.subTest(new):
                n, said = self.wrong(broken(old, new, OLD))
                self.assertEqual(n, 1, said)
                self.assertIn(words, said)
        for name, old, new, words in (
                ("members.csv", b"1002;Ben", b"1002;Ben;", "line 3 has 7 values"),
                ("members.csv", b"1002;Ben", b"1001;Ben", "repeat unique key UK_MEMBERS (MEMBER) = 1001"),
                ("members.csv", b"Ben", b"B\xe9n", "line 3, Full name: this is not UTF-8"),
                ("members.csv", b"$3.50", b"3,50", "line 3, Owes: '3,50' is no number"),
                ("members.csv", b"1002;Ben", b"1002;Ben | B", "a text has a | between spaces, or a line break, in it. The rows start with: 1002"),
                ("members.csv", b"1002;Ben Example", b'1002;"Ben\nExample"', "a text has a | between spaces, or a line break, in it"),
                ("BOOKS.DAT", b"20010220", b"20010230", "line 2, bought: '20010230' is no day"),
                ("BOOKS.DAT", b"0000899", b"0000899 X", "place 73"),
                ("loans.json", b'"book": "000013"', b'"book": "000014"', "BOOK = 000014 names no record of BOOKS"),
                ("loans.json", b'"in": null}', b'"in": null, "fine": 2}', "also has fine")):
            with self.subTest(words):
                shutil.copytree(HERE / "old_library" / "old", TRIAL / "old", dirs_exist_ok=True)
                self.change(name, old, new)
                n, said = self.wrong(OLD)
                self.assertEqual(n, 1, said)
                self.assertIn(words, said)

    def test_a_habit_on_every_line_is_said_a_few_times(self):
        lines = ["Nr;Full name;Joined;Owes;Kind;Remarks"] + [f"{n};Ana;2020-01-01;1;A;" for n in range(1, 101)]
        (TRIAL / "old" / "members.csv").write_text("\n".join(lines), encoding="utf-8")
        said = self.wrong(OLD.replace("rows: 5 ", "rows: 100 ").replace("      totals: {OWES: 1254.25}\n", ""))[1]
        self.assertEqual(said.count("is no day written as MM/DD/YYYY"), 8)
        self.assertIn("and 92 more lines that are wrong", said)

    def test_sqlite_and_old_letters(self):
        conn = sqlite3.connect(TRIAL / "old" / "old one.db")
        conn.execute("CREATE TABLE Leden (nr INTEGER, naam TEXT, sinds TEXT, open REAL)")
        conn.executemany("INSERT INTO Leden VALUES (?, ?, ?, ?)", [(1, "Jos\u00e9 = 1", "2020-01-02 00:00:00", 0.1 + 0.2), (2, "Zo\u00eb", "2021-03-04", None)])
        conn.commit()
        conn.close()
        a, b = OLD.index("    import:\n      file: old/members.csv"), OLD.index("  BOOKS:\n    about")
        there = "    import: {file: old/old one.db, table: Leden, rows: 2, number: MEMBER, columns: {NAME: naam, JOINED: sinds, OWES: open, KIND: nr}, change: {KIND: {'1': adult, '2': child}}}\n"
        ours = OLD[:a] + there + OLD[b:]
        # the loans of the example belong to its own members
        self.change("loans.json", b"1001", b"1")
        for n, m in ((b"1002", b"2"), (b"1007", b"1"), (b"1010", b"2")):
            f = TRIAL / "old" / "loans.json"
            f.write_bytes(f.read_bytes().replace(n, m))
        _s, (members,) = self.kept(ours, "MEMBERS")
        self.assertEqual([[v or None for v in r.values()] for r in members], [[1, "Jos\u00e9 = 1", "2020-01-02", 0.3, "adult"], [2, "Zo\u00eb", "2021-03-04", None, "child"]])
        self.assertIn("needs table: which one. It holds Leden", "\n".join(self.read(ours.replace("table: Leden, ", "")).problems))

    def test_a_windows_file(self):
        self.change("members.csv", b"Ben", b"B\xe9n")
        _s, (members,) = self.kept(OLD.replace("separator: semicolon", "separator: semicolon\n      encoding: windows-1252"), "MEMBERS")
        self.assertEqual(members[1]["NAME"], "B\u00e9n Example")

    def test_a_total_that_the_table_does_not_have_is_caught(self):
        s, out = self.read(OLD), io.StringIO()
        maker = solution.make(s, TRIAL / "app", ENGINE)
        s.brought["MEMBERS"]["totals"] = {"OWES": "1254.26"}
        with contextlib.redirect_stdout(out):
            self.assertEqual(solution.try_cases(s, maker, ENGINE), 1)
        self.assertIn("WRONG MEMBERS: OWES adds up to 1254.26", out.getvalue())

    def test_a_file_with_one_other_letter_is_caught(self):
        n, said = self.wrong(OLD.replace("title: 7-36, author: 37-56, bought: 57-64, price: 65-71}\n        columns", "title: 7-35, author: 36-56, bought: 57-64, price: 65-71}\n        columns"))
        self.assertEqual(n, 1, said)
        self.assertIn("NOT the same as old/BOOKS.DAT", said)

    def test_a_file_shows_what_the_form_did_before_it(self):
        """A step above export stores a loan, and the file has it. An output keeps its own order."""
        text = broken("    - store: {in: LOANS, LOAN: new", "    - store: {in: LOANS, LOAN: new", OLD)
        a = text.index("    - say:   \"{name} has {title} for")
        text = text[:a] + "    - export: {from: OUT, file: out.json}\n    - check: {fewer than: 4, in: OUT, else: too many}\n" + text[a:]
        text = text.replace("because: Ana Example has Hatchet}", "because: File with 2 rows}")
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)

    def test_a_form_can_go_through_only_so_many_rows(self):
        rows = "".join(f"      - [{n}, 3, PEAS, 1]\n" for n in range(5, 506))
        text = SEEDS.replace("      - [4, 2, PEAS, 2]\n", "      - [4, 2, PEAS, 2]\n" + rows).replace("because: has no lines", "because: can go through 500")
        self.assertIn("ok    case 11", self.wrong(text)[1])

    def test_a_number_that_was_taken_away_is_not_given_again(self):
        """The newest row on the waiting list goes, and somebody else goes on it. The engine keeps the number of a row that is gone."""
        text = SHED[:SHED.index("try:")] + """try:
  - {do: BORROW, with: {TOOL: T1, NEIGHBOR: N2}, get: done, because: on the list}
  - {do: RETURN, with: {LOAN: 1}, get: done}
  - {do: BORROW, with: {TOOL: T1, NEIGHBOR: N2}, get: done, because: Ben Example has}
  - {do: BORROW, with: {TOOL: T1, NEIGHBOR: N3}, get: done, because: on the list}
  - {see: LIST, where: {NAME: Cora Example}, shows: {WAIT: 2, HELD: ""}}
"""
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)

    def test_a_key_that_is_not_there(self):
        text = SHELF.replace("READER: {ask: Reader, pick: ALL_READERS}", "READER: {ask: Reader, type: text}").replace(", name: READERS.NAME", "").replace("{name}", "R")
        text += "  - {do: LEND, with: {BOOK: B001, READER: R077}, get: refused, because: There is no READER R077 in READERS}\n"
        text = text.replace("because: already out", "because: out").replace("{NAME: Cora Example, ", "{").replace("because: Eli Example has", "because: R has")
        n, said = self.wrong(text)
        self.assertEqual(n, 0, said)


if __name__ == "__main__":
    unittest.main()
