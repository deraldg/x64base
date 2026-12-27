"""Tests for The Rules Move In: python -m unittest discover -s labtalk/labs/the_rules_move_in -p "test_*.py"

They need a built DotTalk++. Name it in the DOTTALKPP environment variable, or let the tests find the staged copy in
dottalkpp/bin. Without one they are skipped, and say so. Everything is written to a temporary folder.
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
sys.path.insert(0, str(HERE.parent / "the_card_that_came_back"))
import deck  # noqa: E402

DATA = ROOT / "dottalkpp/data"
STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)
GOOD = dict(FORM="00024", LINE="1", NUMBER="100417", INSTR="ADDHSG", STARTS="1983-03-01", AMOUNT="10.00")


def insert(**card):
    names = [n for n, v in card.items() if v is not None]
    return f"SQLSEL INSERT INTO DOOR ({', '.join(names)}) VALUES ({', '.join(repr(card[n]) for n in names)})"


def cents(money):
    return f"{int(money) / 100:.2f}"


def written():
    """The ten lines of the paper forms, as a table row shows them."""
    return [[form, line, number, instruction, "19" + date, cents(amount)] for form, line, instruction, number, _, date, amount in deck.FORMS]


@unittest.skipUnless(ENGINE, "no DotTalk++ found: set DOTTALKPP to the program")
class TheDoor(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.folder = pathlib.Path(home.name)
        (self.folder / "schemas").mkdir()
        # what the pay program hands on; NEW_PAY plays no part in these tests, so it repeats OLD_PAY
        deck.write(self.folder, "pay_soldiers.csv", ["NUMBER,NAME,OLD_PAY,NEW_PAY"] + [f"{n},{name},{cents(pay)},{cents(pay)}" for n, name, pay in deck.SOLDIERS])
        deck.write(self.folder, "pay_forms.csv", deck.form_totals())
        deck.write(self.folder, "pay_changes.csv", ["FORM,LINE,NUMBER,INSTR,STARTS,AMOUNT"] + [",".join(row) for row in written()])

    def script(self, name):
        """The lesson's own script, with the temporary folder in place of the two it names."""
        text = (HERE / name).read_text(encoding="ascii")
        for place in ("&_DATA/tmp/pay_history/office", "&_DATA/projects/cobol/data"):
            text = text.replace(place, self.folder.as_posix())
        return [line for line in text.splitlines() if line and not line.startswith("*")]

    def talk(self, *lines):
        """What DotTalk++ prints for each of these lines, after pay_rules.dts."""
        marked = [part for line in lines for part in ("ECHO @@", line)]
        out = subprocess.run([ENGINE], input="\n".join([*self.script("pay_rules.dts"), *marked, "QUIT", ""]), cwd=DATA, capture_output=True, text=True, timeout=120).stdout
        parts = out.split("; @@")[1:]
        self.assertEqual(len(parts), len(lines), out)
        return parts

    def rows(self, printed):
        return [line.split(" | ") for line in printed.splitlines() if re.match(r"\d{5} \| ", line)]

    def test_the_script_holds_the_first_deck(self):
        cards = re.findall(r"^SQLSEL .*VALUES \((.*)\)$", (HERE / "first_deck.dts").read_text(encoding="ascii"), re.M)
        expected = []
        for card in deck.new_deck()[1:]:
            form, line, number, instruction, date, amount = (deck.get(card, f) for f in ("FORM", "LINE", "NUMBER", "INSTR", "DATE", "AMOUNT"))
            expected.append(f"'{form}', '{line}', '{number}', '{instruction}', '19{date[:2]}-{date[2:4]}-{date[4:]}', '{amount[:5]}.{amount[5:]}'")
        self.assertEqual(cards, expected)

    def test_the_first_deck_leaves_three_cards_outside_and_lets_two_wrong_ones_in(self):
        inserts = [line for line in self.script("first_deck.dts") if line.startswith("SQLSEL")]
        *answers, table = self.talk(*inserts, "SQLSEL SELECT FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT FROM DOOR ORDER BY FORM, LINE")
        self.assertEqual([at for at, answer in enumerate(answers, 1) if "INSERT refused" in answer], [3, 7, 11])
        paper = written()
        inside = self.rows(table)
        self.assertEqual(len(inside), 8)
        wrong = [row for row in inside if row not in paper]
        self.assertEqual([(row[0] + row[1], row[2], row[5]) for row in wrong], [("000221", "100428", "140.00"), ("000224", "100719", "750.00")])

    def test_each_rule_refuses_its_own_mistake(self):
        cases = {"INSTR must be one of": dict(INSTR="ADDHAT"), "STARTS: invalid date": dict(STARTS="1983-02-31"), "AMOUNT: invalid numeric": dict(AMOUNT="00090.O0"),
                 "AMOUNT must be 0.01 or greater": dict(AMOUNT="-10.00"), "would repeat unique key UK_CHANGES (FORM, LINE)": dict()}
        cases |= {f"{field}: a value is required": {field: None} for field in GOOD}
        good, *answers = self.talk(insert(**GOOD), *(insert(**(GOOD | dict(LINE="2") | change if change else GOOD)) for change in cases.values()))
        self.assertIn("INSERT affected 1 row", good)
        for (message, _), answer in zip(cases.items(), answers):
            with self.subTest(message):
                self.assertIn("INSERT refused", answer)
                self.assertIn(message, answer)

    def test_the_rules_hold_for_a_second_way_in(self):
        *_, amount, _, instruction = self.talk(insert(**GOOD), "SELECT 4", "GO TOP", "REPLACE AMOUNT WITH -5", "? AMOUNT", "REPLACE INSTR WITH 'ADDHAT'", "? INSTR")
        self.assertIn("10.00", amount)
        self.assertIn("ADDHSG", instruction)

    def test_known_gap_a_declared_relation_does_not_stop_an_unknown_soldier(self):
        # When this fails the engine has begun to enforce foreign keys (AIF-184, FK2): rewrite steps 6 and 7 of the lesson.
        landed, orphans = self.talk(insert(**(GOOD | dict(NUMBER="999999"))), "SQLSEL SELECT d.FORM, d.LINE, d.NUMBER FROM DOOR d LEFT JOIN SOLDIERS s ON s.NUMBER = d.NUMBER WHERE s.NUMBER IS NULL")
        self.assertIn("INSERT affected 1 row", landed)
        self.assertEqual(self.rows(orphans), [["00024", "1", "999999"]])


if __name__ == "__main__":
    unittest.main()
