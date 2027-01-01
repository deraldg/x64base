# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: MAINT and BBOX catalog, repository references and command dispatch
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_maint_messages.py --cli <dottalkpp.exe>
"""Check read-only MAINT and BBOX reports in an isolated CLI."""
import argparse
from collections import Counter
import csv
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
# The CSV seed of the message tables still holds the first five languages.
SEED_LANGS = LANGS[:5]
CLI = None
REPORTS = {
    "MaintStatusText": ("MAINT", "MAINT STATUS"),
    "MaintUsageText": ("MAINT USAGE", "MAINT HELP"),
    "MaintLanesText": ("MAINT LANES",),
    "MaintCookbookText": ("MAINT COOKBOOK", "MAINT COOKBOOK example"),
    "MaintBoundaryText": ("MAINT BOUNDARY", "MAINT BOUNDARIES"),
    "MaintBboxRelationText": ("MAINT BBOX", "MAINT BLACKBOX"),
    "MaintDocsText": ("MAINT DOCS", "MAINT DOCUMENTS", "MAINT DOCUMENTATION"),
    "MaintGuiText": ("MAINT GUI", "MAINT UI", "MAINT UIS"),
    "MaintAiStatusText": ("MAINT AI", "MAINT AI STATUS", "MAINT AIFRIENDLY",
                          "MAINT AI-FRIENDLY", "MAINT AI_FRIENDLY"),
    "MaintAiUsageText": ("MAINT AI USAGE", "MAINT AI HELP", "MAINT AI ?"),
    "MaintAiDashboardText": ("MAINT AI DASHBOARD",),
    "MaintAiAssimilateText": ("MAINT AI ASSIMILATE", "MAINT AI ASSIMILATION", "MAINT AI BOOK",
                              "MAINT AI PORTAL", "MAINT AI ONBOARD", "MAINT AI ONBOARDING"),
    "MaintAiIntakeText": ("MAINT AI INTAKE", "MAINT AI QUEUE"),
    "MaintAiGatesText": ("MAINT AI GATES",),
    "MaintAiVisibilityText": ("MAINT AI VISIBILITY", "MAINT AI VISIBLE"),
    "MaintContractsStatusText": ("MAINT CONTRACTS", "MAINT CONTRACT", "MAINT CONTRACTS STATUS"),
    "MaintContractsUsageText": ("MAINT CONTRACTS USAGE", "MAINT CONTRACTS HELP", "MAINT CONTRACTS ?"),
    "MaintContractsScanText": ("MAINT CONTRACTS SCAN",),
    "MaintContractsRegistryText": ("MAINT CONTRACTS REGISTRY",),
    "MaintContractsIntakeText": ("MAINT CONTRACTS INTAKE",),
    "MaintContractsDriftText": ("MAINT CONTRACTS DRIFT",),
    "MaintContractsGatesText": ("MAINT CONTRACTS GATES",),
    "BBoxUsageText": ("BBOX USAGE",),
    "BBoxModelText": ("BBOX MODEL",),
    "BBoxLanesText": ("BBOX LANES",),
    "BBoxCommentsLaneText": ("BBOX COMMENTS",),
    "BBoxHelpLaneText": ("BBOX HELP", "BBOX HELPDATA", "BBOX CMDHELP", "BBOX DOTREF"),
    "BBoxManualgenLaneText": ("BBOX MANUALGEN", "BBOX MANUAL"),
    "BBoxDatadictLaneText": ("BBOX DATADICT", "BBOX DDICT", "BBOX DATA DICTIONARY"),
    "BBoxMessagingLaneText": ("BBOX MESSAGING", "BBOX MSG"),
    "BBoxMaintLaneText": ("BBOX MAINT", "BBOX MAINTENANCE"),
    "BBoxContractsLaneText": ("BBOX CONTRACTS", "BBOX CONTRACT"),
}
ERRORS = {
    "MAINT": ("MaintUnknownTopic", None),
    "MAINT AI": ("MaintAiUnknownTopic", "MaintAiUsageText"),
    "MAINT CONTRACTS": ("MaintContractsUnknownTopic", "MaintContractsUsageText"),
    "BBOX": ("BBoxUnknownTopic", "BBoxUsageText"),
}


class MaintMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)
        source = (ROOT / "src/cli/cmd_maint.cpp").read_text(encoding="utf8")
        cls.paths = dict(re.findall(r'\{"(\w+)", "([^"]+)"\},', source))

    def msg(self, key, lang):
        return self.registry["texts"][key, lang]["text"]

    def rendered(self, key, lang):
        return self.msg(key, lang).format(**self.paths) if key.startswith("MaintAi") else self.msg(key, lang)

    def test_catalog(self):
        expected = set(REPORTS) | {key for key, _ in ERRORS.values()}
        actual = set()
        for cmd in ("maint", "bbox"):
            source = (ROOT / f"src/cli/cmd_{cmd}.cpp").read_text(encoding="utf8")
            actual.update(re.findall(r"MessageId::(\w+)", source))
            self.assertNotRegex(source, r'print_info\(|print_line\("[^"]')
        self.assertEqual(actual, expected)
        for key in sorted(expected):
            default = self.registry["defs"][key]["text"]
            self.assertEqual(default, self.msg(key, "en-US"))
            self.assertEqual(len({self.msg(key, lang) for lang in LANGS}), len(LANGS), key)
            for lang in LANGS:
                with self.subTest(key=key, lang=lang):
                    text = self.msg(key, lang)
                    self.assertTrue(text.strip())
                    self.assertFalse(text.endswith("\n"))
                    self.assertNotIn("\ufffd", text)
                    tokens = r"{\w+}|<locale>|(?:tools|docs|labtalk|dottalkpp)[/\\][\w./\\-]+"
                    self.assertEqual(Counter(re.findall(tokens, default)), Counter(re.findall(tokens, text)))

    def test_repository_references(self):
        # exists() alone accepts mismatched case on Windows. Git tracks files,
        # so include parent directories for references such as docs/ai-friendly.
        tracked = subprocess.check_output(
            ["git", "ls-files", "-z", "--", "docs", "tools", "labtalk", "dottalkpp",
             self.paths["readme"], self.paths["portal"]], cwd=ROOT
        ).decode("utf-8", errors="surrogateescape").split("\0")
        paths = set(tracked)
        for name in tracked:
            while "/" in name:
                name = name.rsplit("/", 1)[0]
                paths.add(name)
        for lang in LANGS:
            for key in REPORTS:
                for path in re.findall(r"(?:tools|docs|labtalk|dottalkpp)[/\\][\w./\\-]+|AI_(?:README|PORTAL)\.md",
                                       self.rendered(key, lang)):
                    self.assertTrue(path in paths and (ROOT / path).exists(), (key, lang, path))
            self.assertIn("  BBOX CONTRACTS\n", self.msg("BBoxUsageText", lang))
            self.assertIn("CONTRACTS", self.msg("BBoxLanesText", lang))
            self.assertIn("MAINT STATUS", self.msg("BBoxMaintLaneText", lang))
            startup = self.rendered("MaintAiAssimilateText", lang)
            names = [self.paths[key] for key in ("readme", "seed", "laws", "snapshot")]
            positions = [startup.index(name) for name in names]
            self.assertEqual(positions, sorted(positions))
            for key in ("MaintContractsScanText", "MaintContractsDriftText"):
                self.assertIn("python tools/contracts/contract_scan.py --summary", self.msg(key, lang))

    def test_review_wording(self):
        for key in ("BBoxManualgenLaneText", "BBoxContractsLaneText", "MaintAiIntakeText"):
            self.assertIn("Prüfwarteschlange", self.msg(key, "de"))
        for key in ("BBoxContractsLaneText", "MaintUsageText", "MaintStatusText",
                    "MaintAiUsageText", "MaintContractsUsageText", "MaintContractsStatusText"):
            self.assertIn("leitfaden (nur anzeige)", self.msg(key, "de").lower())
        self.assertIn("evidencias que faltan", self.msg("MaintAiDashboardText", "es"))

    def test_import_texts(self):
        directory = ROOT / "dottalkpp/data/scripts/messaging"
        with (directory / "SYSTEM_MESSAGES_IMPORT_v1.csv").open(encoding="utf-8-sig") as f:
            ids = {r["ENUMNAME"]: r["MSGID"] for r in csv.DictReader(f)
                   if r["ENUMNAME"].startswith(("Maint", "BBox"))}
        self.assertEqual(ids["MaintBoundaryText"], "32")
        self.assertEqual(ids["BBoxMessagingLaneText"], "31")
        seen = set()
        with (directory / "SYSTEM_MESSAGE_TEXT_IMPORT_v1.csv").open(encoding="utf-8-sig") as f:
            for row in csv.DictReader(f):
                key, lang = row["ENUMNAME"], row["LOCALE"]
                if key not in ids:
                    continue
                self.assertNotIn((key, lang), seen)
                seen.add((key, lang))
                symbol = self.registry["defs"][key]["symbol"]
                self.assertEqual(row["MSGID"], ids[key])
                self.assertEqual(row["SYMBOL"], symbol)
                self.assertEqual(row["MSGLOCALE"], ids[key].zfill(10) + "|" + lang)
                self.assertEqual(row["SYMBOLLOC"], symbol + "|" + lang)
                self.assertEqual(row["TEXT"], self.msg(key, lang))
                self.assertEqual(row["TXTHASH"], hashlib.sha256(row["TEXT"].encode()).hexdigest())
        self.assertEqual(seen, {(key, lang) for key in ids for lang in SEED_LANGS})

    def test_cli(self):
        if not CLI:
            self.skipTest("provide --cli for live checks")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for src in (CLI, *CLI.parent.glob("*.dll")):
                shutil.copy2(src, root / src.name)
            data = root / "data"
            for slot in ("dbf", "indexes", "lmdb", "workspaces", "scripts", "tmp", "metadata"):
                (data / slot).mkdir(parents=True)
            env = dict(os.environ, TMP=tmp, TEMP=tmp, DOTTALKPP_DATA=str(data), DOTTALK_DATA=str(data),
                       X64BASE_BBS_STATE=str(root / "bbs"))
            for lang in LANGS:
                cases = {cmd: self.rendered(key, lang) for key, commands in REPORTS.items() for cmd in commands}
                cases["BBOX"] = self.msg("BBoxModelText", lang) + "\n\n" + self.msg("BBoxLanesText", lang)
                for cmd, (key, usage) in ERRORS.items():
                    topic = "MixedCase" if cmd == "MAINT" else "MIXEDCASE"
                    text = cmd.split()[0] + ": " + self.msg(key, lang).format(topic=topic)
                    cases[cmd + " MixedCase"] = text + ("\n" + self.msg(usage, lang) if usage else "")
                script = root / "reports.dts"
                script.write_text(f"SET LANGUAGE CHECK\nSET LANGUAGE TO {lang}\n" +
                                  "\n".join(cases) + "\n", encoding="ascii")
                result = subprocess.run([root / CLI.name, "--script", script], cwd=data, env=env,
                                        capture_output=True, encoding="utf8", timeout=90, check=True)
                self.assertIn("issues: 0", result.stdout)
                reports = result.stdout.split("\n. ")[-len(cases)-1:-1]
                self.assertEqual(len(reports), len(cases))
                for (cmd, expected), actual in zip(cases.items(), reports):
                    with self.subTest(lang=lang, command=cmd):
                        self.assertEqual(actual, expected)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
