"""Regression checks for the public-download build of the assembled manual.

Two defects found 2026-12-07 when the rebuilt manual was staged for the site:
relative links into the repository tree (dead once the manual is downloaded),
and workstation paths plus a retired host that the site's public-content guard
refuses. Links become GitHub URLs pinned to the build commit; --public redacts
the paths in the rendered output only.
"""

from __future__ import annotations

import sys
import tempfile
import unittest
from pathlib import Path


MANUALGEN_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(MANUALGEN_ROOT))

import assemble_manual as am  # noqa: E402


COMMIT = "0123456789abcdef0123456789abcdef01234567"
BLOB = "https://github.com/deraldg/x64base/blob/" + COMMIT + "/"
TREE = "https://github.com/deraldg/x64base/tree/" + COMMIT + "/"


class RepoLinkTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        (self.root / "docs" / "manuals" / "user").mkdir(parents=True)
        (self.root / "src" / "cli").mkdir(parents=True)
        self.source = self.root / "docs" / "manuals" / "user" / "page.md"
        self.tracked = frozenset({
            "docs/manuals/user/page.md",
            "docs/manuals/user/other.md",
            "src/cli/cmd_x.cpp",
        })

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def rebase(self, text: str, output_dir=None) -> str:
        return am.rebase_source_links(text, str(self.source), output_dir,
                                      commit=COMMIT, tracked=self.tracked, root=str(self.root))

    def test_tracked_file_becomes_pinned_blob_url(self) -> None:
        self.assertEqual(self.rebase("see [other](other.md)"),
                         "see [other](" + BLOB + "docs/manuals/user/other.md)")
        self.assertEqual(self.rebase("[c](../../../src/cli/cmd_x.cpp#L10)"),
                         "[c](" + BLOB + "src/cli/cmd_x.cpp#L10)")

    def test_directory_of_tracked_files_becomes_tree_url(self) -> None:
        self.assertEqual(self.rebase("[cli](../../../src/cli/)"),
                         "[cli](" + TREE + "src/cli)")

    def test_anchors_and_absolute_urls_are_untouched(self) -> None:
        for text in ("[a](#getting-started)", "[w](https://x64base.com/)",
                     "[m](mailto:a@b.c)", "[r](/docs/x)"):
            with self.subTest(text=text):
                self.assertEqual(self.rebase(text), text)

    def test_untracked_target_keeps_relative_behaviour(self) -> None:
        self.assertEqual(self.rebase("[n](nothere.md)"), "[n](nothere.md)")

    def test_escaping_target_is_not_linked_to_github(self) -> None:
        self.assertEqual(self.rebase("[x](../../../../outside.md)"), "[x](../../../../outside.md)")

    def test_fenced_code_is_left_alone(self) -> None:
        text = "```text\n[other](other.md)\n```\n[other](other.md)\n"
        out = self.rebase(text)
        self.assertIn("```text\n[other](other.md)\n```", out)
        self.assertTrue(out.endswith("[other](" + BLOB + "docs/manuals/user/other.md)\n"))

    def test_no_commit_means_no_github_url(self) -> None:
        out = am.rebase_source_links("[other](other.md)", str(self.source), None,
                                     commit=None, tracked=self.tracked, root=str(self.root))
        self.assertEqual(out, "[other](other.md)")


class TableCellTests(unittest.TestCase):
    def test_placeholders_survive_the_render(self) -> None:
        self.assertEqual(am.table_cell("remove <length> chars | at <start>"),
                         "remove &lt;length&gt; chars \\| at &lt;start&gt;")


