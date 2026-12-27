"""Tests for Follow the Ring: python -m unittest discover -s labtalk/labs/follow_the_ring -p "test_*.py"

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
from collections import Counter

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent / "the_card_that_came_back"))
import deck  # noqa: E402

DATA = ROOT / "dottalkpp/data"
STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)


def talk(*lines):
    """What DotTalk++ prints for these command lines."""
    return subprocess.run([ENGINE], input="\n".join([*lines, "QUIT", ""]), cwd=DATA, capture_output=True, text=True, timeout=120).stdout


def sets(world):
    """(set, owner table, member table, owner field) for each set of a world."""
    return re.findall(r"^  (\w+)  OWNER=(\w+)  MEMBER=(\w+)  KEY=(\w+)=\w+$", talk(f"CODASYL LOAD {world}", "CODASYL SETS"), re.M)


def column(table, field):
    """One column of a DBF file, read without DotTalk++."""
    raw = (DATA / f"dbf/x32/{table}.dbf").read_bytes()
    count, start, width = int.from_bytes(raw[4:8], "little"), int.from_bytes(raw[8:10], "little"), int.from_bytes(raw[10:12], "little")
    at = 1
    for d in range(32, start - 1, 32):
        if raw[d] == 0x0D:
            break
        if raw[d:d + 11].split(b"\0")[0].decode() == field:
            rows = (raw[start + r * width:start + (r + 1) * width] for r in range(count))
            return [row[at:at + raw[d + 16]].decode().strip() for row in rows if row[:1] != b"*"]
        at += raw[d + 16]
    raise ValueError(f"{table} has no field {field}")


@unittest.skipUnless(ENGINE, "no DotTalk++ found: set DOTTALKPP to the program")
class TheSets(unittest.TestCase):
    def test_an_owner_is_one_record_in_every_college_set(self):
        college = sets("MCC")
        self.assertEqual(len(college), 7)
        for name, owner, member, field in college:
            with self.subTest(name):
                if owner == "CLASSES":
                    # Known: CLS_ID is too short in the frozen college tables, so 200 sections share
                    # 146 values (labtalk/house_schema/README.md, row 4). Another count is news.
                    self.assertEqual((len(column(owner, field)), len(set(column(owner, field)))), (200, 146))
                else:
                    self.assertEqual([key for key, n in Counter(column(owner, field)).items() if n > 1], [], f"{owner} is not the one side of {name}")
                self.assertTrue(set(column(member, field)) & set(column(owner, field)), f"{name} has no members at all")


@unittest.skipUnless(ENGINE, "no DotTalk++ found: set DOTTALKPP to the program")
class ThePayWorld(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.home = tempfile.TemporaryDirectory()
        cls.folder = pathlib.Path(cls.home.name)
        pay = {n: int(old) for n, _, old in deck.SOLDIERS}
        cls.changes = []
        for form, line, instruction, number, _, date, amount in deck.FORMS:
            pay[number] += int(amount) * (1 if instruction.startswith("ADD") else -1)
            cls.changes.append(dict(FORM=form, LINE=line, NUMBER=number, INSTR=instruction, STARTS="19" + date, AMOUNT=f"{int(amount) / 100:.2f}"))
        deck.write(cls.folder, "pay_soldiers.csv", ["NUMBER,NAME,OLD_PAY,NEW_PAY"] + [f"{n},{name},{int(old) / 100:.2f},{pay[n] / 100:.2f}" for n, name, old in deck.SOLDIERS])
        deck.write(cls.folder, "pay_changes.csv", [",".join(cls.changes[0])] + [",".join(c.values()) for c in cls.changes])
        deck.write(cls.folder, "pay_forms.csv", deck.form_totals())
        # the lesson's own script, with the temporary folder in place of the two it names
        script = (HERE / "pay_sets.dts").read_text(encoding="ascii")
        cls.load = [line.replace("&_DATA/tmp/pay_history", cls.folder.as_posix()).replace("&_DATA/projects/cobol/data", cls.folder.as_posix())
                    for line in script.splitlines() if line and not line.startswith("*")]

    @classmethod
    def tearDownClass(cls):
        cls.home.cleanup()

    def ring(self, set_name, key):
        out = talk(*self.load, f"CODASYL FIND OWNER {set_name} {key}", "CODASYL WALK")
        self.assertIn(f"key={key}", out)
        return [dict(pair.split("=") for pair in line.split()) for line in re.findall(r"^ +\d+ -> CHANGES recno \d+(.*)$", out, re.M)]

    def test_every_ring_holds_its_changes_and_no_others(self):
        for set_name, field, keys in (("SOLDIER_CHANGES", "NUMBER", [s[0] for s in deck.SOLDIERS]), ("FORM_CHANGES", "FORM", sorted({f[0] for f in deck.FORMS}))):
            for key in keys:
                with self.subTest(set_name, key=key):
                    expected = [{name: value for name, value in c.items() if name != field} for c in self.changes if c[field] == key]
                    self.assertTrue(expected)
                    self.assertEqual(self.ring(set_name, key), expected)

    def test_the_ring_comes_back_to_its_first_member(self):
        out = talk(*self.load, "CODASYL FIND OWNER SOLDIER_CHANGES 100608", "CODASYL GET FIRST", "CODASYL GET NEXT", "CODASYL GET NEXT")
        self.assertEqual(re.findall(r"position=(\d of \d)", out), ["1 of 2", "2 of 2", "1 of 2"])

    def test_a_failed_find_leaves_the_old_owner_current(self):
        out = talk(*self.load, "CODASYL FIND OWNER SOLDIER_CHANGES 100417", "CODASYL FIND OWNER SOLDIER_CHANGES 999999", "CODASYL WALK")
        self.assertIn("no owner found for value '999999'", out)
        self.assertIn("OWNER : SOLDIERS recno 1  key=100417", out)


if __name__ == "__main__":
    unittest.main()
