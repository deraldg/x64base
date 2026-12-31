# entry: python src/tests/test_sql_dml_messages.py --cli <dottalkpp.exe>
"""Check INSERT, UPDATE and SQLERASE messages and disposable DBF contents."""
import argparse
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/fullstack_docs"))
from message_inventory import read_registry

LANGS = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
CLI = None


def empty_dbf():
    """dBASE III with ID N(4) and TXT C(8)."""
    header = bytearray(97)
    struct.pack_into("<4BIHH", header, 0, 3, 124, 1, 1, 0, 97, 13)
    header[32:34] = b"ID"
    header[43] = ord("N")
    header[48] = 4
    header[64:67] = b"TXT"
    header[75] = ord("C")
    header[80] = 8
    header[96] = 13
    return bytes(header) + b"\x1a"


class SqlDmlMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def test_catalog(self):
        keys = set()
        for stem in ("insert", "update", "erase"):
            source = (ROOT / f"src/cli/cmd_sql_{stem}.cpp").read_text(encoding="utf8")
            self.assertNotRegex(source, r"std::(?:cout|cerr)\s*<<")
            keys.update(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"SqlInsertCount", "SqlUpdateCount", "SqlEraseCount",
                         "SqlEraseWhere", "SqlDmlKeyCheck"} <= keys)
        for key in sorted(keys):
            base = self.registry["defs"][key]["text"]
            self.assertEqual(base, self.registry["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.registry["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", base), re.findall(r"{\w+}", text))
                    if key.endswith("UsageText"):
                        self.assertEqual([x for x in text.splitlines() if x.startswith("  ") and not x.startswith("  -")],
                                         [x for x in base.splitlines() if x.startswith("  ") and not x.startswith("  -")])
                        self.assertEqual(text.count("  - "), base.count("  - "))
                    if key not in ("SqlDmlDetail",) and lang != "en-US":
                        self.assertNotEqual(base, text)

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli for executable checks")
        for lang in LANGS:
            with self.subTest(lang=lang), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                data = root / "data"
                for slot in ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp", "metadata"):
                    (data / slot).mkdir(parents=True)
                for src in (CLI, *CLI.parent.glob("*.dll")):
                    shutil.copy2(src, root / src.name)
                env = dict(os.environ, TMP=tmp, TEMP=tmp, DOTTALKPP_DATA=str(data),
                           DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"))
                table = data / "dbf/DMLFIX.dbf"
                table.write_bytes(empty_dbf())

                def msg(key, **kw):
                    return self.registry["texts"]["Sql" + key, lang]["text"].format(**kw)

                def run(lines):
                    script = root / "check.dts"
                    script.write_text("SET LANGUAGE TO en-US\nSTOP_ON_ERROR OFF\n" +
                                      "\n".join(lines) + "\n", encoding="ascii")
                    return subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                          capture_output=True, encoding="utf8", timeout=150,
                                          check=True).stdout

                readonly = data / "dbf/D2STUD.dbf"
                db2 = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
                readonly.write_bytes(db2)
                commands = ["SET LANGUAGE CHECK", f"SET LANGUAGE TO {lang}"]
                for cmd in ("INSERT", "UPDATE", "SQLERASE"):
                    commands.extend(cmd + " " + opt for opt in ("USAGE", "HELP", "?"))
                    commands.append(cmd)
                commands.extend(["USE DMLFIX NOINDEX", "INSERT (ID) BAD", "INSERT (ID,TXT) VALUES (1)",
                                 "INSERT BAD=2", "UPDATE BAD", "UPDATE SET BAD=1", "SQLERASE BAD",
                                 'INSERT (ID,TXT) VALUES (1,"ONE")', 'INSERT ID=2, TXT="TWO"',
                                 'UPDATE SET TXT="FIX" WHERE ID = 1', "SQLERASE FROM DMLFIX", "CLOSE"])
                output = run(commands)
                self.assertIn("issues: 0", output)
                for verb in ("Insert", "Update", "Erase"):
                    self.assertEqual(output.count(msg(verb + "UsageText")), 3, output)
                self.assertEqual(output.count(msg("DmlNoFile")), 3, output)
                for expected in ("INSERT: " + msg("InsertValues"), "INSERT: " + msg("InsertMismatch"),
                                 "INSERT: " + msg("DmlUnknownField", field="BAD"),
                                 "UPDATE: " + msg("UpdateExpectedSet"),
                                 "UPDATE: " + msg("DmlUnknownField", field="BAD"),
                                 msg("EraseSyntax"), msg("EraseWhere"), msg("InsertCount", count=1),
                                 msg("UpdateCount", count=1, scanned=2)):
                    self.assertIn(expected, output)
                before = table.read_bytes()
                self.assertEqual(struct.unpack_from("<I", before, 4)[0], 2)
                self.assertEqual(before[97:123], b"    1FIX         2TWO     ")
                # Every predicate would match row 1 if the target guard were bypassed.
                other = data / "dbf/OTHER.dbf"
                other.write_bytes(before)
                invalid = ("OTHER", "OTHER.dbf", "DMLFI", "DMLFIX2", "DMLFIX.bak",
                           "other/DMLFIX.dbf", r"other\DMLFIX.dbf", "DMLFIX extra", "LOCALNAME")
                output = run([f"SET LANGUAGE TO {lang}", "USE DMLFIX ALIAS LOCALNAME NOINDEX",
                              *(f"SQLERASE FROM {name} WHERE ID = 1" for name in invalid),
                              "SQLERASE FROM WHERE ID = 1", "CLOSE"])
                self.assertEqual(table.read_bytes(), before)
                self.assertEqual(other.read_bytes(), before)
                for name in invalid:
                    self.assertIn(msg("EraseTargetMismatch", target=name, open=table.name), output)
                self.assertIn(msg("EraseWhere"), output)
                self.assertNotIn(msg("EraseCount", count=1, failed=0, scanned=2), output)

                # A valid match works even with a different work-area alias.
                output = run([f"SET LANGUAGE TO {lang}", "USE DMLFIX ALIAS LOCALNAME NOINDEX",
                              "SQLERASE FROM dMlFiX.DbF WHERE ID = 2", "CLOSE"])
                self.assertIn(msg("EraseCount", count=1, failed=0, scanned=2), output)
                self.assertEqual(table.read_bytes()[97:123], before[97:110] + b"*" + before[111:123])
                output = run([f"SET LANGUAGE TO {lang}", "USE D2STUD NOINDEX",
                              "SQLERASE FROM d2stud WHERE STU_NMBR = 1", "CLOSE"])
                self.assertIn(msg("EraseCount", count=0, failed=1, scanned=5), output)
                self.assertEqual(readonly.read_bytes(), db2)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
