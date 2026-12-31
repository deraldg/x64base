"""BUILDLMDB catalog and behavioral checks using disposable CDX and LMDB files."""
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


class BuildLmdbMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_buildlmdb.cpp").read_text(encoding="utf8")
        keys = set(re.findall(r"MessageId::(\w+)", source))
        self.assertTrue({"BuildLmdbUnbuildable", "BuildLmdbDiscarded", "BuildLmdbTagRemoved",
                         "BuildLmdbTagRetained", "BuildLmdbClearMarkFailed"} <= keys)
        keys.update(k for k in self.catalog["defs"] if k.startswith("BuildLmdb"))
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key in ("BuildLmdbUsageText", "BuildLmdbDestructiveWarningText"):
                        for line in base.splitlines():
                            if line.startswith("  "):
                                self.assertIn(line, text.splitlines())
                        self.assertIn("CLEAN ARCHIVE", text)
                    if key == "BuildLmdbUsageText":
                        for token in ("FORCE", "KEEP", "SILENT", "ROWWISE", "DOTTALK_BUILDLMDB_BULK=0"):
                            self.assertIn(token, text)
                    if key == "BuildLmdbIncompleteLine":
                        self.assertIn("BUILDLMDB", text)

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli with an LMDB-enabled executable")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for src in (CLI, *CLI.parent.glob("*.dll")):
                shutil.copy2(src, root / src.name)
            for slot in ("dbf", "indexes", "lmdb", "workspaces", "tmp", "scripts", "metadata"):
                (root / "data" / slot).mkdir(parents=True)
            for lang in LANGS:
                with self.subTest(lang=lang):
                    self.exercise(root, lang)

    def exercise(self, root, lang):
        data = root / "data"
        table = "BL" + lang[:2].upper()
        path = data / "lmdb" / (table + ".cdx.d")
        backups = path.parent / "backups"
        cdx = data / "indexes" / (table + ".cdx")
        env = dict(os.environ, TMP=str(root), TEMP=str(root), DOTTALKPP_DATA=str(data),
                   DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"),
                   DOTTALK_BULK="1", DOTTALK_BUILDLMDB_BULK="1")

        def run(commands, **options):
            script = root / "buildlmdb.dts"
            script.write_text("SET LANGUAGE TO en-US\nSET LANGUAGE CHECK\n"
                              f"SET LANGUAGE TO {lang}\nSTOP_ON_ERROR OFF\n" + commands,
                              encoding="ascii")
            return subprocess.run([root / CLI.name, "--script", script], cwd=data,
                                  env={**env, **options}, capture_output=True,
                                  encoding="utf8", timeout=240, check=True).stdout

        def msg(key, **values):
            return self.catalog["texts"]["BuildLmdb" + key, lang]["text"].format(**values)

        def digest(folder):
            return hashlib.sha256((folder / "data.mdb").read_bytes()).digest()

        created = run(f"""BUILDLMDB USAGE
BUILDLMDB HELP
BUILDLMDB ?
BUILDLMDB MAPSIZE
BUILDLMDB SIZE BAD
BUILDLMDB BOGUS
BUILDLMDB
CREATE X64 {table} (ID N(6,0), NAME C(16))
APPEND
REPLACE ID WITH 9
APPEND
REPLACE ID WITH 3
CDX CREATE
CDX ADDTAG ID
BUILDLMDB CLEAN MAPSIZE 8M YES
CLOSE
""")
        size = self.catalog["texts"]["AppendMemoBytes", lang]["text"].format(count=8388608)
        done = msg("DoneOfTotal", count=1, total=1)
        expected = ["issues: 0", msg("MapsizeRequiresValue", keyword="MAPSIZE"),
                    msg("InvalidMapsize", value="BAD"), msg("UnknownOptions", options="BOGUS"),
                    msg("NoTableOpen"), msg("TargetContainerLine", path=cdx),
                    msg("EnvLine", path=path), msg("MapsizeInfoLine", value=size + " (8.0 MiB)"),
                    msg("BuilderBulkLine", passes=1, rows=2), msg("TagOkLine", index=1, tag="ID"),
                    msg("CdxContainerLine", path=cdx), msg("LmdbEnvironmentLine", path=path), done]
        self.assertFalse([x for x in expected if x not in created], created[-1400:])
        self.assertEqual(created.count(msg("UsageText")), 4)
        old = digest(path)
        sentinel = path / "before.txt"
        sentinel.write_bytes(b"original")
        refused = run(f"USE {table}\nBUILDLMDB\nCLOSE\n")
        self.assertIn(msg("DestructiveWarningText", path=path), refused)
        self.assertNotIn(done, refused)
        self.assertEqual(digest(path), old)
        self.assertTrue(sentinel.exists())
        self.assertFalse(list(backups.glob(path.name + "*")))
        archived = run(f"USE {table}\nBUILDLMDB CLEAN ARCHIVE ROWWISE SMALL YES\nCLOSE\n")
        copies = list(backups.glob(path.name + "*"))
        self.assertEqual(len(copies), 1, archived[-1000:])
        self.assertEqual(digest(copies[0]), old)
        self.assertEqual((copies[0] / sentinel.name).read_bytes(), b"original")
        self.assertIn(msg("ArchivedEnvdir", path=copies[0]), archived)
        self.assertIn(msg("BuilderRowwiseLine", why="ROWWISE"), archived)
        self.assertIn(done, archived)
        sentinel.write_bytes(b"discard")
        cleaned = run(f"""USE {table}
BUILDLMDB CLEAN YES
SET ORDER TO TAG ID
GO TOP
? "BL_TOP:" + (ID = 3)
CLOSE
""", DOTTALK_BUILDLMDB_BULK="0")
        self.assertIn(msg("Discarded"), cleaned)
        self.assertIn(msg("BuilderRowwiseLine", why=msg("BulkDisabled")), cleaned)
        self.assertIn(done, cleaned)
        self.assertIn("BL_TOP:.T.", cleaned)
        self.assertFalse(sentinel.exists())
        self.assertEqual(list(backups.glob(path.name + "*")), copies)
        self.assertEqual(digest(copies[0]), old)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
