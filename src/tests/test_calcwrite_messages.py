"""Validate CALCWRITE translations and writes in disposable tables."""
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


class CalcWriteMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_calcwrite.cpp").read_text(encoding="utf8")
        keys = {key for key in self.catalog["defs"] if key.startswith("CalcWrite")}
        keys.update(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"CalcWriteNullFailed", "CalcWriteMemoUpdateFailed", "CalcWriteInvalidDateTime"} <= keys)
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key == "CalcWriteUsageText":
                        for line in base.splitlines():
                            if line.startswith("  CALCWRITE"):
                                self.assertIn(line, text.splitlines())
                        for word in ("TABLE ON", "TABLE OFF", "DbArea::replaceFieldStored", "xexpr"):
                            self.assertIn(word, text)

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli to test CALCWRITE writes")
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
            return self.catalog["texts"]["CalcWrite" + key + "Text", lang]["text"].format(**args)

        locked = data / "dbf/D2STUD.dbf"
        original = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
        locked.write_bytes(original)
        table = "CW" + lang[:2].upper()
        script = root / "calcwrite.dts"
        script.write_text(f"""SET LANGUAGE CHECK
SET LANGUAGE TO {lang}
SET TALK ON
STOP_ON_ERROR OFF
CALCWRITE USAGE
CALCWRITE HELP
CALCWRITE ?
CALCWRITE AMT = 3
USE D2STUD NOINDEX
GO TOP
CALCWRITE NAME = "Changed"
CLOSE
CREATE X64 {table} (AMT N(6,0), NAME C(16), DOB D, STAMP T)
CALCWRITE AMT = 1
APPEND
CALCWRITE MISSING = 1
CALCWRITE AMT = 7
CALCWRITE NAME = "Mixed"
CALCWRITE AMT = "bad"
CALCWRITE DOB = "invalid"
CALCWRITE STAMP = "invalid"
GO 1
? "CW_DIRECT:" + (AMT = 7 AND ALLTRIM(NAME) = "Mixed")
TABLE ON
CALCWRITE AMT = AMT + 1
ROLLBACK
GO 1
? "CW_ROLLBACK:" + (AMT = 7)
SET TALK OFF
CALCWRITE NAME = "Final"
SET TALK ON
COMMIT
CLOSE
USE {table}
GO 1
? "CW_COMMIT:" + (AMT = 7 AND ALLTRIM(NAME) = "Final")
CLOSE
""", encoding="ascii")
        result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                capture_output=True, encoding="utf8", timeout=180, check=True)
        output = result.stdout
        self.assertEqual(locked.read_bytes(), original)
        expected = ["issues: 0", msg("NoFileOpen"), msg("NoCurrentRecord"),
                    msg("UnknownField", field="MISSING"),
                    msg("WroteFieldValue", field="NAME", value="Mixed"),
                    msg("BufferedFieldValue", field="AMT", value=8, recno=1),
                    msg("BufferedField", field="NAME")]
        for key in ("TableReadOnlyReason", "ReplaceMultiInvalidNumericForFieldText",
                    "ReplaceMultiInvalidDateForFieldText", "CalcWriteInvalidDateTime"):
            expected.append("CALCWRITE: " + self.catalog["texts"][key, lang]["text"])
        expected.extend("CW_" + name + ":.T." for name in ("DIRECT", "ROLLBACK", "COMMIT"))
        self.assertFalse([s for s in expected if s not in output], output[-1700:])
        self.assertGreaterEqual(output.count(msg("Usage")), 3)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
