"""Tests for the AI-orthogonality gate.

Every case states which behaviour it pins. The gate has three directions
(forward, reverse, structure) and an allowlist, and each one was falsified
here before the gate was wired in: a planted violation goes red, the same text
in a comment stays green.

Run from tools/staging:  python -m unittest test_check_ai_orthogonality
"""

import io
import unittest

import check_ai_orthogonality as gate


def _run(files, tracked=None, allow=""):
    tracked = sorted(tracked if tracked is not None else files)
    out, err = io.StringIO(), io.StringIO()
    rc = gate.evaluate(files, tracked, gate.parse_allowlist(allow), out=out, err=err)
    return rc, out.getvalue() + err.getvalue()


class ForwardTests(unittest.TestCase):
    def test_product_string_naming_ai_portal_blocks(self):
        rc, text = _run({"src/cli/x.cpp": 'auto p = "labtalk/ai_portal/seed.md";\n'})
        self.assertEqual(rc, 2)
        self.assertIn("FORWARD: src/cli/x.cpp:1", text)

    def test_cpp_comment_citation_is_not_a_dependency(self):
        src = ("// see docs/ai-friendly/R_RULING_REGISTER_V1.md\n"
               "/* and labtalk/ai_portal/X.md */ int x = 1;\n")
        self.assertEqual(_run({"include/a.hpp": src})[0], 0)

    def test_comment_marker_inside_a_string_does_not_hide_code(self):
        src = 'const char* u = "http://x"; const char* p = "AI_PORTAL.md";\n'
        self.assertEqual(_run({"src/a.cpp": src})[0], 2)

    def test_python_docstring_is_stripped_but_code_string_is_not(self):
        doc = '"""Mentions labtalk/ai_portal/check.py."""\nX = 1\n'
        self.assertEqual(_run({"gui/uidef/a.py": doc})[0], 0)
        code = 'STAGE = ["docs/agents/CURRENT_TARGET.md"]\n'
        self.assertEqual(_run({"gui/uidef/a.py": code})[0], 2)

    def test_cmake_reference_blocks_and_cmake_comment_does_not(self):
        self.assertEqual(_run({"CMakeLists.txt": "# tools/memory/x.py\n"})[0], 0)
        self.assertEqual(
            _run({"CMakeLists.txt": 'add_custom_target(m COMMAND py tools/memory/promote.py)\n'})[0], 2)

    def test_build_entry_script_is_product_side(self):
        ps = "& $py12 labtalk\\ai_portal\\recall.py onboard\n"
        self.assertEqual(_run({"build.ps1": ps})[0], 2)

    def test_files_outside_product_scope_are_ignored(self):
        self.assertEqual(_run({"docs/maintenance/x.md": "labtalk/ai_portal\n"})[0], 0)

    def test_labtalk_process_records_are_not_xaibase(self):
        """Owner ruling 2026-12-03: claims, runs and proofs are LabTalk."""
        code = 'P = ["labtalk/registries/projects.yaml", "coordination/aif/AIF-1.claim"]\n'
        self.assertEqual(_run({"gui/uidef/m.py": code})[0], 0)

    def test_case_and_separator_variants_still_match(self):
        self.assertEqual(_run({"src/a.cpp": 'p("docs\\\\AI-Friendly\\\\Q.md");\n'})[0], 2)


class AllowlistTests(unittest.TestCase):
    SRC = {"src/cli/m.cpp": 'print("AI_PORTAL.md");\n'}

    def test_allowlisted_pair_passes(self):
        rc, _ = _run(self.SRC, allow="src/cli/m.cpp :: front-door :: display\n")
        self.assertEqual(rc, 0)

    def test_new_root_in_allowlisted_file_still_blocks(self):
        src = {"src/cli/m.cpp": 'print("AI_PORTAL.md"); print("tools/memory/x");\n'}
        rc, text = _run(src, allow="src/cli/m.cpp :: front-door :: display\n")
        self.assertEqual(rc, 2)
        self.assertIn("[tools/memory/]", text)

    def test_stale_allowlist_line_is_advisory(self):
        rc, text = _run({"src/a.cpp": "int x;\n"},
                        allow="src/cli/m.cpp :: front-door :: gone\n")
        self.assertEqual(rc, 3)
        self.assertIn("FIXED", text)


