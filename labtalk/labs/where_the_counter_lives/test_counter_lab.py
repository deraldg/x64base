"""Tests for Where Does the Counter Live: python -m unittest discover -s labtalk/labs/where_the_counter_lives -p "test_*.py"

They do every step of the lesson and check what it promises. They need a built DotTalk++: name it in the DOTTALKPP
environment variable, or let them find the staged copy in dottalkpp/bin. Without one, or with one that does not know
AUTOINC for FoxPro 2.6 tables, they are skipped, and say so. Everything is written to temporary folders.
"""
import os
import pathlib
import re
import shutil
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "src/tests"))
from test_two_program_writes_cli import Program  # noqa: E402

STAGED = [ROOT / "dottalkpp/bin/dottalkpp.exe", ROOT / "dottalkpp/bin/dottalkpp"]
ENGINE = os.environ.get("DOTTALKPP") or next((str(p) for p in STAGED if p.exists()), None)
TICKET = f"DOTSCRIPT {(HERE / 'ticket.dts').as_posix()}"
LOCKED = f"DOTSCRIPT {(HERE / 'ticket_locked.dts').as_posix()}"
BUILTIN = ("SELECT 1", "USE BUILTIN", "APPEND", "CLOSE")
LOOK = ("SELECT 2", "USE COUNTERS", "VAR mine = NEXT_NO")
FINISH = ("SELECT 1", "USE BYHAND", "APPEND", "REPLACE ID WITH $mine", "CLOSE", "SELECT 2", "REPLACE NEXT_NO WITH $mine + 1")


@unittest.skipUnless(ENGINE, "DotTalk++ not found (set DOTTALKPP to the program)")
class TheCounter(unittest.TestCase):
    def setUp(self):
        home = tempfile.TemporaryDirectory()
        self.addCleanup(home.cleanup)
        self.folder = pathlib.Path(home.name)
        make = (HERE / "make.dts").read_text(encoding="ascii")
        self.assertIn("&_DATA/tmp/counter_lab", make)
        script = self.folder / "make.dts"
        script.write_text(make.replace("&_DATA/tmp/counter_lab", self.folder.as_posix()), encoding="ascii")
        self.me = self.clerk()
        said = self.me.say(f"DOTSCRIPT {script.as_posix()}")
        if "AUTOINC" in said:
            self.skipTest("this DotTalk++ does not number FoxPro 2.6 tables: " + said[-200:])
        self.assertIn("READY", said)
        for _ in range(3):
            self.me.say(TICKET)
            self.me.say(*BUILTIN)
        self.expect("1 2 3", "1 2 3")

    def clerk(self, folder=None):
        p = Program(ENGINE, folder or self.folder, table=None)
        self.addCleanup(p.quit)
        p.say(*(f"SETPATH {slot} {(folder or self.folder).as_posix()}" for slot in ("DBF", "INDEXES", "LMDB")))
        return p

    def ids(self, table, who=None):
        said = (who or self.me).say("SELECT 3", f"USE {table}", "SCAN", '? "ID=" + STR(ID,6) + "."', "ENDSCAN", "CLOSE", "SELECT 1")
        return " ".join(n or "-" for n in re.findall(r"ID= *(\d*)\.", said))

    def expect(self, by_hand, builtin, who=None):
        self.assertEqual((self.ids("BYHAND", who), self.ids("BUILTIN", who)), (by_hand, builtin))

    def test_a_number_thrown_away_is_not_used_again(self):
        for table in ("BYHAND", "BUILTIN"):
            self.me.say("SELECT 1", f"USE {table}", "GO 3", "DELETE", "PACK", "CLOSE")
        self.me.say(TICKET)
        self.me.say(*BUILTIN)
        self.expect("1 2 4", "1 2 4")

    def test_the_file_travels_without_its_counter(self):
        away = self.folder / "away"
        away.mkdir()
        for table in ("BYHAND", "BUILTIN"):
            shutil.copy(self.folder / f"{table}.dbf", away)
        other = self.clerk(away)
        self.assertIn("COUNTERS", other.say(TICKET))
        other.say(*BUILTIN)
        self.expect("1 2 3 -", "1 2 3 4", other)

    def test_an_old_copy_is_put_back(self):
        for table in ("BYHAND", "BUILTIN"):
            shutil.copy(self.folder / f"{table}.dbf", self.folder / f"{table}.bak")
        self.me.say(TICKET, TICKET)
        self.me.say(*BUILTIN, *BUILTIN)
        for table in ("BYHAND", "BUILTIN"):
            shutil.copy(self.folder / f"{table}.bak", self.folder / f"{table}.dbf")
        self.me.say(TICKET)
        self.me.say(*BUILTIN)
        self.expect("1 2 3 6", "1 2 3 4")

    def test_two_clerks_get_one_number(self):
        ben = self.clerk()
        self.me.say(*LOOK)
        ben.say(TICKET)
        self.me.say(*FINISH, "CLOSE")
        self.me.say("SELECT 1", "USE BUILTIN")
        ben.say(*BUILTIN)
        self.me.say("APPEND", "CLOSE")
        self.expect("1 2 3 4 4", "1 2 3 4 5")

    def test_a_lock_that_is_not_obeyed(self):
        ben = self.clerk()
        self.me.say("SELECT 2", "USE COUNTERS", "LOCK TABLE", "VAR mine = NEXT_NO")
        self.assertIn("LOCK: failed", ben.say(LOCKED))
        self.me.say(*FINISH, "UNLOCK TABLE", "CLOSE")
        self.assertEqual(self.ids("BYHAND"), "1 2 3 4 4")
        self.assertNotIn("failed", ben.say(LOCKED))
        self.assertEqual(self.ids("BYHAND"), "1 2 3 4 4 5")

    def test_a_script_that_stops_without_its_lock(self):
        ben = self.clerk()
        careful = f"DOTSCRIPT {(HERE / 'ticket_careful.dts').as_posix()}"
        self.me.say("SELECT 2", "USE COUNTERS", "LOCK TABLE", "VAR mine = NEXT_NO")
        said = ben.say(careful)
        self.assertIn("LOCK: failed", said)
        self.assertIn("stopped (STOP_ON_ERROR", said)
        self.me.say(*FINISH, "UNLOCK TABLE", "CLOSE")
        self.assertEqual(self.ids("BYHAND"), "1 2 3 4")
        self.assertNotIn("stopped", ben.say(careful))
        self.assertEqual(self.ids("BYHAND"), "1 2 3 4 5")


if __name__ == "__main__":
    unittest.main()
