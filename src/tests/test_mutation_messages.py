# entry: python src/tests/test_mutation_messages.py --cli <dottalkpp.exe>
"""Catalog checks and disposable CLI tests for DELETE, RECALL, REPLACE and COMMIT."""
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


class MutationMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def test_catalog(self):
        keys = set()
        for stem in ("cmd_delete", "cmd_recall", "cmd_replace", "cmd_commit", "table_commit_core"):
            source = (ROOT / f"src/cli/{stem}.cpp").read_text(encoding="utf8")
            keys.update(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"DeleteForFailure", "RecallForFailure", "ReplaceScopeError",
                         "CommitVerdictPartial", "GroupCommitRefused", "CommitPaused"} <= keys)
        for key in sorted(keys):
            base = self.registry["defs"][key]["text"]
            self.assertEqual(base, self.registry["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    value = self.registry["texts"][key, lang]["text"]
                    self.assertTrue(value.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", value), re.findall(r"{\w+}", base))
                    if key == "GroupCommitUsageText":
                        for token in ("TABLE BUFFER ON PERSISTENT", "ROLLBACK", "USE", "RamOnly"):
                            self.assertIn(token, value)
                    if key == "ReplaceUsageText":
                        for token in ("NEXT <n>", "FOR", "WHILE", "TABLE ON", "TABLE OFF"):
                            self.assertIn(token, value)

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
                locked = data / "dbf/LOCKED.dbf"
                original = (ROOT / "dottalkpp/data/dbf/dbase2/D2STUD.dbf").read_bytes()
                locked.write_bytes(original)
                script = root / "check.dts"
                commands = ["SET LANGUAGE CHECK", f"SET LANGUAGE TO {lang}", "SET TALK ON",
                            "STOP_ON_ERROR OFF"]
                expected = ["issues: 0"]

                def msg(key, **kwargs):
                    return self.registry["texts"][key, lang]["text"].format(**kwargs)

                for key in ("Delete", "Recall", "Replace", "Commit", "GroupCommit"):
                    commands.append(key.upper() + " USAGE")
                    expected.append(msg(key + "UsageText"))
                commands.extend(["GROUPCOMMIT INVALID", "USE LOCKED NOINDEX", "DELETE",
                                 "UNDELETE", "CLOSE", "CREATE X64 MSGFIX (ID N(4,0), TXT C(10))",
                                 "APPEND BLANK", "REPLACE ID WITH 1", "REPLACE MISSING WITH 1",
                                 "REPLACE ID WITH 2 NEXT 0", "REPLACE ID WITH 2 ALL REST",
                                 "REPLACE ID WITH 2 ALL", "DELETE FOR NOSUCHFN(TXT) > 0",
                                 "REPLACE ID WITH 4 FOR NOSUCHFN(TXT) > 0", "DELETE",
                                 "RECALL FOR NOSUCHFN(TXT) > 0", "RECALL", "TABLE BUFFER ON",
                                 "REPLACE ID WITH 3", "COMMIT", "GROUPCOMMIT", "CLOSE"])
                expected.extend(["GROUPCOMMIT: " + msg("GroupCommitArgument", arg="INVALID"),
                                 "DELETE: " + msg("DeleteReadOnly"), "RECALL: " + msg("DeleteReadOnly"),
                                 "REPLACE: " + msg("ReplaceFieldNotFoundText"),
                                 "REPLACE: " + msg("ReplaceRefusal", detail=msg("ReplacePositive", word="NEXT")),
                                 "REPLACE: " + msg("ReplaceRefusal", detail=msg("ReplaceOneScope")),
                                 "REPLACE: " + msg("ReplaceTotal", count=1),
                                 msg("DeleteCountText", count=1), msg("RecallCountText", count=1),
                                 msg("ReplaceBufferedFieldRecordText", field=1, recno=1),
                                 msg("CommitCompleteText", ok=1), msg("GroupCommitEmpty")])
                script.write_text("\n".join(commands) + "\n", encoding="ascii")
                result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                        capture_output=True, encoding="utf8", timeout=120, check=True)
                self.assertEqual(locked.read_bytes(), original)
                for name in ("Delete", "Recall", "Replace"):
                    # The expression engine owns the embedded diagnostic.
                    pattern = re.escape(msg(name + "ForFailure", count=1, detail="DIAGNOSTIC"))
                    self.assertRegex(result.stdout, pattern.replace("DIAGNOSTIC", r"[^\n]+"))
                missing = [t for t in expected if t not in result.stdout]
                self.assertFalse(missing, f"{missing!r}\n{result.stdout[-1500:]}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
