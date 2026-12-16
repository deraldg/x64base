"""Offline unit tests for the LTI tool state (AIF-194 L1). No Moodle needed.

Run by file path, not with `python -m unittest labtalk/...`: the repo-root
labtalk/ folder would shadow src/labtalk.

    python labtalk/lti/tests/test_lti_state.py -v
"""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[3] / "src"
sys.path.insert(0, str(SRC))
try:
    from labtalk.lti.app import summarize, short_role
    from labtalk.lti.state import ToolState
except ImportError as e:  # packages from src/labtalk/lti/requirements.txt missing
    raise unittest.SkipTest(f"LTI requirements not installed: {e}")

CLAIM = "https://purl.imsglobal.org/spec/lti/claim/"


class StateTests(unittest.TestCase):
    def setUp(self):
        self.home = Path(tempfile.mkdtemp(prefix="x64lti_test_"))
        self.st = ToolState(self.home)

    def test_keys_created_once_and_private_is_0600(self):
        p1, _ = self.st.ensure_keys()
        p2, _ = self.st.ensure_keys()
        self.assertEqual(p1, p2)
        mode = (self.home / ToolState.PRIVATE).stat().st_mode & 0o777
        if sys.platform != "win32":
            self.assertEqual(mode, 0o600)

    def test_jwks_kid_matches_thumbprint_and_has_no_private_parts(self):
        jw = self.st.jwks()["keys"][0]
        self.assertEqual(jw["kid"], self.st.kid())
        self.assertEqual(jw["kty"], "RSA")
        for private in ("d", "p", "q", "dp", "dq", "qi"):
            self.assertNotIn(private, jw)

    def test_nonce_is_single_use_per_issuer(self):
        self.assertTrue(self.st.consume_nonce("https://a", "n1"))
        self.assertFalse(self.st.consume_nonce("https://a", "n1"))
        self.assertTrue(self.st.consume_nonce("https://b", "n1"))

    def test_save_platform_requires_fields_and_builds_pylti_config(self):
        with self.assertRaises(ValueError):
            self.st.save_platform({"issuer": "https://a"})
        self.st.save_platform({
            "issuer": "https://a", "client_id": "c", "deployment_id": 7,
            "auth_login_url": "https://a/auth", "auth_token_url": "https://a/token",
            "key_set_url": "https://a/certs",
        })
        conf = self.st.pylti_config()["https://a"]
        self.assertEqual(conf["deployment_ids"], ["7"])
        self.assertEqual(conf["client_id"], "c")

    def test_summarize_drops_name_and_email(self):
        s = summarize({
            "iss": "https://a", "sub": "42", "name": "Real Person", "email": "x@y",
            "given_name": "Real", CLAIM + "roles": [
                "http://purl.imsglobal.org/vocab/lis/v2/membership#Learner"],
            CLAIM + "context": {"id": "2", "title": "LTI 101"},
        })
        flat = json.dumps(s)
        self.assertNotIn("Real", flat)
        self.assertNotIn("x@y", flat)
        self.assertEqual(s["roles"], ["Learner"])
        self.assertEqual(short_role("urn:other"), "urn:other")


if __name__ == "__main__":
    unittest.main()
