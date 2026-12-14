"""Offline unit tests for the NRPS roster (AIF-194 L4). No Moodle needed.

Run by file path (the repo-root labtalk/ folder would shadow src/labtalk):

    python labtalk/lti/tests/test_lti_nrps.py -v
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
    import requests

    from labtalk.lti import nrps
    from labtalk.lti.state import ToolState
except ImportError as e:  # packages from src/labtalk/lti/requirements.txt missing
    raise unittest.SkipTest(f"LTI requirements not installed: {e}")

ISS = "http://localhost:8000"
URL = ISS + "/mod/lti/services.php/CourseSection/2/bindings/1/memberships"
ROLE = "http://purl.imsglobal.org/vocab/lis/v2/membership#"


def response(code, body, url="", link=None):
    r = requests.Response()
    r.status_code = code
    r._content = json.dumps(body).encode()
    r.url = url
    if link:
        r.headers["link"] = link
    return r


class FakeSession(requests.Session):
    def __init__(self, pages, code=200):
        super().__init__()
        self.pages = list(pages)
        self.code = code
        self.token_scopes = []
        self.gets = []

    def post(self, url, data=None, **kw):
        self.token_scopes.append(data["scope"])
        return response(200, {"access_token": "SECRET-TOKEN"}, url)

    def get(self, url, headers=None, **kw):
        self.gets.append(url)
        if self.code != 200:
            return response(self.code, {"error": "no"}, url)
        members, link = self.pages.pop(0)
        return response(200, {"members": members}, url, link)


FULL = {"user_id": "4", "roles": [ROLE + "Learner"], "status": "Active", "name": "Sam Student",
        "given_name": "Sam", "family_name": "Student", "email": "lti_student1@example.com",
        "picture": "http://x/p.png", "lis_person_sourcedid": "S123", "ext_user_username": "lti_student1"}


class RosterTests(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.state = ToolState(Path(self._dir.name))
        self.state.save_platform({
            "issuer": ISS, "client_id": "client-1", "deployment_id": "1",
            "auth_login_url": ISS + "/mod/lti/auth.php", "auth_token_url": ISS + "/mod/lti/token.php",
            "key_set_url": ISS + "/mod/lti/certs.php"})

    def tearDown(self):
        self._dir.cleanup()

    def fetch(self, session, iss=ISS, client="client-1"):
        return nrps.fetch_members(self.state, iss, client, URL, session_factory=lambda: session)

    def test_minimal_drops_everything_but_id_roles_status(self):
        m = nrps.minimal(FULL)
        self.assertEqual(m, {"user_id": "4", "roles": ["Learner"], "status": "Active"})

    def test_platform_sending_names_is_minimized(self):
        members = self.fetch(FakeSession([([FULL], None)]))
        blob = json.dumps(members)
        for word in ("Sam", "example.com", "S123", "lti_student1", "picture"):
            self.assertNotIn(word, blob)

    def test_token_asks_only_for_membership_scope(self):
        s = FakeSession([([FULL], None)])
        self.fetch(s)
        self.assertEqual(s.token_scopes, [nrps.SCOPE_MEMBERSHIP])

    def test_pages_followed_on_same_host_only(self):
        teacher = {"user_id": "3", "roles": [ROLE + "Instructor"]}
        s = FakeSession([([FULL], f'<{URL}?page=2>; rel="next"'),
                         ([teacher], '<http://evil.example/steal>; rel="next"')])
        members = self.fetch(s)
        self.assertEqual(len(s.gets), 2)
        self.assertEqual([m["user_id"] for m in members], ["3", "4"])    # instructors first

    def test_duplicates_and_blank_ids_dropped(self):
        members = self.fetch(FakeSession([([FULL, FULL, {"user_id": "", "roles": []}], None)]))
        self.assertEqual([m["user_id"] for m in members], ["4"])

    def test_refusal_and_unregistered_raise_redacted(self):
        with self.assertRaises(nrps.RosterUnavailable) as cm:
            self.fetch(FakeSession([], code=403))
        self.assertIn("403", str(cm.exception))
        self.assertNotIn("SECRET", str(cm.exception))
        with self.assertRaises(nrps.RosterUnavailable):
            self.fetch(FakeSession([]), iss="http://elsewhere")

    def test_endpoint_reads_claim(self):
        self.assertEqual(nrps.endpoint({nrps.NRPS_CLAIM: {"context_memberships_url": URL}}), URL)
        self.assertIsNone(nrps.endpoint({}))


if __name__ == "__main__":
    unittest.main()
