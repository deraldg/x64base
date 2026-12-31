# entry: python src/tests/test_append_messages.py --cli <dottalkpp.exe>
"""APPEND and APPEND_BLANK messages in a disposable CLI data directory."""
import argparse
import hashlib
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


class AppendMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def test_catalog(self):
        keys = {key for key in self.registry["defs"] if key.startswith("Append")}
        for stem in ("cmd_append", "cmd_append_blank", "append_support", "row_key_plan", "cmd_copy_memo"):
            src = (ROOT / f"src/cli/{stem}.cpp").read_text(encoding="utf8")
            keys.update(re.findall(r"MessageId::(Append\w+)", src))
        self.assertTrue({"AppendMemoStored", "AppendUsageText", "AppendBlankUsageText",
                         "AppendTraceKey", "AppendBufferCapacity"} <= keys)
        for key in sorted(keys):
            base = self.registry["defs"][key]["text"]
            self.assertEqual(base, self.registry["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.registry["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key.endswith("UsageText"):
                        for syntax in base.splitlines():
                            if syntax.startswith("  APPEND"):
                                self.assertIn(syntax, text.splitlines())
                        self.assertEqual(text.count("  - "), base.count("  - "))

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli to exercise the executable")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for src in (CLI, *CLI.parent.glob("*.dll")):
                shutil.copy2(src, root / src.name)
            for lang in LANGS:
                with self.subTest(lang=lang):
                    self.check_locale(root, lang)

    def check_locale(self, root, lang):
        data = root / "data"
        for slot in ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp", "metadata"):
            (data / slot).mkdir(parents=True, exist_ok=True)
        env = dict(os.environ, TMP=str(root), TEMP=str(root), DOTTALKPP_DATA=str(data),
                   DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"), DOTTALK_APPEND_TRACE="1")
        db2 = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
        locked = data / "dbf/D2STUD.dbf"
        locked.write_bytes(db2)
        (data / "tiny.bin").write_bytes(b"x")
        name = "AP" + lang[:2].upper()

        def msg(key, **kw):
            return self.registry["texts"][key, lang]["text"].format(**kw)

        lines = ["SET LANGUAGE CHECK", f"SET LANGUAGE TO {lang}", "SET TALK ON",
                 "STOP_ON_ERROR OFF", "APPEND", "APPEND_BLANK", "APPEND MEMO",
                 "APPEND MEMO PIC FROM tiny.bin", "APPEND MANY", "APPEND RAW MANY",
                 "APPEND RAW BAD", "APPEND MANY xyz", "APPEND RAW MANY 0",
                 "USE D2STUD NOINDEX", "APPEND BLANK", "CLOSE"]
        for verb in ("APPEND", "APPEND_BLANK", "APPEND BLANK"):
            lines.extend(verb + " " + opt for opt in ("USAGE", "HELP", "?"))
        lines.extend([f"CREATE X64 {name} (ID N(6,0), PIC W NULL)", "APPEND BLANK GARBAGE",
                      "APPEND", "APPEND BLANK", "APPEND_BLANK", "APPEND MANY 2", "APPEND 3",
                      "APPEND RAW MANY 2", "GO TOP", "APPEND MEMO ID FROM tiny.bin",
                      "APPEND MEMO PIC FROM missing.bin", "APPEND MEMO PIC FROM tiny.bin",
                      "SET BLOBMAX TO 1", "APPEND MEMO PIC FROM tiny.bin", "SET BLOBMAX TO DEFAULT",
                      "APPEND MEMO PIC FROM tiny.bin", "TABLE BUFFER ON", "APPEND BLANK",
                      "APPEND MANY 10001", "ROLLBACK", "CLOSE"])
        script = root / "append.dts"
        script.write_text("\n".join(lines) + "\n", encoding="ascii")
        result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                capture_output=True, encoding="utf8", timeout=180, check=True)
        output = result.stdout
        self.assertEqual(locked.read_bytes(), db2)
        expected = ["issues: 0", msg("AppendUsageText"), msg("AppendBlankUsageText"),
                    "APPEND: " + msg("NoOpenTable"), "APPEND MEMO: " + msg("AppendMemoUsage"),
                    msg("AppendMemoNoTable"), msg("AppendUsageManyLine"), msg("AppendUsageRawManyLine"),
                    msg("AppendUsageRawSummaryLine"), msg("AppendInvalidCount", value="xyz"),
                    msg("AppendInvalidCount", value="0"),
                    msg("AppendTableLocked", detail=msg("TableReadOnlyReason")),
                    msg("AppendManySuccess", count=2), msg("AppendManySuccess", count=3),
                    msg("AppendRawManySuccess", count=2), msg("AppendMemoWrongField", field="ID"),
                    msg("AppendMemoMissing", path="missing.bin"),
                    msg("AppendMemoRefused", detail=msg("AppendMemoLimit",
                        size=msg("AppendMemoBytes", count=2), limit=msg("AppendMemoByte", count=1))),
                    msg("AppendBuffered", count=1, row=11)]
        for recno in (1, 2, 3):
            expected.append(msg("AppendBlankSuccess", recno=recno))
        for n in (1, 2):
            size = msg("AppendMemoByte" if n == 1 else "AppendMemoBytes", count=n)
            expected.append(msg("AppendMemoStored", size=size, field="PIC", recno=1,
                                hash=hashlib.sha256(b"x" * n).hexdigest(), detail=""))
        missing = [s for s in expected if s not in output]
        self.assertFalse(missing, f"{missing!r}\n{output[-1650:]}")
        capacity = msg("AppendBufferCapacity", count=10001, held=1, limit="LIMIT")
        self.assertRegex(output, re.escape(capacity).replace("LIMIT", r"\d+"))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
