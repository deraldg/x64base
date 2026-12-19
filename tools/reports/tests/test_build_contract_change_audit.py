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

    def test_batched_show_matches_git_show(self):
        """Git.show() reads through one cat-file process and returns the text the
        old one-process-per-file `git show` returned, CRLF and non-UTF-8 included."""
        raw = b"a\r\nb\rc\n\xff end\n"
        (self.root / "src" / "cli" / "crlf.cpp").write_bytes(raw)
        self.git("-c", "core.autocrlf=false", "add", "-A")
        self.commit("crlf", days_ago=0)
        g = cca.Git(self.root)
        try:
            for path in ("src/cli/crlf.cpp", "src/cli/cmd_foo.cpp", "include/dotref.hpp"):
                old = subprocess.run(["git", "-C", str(self.root), "show", "HEAD:" + path],
                                     capture_output=True, text=True, encoding="utf-8",
                                     errors="replace").stdout
                self.assertEqual(g.show("HEAD", path), old, path)
            self.assertIsNone(g.show("HEAD", "src/cli/no_such_file.cpp"))
            self.assertIsNone(g.show("HEAD", "src"))  # a tree is not a file
            self.assertIsNone(g.show("", "src/cli/cmd_foo.cpp"))
            # Still answering after a miss: the batch stream stayed in step.
            self.assertIn("cmd_FOO", g.show("HEAD", "src/cli/cmd_foo.cpp"))
        finally:
            g.close()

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

    def test_scripts_are_report_only(self):
        # AIF-181 slice 3: a script in the window is graded in its own section,
        # REVIEW at worst, and never enters counts (summary line, exit code).
        before, _ = self.run_audit()
        (self.root / "src/cli/cmd_uncommitted.cpp").unlink()  # commit() adds -A
        self.write("tools/x/no_banner.py", "print(1)\n")
        self.write("tools/x/banner.py",
                   "# @dottalk.file v1\n# layer: tool\n# owner: member.derald\n"
                   "# status: candidate\nprint(1)\n")
        self.commit("scripts", days_ago=1)
        r, by = self.run_audit()
        self.assertEqual(r["counts"], before["counts"])
        self.assertNotIn("tools/x/no_banner.py", by)
        sv = {f["path"]: f["verdict"] for f in r["scripts"]}
        self.assertEqual(sv["tools/x/no_banner.py"], "REVIEW")
        self.assertEqual(sv["tools/x/banner.py"], "OK")
        self.assertEqual(r["script_counts"], {"REVIEW": 1, "OK": 1})
        self.assertIn("## Scripts (AIF-181, report-only)", cca.render_md(r))

    def test_keyword_drift_ignores_moved_lines(self):
        body = ['if (tok == "ALL") x();', 'y();']
        moved = ['y();', 'if (tok == "ALL") x();']
        self.assertEqual(cca.keyword_drift(body, moved, ""), ([], []))
        self.assertEqual(cca.keyword_drift(body, ['y();'], "// usage: FOO ALL"),
                         ([], ["ALL"]))


if __name__ == "__main__":
    unittest.main()


class NotifyTest(unittest.TestCase):
    """Notifications are best effort: they report, they never raise, and they
    never change the audit's exit code. Nothing here touches the network."""

    def setUp(self):
        import report_notify as rn
        self.rn = rn
        self.tmp = Path(tempfile.mkdtemp(prefix="cca_notify_"))
        subprocess.run(["git", "init", "-q", str(self.tmp)], check=True)
        subprocess.run(["git", "-C", str(self.tmp), "config", "user.email", "owner@example.invalid"],
                       check=True)

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def test_email_sends_to_git_config_address(self):
        sent = {}

        class FakeSMTP:
            def __init__(self, host, port, timeout):
                sent["host"] = (host, port)
            def __enter__(self): return self
            def __exit__(self, *a): return False
            def starttls(self, context): sent["tls"] = True
            def login(self, user, pw): sent["login"] = (user, pw)
            def send_message(self, msg): sent["to"] = msg["To"]; sent["subject"] = msg["Subject"]

        orig, orig_u = self.rn.gmail_app_password, self.rn.gmail_user
        self.rn.gmail_app_password = lambda: "abcdabcdabcdabcd"
        self.rn.gmail_user = lambda: None
        try:
            out = self.rn.send_email(self.tmp, "S", "B", smtp_factory=FakeSMTP)
            self.assertEqual(sent["to"], "owner@example.invalid")
            self.rn.gmail_user = lambda: "owner.gmail@example.invalid"
            out = self.rn.send_email(self.tmp, "S", "B", smtp_factory=FakeSMTP)
        finally:
            self.rn.gmail_app_password, self.rn.gmail_user = orig, orig_u
        self.assertIn("Credential Manager account", out)
        self.assertEqual(sent["to"], "owner.gmail@example.invalid")
        self.assertEqual(sent["login"][0], "owner.gmail@example.invalid")
        self.assertEqual(sent["host"], ("smtp.gmail.com", 587))
        self.assertTrue(sent["tls"])

    def test_email_failure_is_returned_not_raised(self):
        class Broken:
            def __init__(self, *a, **k): raise OSError("network down")
        orig = self.rn.gmail_app_password
        self.rn.gmail_app_password = lambda: "x"
        try:
            out = self.rn.send_email(self.tmp, "S", "B", smtp_factory=Broken)
        finally:
            self.rn.gmail_app_password = orig
        self.assertTrue(out.startswith("email: FAILED"))

    def test_email_without_password_skips(self):
        orig = self.rn.gmail_app_password
        self.rn.gmail_app_password = lambda: None
        try:
            self.assertIn("SKIPPED", self.rn.send_email(self.tmp, "S", "B"))
        finally:
            self.rn.gmail_app_password = orig

    def test_bbs_failure_is_returned_not_raised(self):
        os.environ["X64BASE_BBS_STATE"] = str(self.tmp)
        try:
            (self.tmp / "tokens").mkdir()
            (self.tmp / "tokens" / "member.svc.t.token").write_text("tok")

            class Refused:
                def __init__(self, *a, **k): pass
                def post(self, s, b): raise PermissionError("AUTH refused")

            class Ok:
                def __init__(self, member, token, board): self.args = (member, token, board)
                def post(self, s, b): return 42

            self.assertTrue(self.rn.post_bbs("member.svc.t", "board.worklog", "S", "B",
                                             client_factory=Refused).startswith("bbs: FAILED"))
            self.assertIn("#42", self.rn.post_bbs("member.svc.t", "board.worklog", "S", "B",
                                                  client_factory=Ok))
            self.assertIn("SKIPPED", self.rn.post_bbs("member.svc.none", "board.worklog", "S", "B"))
        finally:
            del os.environ["X64BASE_BBS_STATE"]

    def test_notifier_crash_does_not_change_exit_code(self):
        import argparse
        a = argparse.Namespace(notify_bbs=True, notify_email=False, notify_dry_run=False,
                               bbs_member="m", bbs_board="b")
        # prov=None with counts present makes _notify raise; notify() must contain it.
        out = cca.notify(a, self.tmp, "2026-01-01", {"FAIL": 0, "LIKELY_STALE": 0,
                                                     "REVIEW": 0, "OK": 1}, 0, None, None, None)
        self.assertTrue(out[0].startswith("notify: FAILED"))
