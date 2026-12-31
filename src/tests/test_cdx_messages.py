"""CDX messages, index attachment and metadata diagnostics on disposable indexes."""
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


class CdxMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.catalog = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_cdx.cpp").read_text(encoding="utf8")
        keys = set(re.findall(r"MessageId::(Cdx\w+)", source))
        self.assertIn("CdxInfoLmdbNote", keys)
        keys.update(k for k in self.catalog["defs"] if k.startswith("Cdx"))
        keys.update(("SetOrderFileNotFoundText", "SetIndexUsageText", "SetIndexNoTableOpenText",
                     "SetIndexCnxNotice", "SetIndexCnxAttachedText", "SetIndexCdxAttachedText"))
        for lang in LANGS:
            def text(key):
                return self.catalog["texts"][key, lang]["text"]

            # Keep published IDs stable while sharing the wording of equivalent operations.
            for key in keys:
                if key.startswith("Cdx") and key not in ("CdxUsageText", "CdxInfoLmdbNote",
                                                       "CdxAddTagFieldNotFoundText"):
                    other = text("Cnx" + key[3:]).replace("CNX", "CDX").replace("REBUILD", "BUILDLMDB")
                    self.assertEqual(text(key), other, (key, lang))
            for suffix in ("UsageText", "FailedText", "AttachedText"):
                self.assertEqual(text("SetCdx" + suffix), text("SetCnx" + suffix).replace("CNX", "CDX"))
            self.assertIn("BUILDLMDB", text("CdxUsageText"))
            self.assertNotIn("WALK", text("CdxUsageText"))
        for key in sorted(keys):
            base = self.catalog["defs"][key]["text"]
            self.assertEqual(base, self.catalog["texts"][key, "en-US"]["text"])
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.catalog["texts"][key, lang]["text"]
                    self.assertTrue(text.strip())
                    self.assertCountEqual(re.findall(r"{\w+}", text), re.findall(r"{\w+}", base))
                    if key == "CdxUsageText":
                        syntax = lambda s: [line for line in s.splitlines() if line.startswith("  CDX")]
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
            script = root / "cdx.dts"
            script.write_text("SET LANGUAGE TO en-US\nSET LANGUAGE CHECK\n"
                              f"SET LANGUAGE TO {lang}\nSTOP_ON_ERROR OFF\n" + commands,
                              encoding="ascii")
            return subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                  capture_output=True, encoding="utf8", timeout=180, check=True).stdout

        def msg(key, **kwargs):
            return self.catalog["texts"]["Cdx" + key, lang]["text"].format(**kwargs)

        table = "CD" + lang[:2].upper()
        path = data / "indexes" / (table + ".cdx")
        created = run(f"""CDX
CDX USAGE
CDX HELP
CDX ?
SET INDEX USAGE
SETINDEX USAGE
SET INDEX TO
SET CDX USAGE
SETCDX USAGE
SET CNX USAGE
SETCNX USAGE
SET CDX MISSING.cdx
SET CNX MISSING.cnx
CDX BAD
CDX ADDTAG
CDX DROPTAG
CDX ADDTAG ID
CDX INFO MISSING.cdx
CREATE X64 {table} (ID N(6,0), NAME C(12))
APPEND 2
REPLACE ALL ID WITH 3 - RECNO()
CDX CREATE
CDX TAGS
CDX ADDTAG NONFIELD
CDX ADDTAG ID
CDX ADDTAG ID
CDX INFO
CDX TAGS
CLOSE
""")
        def catalog(key, **kwargs):
            return self.catalog["texts"][key, lang]["text"].format(**kwargs)

        self.assertEqual(created.count(msg("UsageText")), 4, created[-1300:])
        for kind in ("Cdx", "Cnx", "Index"):
            self.assertEqual(created.count(catalog("Set" + kind + "UsageText")), 2, created[:1700])
        for ext in ("cdx", "cnx"):
            self.assertIn(catalog("SetOrderFileNotFoundText", path=path.with_name("MISSING." + ext)), created)
        self.assertEqual(created.count(msg("AddTagMissingNameText")), 2)
        expected = ["issues: 0", catalog("SetIndexNoTableOpenText"),
                    msg("UnknownSubcommandText", subcommand="BAD"),
                    msg("FileNotFoundText", path=path.with_name("MISSING.cdx")),
                    msg("AddTagNoFileOpenText"), msg("CreatedText", path=path), msg("NoTagsText"),
                    msg("AddTagFieldNotFoundText", name="NONFIELD"), msg("AddTagAddedText", tag="ID"),
                    msg("AddTagAlreadyExistsText"), msg("InfoFileLineText", path=path),
                    msg("InfoTagsLineText", count=1), msg("TagLineText", tag_id=1, name="ID"),
                    msg("InfoTagLineText", tag_id=1, name="ID", root_off=0, recs=0)]
        self.assertFalse([x for x in expected if x not in created], created[-1800:])
        self.assertNotIn(msg("InfoLmdbNote"), created)
        original = path.read_bytes()
        inspected = run(f"""USE {table}
CDX CREATE {path.name}
BUILDLMDB CLEAN YES
CDX INFO {path.name}
SETCDX {path.name}
SET CDX {path.name}
SET INDEX TO {table}
SET INDEX TO {path.name} TAG ID
GO TOP
? "CD_TOP:" + (ID = 1)
CNX CREATE
CNX ADDTAG ID
SETCNX {table}.cnx
SET CNX {table}.cnx
SET INDEX TO {table}.cnx
CLOSE
""")
        self.assertEqual(path.read_bytes(), original)
        self.assertIn(msg("CreateFileExistsText", path=path), inspected)
        self.assertEqual(inspected.count(msg("InfoLmdbNote")), 1, inspected[-1800:])
        for kind in ("Cdx", "Cnx"):
            attached = catalog("Set" + kind + "AttachedText", path=path.with_suffix("." + kind.lower()))
            self.assertEqual(inspected.count(attached), 2, inspected[-1900:])
            self.assertIn(catalog("SetIndex" + kind + "AttachedText"), inspected)
        self.assertIn(catalog("SetIndexCnxNotice"), inspected)
        self.assertIn(catalog("SetIndexAttachedActivatedText"), inspected)
        self.assertIn("CD_TOP:.T.", inspected)
        dropped = run(f"CDX DROPTAG BAD {path.name}\nCDX DROPTAG ID {path.name}\nCDX TAGS {path.name}\n")
        self.assertIn(msg("DropTagNotFoundText"), dropped)
        self.assertIn(msg("DropTagRemovedText", tag="ID"), dropped)
        self.assertIn(msg("NoTagsText"), dropped)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
