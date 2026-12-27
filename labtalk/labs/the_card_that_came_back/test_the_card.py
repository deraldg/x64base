"""Tests for The Card That Came Back: python -m unittest discover -s labtalk/labs/the_card_that_came_back -p "test_*.py"

The pay program is COBOL, so its rules are written a second time here in Python and both judge the same decks.
Needs cobc for the pay program and node for the page; those tests are skipped, and say so, when one is missing.
"""
import datetime
import json
import pathlib
import random
import re
import shutil
import subprocess
import tempfile
import unittest

import deck

HERE = pathlib.Path(__file__).resolve().parent
MASTER_LINES = [n + name.ljust(20) + pay for n, name, pay in deck.SOLDIERS]


def judge(cards):
    """(verdicts, difference, last line) for the cards after the control card."""
    names = {n: name for n, name, _ in deck.SOLDIERS}
    paid, verdicts, total = set(), [], 0
    for card in cards:
        instruction, number, name, date, amount = (deck.get(card, f) for f in ("INSTR", "NUMBER", "NAME", "DATE", "AMOUNT"))
        form = card[74:]
        total += int(amount) if amount.isdigit() else 0
        try:
            good_date = date.isdigit() and date != "000229" and bool(datetime.date(1900 + int(date[:2]), int(date[2:4]), int(date[4:])))
        except ValueError:
            good_date = False
        verdict = ("R1" if instruction not in deck.INSTRUCTIONS else "R2" if number not in names else "R3" if names[number][:5] != name
                   else "R4" if not good_date else "R5" if not amount.isdigit() else "R6" if form in paid else "PAY")
        if verdict == "PAY":
            paid.add(form)
        verdicts.append(verdict)
    off = total - sum(int(f[6]) for f in deck.FORMS)
    end = ("CORRECT THE REJECTS" if set(verdicts) - {"PAY"} else "DO NOT AGREE" if off or len(cards) != len(deck.FORMS) else "PAY IT")
    return verdicts, off, end


class TheDeck(unittest.TestCase):
    def test_the_layout_is_one_80_column_card(self):
        for card in deck.new_deck():
            self.assertEqual(len(card), 80)

    def test_the_card_code(self):
        self.assertEqual([deck.holes(c) for c in "A I J R S Z 0 9".split()],
                         [["12", "1"], ["12", "9"], ["11", "1"], ["11", "9"], ["0", "2"], ["0", "9"], ["0"], ["9"]])
        patterns = [tuple(deck.holes(c)) for c in " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"]
        self.assertEqual(len(set(patterns)), 37)

    def test_a_value_that_does_not_fit_is_refused(self):
        with self.assertRaises(ValueError):
            deck.put(" " * 80, "AMOUNT", "12345678")
        with self.assertRaises(ValueError):
            deck.put(" " * 80, "AMOUNT", "125.00")

    def test_one_wrong_card_passes_every_rule(self):
        cards = deck.new_deck()[1:]
        verdicts, _, _ = judge(cards)
        self.assertEqual(verdicts, ["PAY", "PAY", "R5", "PAY", "R3", "PAY", "R4", "PAY", "PAY", "PAY", "R6"])
        self.assertEqual(deck.get(cards[7], "AMOUNT"), "0075000")  # the form says 75.00