class ReverseTests(unittest.TestCase):
    def test_ai_cli_in_a_build_script_blocks(self):
        rc, text = _run({"build.ps1": "claude -p 'fix the build'\n"})
        self.assertEqual(rc, 2)
        self.assertIn("REVERSE: build.ps1:1", text)

    def test_provider_key_in_the_gate_blocks(self):
        src = 'import os\nk = os.environ["OPENAI_API_KEY"]\n'
        self.assertEqual(_run({"tools/staging/prepush_gate.py": src})[0], 2)

    def test_hosted_endpoint_in_cmake_blocks(self):
        src = 'file(DOWNLOAD https://api.anthropic.com/v1/x out)\n'
        self.assertEqual(_run({"cmake/x.cmake": src})[0], 2)

    def test_member_key_and_comment_mentions_are_fine(self):
        src = ("# Run by claude or codex sessions alike.\n"
               "Param([string]$Member = 'member.ai.claude.cowork')\n")
        self.assertEqual(_run({"AIFgen.ps1": src})[0], 0)

    def test_product_source_may_offer_optional_local_ai(self):
        """BBS CHAT -> local Ollama is an optional feature, outside REVERSE."""
        src = 'http_post_local("127.0.0.1", 11434, "/api/generate");\n'
        self.assertEqual(_run({"src/bbs/bbs_server.cpp": src})[0], 0)


class StructureTests(unittest.TestCase):
    DRAFT = "src/AIPortal/sessions/s/probe.cpp"
    EXCL = 'set(_EXCLUDE_DIRS\n  "${CMAKE_CURRENT_SOURCE_DIR}/AIPortal"\n)\n'

    def test_aiportal_cpp_with_exclusion_passes(self):
        files = {self.DRAFT: "int main(){}\n", "src/CMakeLists.txt": self.EXCL}
        self.assertEqual(_run(files)[0], 0)

    def test_aiportal_cpp_without_exclusion_blocks(self):
        files = {self.DRAFT: "int main(){}\n", "src/CMakeLists.txt": "set(_EXCLUDE_DIRS)\n"}
        rc, text = _run(files)
        self.assertEqual(rc, 2)
        self.assertIn("STRUCTURE", text)

    def test_commented_out_exclusion_does_not_count(self):
        files = {self.DRAFT: "int main(){}\n",
                 "src/CMakeLists.txt": '# "${CMAKE_CURRENT_SOURCE_DIR}/AIPortal"\n'}
        self.assertEqual(_run(files)[0], 2)

    def test_aiportal_itself_is_not_scanned_forward(self):
        files = {"src/AIPortal/notes.py": 'X = "labtalk/ai_portal/a.md"\n'}
        self.assertEqual(_run(files)[0], 0)


class StripperTests(unittest.TestCase):
    def test_strippers_keep_line_count(self):
        c = "a\n/* x\ny */\nb // z\n"
        self.assertEqual(gate.strip_c_comments(c).count("\n"), c.count("\n"))
        p = 'def f():\n    """doc\n    more"""\n    return "s"  # c\n'
        self.assertEqual(gate.strip_python_comments(p).count("\n"), p.count("\n"))
        ps = "<# a\nb #>\n$x = 1 # c\n"
        self.assertEqual(gate.strip_hash_comments(ps, "a.ps1").count("\n"), ps.count("\n"))

    def test_powershell_hash_inside_quotes_is_kept(self):
        line = "$u = 'docs/agents/#frag'\n"
        self.assertIn("docs/agents", gate.strip_hash_comments(line, "a.ps1"))


if __name__ == "__main__":
    unittest.main()
