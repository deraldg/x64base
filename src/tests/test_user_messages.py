# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: USER message coverage, invitation syntax and isolated CLI output
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_user_messages.py --cli <dottalkpp.exe>
"""Check USER translations without signing in, sending mail or rotating secrets."""
import argparse
from collections import Counter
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

LOCALES = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
CLI = None
COMMANDS = """USER USAGE
USER STORE
USER LIST
USER ROLES
USER PERMS
USER WHOAMI
USER ORGS
USER REQUESTS
USER GRANTS
USER CAN nonexistent.permission
USER ORG
USER ORG BAD
USER SAVE unused
USER VERIFY unused
USER TOKEN
USER PASSWD
USER LOGIN
USER INVITE
USER CAN git.commit FOR missing.{permission}"""


def private_cli(binary, root):
    exe = root / binary.name
    for src in [binary, *binary.parent.glob("*.dll")]:
        shutil.copy2(src, root / src.name)
    data = root / "data"
    for slot in ("dbf", "workspaces", "indexes", "lmdb", "scripts", "tmp", "metadata"):
        (data / slot).mkdir(parents=True)
    env = dict(os.environ, TMP=str(root), TEMP=str(root), X64BASE_BBS_STATE=str(root / "bbs"),
               DOTTALKPP_DATA=str(data), DOTTALK_DATA=str(data))

    def run(commands):
        script = root / "test.dts"
        script.write_text(commands + "\n", encoding="ascii")
        return subprocess.run([exe, "--script", script], cwd=data, env=env, capture_output=True,
                              encoding="utf8", check=True, timeout=90).stdout
    return run


class UserMessages(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.registry = read_registry(ROOT)

    def msg(self, key, lang):
        return self.registry["texts"]["User" + key, lang]["text"]

    def test_catalog(self):
        source = (ROOT / "src/cli/cmd_user.cpp").read_text(encoding="utf8")
        keys = set(re.findall(r"MessageId::(User\w+)", source))
        defs = self.registry["defs"]
        self.assertEqual(keys, {key for key in defs if key.startswith("User")})
        self.assertGreaterEqual(len(keys), 114)
        for key in sorted(keys):
            english = defs[key]["text"]
            self.assertEqual(english, self.msg(key[4:], "en-US"))
            for lang in LOCALES:
                with self.subTest(key=key, lang=lang):
                    text = self.msg(key[4:], lang)
                    self.assertTrue(text.strip())
                    self.assertNotIn("\ufffd", text)
                    self.assertEqual(Counter(re.findall(r"{\w+}", english)),
                                     Counter(re.findall(r"{\w+}", text)))
                    self.assertEqual(english.endswith("\n"), text.endswith("\n"))

    def test_mail_language_follows_complete_invitation(self):
        for lang in LOCALES:
            with self.subTest(lang=lang):
                usage = self.msg("Usage", lang)
                invitation = usage.split("  USER INVITE ", 1)[1].split("  USER PREF ", 1)[0]
                lines = invitation.strip().splitlines()
                self.assertEqual(len(lines), 4)
                self.assertIn("72", lines[1])
                self.assertIn("USER LOGIN", lines[1])
                self.assertIn("BBS REMOTE SETUP", lines[2])
                self.assertTrue(lines[3].strip())

    def test_secret_and_invitation_templates(self):
        for lang in LOCALES:
            with self.subTest(lang=lang):
                self.assertIn("USER TOKEN <member.key> [SHOW]", self.msg("TokenUsage", lang))
                self.assertIn("USER LOGIN {member} {token}", self.msg("TokenShow", lang))
                self.assertIn("USER TOKEN {member}", self.msg("TokenSaveFailed", lang))
                for key in ("TokenSaved", "TokenSaveFailed", "TokenWriteFailed", "InviteSent"):
                    self.assertNotRegex(self.msg(key, lang), r"{(token|code|secret)}")
                remote = "".join(self.msg("Remote" + part, lang) for part in
                                 ("Intro", "Install", "Share", "Download", "Password", "Commands"))
                for command in ("BBS REMOTE SETUP {host} {member}", "Test-NetConnection {host} -Port {port}",
                                "BBS REMOTE LOGIN {host} {member}"):
                    self.assertIn(command, remote)

    def test_cli(self):
        if not CLI:
            self.skipTest("provide --cli for live checks")
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            run = private_cli(CLI, root)
            initial = run("SET LANGUAGE CHECK\nUSER STORE")
            self.assertIn("issues: 0", initial)
            self.assertIn(str(root / "data" / "metadata"), initial)
            for lang in LOCALES:
                with self.subTest(lang=lang):
                    output = run(f"SET LANGUAGE TO {lang}\n{COMMANDS}")
                    for key in ("Usage", "Pending", "VerifyPath", "TokenUsage", "PasswdUsage",
                                "LoginUsage", "InviteUsage", "OrgUsage"):
                        self.assertIn(self.msg(key, lang), output)
                    for key in ("Store", "Members", "Roles", "Permissions", "SavePath"):
                        self.assertIn(self.msg(key, lang).split("{")[0], output)
                    self.assertIn(self.msg("OrgUnknown", lang).format(command="BAD"), output)
                    self.assertIn(self.msg("UnknownPermission", lang).format(
                        permission="nonexistent.permission"), output)
                    self.assertIn(self.msg("UnknownMember", lang).format(
                        member="missing.{permission}"), output)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--cli", type=Path)
    args, rest = parser.parse_known_args()
    CLI = args.cli.resolve() if args.cli else None
    unittest.main(argv=[sys.argv[0], *rest])
