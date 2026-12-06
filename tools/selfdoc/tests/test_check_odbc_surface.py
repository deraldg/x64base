# @dottalk.file v1
# subsystem: selfdoc
# layer: test
# owns: unit tests for tools/selfdoc/check_odbc_surface.py
# project: project.x64base.odbc
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python -m unittest tools.selfdoc.tests.test_check_odbc_surface
from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "check_odbc_surface.py"
SPEC = importlib.util.spec_from_file_location("check_odbc_surface", SCRIPT)
MOD = importlib.util.module_from_spec(SPEC)
assert SPEC.loader
SPEC.loader.exec_module(MOD)

DRIVER = """
bool supported(SQLUSMALLINT id) {
    switch (id) {
    case SQL_API_SQLALLOCHANDLE: case SQL_API_SQLCOLATTRIBUTE: case SQL_API_SQLFETCH:
        return true;
    default: return false;
    }
}
#define X64_ODBC_API SQLRETURN SQL_API
X64_ODBC_API SQLAllocHandle(SQLSMALLINT t) { return 0; }
X64_ODBC_API SQLColAttributeW(SQLHSTMT s) { return 0; }
X64_ODBC_API SQLExtraThing(SQLHSTMT s) { return 0; }
"""


def tree(root: Path, exports: str, contract: str, probe: str) -> None:
    files = {
        MOD.DEF: "LIBRARY x\nEXPORTS\n" + exports,
        MOD.DRIVER: DRIVER,
        MOD.CONTRACT: contract,
        MOD.PROBE: probe,
    }
    for rel, text in files.items():
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8")


class SurfaceCheckTests(unittest.TestCase):
    def run_on(self, exports, contract="", probe=""):
        with tempfile.TemporaryDirectory() as d:
            tree(Path(d), exports, contract, probe)
            return MOD.measure(Path(d))

    def test_unicode_suffix_is_stripped(self) -> None:
        self.assertEqual(MOD.base("SQLColAttributeW"), "SQLColAttribute")
        self.assertEqual(MOD.base("SQLGetDiagRecW"), "SQLGetDiagRec")
        self.assertEqual(MOD.base("SQLFetch"), "SQLFetch")
        self.assertEqual(MOD.api_id("SQLColAttributeW"), "SQLCOLATTRIBUTE")

    def test_all_sources_agree_is_ok(self) -> None:
        res = self.run_on(
            "    SQLAllocHandle\n    SQLColAttributeW\n",
            contract="SQLAllocHandle and SQLColAttribute are provided.",
            probe="[DllImport(DM)] static extern short SQLAllocHandle(short t);\n"
                  "[DllImport(DM)] static extern short SQLColAttributeW(IntPtr s);\n",
        )
        verdicts = {r["function"]: r["verdict"] for r in res["functions"]}
        self.assertEqual(verdicts, {"SQLAllocHandle": "OK", "SQLColAttributeW": "OK"})

    def test_advertised_but_not_exported_fails(self) -> None:
        res = self.run_on("    SQLAllocHandle\n    SQLColAttributeW\n")
        fails = [f["finding"] for f in res["surface_findings"] if f["verdict"] == "FAIL"]
        self.assertTrue(any("SQL_API_SQLFETCH" in f for f in fails))

    def test_exported_but_not_defined_fails(self) -> None:
        res = self.run_on("    SQLAllocHandle\n    SQLColAttributeW\n    SQLFetch\n")
        row = next(r for r in res["functions"] if r["function"] == "SQLFetch")
        self.assertEqual(row["verdict"], "FAIL")

    def test_defined_but_not_exported_is_review(self) -> None:
        res = self.run_on("    SQLAllocHandle\n    SQLColAttributeW\n")
        self.assertTrue(any("SQLExtraThing" in f["finding"] and f["verdict"] == "REVIEW"
                            for f in res["surface_findings"]))

    def test_def_comments_are_ignored(self) -> None:
        self.assertEqual(MOD.exports("; header\nEXPORTS\n  SQLFetch ; trailing\n  SQLA=SQLB\n"),
                         ["SQLFetch", "SQLA"])


if __name__ == "__main__":
    unittest.main()
