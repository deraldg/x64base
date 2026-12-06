# @dottalk.file v1
# subsystem: selfdoc
# layer: test
# owns: unit tests for tools/selfdoc/contract_surface.py (scanned set and banner reader)
# project: project.x64base.runtime
# lane: AIF-181
# owner: member.derald
# status: candidate
# entry: python -m unittest tools.selfdoc.tests.test_contract_surface
from __future__ import annotations

import importlib.util
import unittest
from pathlib import Path


SCRIPT = Path(__file__).resolve().parents[1] / "contract_surface.py"
SPEC = importlib.util.spec_from_file_location("contract_surface", SCRIPT)
MOD = importlib.util.module_from_spec(SPEC)
assert SPEC.loader
SPEC.loader.exec_module(MOD)

FIELDS = (
    "@dottalk.file v1\n"
    "{c} subsystem: bindings\n"
    "{c} layer: harness\n"
    "{c} owns: something\n"
    "{c} project: project.x64base.odbc\n"
    "{c} lane: AIF-177\n"
    "{c} owner: member.derald\n"
    "{c} status: experimental\n"
)


def banner(leader: str, prefix: str = "") -> str:
    return prefix + leader + " " + FIELDS.format(c=leader) + "code follows\n"


class BannerReaderTests(unittest.TestCase):
    def test_every_leader_reads_the_same_fields(self) -> None:
        for leader in ("//", "#", ";", "REM", "::"):
            with self.subTest(leader=leader):
                got = MOD.banner_fields(banner(leader))
                self.assertIsNotNone(got)
                self.assertEqual(got["project"], "project.x64base.odbc")
                self.assertEqual(got["layer"], "harness")
                self.assertEqual(got["status"], "experimental")

    def test_banner_after_shebang(self) -> None:
        got = MOD.banner_fields(banner("#", "#!/usr/bin/env python3\n"))
        self.assertEqual(got["lane"], "AIF-177")

    def test_script_only_fields(self) -> None:
        text = banner("#").replace(
            "code follows\n",
            "# entry: python tools/x.py --summary\n# invoked_by: task:DotTalkWeeklyContractAudit\n",
        )
        got = MOD.banner_fields(text)
        self.assertEqual(got["entry"], "python tools/x.py --summary")
        self.assertEqual(got["invoked_by"], "task:DotTalkWeeklyContractAudit")

    def test_a_mention_is_not_a_banner(self) -> None:
        text = "# This script predates the @dottalk.file v1 banner backfill.\nprint(1)\n"
        self.assertIsNone(MOD.banner_fields(text))

    def test_fields_stop_at_first_non_field_line(self) -> None:
        text = "# @dottalk.file v1\n# layer: gate\nimport os\n# owner: not-this\n"
        self.assertEqual(MOD.banner_fields(text), {"layer": "gate"})

    def test_banner_beyond_the_head_is_not_read(self) -> None:
        text = "x = 1\n" * (MOD.HEAD_LINES + 1) + banner("#")
        self.assertFalse(MOD.has_banner(text))


class SurfaceTests(unittest.TestCase):
    def test_cpp_source_set_is_unchanged(self) -> None:
        # Measured 2026-12-05: these are the values every scanner used before
        # AIF-181 moved them here. A change is a coverage change, not a refactor.
        self.assertEqual(MOD.CPP_SOURCE_ROOTS, ("src", "include", "bindings"))
        self.assertEqual(MOD.CPP_AUDIT_ROOTS, ("src", "include", "gui", "bindings"))
        self.assertTrue(MOD.is_cpp_source("bindings/odbc/src/driver.cpp"))
        self.assertFalse(MOD.is_cpp_source("gui/x.cpp"))
        self.assertTrue(MOD.is_cpp_source("gui/x.cpp", MOD.CPP_AUDIT_ROOTS))
        self.assertFalse(MOD.is_cpp_source("tools/odbc_inspect/fixture_gen.py"))

    def test_scripts_never_enter_the_cpp_source_set(self) -> None:
        for rel in ("src/x.py", "bindings/odbc/CMakeLists.txt", "include/a.ps1"):
            with self.subTest(rel=rel):
                self.assertFalse(MOD.is_cpp_source(rel))

    def test_script_surface(self) -> None:
        yes = (
            "build.ps1",
            "bindings/odbc/CMakeLists.txt",
            "bindings/odbc/src/driver.def",
            "tools/odbc_inspect/Run-OdbcInspection.cmd",
            "tools/odbc_inspect/OdbcProbe.cs",
            "tools/odbc_inspect/probes.psd1",
        )
        no = (
            "tools/messaging/append_messaging_savepoint.py",
            "tools/odbc_inspect/reports/ODBC_INSPECTION_20261205-190344.md",
            "tmp/x.py",
            "build/src/x.py",
            "build-wsl/y.sh",
            "bindings/odbc/vcpkg.json",
            "src/cli/cmd_use.cpp",
        )
        for rel in yes:
            with self.subTest(rel=rel):
                self.assertTrue(MOD.is_script_surface(rel))
        for rel in no:
            with self.subTest(rel=rel):
                self.assertFalse(MOD.is_script_surface(rel))


if __name__ == "__main__":
    unittest.main()
