# @dottalk.file v1
# subsystem: gui
# layer: test
# owns: WORKSPACE OPEN shell-to-GUI localization regression
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_gui_workspace_bridge.py --gui <async-smoke> --cli <dottalkpp> [--lmdb]
"""Both modes can attach CNX. Use --lmdb to also build and attach a CDX."""
import argparse
import csv
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/fullstack_docs"))
from message_inventory import read_registry

LANGS = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
BINARIES = None


def copy_binary(binary, directory):
    directory.mkdir(exist_ok=True)
    for src in (binary, *binary.parent.glob("*.dll")):
        shutil.copy2(src, directory / src.name)
    return directory / binary.name


class WorkspaceBridge(unittest.TestCase):
    def test_terminology(self):
        with (ROOT / "dottalkpp/data/messaging/gui_messages.csv").open(encoding="utf-8-sig") as f:
            rows = {row["enum"]: row for row in csv.DictReader(f)}
        for row in rows.values():
            self.assertNotIn("arbeitsumgebung", row["de"].lower())
            self.assertNotRegex(row["it"].lower(), "spazi[oi] di lavoro")
        for lang in LANGS:
            self.assertEqual(rows["SessionWorkspace"][lang].rstrip(": "), rows["Workspace"][lang])
        for key in ("SessionHelpArea", "SessionHelpSelect", "SessionNoSlot", "StatusAreaSelected"):
            self.assertIn("Bereich", rows[key]["de"])
            self.assertNotIn("Arbeitsbereich", rows[key]["de"])
        for lang, rule in zip(LANGS, ("must not", "no debe", "ne doit pas", "darf keine", "non deve", "não deve", "mag geen")):
            self.assertIn(rule, rows["SessionWidgets"][lang])
        self.assertIn("des couches basses vers les couches hautes", rows["SessionRuntimeAuthority"]["fr"])

    def test_live_bridge(self):
        if not BINARIES:
            self.skipTest("supply --gui and --cli for the live bridge")
        texts = read_registry(ROOT)["texts"]
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            data = root / "data"
            for slot in ("dbf/x64", "indexes/x64", "lmdb/x64", "dbf/x32", "indexes/x32",
                         "lmdb/x32", "workspaces", "scripts", "tmp"):
                (data / slot).mkdir(parents=True)
            for path in ("dbf/x64/STUDENTS.dbf", "indexes/x64/STUDENTS.cdx",
                         "dbf/x32/STUDENTS.dbf", "indexes/x32/STUDENTS.cnx"):
                shutil.copy2(ROOT / "dottalkpp/data" / path, data / path)
            gui = copy_binary(BINARIES.gui, root)
            cli = copy_binary(BINARIES.cli, root)
            env = dict(os.environ, TMP=tmp, TEMP=tmp, DOTTALK_GUI_LOCALE="en-US",
                       DOTTALKPP_DATA=str(data), DOTTALK_DATA=str(data), DOTTALKPP_GUI_BIN=tmp,
                       DOTTALKPP_GUI_CLI=str(cli), DOTTALKPP_EXE=str(cli))
            script = root / "bridge.dts"

            def run(*args):
                result = subprocess.run(args, cwd=root, env=env, stdout=subprocess.PIPE,
                                        stderr=subprocess.STDOUT, encoding="utf8", timeout=60)
                self.assertEqual(result.returncode, 0, result.stdout[-1800:])
                return result.stdout

            cases = [("x64", "CDX", "detached"), ("x32", "CNX", "attached")]
            if BINARIES.lmdb:
                cases.append(("x64", "CDX", "attached"))
            for slot, mode, status in cases:
                paths = (f"SET PATH DBF dbf/{slot}\nSET PATH INDEXES indexes/{slot}\n"
                         f"SET PATH LMDB lmdb/{slot}\n")
                if mode == "CDX" and status == "attached":
                    script.write_text(paths + "USE STUDENTS NOINDEX\nBUILDLMDB CLEAN YES\nCLOSE\n")
                    self.assertIn("BUILDLMDB: done OK=", run(cli, "--script", script))
                for lang in LANGS:
                    with self.subTest(lang=lang, mode=mode, status=status):
                        script.write_text(paths + f"SET LANGUAGE TO {lang}\nWORKSPACE OPEN DBF {mode}\n")
                        output = run(gui, "--workspace-bridge", script, status)
                        self.assertIn(texts["WorkspaceScan", lang]["text"].split("{")[0], output)
                        self.assertIn(texts["WorkspaceIndex" + status.title(), lang]["text"], output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--lmdb", action="store_true")
    for flag in ("gui", "cli"):
        parser.add_argument("--" + flag, type=Path)
    args, rest = parser.parse_known_args()
    if args.gui or args.cli:
        if not args.gui or not args.cli:
            parser.error("--gui and --cli must be supplied together")
        BINARIES = args
    unittest.main(argv=[sys.argv[0], *rest])
