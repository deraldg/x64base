# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: SET compiled message coverage and live locale switching
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_set_messages.py --cli <dottalkpp.exe> --index-mode LMDB
"""Check SET translations without relying on an installed message DBF."""
import argparse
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

LOCALES = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
RESERVED = ("ru", "uk", "ja", "zh-CN", "zh-TW", "ko")
CLI = None
INDEX_MODE = None


class SetMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CLI:
            return
        # A working directory alone does not isolate the runtime. It also
        # searches for a data directory relative to its executable.
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        directory = Path(temp.name)
        cls.data = directory / "data"
        (cls.data / "dbf").mkdir(parents=True)
        (cls.data / "indexes").mkdir()
        cls.exe = directory / CLI.name
        shutil.copy2(CLI, cls.exe)
        for dll in CLI.parent.glob("*.dll"):
            shutil.copy2(dll, directory / dll.name)
        script = directory / "init.dts"
        script.write_text("SET LANGUAGE CHECK\nSET USAGE\n", encoding="ascii")
        init = subprocess.run([cls.exe, "--script", script], cwd=directory,
                              capture_output=True, timeout=90, check=True).stdout.decode("utf-8")
        for slot in ("DBF", "INDEXES"):
            match = re.search(rf"(?m)^\s*{slot}\s*:\s*(.+)$", init)
            if not match or Path(match[1].strip()).resolve() != cls.data.resolve() / slot.lower():
                raise RuntimeError(f"{slot} is outside the isolated SET fixture")
        cls.index_mode = INDEX_MODE or ("LMDB" if "  SET LMDB <args...>" in init else "LEGACY")

    def test_explicit_translations(self):
        registry = read_registry(ROOT)
        ids = set()
        cli = ROOT / "src/cli"
        for path in [*cli.glob("cmd_set*.cpp"), cli / "memory_budget.cpp"]:
            source = path.read_text(encoding="utf-8")
            ids.update(re.findall(r"\bMessageId::(\w+)", source))
        self.assertIn("SetModeInvalid", ids)
        self.assertIn("SetMemorySummary", ids)
        self.assertTrue({"SetOrderCnxFallback", "SetIndexNullableRefusal",
                         "SetPathBoundSeparate", "SetUniqueMissingField"} <= ids)
        for key in sorted(ids):
            with self.subTest(key=key):
                expected = registry["defs"][key]["text"]
                for locale in LOCALES:
                    template = registry["texts"][key, locale]["text"]
                    self.assertTrue(template.strip(), (key, locale))
                    # The bilingual proof line deliberately repeats {mode}.
                    self.assertEqual(set(re.findall(r"{\w+}", template)),
                                     set(re.findall(r"{\w+}", expected)), (key, locale))

    def test_language_lists(self):
        registry = read_registry(ROOT)
        source = (ROOT / "src/help/helpdata_messages.cpp").read_text(encoding="utf-8")
        body = source.split("reserved_locales()\n{", 1)[1].split("return", 1)[0]
        self.assertEqual(tuple(re.findall(r'"([\w-]+)"', body)), RESERVED)
        prefs = (ROOT / "src/cli/user_prefs.cpp").read_text(encoding="utf-8")
        self.assertIn(f'"{", ".join(LOCALES)} (or reserved: {", ".join(RESERVED)})"', prefs)
        finished = {locale for _key, locale in registry["texts"]} - set(RESERVED)
        self.assertEqual(finished, set(LOCALES))
        for locale in LOCALES:
            lines = registry["texts"]["SetLanguageStatusText", locale]["text"].splitlines()
            self.assertTrue(lines[1].endswith(": " + ", ".join(LOCALES)), lines[1])
            self.assertTrue(lines[2].endswith(": " + ", ".join(RESERVED)), lines[2])
            self.assertIn("<" + "|".join(LOCALES) + "|DEFAULT>", lines[3])

    def test_reserved_languages(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        texts = read_registry(ROOT)["texts"]
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "reserved.dts"
            for locale in (*RESERVED, *LOCALES):
                with self.subTest(locale=locale):
                    script.write_text(f"SET LANGUAGE TO {locale}\nSET LANGUAGE\nSET INDEX TO x\n",
                                      encoding="ascii")
                    output = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                            capture_output=True, timeout=90, check=True).stdout.decode("utf-8")
                    shown = "en-US" if locale in RESERVED else locale
                    notice = texts["SetLanguageReservedText", shown]["text"].format(locale=locale)
                    self.assertEqual(notice in output, locale in RESERVED, output)
                    status = texts["SetLanguageStatusText", shown]["text"].splitlines()[0]
                    self.assertIn(status.format(locale=locale), output)
                    self.assertIn(texts["SetIndexNoTableOpenText", shown]["text"], output)

    def test_usage_build_guards(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        baseline = None
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "options.dts"
            for locale in LOCALES:
                script.write_text(f"SET LANGUAGE TO {locale}\nSET USAGE\n", encoding="ascii")
                output = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                        capture_output=True, timeout=90, check=True).stdout.decode("utf-8")
                syntax = [s.strip() for s in output.splitlines() if s.startswith("  SET")]
                self.assertIn("SET USAGE", syntax)
                if baseline is None:
                    baseline = syntax
                self.assertEqual(syntax, baseline, locale)
                for option in ("CDX", "LMDB"):
                    self.assertEqual(any(s.startswith(f"SET {option} ") for s in syntax),
                                     self.index_mode == "LMDB", (locale, option))

    def test_old_index_refusals(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        with tempfile.TemporaryDirectory() as directory:
            indexes = self.data / "indexes"
            for name, field, width in (("OLDT", b"STAMP", 8), ("OLDN", b"NOTE", 6)):
                header = b"2INX" + struct.pack("<HHH", 2, width, len(field)) + field + struct.pack("<I", 0)
                (indexes / (name + ".inx")).write_bytes(header)
            script = Path(directory) / "old.dts"
            commands = ["CREATE VFP TSTAMP (ID N(4,0), STAMP T, NOTE C(6) NULL)", "USE TSTAMP"]
            for locale in LOCALES:
                commands.extend([f"SET LANGUAGE TO {locale}", "SET INDEX TO OLDT.inx", "SET INDEX TO OLDN.inx"])
            script.write_text("\n".join(commands) + "\nCLOSE\n", encoding="ascii")
            text = subprocess.run([self.exe, "--script", script], cwd=directory,
                                  capture_output=True, timeout=90, check=True).stdout.decode("utf-8")
            for filename, field in (("OLDT.inx", "STAMP"), ("OLDN.inx", "NOTE")):
                refusals = [line for line in text.splitlines() if filename in line and field in line
                            and "REINDEX" in line and "INDEX ON" in line]
                self.assertEqual(len(refusals), len(LOCALES), text)
                self.assertEqual(len(set(refusals)), len(LOCALES))

    def test_set_family(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        labels = {
            "en-US": ("Usage:", "no table open", "no such field", "no such workspace"),
            "es": ("Uso:", "ninguna tabla abierta", "no existe el campo", "no existe el espacio"),
            "fr": ("Utilisation :", "aucune table ouverte", "champ ABSENT introuvable", "espace de travail introuvable"),
            "de": ("Verwendung:", "Keine Tabelle", "Feld ABSENT nicht gefunden", "Arbeitsbereich nicht gefunden"),
            "it": ("Uso:", "nessuna tabella aperta", "campo ABSENT inesistente", "spazio di lavoro inesistente"),
            "pt-BR": ("Uso:", "nenhuma tabela aberta", "campo ABSENT não existe", "não existe o espaço"),
            "nl": ("Gebruik:", "geen tabel geopend", "veld ABSENT bestaat niet", "werkruimte bestaat niet"),
        }
        options = ["INDEX", "ORDER", "UNIQUE", "RELATION", "FILTER", "CNX", "CASE", "NEAR"]
        if self.index_mode == "LMDB":
            options.extend(["CDX", "LMDB"])
        commands = [f"SET {option} USAGE" for option in options]
        commands.extend(["SET INDEX TO missing.cdx", "SET ORDER TAG", "SET UNIQUE FIELD ABSENT PRIMARY",
                         "SETPATH DBF TO . IN MISSING_83198"])
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "family.dts"
            for locale, (title, table, field, workspace) in labels.items():
                with self.subTest(locale=locale):
                    script.write_text("\n".join([f"SET LOCALE TO {locale}", *commands]) + "\n",
                                      encoding="ascii")
                    result = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                            capture_output=True, timeout=90, check=True)
                    output = result.stdout.decode("utf-8").replace("\r", "")
                    for option in options:
                        self.assertIn(f"{title}\n  SET {option}", output)
                    for marker in (table, field, workspace, "MISSING_83198"):
                        self.assertIn(marker, output)
                    self.assertNotRegex(output, r"\{(?:workspace|field|slot|path)\}")

    def test_path_usage_and_help_slot(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "path_usage.dts"
            commands = [f"{name} {suffix}" for name in ("SETPATH", "SET PATH")
                        for suffix in ("USAGE", "?", "HELP")]
            script.write_text("\n".join(commands + ["SETPATH HELP TO ."]) + "\n", encoding="ascii")
            result = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                    capture_output=True, timeout=90, check=True)
        output = result.stdout.decode("utf-8").replace("\r", "")
        self.assertEqual(output.count("Usage:\n  SETPATH\n"), len(commands), output)
        self.assertNotIn("unknown slot:", output)
        self.assertIn("SETPATH: HELP = ", output)

    def test_compiled_emit(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "emit.dts"
            script.write_text("SET LANGUAGE TO fr\nSET LANGUAGE CHECK\n"
                              "SET MESSAGE EMIT HELP_HINT_COMMAND LOCALE de ARG command SET\n",
                              encoding="ascii")
            result = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                    capture_output=True, timeout=90, check=True)
        output = result.stdout.decode("utf-8")
        self.assertIn("Tapez HELP {command}", output)
        self.assertIn("Geben Sie HELP SET", output)
        self.assertIn("problèmes : 0", output)

    def test_language_switch(self):
        if not CLI:
            self.skipTest("pass --cli to run the live command checks")
        checks = (
            ("en-US", "session only", "invalid severity", "reporting only", "Usage:"),
            ("es", "solo esta sesión", "gravedad no válida", "solo informativo", "Uso:"),
            ("fr", "session en cours uniquement", "niveau de gravité", "à titre indicatif", "Utilisation :"),
            ("de", "nur für diese Sitzung", "Ungültiger Schweregrad", "nur zur Information", "Verwendung:"),
            ("it", "solo per questa sessione", "gravità non valida", "solo informativo", "Uso:"),
            ("pt-BR", "somente nesta sessão", "gravidade inválida", "somente informativo", "Uso:"),
            ("nl", "alleen deze sessie", "ongeldige ernst", "alleen ter informatie", "Gebruik:"),
        )
        commands = []
        for locale, *_ in checks:
            commands.extend([f"SET LANGUAGE TO {locale}", "SET MODE", "SET VERBOSE BAD",
                             "SET ERRORSTOP BAD", "SET MEMORY STATUS", "SET MESSAGE PROOF CHECK"])
        commands.extend(["SET LOCALE TO DEFAULT", "SET MODE"])
        with tempfile.TemporaryDirectory() as directory:
            script = Path(directory) / "set_messages.dts"
            script.write_text("\n".join(commands) + "\n", encoding="ascii")
            result = subprocess.run([self.exe, "--script", str(script)], cwd=directory,
                                    env=dict(os.environ, DOTTALK_MEMORY_MB="bad"),
                                    capture_output=True, timeout=90)
        output = result.stdout.decode("utf-8", errors="replace")
        self.assertEqual(result.returncode, 0, result.stderr)
        pos = 0
        for locale, mode, severity, memory, usage in checks:
            for marker in (mode, usage + " SET VERBOSE", severity, memory,
                           "DOTTALK_MEMORY_MB", "Message routing proof mode:"):
                index = output.find(marker, pos)
                self.assertGreaterEqual(index, 0, (locale, marker, output[pos:pos+500]))
                pos = index + len(marker)
        self.assertIn("session only", output[pos:])
        self.assertNotRegex(output, r"\{(?:mode|budget|level|source|value|ram)\}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    parser.add_argument("--index-mode", choices=("LEGACY", "LMDB"), default=None)
    args = parser.parse_args()
    INDEX_MODE = args.index_mode
    if args.cli:
        CLI = args.cli.resolve()
    unittest.main(argv=[sys.argv[0]])
