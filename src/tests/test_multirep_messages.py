"""Validate MULTIREP translations and writes in disposable tables."""
import argparse
import os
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

LANGS = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
CLI = None


class MultiRepMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_replace_multi.cpp").read_text(encoding="utf8")
        keys = {key for key in self.catalog["defs"] if key.startswith("ReplaceMulti")}
        keys.update(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"ReplaceMultiNullDeniedText", "ReplaceMultiKeyCheckText"} <= keys)
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key == "ReplaceMultiUsageText":
                        for line in base.splitlines():
                            if line.startswith("  MULTIREP"):
                                self.assertIn(line, text.splitlines())
                        for word in ("TABLE ON", "TABLE OFF", "COMMIT", "ROLLBACK", "STALE"):
                            self.assertIn(word, text)

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli to test MULTIREP writes")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for src in (CLI, *CLI.parent.glob("*.dll")):
                shutil.copy2(src, root / src.name)
            for lang in LANGS:
                with self.subTest(lang=lang):
                    self.exercise(root, lang)

    def exercise(self, root, lang):
        data = root / "data"
        for slot in ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp", "metadata"):
            (data / slot).mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TMP=str(root), TEMP=str(root), DOTTALKPP_DATA=str(data),
                   DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"))

        def msg(key, **args):
            return self.catalog["texts"]["ReplaceMulti" + key + "Text", lang]["text"].format(**args)

        locked = data / "dbf/D2STUD.dbf"
        original = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
        locked.write_bytes(original)
        table = "MR" + lang[:2].upper()
        script = root / "multirep.dts"
        script.write_text(f"""SET LANGUAGE TO {lang}
SET TALK ON
STOP_ON_ERROR OFF
MULTIREP USAGE
MULTIREP HELP
MULTIREP ?
MULTIREP 1 WITH 3
USE D2STUD NOINDEX
GO TOP
MULTIREP 1 WITH 3
CLOSE
CREATE X64 {table} (ID N(6,0), NAME C(16))
MULTIREP ID WITH 1
APPEND
MULTIREP FIELD
MULTIREP ID 1
MULTIREP ID WITH
MULTIREP @BAD WITH 1
MULTIREP MISSING WITH 1
MULTIREP NAME WITH "Smith, Jr", ID WITH 7
GO 1
? "MR_DIRECT:" + (ID = 7 AND ALLTRIM(NAME) = "Smith, Jr")
MULTIREP NAME WITH "INVALID", ID WITH "bad"
MULTIREP NAME WITH "INVALID", ID WITH CAST(' ' AS INTEGER)
GO 1
? "MR_REFUSED:" + (ID = 7 AND ALLTRIM(NAME) = "Smith, Jr")
TABLE ON
MULTIREP NAME WITH "INVALID", ID WITH CAST(' ' AS INTEGER)
MULTIREP NAME WITH "PENDING", ID WITH 8
ROLLBACK
GO 1
? "MR_ROLLBACK:" + (ID = 7 AND ALLTRIM(NAME) = "Smith, Jr")
MULTIREP NAME WITH "FINAL", ID WITH 9
COMMIT
CLOSE
USE {table}
GO 1
? "MR_COMMIT:" + (ID = 9 AND ALLTRIM(NAME) = "FINAL")
CLOSE
""", encoding="ascii")
        result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                capture_output=True, encoding="utf8", timeout=180, check=True)
        output = result.stdout
        self.assertEqual(locked.read_bytes(), original)
        readonly = self.catalog["texts"]["TableReadOnlyReason", lang]["text"]
        expected = [msg("RecordLocked", detail=readonly), msg("NoFileOpen"), msg("NoCurrentRecord"), msg("ExpectedFieldAfterField"),
                    msg("ExpectedWithAfterField"), msg("EmptyValue"),
                    msg("InvalidFieldToken", field="@BAD"), msg("UnknownField", field="MISSING"),
                    msg("InvalidNumericForField"), msg("UpdatedFields", count=2)]
        expected.extend("MR_" + name + ":.T." for name in ("DIRECT", "REFUSED", "ROLLBACK", "COMMIT"))
        self.assertFalse([s for s in expected if s not in output], output[-1700:])
        self.assertGreaterEqual(output.count(msg("Usage")), 3)
        self.assertEqual(output.count(msg("NullDenied", field="ID")), 2, output[-1300:])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