@unittest.skipUnless(shutil.which("cobc"), "GnuCOBOL (cobc) is not installed")
class ThePayProgram(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.home = tempfile.TemporaryDirectory()
        cls.root = pathlib.Path(cls.home.name)
        (cls.root / "bin").mkdir()
        cls.program = cls.root / "bin/pay_cards.exe"
        subprocess.run(["cobc", "-x", "-free", str(deck.COBOL / "src/pay_cards.cob"), "-o", str(cls.program)], check=True, capture_output=True)
        deck.write(cls.root / "data", deck.MASTER, MASTER_LINES)

    @classmethod
    def tearDownClass(cls):
        cls.home.cleanup()

    def run_deck(self, cards):
        deck.write(self.root / "data", deck.CARDS, cards)
        out = subprocess.run([str(self.program)], cwd=self.root / "bin", check=True, capture_output=True, text=True).stdout
        verdicts = [m[1] or "PAY" for m in re.finditer(r"^CARD +\d+ .*?(?:REJECT  (R\d)|NOW).*$", out, re.M)]
        off = re.search(r"^DIFFERENCE +([\d,.]+)(-?)", out, re.M)
        return verdicts, int(re.sub(r"[,.]", "", off[1])) * (-1 if off[2] else 1), out

    def agree(self, cards):
        verdicts, off, out = self.run_deck(cards)
        expected = judge(cards[1:])
        self.assertEqual((verdicts, off), expected[:2], out)
        self.assertIn(expected[2], out.split("DIFFERENCE")[1])
        self.assertEqual(self.handed_on(), self.what_should_go_on(cards[1:]) if expected[2] == "PAY IT" else ([], []))
        return out

    def handed_on(self):
        return tuple([line.split(",") for line in (self.root / "data" / name).read_text().splitlines()[1:]] for name in ("pay_soldiers.csv", "pay_changes.csv"))

    def what_should_go_on(self, cards):
        pay = {n: int(old) for n, _, old in deck.SOLDIERS}
        changes = []
        for card in cards:
            form, line, instruction, number, date, amount = (deck.get(card, f) for f in ("FORM", "LINE", "INSTR", "NUMBER", "DATE", "AMOUNT"))
            pay[number] += int(amount) * (1 if instruction.startswith("ADD") else -1)
            changes.append([form, line, number, instruction, "19" + date, f"{int(amount) / 100:.2f}"])
        return [[n, name, f"{int(old) / 100:.2f}", f"{pay[n] / 100:.2f}"] for n, name, old in deck.SOLDIERS], changes

    def test_the_lesson_from_rejects_to_balance(self):
        cards = deck.new_deck()
        self.assertIn("CORRECT THE REJECTS", self.agree(cards))
        cards[3] = deck.put(cards[3], "AMOUNT", "0009000")
        cards[5] = deck.put(cards[5], "NUMBER", "100482")
        cards[7] = deck.put(cards[7], "DATE", "830213")
        del cards[11]
        out = self.agree(cards)
        self.assertIn("DO NOT AGREE", out)
        self.assertRegex(out, r"DIFFERENCE +675\.00")
        cards[8] = deck.put(cards[8], "AMOUNT", "0007500")
        self.assertIn("BATCH IN BALANCE", self.agree(cards))

    def test_300_damaged_decks(self):
        dice, seen = random.Random(1981), set()
        good = [deck.control_card()] + [deck.punch(*f) for f in deck.FORMS]
        for _ in range(300):
            cards = list(good)
            for _ in range(dice.randint(0, 4)):
                at = dice.randint(1, len(cards) - 1)
                field = dice.choice(deck.FIELDS)
                column = dice.randint(field[1], field[2]) - 1
                cards[at] = cards[at][:column] + dice.choice("0123456789OISB ") + cards[at][column + 1:]
            if dice.random() < .2:
                cards.append(cards[dice.randint(1, 10)])
            self.agree(cards)
            seen.update(judge(cards[1:])[0])
        self.assertEqual(seen, {"PAY", "R1", "R2", "R3", "R4", "R5", "R6"})

    def test_a_deck_without_a_control_card_is_held(self):
        _, _, out = self.run_deck(deck.new_deck()[1:])
        self.assertIn("NO CONTROL CARD", out)


@unittest.skipUnless(shutil.which("node"), "node is not installed")
class ThePage(unittest.TestCase):
    def test_the_page_punches_the_same_card(self):
        script = re.search(r"<script>(.*)</script>", (HERE / "punch_a_card.html").read_text(encoding="utf-8"), re.S)[1]
        forms = [dict(zip(("FORM", "LINE", "INSTR", "NUMBER", "NAME", "DATE", "AMOUNT"), f)) for f in deck.FORMS]
        letters = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"
        dates = [f"{y:02}{m:02}{d:02}" for y in (0, 83, 84) for m in range(14) for d in (0, 1, 28, 29, 30, 31, 32)]
        ask = (f"\nconst out = {{cards: {json.dumps(forms)}.map(punch), holes: [...{json.dumps(letters)}].map(holes),"
               f" dates: {json.dumps(dates)}.map(DATE => edit(punch({{INSTR: 'ADDHSG', DATE, AMOUNT: '0000100'}})) === '')}}; console.log(JSON.stringify(out));")
        out = json.loads(subprocess.run(["node", "-"], input=script + ask, capture_output=True, text=True, check=True).stdout)
        self.assertEqual(out["cards"], [deck.punch(*f) for f in deck.FORMS])
        self.assertEqual(out["holes"], [deck.holes(c) for c in letters])
        good = deck.punch(*deck.FORMS[0])
        self.assertEqual(out["dates"], [judge([deck.put(good, "DATE", d)])[0] == ["PAY"] for d in dates])


if __name__ == "__main__":
    unittest.main()
