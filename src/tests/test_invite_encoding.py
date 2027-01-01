# @dottalk.file v1
# subsystem: cli
# layer: test
# owns: Offline USER INVITE SMTP subject, body and language regressions
# project: project.x64base.runtime
# owner: member.derald
# status: candidate
# entry: python src/tests/test_invite_encoding.py
"""Round-trip localized invitations through the real probe with SMTP replaced in memory."""
import argparse
from email import policy
from email.parser import BytesParser
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools/fullstack_docs"))
from message_inventory import read_registry

LANGS = ("en-US", "es", "fr", "de", "it", "pt-BR", "nl")
DRIVER = None

# This script is also a DOTTALK_SMTP_PROBE stand-in for the native transport
# fixture. Capture the serialized message so header encoding is tested too.
STUB = """\
from email import policy
import os
from pathlib import Path
import runpy
import sys
from unittest.mock import patch

os.environ.update(SMTP_USER="fixture@example.invalid", SMTP_PASS="fixture",
                  SMTP_HOST="localhost", SMTP_PORT="1")
with patch("socket.create_connection", side_effect=AssertionError("offline only")), \\
     patch("smtplib.SMTP") as smtp:
    probe = runpy.run_path(sys.argv[0] + ".probe")
    if probe["main"]() != 0:
        raise SystemExit(1)
    send = smtp.return_value.__enter__.return_value.send_message
    send.assert_called_once()
    Path("mail.eml").write_bytes(send.call_args.args[0].as_bytes(policy=policy.SMTP))
"""


class InviteEncoding(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.texts = read_registry(ROOT)["texts"]

    def message(self, key, lang):
        return self.texts["User" + key, lang]["text"]

    def test_sender_locale_and_handoff(self):
        for lang, hint in zip(LANGS, ("sender", "remitente", "expéditeur", "Absenders", "mittente", "remetente", "afzender")):
            for key in ("Usage", "InviteUsage"):
                self.assertIn(hint, self.message(key, lang))
            self.assertNotRegex(self.message("InviteFailed", lang),
                                "by hand|personalmente|en main propre|persönlich|di persona")
        self.assertIn("código indicado arriba", self.message("RemotePassword", "es"))
        self.assertIn("{command} : {detail}", self.message("Result", "fr"))

    def test_invite_mail(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            stub = root / "record.py"
            stub.write_text(STUB, encoding="utf-8")
            (root / "record.py.probe").write_bytes((ROOT / "tools/notify/smtp_probe.py").read_bytes())
            env = dict(os.environ, PYTHONIOENCODING="cp1252", PYTHONUTF8="0", TMP=tmp, TEMP=tmp,
                       DOTTALK_SMTP_PYTHON=sys.executable, DOTTALK_SMTP_PROBE=stub.name,
                       SMTP_PASS="", SMTP_USER="", SMTP_HOST="localhost", SMTP_PORT="1")
            values = dict(member="member.example", hours=24, host="example.invalid",
                          port=1234, code="TEST-ONLY")
            for lang in LANGS:
                subject = self.message("InviteSubject", lang).format(**values)
                for remote in (False, True):
                    with self.subTest(lang=lang, remote=remote):
                        steps = ["Remote" + name for name in
                                 ("Intro", "Install", "Share", "Download", "Password", "Commands", "Bugs")]
                        keys = ["InviteBody", *(steps if remote else ["LocalSteps"]), "InviteExpired"]
                        body = "".join(self.message(key, lang).format(**values) for key in keys)
                        mail = root / "mail.eml"
                        mail.unlink(missing_ok=True)
                        if DRIVER:
                            # Optional native, offline test driver stages body.txt and
                            # passes the UTF-8 subject from subject.txt to the stub.
                            (root / "subject.txt").write_bytes(subject.encode())
                            (root / "body.txt").write_bytes(body.encode())
                            args, payload = [DRIVER], None
                        else:
                            args, payload = [sys.executable, stub, "--send", subject], body.encode()
                        result = subprocess.run(args, input=payload, cwd=root, env=env,
                                                capture_output=True, timeout=30)
                        self.assertEqual(result.returncode, 0, result.stderr)
                        parsed = BytesParser(policy=policy.default).parsebytes(mail.read_bytes())
                        self.assertEqual(str(parsed["Subject"]), subject)
                        self.assertEqual(parsed.get_content().replace("\r\n", "\n"), body)
                        self.assertFalse(list(root.glob("dottalk_smtp_body_*.txt")))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--driver", type=Path)
    args, rest = parser.parse_known_args()
    DRIVER = args.driver.resolve() if args.driver else None
    unittest.main(argv=[sys.argv[0], *rest])
