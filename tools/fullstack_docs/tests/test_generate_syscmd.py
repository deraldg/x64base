#!/usr/bin/env python3
"""generate_syscmd: which registry names get a SYSCMD row, and as what (DQ-0096)."""
from __future__ import annotations

import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import generate_syscmd as g  # noqa: E402

SOURCE = '''\
// @dottalk.usage v1
// command: QUIT
// aliases: EXIT
// summary:
//   Leave the shell.
void f() {
    registry().add("QUIT", [](DbArea& A, std::istringstream& S){ cmd_QUIT(A,S); });
    registry().add("EXIT", [](DbArea& A, std::istringstream& S){ cmd_QUIT(A,S); });
    registry().add("LEAVE", [](DbArea& A, std::istringstream& S){ cmd_QUIT(A,S); });
    registry().add("SETORDER", [](DbArea& A, std::istringstream& S){ cmd_SETORDER(A,S); });
    registry().add("ERROR CLEAR", [](DbArea& A, std::istringstream& S){ cmd_ERROR_CLEAR(A,S); });
    registry().add("!", [](DbArea& A, std::istringstream& S){ cmd_BANG(A,S); });
    registry().add("USE", [](DbArea& A, std::istringstream& S){
        // cmd_WRONG( is only a comment
        cmd_USE(A,S);
    });
    registry().add("NONE", [](DbArea& A, std::istringstream& S){
    });
    registry().add("NEXT", [](DbArea& A, std::istringstream& S){ cmd_NEXT(A,S); });
}
    // @dottalk.subusage v1
    // parent: SET
    // sub: ORDER
    // summary: aliases: NOTONE
'''


class GenerateSyscmd(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / "src").mkdir()
        (self.root / "src/a.cpp").write_text(SOURCE, encoding="utf-8")
        subprocess.run(["git", "init", "-q", str(self.root)], check=True)
        subprocess.run(["git", "-C", str(self.root), "add", "src/a.cpp"], check=True)

    def tearDown(self):
        self.tmp.cleanup()

    def test_rows_are_registered_commands_only(self):
        self.assertEqual(g.catalog_names(g.registry_map(self.root)),
                         ["EXIT", "LEAVE", "NEXT", "NONE", "QUIT", "SETORDER", "USE"])

    def test_handler_on_a_later_line(self):
        reg = g.registry_map(self.root)
        self.assertEqual(reg["USE"], "cmd_USE")
        self.assertEqual(reg["NONE"], "", "must not borrow the next registration's handler")

    def test_alias_needs_a_declaration(self):
        got = g.declared_aliases(self.root)
        self.assertEqual(got, {"EXIT", "SETORDER"})
        self.assertNotIn("LEAVE", got, "a shared handler is not proof of an alias")

    def test_exclusion_words_match_the_engine(self):
        cpp = (Path(__file__).resolve().parents[3] / "src/cli/cmdhelp_registry.cpp").read_text(encoding="utf-8")
        for name in ("ERROR CLEAR", "!"):
            self.assertIn(f'return "{g.registry_exclusion(name)}";', cpp)


if __name__ == "__main__":
    unittest.main()
