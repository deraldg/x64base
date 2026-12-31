# entry: python src/tests/test_pack_messages.py --cli <dottalkpp.exe>
"""Check PACK, TURBOPACK and ZAP against disposable dBASE III tables."""
import argparse
import csv
import hashlib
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
# The CSV seed of the message tables still holds the first five languages.
SEED_LANGS = LANGS[:5]
COMMANDS = ("Pack", "Turbopack", "Zap")
CLI = None


def fixture():
    header = bytearray(65)
    struct.pack_into("<4BIHH", header, 0, 3, 124, 1, 1, 2, 65, 5)
    header[32:36] = b"NAME"
    header[43] = ord("C")
    header[48] = 4
    header[64] = 13
    return bytes(header) + b" KEEP*GONE\x1a"


class PackMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def msg(self, key, lang):
        return self.registry["texts"][key, lang]["text"]

    def test_catalog(self):
        keys = set()
        for name in ("pack", "turbo_pack", "zap"):
            source = (ROOT / f"src/cli/cmd_{name}.cpp").read_text(encoding="utf8")
            keys.update(re.findall(r"MessageId::(\w+)", source))
            self.assertNotRegex(source, r'\berr\s*=\s*"|print_prefixed_message\("Warning"')
        for name in ("pack", "zap"):
            source = (ROOT / f"src/cli/cmd_{name}.cpp").read_text(encoding="utf8")
            check = source.index("if (!cli::finish_temp_table(out, tmpPath))")
            replace = source.index("if (!replace_file_with_backup(origPath, tmpPath, bakPath))", check)
            self.assertIn("MessageId::TableTempFinalizeFailed", source[check:replace])
            self.assertIn("return;", source[check:replace])
        self.assertTrue({"PackUnsupportedMemo", "TableExclusiveRefusedText",
                         "TableReadOnlyReason", "PackShortFile"} <= keys)
        for key in sorted(keys):
            base = self.registry["defs"][key]["text"]
            self.assertEqual(base, self.msg(key, "en-US"))
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.msg(key, lang)
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", base), re.findall(r"{\w+}", text))
                    if key.endswith("UsageText"):
                        self.assertIn("ODBC", text)
                        self.assertEqual(text.count("  - "), base.count("  - "))
                    if key in ("TableExclusiveRefusedText", "TableReadOnlyReason",
                               "PackUnsupportedMemo") and lang != "en-US":
                        self.assertNotEqual(text, base)

    def test_import_catalog(self):
        folder = ROOT / "dottalkpp/data/scripts/messaging"
        with (folder / "SYSTEM_MESSAGES_IMPORT_v1.csv").open(encoding="utf-8-sig") as f:
            ids = {row["ENUMNAME"]: row["MSGID"] for row in csv.DictReader(f)
                   if row["ENUMNAME"].startswith(COMMANDS)}
        self.assertTrue({"PackUsageText", "TurbopackUsageText", "ZapUsageText",
                         "PackHeaderNoTerminatorText", "ZapHeaderNoTerminatorText"} <= ids.keys())
        seen = set()
        with (folder / "SYSTEM_MESSAGE_TEXT_IMPORT_v1.csv").open(encoding="utf-8-sig") as f:
            for row in csv.DictReader(f):
                key, lang = row["ENUMNAME"], row["LOCALE"]
                if key not in ids:
                    continue
                self.assertNotIn((key, lang), seen)
                seen.add((key, lang))
                self.assertEqual(row["MSGID"], ids[key])
                self.assertEqual(row["SYMBOL"], self.registry["defs"][key]["symbol"])
                self.assertEqual(row["TEXT"], self.msg(key, lang), (key, lang))
                self.assertEqual(row["TXTHASH"], hashlib.sha256(row["TEXT"].encode()).hexdigest())
        self.assertEqual(seen, {(key, lang) for key in ids for lang in SEED_LANGS})

    def test_commands(self):
        if not CLI:
            self.skipTest("Pass --cli to exercise the executable")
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
                script = root / "check.dts"
                lines = ["SET LANGUAGE CHECK", f"SET LANGUAGE TO {lang}"]
                expected = ["issues: 0"]
                original = fixture()
                locked = data / "dbf/LOCKED.dbf"
                readonly = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
                locked.write_bytes(readonly)
                for name in COMMANDS:
                    cmd = name.upper()
                    lines.extend([cmd + " USAGE", cmd])
                    expected.extend([self.msg(name + "UsageText", lang),
                                     cmd + ": " + self.msg(name + "NoTableOpenText", lang)])
                lines.append("USE LOCKED NOINDEX")
                for name in COMMANDS:
                    lines.append(name.upper())
                    expected.append(name.upper() + ": " + self.msg(
                        "TableExclusiveRefusedText", lang).format(detail=self.msg("TableReadOnlyReason", lang)))
                lines.append("CLOSE")
                for name in COMMANDS:
                    cmd = name.upper()
                    (data / f"dbf/T{cmd}.dbf").write_bytes(original)
                    lines.extend([f"USE T{cmd} NOINDEX", cmd, "CLOSE"])
                    expected.append(self.msg(name + "CompleteText", lang).format(kept=1, deleted=1, orig=2))
                # Catch misplaced EOF with zero and multiple surviving records.
                for table, records in (("NONELEFT", b"*GONE*ALSO"), ("BOTHLEFT", b" KEEP ALSO")):
                    (data / f"dbf/{table}.dbf").write_bytes(original[:65] + records + b"\x1a")
                    lines.extend([f"USE {table} NOINDEX", "TURBOPACK", "CLOSE"])
                script.write_text("\n".join(lines) + "\n", encoding="ascii")
                result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                        capture_output=True, encoding="utf8", timeout=90, check=True)
                self.assertEqual(locked.read_bytes(), readonly)
                for text in expected:
                    self.assertIn(text, result.stdout)
                for table, records in (("NONELEFT", b""), ("BOTHLEFT", b" KEEP ALSO")):
                    raw = (data / f"dbf/{table}.dbf").read_bytes()
                    self.assertEqual(struct.unpack_from("<I", raw, 4)[0], len(records) // 5)
                    self.assertEqual(raw[65:], records + b"\x1a")
                for name in COMMANDS:
                    raw = (data / f"dbf/T{name.upper()}.dbf").read_bytes()
                    self.assertEqual(raw[8:65], original[8:65])
                    self.assertEqual(struct.unpack_from("<I", raw, 4)[0], int(name != "Zap"))
                    self.assertEqual(raw[65:], b"\x1a" if name == "Zap" else b" KEEP\x1a", name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
