# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: SQLSEL localization and WORKSPACE translation review regressions
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_sqlsel_messages.py --cli <dottalkpp.exe>
"""Exercise the message catalog and SQLSEL with a private data root."""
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
NUMERIC_ERROR = {
    "en-US": "invalid numeric for field.",
    "es": "valor numérico no válido para el campo.",
    "fr": "valeur numérique incorrecte pour le champ.",
    "de": "ungültiger Zahlenwert für das Feld.",
    "it": "valore numerico non valido per il campo.",
    "pt-BR": "número inválido para o campo.",
    "nl": "ongeldig getal voor het veld.",
}
CLI = None


class SqlselMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def msg(self, key, lang):
        return self.registry["texts"][key, lang]["text"]

    def test_workspace_review(self):
        for lang in LOCALES:
            note = self.msg("WorkspaceIndexNotWritten", lang)
            self.assertEqual(note, note.rstrip("\n") + "\n")
        self.assertIn("exclus : {files}", self.msg("WorkspaceCatalogNote", "fr"))
        for lang in LOCALES[1:]:
            with self.subTest(lang=lang):
                usage = self.msg("WorkspaceOpenUsage", lang)
                self.assertIn("x64/v128", usage)
                self.assertIn("VFP/v32", usage)
                self.assertNotIn("WITH INDEXES", usage)
                for key in ("Adopted", "AdoptedChain", "AdoptHistory"):
                    self.assertIn("ADOPTED", self.msg("Workspace" + key, lang))
                for key in ("OpenAllocate", "NewAllocate", "DestroyFailed", "DeleteFailed"):
                    self.assertNotRegex(self.msg("Workspace" + key, lang), r"WORKSPACE [A-Z]+ :")
                for key in ("MiniSize", "WriteStats", "Hydrated", "HydratedMemo"):
                    self.assertNotRegex(self.msg("Workspace" + key, lang),
                                        r"\{(?:files|count)\} (?:archivos|fichiers|Dateien|file)\b")
        self.assertIn("wird nichts geschrieben", self.msg("WorkspaceNotes", "de"))
        self.assertIn("fehlgeschlagen", self.msg("WorkspaceBackend", "de"))
        self.assertIn("tabla declarada no está abierta", self.msg("WorkspaceWriteUsage", "es"))

    def test_recovery_advice(self):
        for lang, retry, discard, rollback in (
            ("en-US", "retries", "ROLLBACK", "transaction rolled back"),
            ("es", "reintentar", "descartarlo", "Transacción revertida"),
            ("fr", "réessayer", "l’annuler", "Transaction annulée"),
            ("de", "erneut versuchen", "verwerfen", "Transaktion zurückgesetzt"),
            ("it", "riprovare", "annullarla", "Transazione annullata"),
            ("pt-BR", "tenta", "ROLLBACK", "transação revertida"),
            ("nl", "probeert", "ROLLBACK", "transactie teruggedraaid"),
        ):
            with self.subTest(lang=lang):
                for key in ("HeldAutocommit", "TheFailedAutocommitIsHeldOpenFurther"):
                    text = self.msg("Sqlsel" + key, lang)
                    self.assertIn(retry, text.split("COMMIT", 1)[1].split("ROLLBACK")[0])
                    self.assertIn(discard, text[text.index("ROLLBACK"):])
                self.assertIn(rollback + " -- {arg1}", self.msg("SqlselTransactionRolledBack", lang))
                lines = self.msg("SqlselCommitRefusedALineInThisTransaction", lang).splitlines()
                self.assertEqual(len(lines), 2)
                self.assertTrue(lines[0].startswith("SQLSEL: COMMIT"))
                self.assertRegex(lines[1], r"^SQLSEL: .+ -- \{arg1\}$")

    def test_trace_and_literal_meanings(self):
        for lang, scalar, negative, order in (
            ("en-US", "scalar subquery", "no MIN", "FROM order"),
            ("es", "Subconsulta escalar", "No hay elementos MIN", "orden de FROM"),
            ("fr", "Sous-requête scalaire", "Aucun élément MIN", "ordre de FROM"),
            ("de", "Skalare Unterabfrage", "Kein MIN", "Reihenfolge von FROM"),
            ("it", "Sottoquery scalare", "Nessun elemento MIN", "ordine di FROM"),
            ("pt-BR", "subconsulta escalar", "nenhum elemento MIN", "ordem de FROM"),
            ("nl", "scalaire subquery", "geen MIN", "FROM-volgorde"),
        ):
            with self.subTest(lang=lang):
                self.assertIn("< 2000 ", self.msg("SqlselTableTooSmallToPartition2000Rows", lang))
                self.assertIn(negative, self.msg("SqlselNoMinOrMaxItem", lang))
                self.assertIn(order, self.msg("SqlselJoinOrderPlannedBy", lang))
                self.assertIn("({arg1})", self.msg("SqlselNotReadFromATag", lang))
                for key in ("IsABlobItIsWrittenFrom", "TheHexLiteralXIsABlob"):
                    self.assertIn("X'..'", self.msg("Sqlsel" + key, lang))
                for key, token in (("NullTheWhere", "NULL"), ("WrittenIntoThe", "{arg1}")):
                    text = self.msg("SqlselScalarSubqueryRunOnce" + key, lang)
                    for part in (scalar, token, "WHERE"):
                        self.assertIn(part, text)
        self.assertIn("type reçu", self.msg("SqlselRequiresANumericColumnGotType", "fr"))

    def test_numeric_field_validation(self):
        for lang in LOCALES:
            with self.subTest(lang=lang):
                self.assertEqual(self.msg("ReplaceMultiInvalidNumericForFieldText", lang),
                                 NUMERIC_ERROR[lang])

    def test_sqlsel_review_1682(self):
        for source in ("TheSource", "TheAggregateSource"):
            self.assertIn("nell’origine", self.msg("Sqlsel" + source, "it"))
        for lang, rows, statement, index in (
            ("es", "filas", "sentencia", "índice"),
            ("fr", "lignes", "instruction", "index"),
            ("de", "Zeilen", "Anweisung", "Index"),
            ("it", "righe", "istruzione", "indice"),
            ("pt-BR", "linhas", "instrução", "índice"),
            ("nl", "rijen", "opdracht", "index"),
        ):
            with self.subTest(lang=lang):
                for key in ("InSubqueryRunOnceValueSFiltered", "FilteredBeforeTheJoin"):
                    self.assertIn(rows, self.msg("Sqlsel" + key, lang))
                for key in ("ALineFailed", "CommitRefusedALineInThisTransaction"):
                    self.assertIn(statement, self.msg("Sqlsel" + key, lang))
                syntax = self.msg("SqlselCorrelatedAggregateSubqueryRequiresSelectAggregateFrom", lang)
                self.assertTrue(syntax.endswith("FROM ..."))
                for suffix in ("Key", "Key2", "Range", "Range2", "ReadFailed", "ReadFailed2"):
                    self.assertIn(index, self.msg("SqlselTag" + suffix, lang))
        for lang, plural in (("es", "evaluados"), ("fr", "évalués"), ("it", "valutati")):
            self.assertIn(plural, self.msg("SqlselDecidedRowByRow", lang))
        for key in ("CommitRefused2", "TheBlobValueIsBytesOverThe", "TagReadFailed"):
            self.assertIn(" : ", self.msg("Sqlsel" + key, "fr"))

    def test_registry(self):
        used = set()
        for file in ("cmd_sql_select.cpp", "sqlsel_statement.cpp"):
            source = (ROOT / "src/cli" / file).read_text(encoding="utf-8")
            used.update(re.findall(r"MessageId::(Sqlsel\w+)", source))
        self.assertIn("SqlselUsage", used)
        self.assertIn("SqlselUsageNotes", used)
        for key in sorted(used):
            default = self.registry["defs"][key]["text"]
            self.assertEqual(default, self.msg(key, "en-US"))
            for lang in LOCALES:
                with self.subTest(key=key, lang=lang):
                    text = self.msg(key, lang)
                    self.assertTrue(text.strip())
                    self.assertNotIn("▁", text)
                    self.assertNotRegex(text, r"�|paritÃ|cuero cabelludo|type leche|\b(Tisch|Bestellung|ordonnances)\b")
                    self.assertEqual(Counter(re.findall(r"{\w+}", text)),
                                     Counter(re.findall(r"{\w+}", default)))
                    self.assertEqual(text.endswith("\n"), default.endswith("\n"))

    def test_live(self):
        if not CLI:
            self.skipTest("pass --cli for runtime checks")
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            exe = root / CLI.name
            shutil.copy2(CLI, exe)
            for dll in CLI.parent.glob("*.dll"):
                shutil.copy2(dll, root / dll.name)
            data = root / "data"
            slots = ("dbf", "indexes", "workspaces", "lmdb", "scripts", "tmp")
            for slot in slots:
                (data / slot).mkdir(parents=True)

            def run(commands):
                script = root / "test.dts"
                script.write_text(commands + "\n", encoding="ascii")
                return subprocess.run([exe, "--script", script], cwd=data,
                                      capture_output=True, check=True, timeout=90,
                                      encoding="utf-8").stdout

            init = run("SET LANGUAGE CHECK")
            self.assertIn("issues: 0", init)
            for slot in slots:
                self.assertIn(str(data / slot), init)
            for i, lang in enumerate(LOCALES):
                with self.subTest(lang=lang):
                    output = run(f"SET LANGUAGE TO {lang}\nSQLSEL USAGE\n"
                                 f"CREATE X64 SQLT{i} (ID N(6), LABEL C(14))\n"
                                 f"SQLSEL SELECT ID FROM SQLT{i} WHERE ID = (SELECT MAX(ID) FROM SQLT{i})\n"
                                 "SQLSEL * FROM MISSING_TABLE\n"
                                 f"SQLSEL ID FROM SQLT{i} ORDER BY ID SIDEWAYS\n"
                                 f"SQLSEL DELETE FROM SQLT{i}\n"
                                 f"SQLSEL INSERT INTO SQLT{i} (ID, LABEL) VALUES (3,'Jane')\n"
                                 "GO TOP\nREPLACE ID WITH 'oops'\n"
                                 f"SQLSEL * FROM SQLT{i}\nSQLSEL COMMIT\n"
                                 f"SQLSEL SELECT ID FROM SQLT{i} WHERE ID = (SELECT MAX(ID) FROM SQLT{i})\n"
                                 "SET VERBOSE ON\n"
                                 f"SQLSEL INSERT INTO SQLT{i} (ID, LABEL) VALUES (3.5,'Rounded')\n"
                                 "SET MODE SQL\nBEGIN\n"
                                 f"INSERT INTO SQLT{i} (ID, LABEL) VALUES (77,'Unsaved')\n"
                                 f"INSERT INTO SQLT{i} (ID) VALUES ('oops')\nCOMMIT\n"
                                 f"SELECT * FROM SQLT{i} WHERE ID = 77")
                    for key, args in (("UsageNotes", {}), ("TableNotOpen", {"arg1": "MISSING_TABLE"}),
                                      ("OrderDirection", {"arg1": "SIDEWAYS"}),
                                      ("RowsSelected", {"arg1": 1}),
                                      ("ScalarSubqueryRunOnceNullTheWhere", {}),
                                      ("ScalarSubqueryRunOnceWrittenIntoThe", {"arg1": 3}),
                                      ("FractionalTruncation", {"arg1": "ID", "arg2": "0" + self.msg("SqlselDecimalPlaceS", lang)})):
                        template = self.msg("Sqlsel" + key, lang)
                        self.assertIn(template.format(**args), output)
                    self.assertIn(self.msg("SqlselUsage", lang).splitlines()[0], output)
                    self.assertIn("3 | Jane", output)
                    refusal = self.msg("SqlselCommitRefusedALineInThisTransaction", lang)
                    prefix, _, _ = refusal.partition("{arg1}")
                    before_commit, marker, after_commit = output.partition(prefix)
                    self.assertTrue(marker)
                    # Both the immediate INSERT error and COMMIT's first failure
                    # must name the field and end with exactly one period.
                    detail = "ID: " + NUMERIC_ERROR[lang] + "\n"
                    self.assertIn("REPLACE: " + NUMERIC_ERROR[lang] + "\n", before_commit)
                    self.assertIn(detail, before_commit)
                    self.assertTrue(after_commit.splitlines(keepends=True)[0].endswith(detail))
                    if lang != "en-US":
                        self.assertNotIn(NUMERIC_ERROR["en-US"], output)
                    self.assertIn(self.msg("SqlselRowsSelected", lang).format(arg1=0), after_commit)
                    self.assertNotIn("77 | Unsaved", after_commit)
                    self.assertNotRegex(output, r"\{arg\d+\}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
