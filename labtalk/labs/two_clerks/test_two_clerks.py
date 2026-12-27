"""Tests for Two Clerks, One Soldier: python -m unittest discover -s labtalk/labs/two_clerks -p "test_*.py"

They need Node.js, a built DotTalk++, x64base_sqld and sqld_test_host. Name DotTalk++ in the DOTTALKPP environment
variable, or let the tests find the staged copy in dottalkpp/bin; counter.mjs says how the other two are found.
Without DotTalk++ or Node.js they are skipped, and say so. Everything is written to temporary folders.
"""
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / "the_card_that_came_back"))
import deck  # noqa: E402

STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)
NODE = shutil.which("node")
LOOK = "SELECT NEW_PAY FROM SOLDIERS WHERE ID = 6"
CHANGE = "INSERT INTO CHANGES (FORM, LINE, NUMBER, INSTR, STARTS, AMOUNT) VALUES ('00024', '{}', '{}', '{}', '1983-05-01', {})"


def cents(money):
    return f"{int(money) / 100:.2f}"


@unittest.skipUnless(ENGINE and NODE, "DotTalk++ (set DOTTALKPP to the program) or Node.js not found")
class TheCounter(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        home = tempfile.TemporaryDirectory()
        cls.addClassCleanup(home.cleanup)
        cls.folder = pathlib.Path(home.name)
        (cls.folder / "schemas").mkdir()
        cls.pay = {n: int(old) for n, _, old in deck.SOLDIERS}
        for _, _, instruction, number, _, _, amount in deck.FORMS:
            cls.pay[number] += int(amount) * (1 if instruction.startswith("ADD") else -1)
        deck.write(cls.folder, "pay_soldiers.csv", ["NUMBER,NAME,OLD_PAY,NEW_PAY"] + [f"{n},{name},{cents(old)},{cents(cls.pay[n])}" for n, name, old in deck.SOLDIERS])
        deck.write(cls.folder, "pay_changes.csv", ["FORM,LINE,NUMBER,INSTR,STARTS,AMOUNT"] + [f"{form},{line},{n},{instr},19{date},{cents(amount)}" for form, line, instr, n, _, date, amount in deck.FORMS])
        # the lesson's own script, with the temporary folder in place of the two it names
        text = (HERE / "pay_counter.dts").read_text(encoding="ascii")
        for place in ("&_DATA/tmp/pay_history/counter", "&_DATA/projects/cobol/data"):
            text = text.replace(place, cls.folder.as_posix())
        lines = [line for line in text.splitlines() if line and not line.startswith("*")]
        subprocess.run([ENGINE], input="\n".join([*lines, "QUIT", ""]), cwd=ROOT / "dottalkpp/data", capture_output=True, text=True, timeout=120)
        cls.before = cls.files()

    @classmethod
    def files(cls):
        return {str(p): p.read_bytes() for p in cls.folder.rglob("*") if p.is_file()}

    def node(self, script, typed="", **env):
        run = subprocess.run([NODE, str(HERE / script)], input=typed, env={**os.environ, "PAY_TABLES": str(self.folder), **env}, capture_output=True, text=True, timeout=120)
        self.assertEqual((run.returncode, run.stderr), (0, ""))
        return run.stdout

    def counter(self, *lines):
        """What the clerks see, one answer for each line."""
        out = self.node("counter.mjs", typed="\n".join([*lines, "quit", ""]))
        answers = [a.strip() for a in re.split(r"^> ", out, flags=re.M)[1:-1]]
        self.assertEqual(len(answers), len(lines), out)
        return answers

    def money(self, answer):
        return answer.splitlines()[1]

    def test_the_tables_hold_the_pay_run_and_the_numbers_are_handed_out(self):
        soldiers, changes = self.counter("ann SELECT ID, NUMBER, NEW_PAY FROM SOLDIERS ORDER BY ID", "ben SELECT ID, FORM, LINE FROM CHANGES ORDER BY ID")
        self.assertEqual(soldiers.splitlines()[1:-1], [f"{i} | {n} | {cents(self.pay[n])}" for i, (n, _, _) in enumerate(deck.SOLDIERS, 1)])
        self.assertEqual(changes.splitlines()[1:-1], [f"{i} | {f[0]} | {f[1]}" for i, f in enumerate(deck.FORMS, 1)])

    def test_the_second_write_wipes_out_the_first(self):
        ann, ben, *_, after = self.counter("ann " + LOOK, "ben " + LOOK, "ann UPDATE SOLDIERS SET NEW_PAY = 1148.00 WHERE ID = 6", "ben UPDATE SOLDIERS SET NEW_PAY = 973.00 WHERE ID = 6", "ann " + LOOK)
        self.assertEqual([self.money(a) for a in (ann, ben, after)], ["1023.00", "1023.00", "973.00"])

    def test_a_write_that_names_the_old_value_does_nothing_when_it_has_changed(self):
        ann, ben, after = self.counter("ann UPDATE SOLDIERS SET NEW_PAY = 1148.00 WHERE ID = 6 AND NEW_PAY = 1023.00", "ben UPDATE SOLDIERS SET NEW_PAY = 973.00 WHERE ID = 6 AND NEW_PAY = 1023.00", "ben " + LOOK)
        self.assertEqual((ann, ben, self.money(after)), ("UPDATE: 1 record", "UPDATE: 0 records", "1148.00"))

    def race(self, row_locks):
        out = self.node("race.mjs", DOTTALK_ROW_WRITE_LOCKS=row_locks)
        return [(int(accepted), float(grew)) for accepted, grew in re.findall(r"accepted (\d+), refused \d+, the pay grew by (.*)", out)]

    def test_with_the_whole_table_locked_every_accepted_change_counts(self):
        one, two = self.race("0")
        self.assertEqual(one, (40, 40))
        self.assertGreater(two[0], 0)
        self.assertEqual(two[1], two[0])

    def test_with_row_locks_every_accepted_change_counts(self):
        # Failed before the repair in docs/maintenance/FINDING_SQL_UPDATE_LOSES_ANOTHER_WRITERS_CHANGE_V1.md.
        one, two = self.race("1")
        self.assertEqual(one, (40, 40))
        self.assertGreater(two[0], 0)
        self.assertEqual(two[1], two[0])

    def test_the_rules_of_the_tables_hold_for_both_clerks(self):
        first, again, unknown, negative = self.counter("ann " + CHANGE.format(1, "100608", "ADDHSG", "125.00"), "ben " + CHANGE.format(1, "100608", "ADDHSG", "125.00"),
                                                       "ben " + CHANGE.format(2, "100608", "ADDHAT", "125.00"), "ann " + CHANGE.format(2, "100608", "ADDHSG", "-5.00"))
        self.assertEqual(first, "INSERT: 1 record")
        for answer, reason in ((again, "UK_CHANGES"), (unknown, "INSTR must be one of"), (negative, "AMOUNT must be 0.01 or greater")):
            with self.subTest(reason):
                self.assertRegex(answer, "^REFUSED 23000: .*" + re.escape(reason))

    def test_a_soldier_nobody_knows_and_a_soldier_with_changes_are_both_safe(self):
        unknown, taken_out, there = self.counter("ann " + CHANGE.format(1, "999999", "ADDHSG", "125.00"), "ben DELETE FROM SOLDIERS WHERE ID = 6", "ann " + LOOK)
        self.assertRegex(unknown, "^REFUSED 23000: .*NUMBER = 999999 names no record of SOLDIERS")
        self.assertRegex(taken_out, "^REFUSED 23000: .*SOLDIERS NUMBER = 100608 is still used by 2 record")
        self.assertEqual(self.money(there), "1023.00")

    def test_the_clerks_work_on_a_copy(self):
        self.counter("ann DELETE FROM CHANGES WHERE ID = 1")
        self.assertEqual(self.files(), self.before)


if __name__ == "__main__":
    unittest.main()
