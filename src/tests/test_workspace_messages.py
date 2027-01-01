# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: WORKSPACE message coverage and language-independent file format
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_workspace_messages.py --cli <dottalkpp.exe>
"""Check WORKSPACE translations and exercise the compiled fallback in isolation."""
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


class WorkspaceMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_workspace.cpp").read_text(encoding="utf-8")
        used = set(re.findall(r"\bMessageId::(Workspace\w+)", source))
        self.assertTrue({"WorkspaceUsage", "WorkspaceLoadRead", "WorkspaceNewName"} <= used)
        self.assertTrue({"WorkspaceFlavorLine", "WorkspaceDbfRootLine", "WorkspaceIndexRootLine",
                         "WorkspaceIdLine", "WorkspacePrimaryKeyLine", "WorkspaceUniqueKeyLine",
                         "WorkspacePayloadShaLine"} <= used)
        for key in sorted(used):
            with self.subTest(key=key):
                default = self.registry["defs"][key]["text"]
                for locale in LOCALES:
                    text = self.registry["texts"][key, locale]["text"]
                    self.assertTrue(text.strip(), locale)
                    self.assertEqual(Counter(re.findall(r"{\w+}", text)),
                                     Counter(re.findall(r"{\w+}", default)), locale)
                    if locale == "en-US":
                        self.assertEqual(text, default)

    def test_live(self):
        if not CLI:
            self.skipTest("pass --cli to exercise the runtime")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / "data"
            slots = ("dbf", "indexes", "workspaces", "lmdb", "scripts", "tmp")
            for slot in slots:
                (data / slot).mkdir(parents=True)
            exe = root / CLI.name
            shutil.copy2(CLI, exe)
            for dll in CLI.parent.glob("*.dll"):
                shutil.copy2(dll, root / dll.name)

            def run(commands):
                script = root / "test.dts"
                script.write_text(commands + "\n", encoding="ascii")
                return subprocess.run([exe, "--script", script], cwd=root, timeout=90,
                                      capture_output=True, check=True, encoding="utf-8").stdout

            init = run("SET LANGUAGE CHECK")
            self.assertIn("issues: 0", init)
            for slot in slots:
                match = re.search(rf"(?m)^\s*{slot.upper()}\s*:\s*(.+)$", init)
                self.assertIsNotNone(match, slot)
                self.assertEqual(Path(match[1].strip()).resolve(), data.resolve() / slot)

            run("CREATE X64 WSLOC (ID N(6), NAME C(10))\nWORKSPACE SAVE ORIGINAL")
            original = (data / "workspaces/ORIGINAL.dtschema").read_bytes()
            self.assertIn(b"dbf=WSLOC.dbf", original)
            run("USE WSLOC NOINDEX\nWORKSPACE SAVE KEYSAMPLE V3")
            session = data / "workspaces/KEYSAMPLE.dtschema"
            # Input is language independent, including both kinds of KEY declaration.
            session.write_bytes(session.read_bytes() + b"\nKEY WSLOC ID PRIMARY\nKEY WSLOC NAME UNIQUE\n")
            fixture = session.read_bytes()
            fields = dict(line.split(" ", 1) for line in fixture.decode("utf8").splitlines()
                          if line.startswith(("FLAVOR ", "WSID ", "DBFROOT ", "IDXROOT ", "LMDBROOT ")))
            for i, locale in enumerate(LOCALES):
                with self.subTest(locale=locale):
                    def message(key):
                        return self.registry["texts"]["Workspace" + key, locale]["text"]

                    out = run(f"SET LANGUAGE TO {locale}\nWORKSPACE USAGE\nWORKSPACE NEW\n"
                              "WORKSPACE SWITCH Unavailable\nWORKSPACE SAVE Test V2 V3\n"
                              f"WORKSPACE LOAD ORIGINAL\nWORKSPACE SAVE SAMPLE{i}")
                    for key in ("Usage", "NewName", "DuplicateVersion"):
                        self.assertIn(message(key), out)
                        if locale != "en-US":
                            self.assertNotEqual(message(key), self.registry["defs"]["Workspace" + key]["text"])
                    self.assertIn(message("SwitchMissing").format(name="Unavailable"), out)
                    self.assertIn(message("Restored").format(count=1), out)
                    saved = (data / f"workspaces/SAMPLE{i}.dtschema").read_bytes()
                    # The carrier ID includes the save time.
                    self.assertEqual(re.sub(rb"(?m)^WSID .+$", b"WSID", saved),
                                     re.sub(rb"(?m)^WSID .+$", b"WSID", original))
                    restored = run(f"SET LANGUAGE TO {locale}\nWORKSPACE LOAD KEYSAMPLE\n"
                                   f"WORKSPACE SAVE LOCAL{i} MEMO V3")
                    for key, args in (
                        ("IdLine", {"id": fields["WSID"]}),
                        ("FlavorLine", {"flavor": fields["FLAVOR"]}),
                        ("DbfRootLine", {"root": fields["DBFROOT"]}),
                        ("IndexRootLine", {"root": fields["IDXROOT"]}),
                        ("LmdbRoot", {"root": fields["LMDBROOT"]}),
                        ("PrimaryKeyLine", {"table": "WSLOC", "field": "ID"}),
                        ("UniqueKeyLine", {"table": "WSLOC", "field": "NAME"}),
                    ):
                        self.assertIn(message(key).format(**args), restored, key)
                    pattern = re.escape(message("PayloadShaLine").format(hash="HASHVALUE"))
                    self.assertRegex(restored, pattern.replace("HASHVALUE", "[a-fA-F0-9]{64}"))
                    self.assertEqual(session.read_bytes(), fixture)



if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
