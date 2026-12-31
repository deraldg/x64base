"""CNX command messages and read-only diagnostics on disposable indexes."""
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


class CnxMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_cnx.cpp").read_text(encoding="utf8")
        keys = set(re.findall(r"MessageId::(Cnx\w+)", source))
        self.assertTrue({"CnxWalkNode", "CnxWalkRun", "CnxWalkBody", "CnxWalkReadError",
                         "CnxWalkChildren", "CnxWalkDepth", "CnxWalkVisited"} <= keys)
        keys.update(k for k in self.catalog["defs"] if k.startswith("Cnx"))
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key == "CnxUsageText":
                        syntax = lambda s: [line for line in s.splitlines() if line.startswith("  CNX")]
                        self.assertEqual(syntax(base), syntax(text))

    def test_cli(self):
        if not CLI:
            self.skipTest("Pass --cli to test the executable")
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
        env = dict(os.environ, TMP=str(root), TEMP=str(root), DOTTALKPP_DATA=str(data),
                   DOTTALK_DATA=str(data), X64BASE_BBS_STATE=str(root / "bbs"))

        def run(commands):
            script = root / "cnx.dts"
            script.write_text("SET LANGUAGE TO en-US\nSET LANGUAGE CHECK\n"
                              f"SET LANGUAGE TO {lang}\nSTOP_ON_ERROR OFF\n" + commands,
                              encoding="ascii")
            return subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                  capture_output=True, encoding="utf8", timeout=180, check=True).stdout

        def msg(key, **kwargs):
            return self.catalog["texts"]["Cnx" + key, lang]["text"].format(**kwargs)

        table = "CN" + lang[:2].upper()
        path = data / "indexes" / (table + ".cnx")
        created = run(f"""CNX
CNX USAGE
CNX HELP
CNX ?
CNX BAD
CNX ADDTAG ID
CNX INFO MISSING.cnx
CREATE X64 {table} (ID N(6,0), NAME C(12))
APPEND 302
REPLACE ALL ID WITH RECNO()
CNX CREATE
CNX TAGS
CNX ADDTAG NONFIELD
CNX ADDTAG ID
CNX ADDTAG ID
CNX INFO
CNX TRACE ID
CNX WALK BAD
CNX TAGS
SET CNX
REBUILD
CLOSE
""")
        self.assertEqual(created.count(msg("UsageText")), 4, created[-1200:])
        expected = ["issues: 0", msg("UnknownSubcommandText", subcommand="BAD"),
                    msg("FileNotFoundText", path=path.with_name("MISSING.cnx")),
                    msg("AddTagNoFileOpenText"), msg("CreatedText", path=path), msg("NoTagsText"),
                    msg("AddTagFieldNotFoundText", name="NONFIELD"), msg("AddTagAddedText", tag="ID"),
                    msg("AddTagAlreadyExistsText"), msg("InfoFileLineText", path=path),
                    msg("InfoTagsLineText", count=1), msg("WalkRootZeroText"),
                    msg("WalkTagNotFoundText", tag="BAD"), msg("TagLineText", tag_id=1, name="ID")]
        self.assertFalse([x for x in expected if x not in created], created[-1700:])
        original = path.read_bytes()
        off = original.index(b"RUN1")
        inspected = run(f"""CNX CREATE {path.name}
CNX INFO {path.name}
CNX WALK ID {path.name}
CNX TRACE ID {path.name}
""")
        self.assertEqual(path.read_bytes(), original)
        self.assertIn(msg("CreateFileExistsText", path=path), inspected)
        self.assertIn(msg("InfoTagLineText", tag_id=1, name="ID", root_off=off, recs=302), inspected)
        for line in (msg("WalkFileSummaryText", path=path, tag="ID", root_off=off, stats_rec=302),
                     msg("WalkRun", off=off, ver=1, tag_id=1, flags=0, recs=302, run_bytes=1240),
                     msg("WalkBody", values="1,2,3,4,5,6,7,8"), msg("WalkNoChildren")):
            self.assertEqual(inspected.count(line), 2, inspected[-1200:])
        # Exercise the fallback dump and a short read on copies only.
        opaque = path.with_name(table + "X.cnx")
        sample = bytes(range(32, 64))
        opaque.write_bytes(original[:off] + sample + original[off + len(sample):])
        dump = run(f"CNX WALK ID {opaque.name}\n")
        self.assertIn(msg("WalkNode", off=off, hex=sample.hex(" ").upper(),
                          ascii=sample.decode("ascii")), dump)
        opaque.write_bytes(original[:off])
        failed = run(f"CNX TRACE ID {opaque.name}\n")
        self.assertIn(msg("WalkReadError", off=off), failed)
        self.assertEqual(path.read_bytes(), original)
        dropped = run(f"CNX DROPTAG BAD {path.name}\nCNX DROPTAG ID {path.name}\nCNX TAGS {path.name}\n")
        self.assertIn(msg("DropTagNotFoundText"), dropped)
        self.assertIn(msg("DropTagRemovedText", tag="ID"), dropped)
        self.assertIn(msg("NoTagsText"), dropped)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
