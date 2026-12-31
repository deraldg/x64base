"""AUTODBF localization, CSV handling and overwrite protection."""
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


class AutoDbfMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_autodbf.cpp").read_text(encoding="utf8")
        keys = set(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"AutoDbfLineDetail", "AutoDbfAfterQuote", "AutoDbfFailedTitle",
                         "AutoDbfPartialRowsImported", "GlobalDefaultsTitle"} <= keys)
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key.startswith("AutoDbfUsage"):
                        self.assertEqual(base, text)

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli to exercise the executable")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for src in (CLI, *CLI.parent.glob("*.dll")):
                shutil.copy2(src, root / src.name)
            data = root / "data"
            for slot in ("dbf", "indexes", "lmdb", "workspaces", "tmp", "scripts", "metadata"):
                (data / slot).mkdir(parents=True)
            files = {
                "good": 'ID,NAME\n12,"Smith, Jr"\n23,"A ""quote"""\n34,"two\nlines"\n',
                "other": "ID,NAME\n99,Other\n",
                "head": "ID,NAME\n",
                "empty": "",
                "count": "ID,NAME\n1,A\n2,B,C\n",
                "after": 'ID,NAME\n1,"abc"x\n',
                "open": 'ID,NAME\n1,"abc\nnext line\n',
                "quote": 'ID,NAME\n1,a"b"c\n',
                "plain": "001,abc\n002,def\n",
            }
            for name, text in files.items():
                (data / (name + ".csv")).write_text(text, encoding="ascii")
            for lang in LANGS:
                with self.subTest(lang=lang):
                    self.exercise(root, lang)

    def exercise(self, root, lang):
        env = dict(os.environ, TMP=str(root), TEMP=str(root), DOTTALKPP_DATA=str(root / "data"),
                   DOTTALK_DATA=str(root / "data"), X64BASE_BBS_STATE=str(root / "bbs"))

        def run(commands):
            script = root / "autodbf.dts"
            script.write_text(f"SET LANGUAGE TO en-US\nSET LANGUAGE CHECK\nSET LANGUAGE TO {lang}\nSTOP_ON_ERROR OFF\n" + commands, encoding="ascii")
            return subprocess.run([root / CLI.name, "--script", script], cwd=root / "data", env=env,
                                  capture_output=True, encoding="utf8", timeout=180, check=True).stdout

        def msg(key, **kwargs):
            return self.catalog["texts"]["AutoDbf" + key, lang]["text"].format(**kwargs)

        table = "AD" + lang[:2].upper()
        bad = table + "BAD"
        output = run(f"""AUTODBF USAGE
AUTODBF HELP
AUTODBF ?
AUTODBF X64
AUTODBF {bad} BAD
AUTODBF {bad} FROM
AUTODBF {bad} FROM good MAXCHAR
AUTODBF {bad} FROM good MAXCHAR 255
AUTODBF {bad} FROM good BOGUS
AUTODBF {bad} FROM missing
AUTODBF {bad} FROM empty
AUTODBF {bad} FROM head HEADER
AUTODBF {bad} FROM count HEADER
AUTODBF {bad} FROM after HEADER
AUTODBF {bad} FROM open HEADER
AUTODBF {bad} FROM quote HEADER
AUTODBF {bad} FROM good.csv HEADER INFER
AUTODBF {bad} FROM good.csv HEADER TEXTONLY MAXCHAR 4
AUTODBF X64 {table} FROM good.csv HEADER TEXTONLY
GO 1
? "AD_COMMA:" + (ALLTRIM(NAME) = "Smith, Jr")
GO 2
? "AD_QUOTES:" + (ALLTRIM(NAME) = 'A "quote"')
? "AD_ROWS:" + (RECCOUNT() = 3)
CLOSE
""")
        dbf = root / "data/dbf" / (table + ".dbf")
        self.assertTrue(dbf.is_file(), output[-1600:])
        self.assertFalse(dbf.with_name(bad + ".dbf").exists())
        original = dbf.read_bytes()
        denied = run(f"AUTODBF {table} FROM other HEADER\n")
        self.assertEqual(dbf.read_bytes(), original)
        self.assertIn(msg("UseOverwriteNote"), denied)
        self.assertIn(msg("FailedTitle"), denied)
        malformed = run(f"AUTODBF {table} FROM after HEADER OVERWRITE\n")
        self.assertIn(msg("LineDetail", line=2, detail=msg("AfterQuote")), malformed)
        self.assertEqual(dbf.read_bytes(), original)
        done = run(f"""AUTODBF {table} FROM plain NOHEADER TEXTONLY OVERWRITE
? "AD_REPLACED:" + (RECCOUNT() = 2)
CLOSE
""")
        self.assertIn("AD_REPLACED:.T.", done, done[-800:])
        self.assertIn(msg("ImportedRowsLine", count=2), done)
        self.assertIn(msg("PlanHeaderLine", mode="NOHEADER", suffix=""), done)
        expected = ["issues: 0", "AD_COMMA:.T.", "AD_QUOTES:.T.", "AD_ROWS:.T.",
                    msg("LongTextRequiresBytes", bytes=9), msg("TextWidthExceedsLimit", width=9, limit=4),
                    msg("PlanTitle"), msg("PlanHeaderLine", mode="HEADER", suffix=""),
                    msg("PlanDataRowsLine", count=3), msg("PlanColumnsLine", count=2),
                    msg("ImportedRowsLine", count=3), msg("OkTitle"),
                    msg("UnknownOption", option="BOGUS"), msg("CannotOpenRead", path="missing.csv"),
                    msg("ScanFailedAtLine", detail=msg("ColumnCountMismatch"), line=3, expected=2, found=3)]
        expected.extend(msg(k) for k in ("MissingTableNameAfterX64", "ExpectedFrom", "MissingCsvFile",
                                         "MaxCharRequiresValue", "MaxCharRange", "EmptyCsv", "NoDataRows"))
        expected.extend(msg("LineDetail", line=2, detail=msg(k)) for k in
                        ("AfterQuote", "UnterminatedQuote", "UnexpectedQuote"))
        expected.extend(self.catalog["texts"][k, lang]["text"] for k in
                        ("GlobalUsageTitle", "GlobalDefaultsTitle", "GlobalNotesTitle"))
        self.assertFalse([part for part in expected if part not in output], output[-1850:])
        usage = output.split("AUTODBF: " + msg("MissingTableNameAfterX64"))[0]
        self.assertEqual(usage.count(msg("UsageLine")), 3)
        self.assertEqual(usage.count(msg("UsageX64Line")), 3)
        inferred = run(f"AUTODBF {table}X FROM other HEADER INFER\nGO 1\n"
                       '? "AD_INFER:" + (ID = 99 AND ALLTRIM(NAME) = "Other")\nCLOSE\n')
        self.assertIn("AD_INFER:.T.", inferred, inferred[-800:])
        auto = run(f"AUTODBF {table}Y FROM other AUTO TEXTONLY\nCLOSE\n")
        self.assertIn(msg("OkTitle"), auto, auto[-800:])
        self.assertTrue(any(msg("PlanHeaderLine", mode=m, suffix=" (AUTO)") in auto
                            for m in ("HEADER", "NOHEADER")))
        if lang != "en-US":
            self.assertNotIn("AUTODBF failed", output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
