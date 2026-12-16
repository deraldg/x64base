"""Offline unit tests for LTI Deep Linking (AIF-194 L2). No Moodle needed.

Run by file path (the repo-root labtalk/ folder would shadow src/labtalk):

    python labtalk/lti/tests/test_lti_deep_link.py -v
"""

from __future__ import annotations

import os
import sys
import tempfile
import time
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[3] / "src"
sys.path.insert(0, str(SRC))

try:
    import jwt
    from pylti1p3.deep_link import DeepLink
    from pylti1p3.deep_link_resource import DeepLinkResource
    from pylti1p3.tool_config import ToolConfDict

    from labtalk.lti import catalog
    from labtalk.lti.app import CLAIM, is_instructor, summarize
    from labtalk.lti.state import ToolState
except ImportError as e:  # packages from src/labtalk/lti/requirements.txt missing
    raise unittest.SkipTest(f"LTI requirements not installed: {e}")

ISS = "http://localhost:8000"
CLIENT = "client-1"


class CatalogTests(unittest.TestCase):
    def test_catalog_is_the_registries(self):
        import yaml
        reg = catalog.REGISTRIES
        labs = {l["id"] for l in yaml.safe_load((reg / "labs.yaml").read_text())["labs"]}
        lessons = {l["id"] for l in yaml.safe_load((reg / "lessons.yaml").read_text())["lessons"]
                   if l.get("lane") == "student"}
        items = catalog.load_catalog()
        self.assertEqual({i.id for i in items}, labs | lessons)
        self.assertEqual(len(items), len({i.id for i in items}), "item ids must be unique")
        self.assertTrue(all(i.kind in ("lab", "lesson") for i in items))

    def test_docs_are_repo_relative(self):
        for i in catalog.load_catalog():
            self.assertFalse(i.doc.startswith(("D:", "/")), i.doc)

    def test_find(self):
        self.assertIsNotNone(catalog.find("lesson.student.records_fields_tables"))
        self.assertIsNone(catalog.find("no.such.item"))

    def test_summary_skips_metadata_lines(self):
        s = catalog.find("lesson.student.records_fields_tables").summary()
        self.assertTrue(s.startswith("Teach the beginner database vocabulary"), s)
        self.assertNotIn("Status:", s)


class PickStoreTests(unittest.TestCase):
    def setUp(self):
        self.st = ToolState(Path(tempfile.mkdtemp(prefix="x64lti_dl_")))

    def test_pick_is_single_use(self):
        tok = self.st.save_pick({"iss": ISS})
        self.assertEqual(self.st.take_pick(tok), {"iss": ISS})
        self.assertIsNone(self.st.take_pick(tok))

    def test_pick_expires(self):
        tok = self.st.save_pick({"iss": ISS})
        p = self.st.home / ToolState.PICKS / tok
        old = time.time() - ToolState.PICK_TTL - 5
        os.utime(p, (old, old))
        self.assertIsNone(self.st.take_pick(tok))

    def test_bad_tokens_refused(self):
        for tok in ("", "../platforms.json", "a/b", "x" * 5):
            self.assertIsNone(self.st.take_pick(tok))


class RoleAndClaimTests(unittest.TestCase):
    def test_instructor_roles(self):
        self.assertTrue(is_instructor(["Instructor"]))
        self.assertTrue(is_instructor(["Administrator", "Instructor"]))
        self.assertFalse(is_instructor(["Learner"]))
        self.assertFalse(is_instructor([]))

    def test_summarize_reads_labtalk_item(self):
        s = summarize({CLAIM + "custom": {catalog.CUSTOM_KEY: "lab.x"}, CLAIM + "roles": []})
        self.assertEqual(s["labtalk_item"], "lab.x")
        self.assertIsNone(summarize({})["labtalk_item"])


class ResponseSigningTests(unittest.TestCase):
    def test_response_is_signed_by_the_tool_key_and_carries_the_item(self):
        st = ToolState(Path(tempfile.mkdtemp(prefix="x64lti_dl_")))
        priv, pub = st.ensure_keys()
        conf = ToolConfDict({ISS: {"default": True, "client_id": CLIENT,
                                   "auth_login_url": ISS + "/a", "auth_token_url": ISS + "/t",
                                   "auth_audience": None, "key_set_url": ISS + "/k",
                                   "key_set": None, "deployment_ids": ["1"]}})
        conf.set_private_key(ISS, priv, client_id=CLIENT)
        conf.set_public_key(ISS, pub, client_id=CLIENT)
        reg = conf.find_registration_by_params(ISS, CLIENT)
        res = (DeepLinkResource().set_url("http://localhost:5001/lti/launch")
               .set_title("T").set_custom_params({catalog.CUSTOM_KEY: "lab.x"}))
        settings = {"deep_link_return_url": ISS + "/return", "data": "opaque"}
        token = DeepLink(reg, "1", settings).get_response_jwt([res])
        claims = jwt.decode(token, pub, algorithms=["RS256"], audience=ISS)
        self.assertEqual(claims["iss"], CLIENT)
        self.assertEqual(claims[CLAIM + "message_type"], "LtiDeepLinkingResponse")
        self.assertEqual(claims["https://purl.imsglobal.org/spec/lti-dl/claim/data"], "opaque")
        item = claims["https://purl.imsglobal.org/spec/lti-dl/claim/content_items"][0]
        self.assertEqual(item["custom"], {catalog.CUSTOM_KEY: "lab.x"})


if __name__ == "__main__":
    unittest.main()
