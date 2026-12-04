"""Tests for build_contract_change_audit.py against a throwaway git repo.

Pins the four verdict paths that matter and the one read rule:
  - a keyword added in code that the untouched usage contract never mentions
    is LIKELY_STALE;
  - a file with no @dottalk.file header, and a command not in dotref.hpp, FAIL;
  - code and contract changed together is OK;
  - a registry row citing a missing path is reported;
  - UNCOMMITTED work is never read (the working tree is not the audit's input).
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "reports"))
import build_contract_change_audit as cca  # noqa: E402

HEADER = """// @dottalk.file v1
// subsystem: cli
// layer: command
// owns: test
// project: project.x64base.runtime
// lane: AIF-000
// owner: member.derald
// status: supported

"""


def usage(cmd, extra=""):
    return ("// @dottalk.usage v1\n// owner: DOT|%s\n// command: %s\n"
            "// status: supported\n// summary:\n//   Test command.%s\n//\n\n"
            % (cmd, cmd, extra))


BODY = 'int cmd_%s() {\n  if (tok == "ALL") return 1;\n  return 0;\n}\n'


class ContractChangeAuditTest(unittest.TestCase):
    def setUp(self):
        self.root = Path(tempfile.mkdtemp(prefix="cca_test_"))
        self.git("init", "-q", "-b", "development")
        self.git("config", "user.email", "t@example.invalid")
        self.git("config", "user.name", "t")
        self.write("include/dotref.hpp",
                   '// @dottalk.file v1\n// owner: x\n// status: s\n\n'
                   'X r[] = {\n  {"FOO", "T", "t", true},\n  {"BAR", "T", "t", true},\n};\n')
        self.write("src/cli/cmd_foo.cpp", HEADER + usage("FOO") + BODY % "FOO")
        self.write("src/cli/cmd_bar.cpp", HEADER + usage("BAR") + BODY % "BAR")
        self.write("docs/contracts/CONTRACT_REGISTRY_V1.md",
                   "| Contract | Kind | Evidence | Owner | Source |\n| --- | --- | --- | --- | --- |\n"
                   "| Gone | k | e | o | `docs/contracts/GONE_V1.md`; `src/cli/cmd_gone.cpp` |\n")
        self.commit("baseline", days_ago=30)

        # In-window changes.
        self.write("src/cli/cmd_foo.cpp", HEADER + usage("FOO") +
                   (BODY % "FOO").replace('return 0;', 'if (tok == "NOFOLLOW") return 2;\n  return 0;'))
        self.write("src/cli/cmd_bar.cpp", HEADER + usage("BAR", " Adds NOFOLLOW.") +
                   (BODY % "BAR").replace('return 0;', 'if (tok == "NOFOLLOW") return 2;\n  return 0;'))
        self.write("src/cli/helper_nohdr.cpp", "int helper() { return 0; }\n")
        self.write("src/cli/cmd_baz.cpp", HEADER + usage("BAZ") + BODY % "BAZ")
        self.commit("in window", days_ago=1)

        # Uncommitted: must be invisible.
        self.write("src/cli/cmd_uncommitted.cpp", "int nothing() { return 0; }\n")

    def tearDown(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def git(self, *args, env=None):
        subprocess.run(["git", "-C", str(self.root), *args], check=True,
                       capture_output=True, env=env)

    def write(self, rel, text):
        p = self.root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding="utf-8", newline="\n")

    def commit(self, msg, days_ago):
        import datetime as dt
        when = (dt.datetime.now() - dt.timedelta(days=days_ago)).strftime("%Y-%m-%dT%H:%M:%S")
        env = dict(os.environ, GIT_AUTHOR_DATE=when, GIT_COMMITTER_DATE=when)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", msg, env=env)

    def run_audit(self):
        r = cca.audit(self.root, "development", 7, 20, None, with_drift=False)
        return r, {f["path"]: f for f in r["files"]}

    def test_verdicts(self):
        r, by = self.run_audit()
        self.assertEqual(by["src/cli/cmd_foo.cpp"]["verdict"], "LIKELY_STALE")
        self.assertIn("NOFOLLOW", " ".join(m for _, m in by["src/cli/cmd_foo.cpp"]["findings"]))
        self.assertEqual(by["src/cli/cmd_bar.cpp"]["verdict"], "OK")
        self.assertEqual(by["src/cli/helper_nohdr.cpp"]["verdict"], "FAIL")
        baz = " ".join(m for _, m in by["src/cli/cmd_baz.cpp"]["findings"])
        self.assertEqual(by["src/cli/cmd_baz.cpp"]["verdict"], "FAIL")
        self.assertIn("BAZ", baz)

    def test_registry_missing_path(self):
        r, _ = self.run_audit()
        missing = {p for _, p in r["registry_missing"]}
        self.assertIn("src/cli/cmd_gone.cpp", missing)

    def test_uncommitted_is_not_read(self):
        _, by = self.run_audit()
        self.assertNotIn("src/cli/cmd_uncommitted.cpp", by)

    def test_report_is_ascii(self):
        r, _ = self.run_audit()
        cca.render_md(r).encode("ascii")

    def test_keyword_drift_ignores_moved_lines(self):
        body = ['if (tok == "ALL") x();', 'y();']
        moved = ['y();', 'if (tok == "ALL") x();']
        self.assertEqual(cca.keyword_drift(body, moved, ""), ([], []))
        self.assertEqual(cca.keyword_drift(body, ['y();'], "// usage: FOO ALL"),
                         ([], ["ALL"]))


if __name__ == "__main__":
    unittest.main()
