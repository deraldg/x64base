# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: IMPORTSQL and EXPORTSQL localized output and stable generated syntax
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_importsql_messages.py --cli <dottalkpp.exe>
"""Check message coverage, imported values and refusals in disposable data roots."""
import argparse
from collections import Counter
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/fullstack_docs"))
from message_inventory import read_registry

LOCALES = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
CLI = None


class ImportSqlMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def msg(self, key, locale):
        return self.registry["texts"][key, locale]["text"]

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_importsql.cpp").read_text(encoding="utf-8")
        ids = set(re.findall(r"MessageId::((?:Import|Export)Sql\w+)", source))
        self.assertTrue({"ImportSqlUsage", "ExportSqlUsage", "ImportSqlRowsImported",
                         "ImportSqlDuplicateKey", "ImportSqlTextTooLong"} <= ids)
        for key in sorted(ids):
            default = self.registry["defs"][key]["text"]
            self.assertEqual(default, self.msg(key, "en-US"))
            for locale in LOCALES:
                with self.subTest(key=key, locale=locale):
                    text = self.msg(key, locale)
                    self.assertTrue(text.strip())
                    self.assertEqual(Counter(re.findall(r"{\w+}", default)),
                                     Counter(re.findall(r"{\w+}", text)))
                    self.assertEqual(default.endswith("\n"), text.endswith("\n"))

    def test_syntax_and_examples(self):
        for key in ("ImportSqlUsage", "ImportSqlShortUsage", "ExportSqlUsage", "ExportSqlShortUsage"):
            def commands(locale):
                return [line for line in self.msg(key, locale).splitlines()
                        if line.startswith(("  IMPORTSQL ", "  EXPORTSQL "))]
            self.assertTrue(commands("en-US"))
            for locale in LOCALES[1:]:
                self.assertEqual(commands(locale), commands("en-US"))
                self.assertNotEqual(self.msg(key, locale), self.msg(key, "en-US"))

    def test_live(self):
        if not CLI:
            self.skipTest("pass --cli for live checks")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / "data"
            slots = ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp")
            for slot in slots:
                (data / slot).mkdir(parents=True)
            exe = root / CLI.name
            shutil.copy2(CLI, exe)
            for dll in CLI.parent.glob("*.dll"):
                shutil.copy2(dll, root / dll.name)

            def run(commands):
                script = root / "import.dts"
                script.write_text(commands + "\n", encoding="ascii")
                return subprocess.run([exe, "--script", script], cwd=data, capture_output=True,
                                      timeout=120, check=True, encoding="utf-8").stdout

            init = run("SET LANGUAGE CHECK")
            self.assertIn("issues: 0", init)
            for slot in slots:
                self.assertIn(str(data / slot), init)
            (data / "good.csv").write_text("ID,NAME\n1,Ada\n", encoding="ascii")
            (data / "bad.csv").write_text("ID,NAME\n2\n", encoding="ascii")
            (data / "duplicate.json").write_text('[{"ID":2,"ID":3}]', encoding="ascii")
            for i, locale in enumerate(LOCALES):
                with self.subTest(locale=locale):
                    table = f"IMTEST{i}"
                    out = run(f"SET LANGUAGE TO {locale}\nIMPORTSQL USAGE\nEXPORTSQL USAGE\n"
                              "IMPORTSQL CREATE good.csv TO PEOPLE DELIM COMMA\n"
                              "IMPORTSQL VALIDATE bad.csv DELIM COMMA\n"
                              f"CREATE X64 {table} (ID N(4,0), NAME C(12))\nCLOSE\nUSE {table}\n"
                              f"IMPORTSQL FILE good.csv TO {table} DELIM COMMA\n"
                              f"IMPORTSQL FILE duplicate.json TO {table} FORMAT JSON\n"
                              f"SQLSEL * FROM {table}\nCLOSE")
                    for key in ("ImportSqlUsage", "ExportSqlUsage", "ImportSqlValidationFailed",
                                "ImportSqlImportOk", "ImportSqlImportRefused"):
                        self.assertIn(self.msg(key, locale), out)
                    for key, values in (("RowsImported", {"arg1": 1}),
                                        ("DuplicateKey", {"arg1": "ID"}),
                                        ("WrongWidth", {"arg1": 2, "arg2": 2, "arg3": 1})):
                        self.assertIn(self.msg("ImportSql" + key, locale).format(**values), out)
                    self.assertIn("CREATE PEOPLE (\n  ID N(1,0),\n  NAME C(5)\n)", out)
                    self.assertIn("1 | Ada", out)
                    self.assertIn(self.msg("SqlselRowsSelected", locale).format(arg1=1), out)
                    self.assertNotRegex(out, r"{arg\d+}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