class PublicRedactionTests(unittest.TestCase):
    def redact(self, doc: str):
        return am.redact_public(doc)

    def test_workstation_paths_in_code(self) -> None:
        doc = ("```powershell\n"
               "cd D:\\code\\ccode\n"
               "git config --global --add safe.directory E:/ccode\n"
               "Set-ItemProperty $k -Name DATABASE -Value 'd:\\code\\ccode\\dottalkpp\\data\\DBF'\n"
               "```\n")
        out, reps = self.redact(doc)
        self.assertIn("cd <repo>\n", out)
        self.assertIn("safe.directory <card>/ccode\n", out)
        self.assertIn("'<repo>\\dottalkpp\\data\\DBF'", out)
        self.assertEqual(len(reps), 3)

    def test_inline_code_keeps_angle_brackets_prose_escapes_them(self) -> None:
        out, _ = self.redact("Never type `D:\\code\\ccode` into it; D:\\code\\ccode is mine.\n")
        self.assertEqual(out, "Never type `<repo>` into it; &lt;repo&gt; is mine.\n")

    def test_dev_root_and_user_profile(self) -> None:
        out, _ = self.redact("`D:/dev/gptbase` and `C:\\Users\\someone\\x` and `D:\\dev\\coop\\a`\n")
        self.assertEqual(out, "`<dev>/gptbase` and `<USERPROFILE>\\x` and `<dev>\\coop\\a`\n")

    def test_code_root_staging_root_and_drive_root(self) -> None:
        doc = ("`D:\\code\\bbs_smoke.ps1` and `D:\\code\\_bbsd_logs\\bbsd.log`\n"
               "`git -C C:\\x64base ls-files` but not C:\\x64base-site\n"
               "```powershell\n"
               "cd E:\\; git clone https://github.com/deraldg/x64base.git ccode; cd E:\\ccode\n"
               "```\n")
        out, _ = self.redact(doc)
        self.assertIn("`<code-root>\\bbs_smoke.ps1` and `<code-root>\\_bbsd_logs\\bbsd.log`", out)
        self.assertIn("`git -C <staging> ls-files`", out)
        self.assertIn("cd <drive>\\; git clone https://github.com/deraldg/x64base.git ccode; "
                      "cd <card>\\ccode", out)

    def test_program_data_literal_path(self) -> None:
        doc = ("```sql\n"
               "  @provstr=N'DRIVER={x64base ODBC};DATABASE=C:\\ProgramData\\x64base\\odbc\\sample;';\n"
               "```\n"
               "Its DLL is at `%ProgramData%\\x64base\\odbc\\x64base_odbc.dll`.\n")
        out, reps = self.redact(doc)
        self.assertIn("DATABASE=<ProgramData>\\x64base\\odbc\\sample;", out)
        self.assertIn("`%ProgramData%\\x64base\\odbc\\x64base_odbc.dll`", out)
        self.assertEqual([r["rules"] for r in reps], [["program-data"]])

    def test_program_files_literal_path(self) -> None:
        # 2026-12-10: the ODBC harness chapter names 64-bit pwsh by full path.
        doc = ("Run in PowerShell 7 (`C:\\Program Files\\PowerShell\\7\\pwsh.exe`):\n"
               "```powershell\n"
               "& 'C:\\Program Files\\PowerShell\\7\\pwsh.exe' -NoProfile -File x.ps1\n"
               "& 'C:\\Program Files (x86)\\Tool\\t.exe'\n"
               "```\n")
        out, reps = self.redact(doc)
        self.assertIn("(`<ProgramFiles>\\PowerShell\\7\\pwsh.exe`)", out)
        self.assertIn("& '<ProgramFiles>\\PowerShell\\7\\pwsh.exe' -NoProfile", out)
        self.assertIn("& '<ProgramFiles(x86)>\\Tool\\t.exe'", out)
        self.assertEqual(len(reps), 3)

    def test_table_br_joined_outside_code(self) -> None:
        # The site guard refuses any HTML-like token in a Markdown table row.
        doc = ("| a | nolmdb: 7/7 pass<br>lmdb: 7/7 pass<br/>probes: `x<br>y` |\n"
               "Prose keeps <br> outside tables.\n"
               "```\n| code | a<br>b |\n```\n")
        out, reps = self.redact(doc)
        self.assertIn("| a | nolmdb: 7/7 pass; lmdb: 7/7 pass; probes: `x<br>y` |\n", out)
        self.assertIn("Prose keeps <br> outside tables.\n", out)
        self.assertIn("| code | a<br>b |\n", out)
        self.assertEqual([r["rules"] for r in reps], [["table-br"]])

    def test_retired_host(self) -> None:
        out, reps = self.redact("Domains such as `dottalk.com` and `derald.com` belong there.\n")
        self.assertNotIn("derald.com", out)
        self.assertEqual(reps[0]["rules"], ["retired-host"])

    def test_similar_names_are_not_redacted(self) -> None:
        doc = "x64base.com, https://github.com/deraldg/x64base, `D:\\codex\\x`, member.derald\n"
        out, reps = self.redact(doc)
        self.assertEqual(out, doc)
        self.assertEqual(reps, [])

    def test_replacements_record_region_source_and_line(self) -> None:
        doc = ("<!-- MAN:BEGIN id=user-x gen=authored src=docs/manuals/user/x.md -->\n"
               "intro\n"
               "`D:\\code\\ccode`\n"
               "<!-- MAN:END id=user-x -->\n")
        _, reps = self.redact(doc)
        self.assertEqual(len(reps), 1)
        rep = reps[0]
        self.assertEqual((rep["region"], rep["source"], rep["line"]),
                         ("user-x", "docs/manuals/user/x.md", 3))
        self.assertEqual((rep["before"], rep["after"]), ("`D:\\code\\ccode`", "`<repo>`"))


class FrontmatterCountTests(unittest.TestCase):
    """The title table once showed the accepted baseline's 183 on a 191-page
    build under one unlabelled row (2026-12-09). Both counts are labelled."""

    def test_build_count_and_baseline_count_are_separate_rows(self) -> None:
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        cmd_dir = Path(tmp.name) / "command_reference_v1" / "commands"
        cmd_dir.mkdir(parents=True)
        for name in ("append", "browse", "vdisk"):
            (cmd_dir / (name + ".md")).write_text("# x\n", encoding="utf-8")
        old = am.PUB_ROOT
        am.PUB_ROOT = tmp.name
        self.addCleanup(setattr, am, "PUB_ROOT", old)
        ctx = {"accepted": {"command_reference_pages": 2}, "machine": {},
               "manifest": {"manual_id": "m"}, "commit": "abc", "build_utc": "t"}
        out = am.gen_frontmatter_title(ctx)
        self.assertIn("| Command-reference pages (this build) | 3 |", out)
        self.assertIn("| Command-reference pages (accepted baseline) | 2 |", out)
        self.assertNotIn("| Command-reference pages | ", out)


if __name__ == "__main__":
    unittest.main()
