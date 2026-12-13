"""Offline unit tests for AGS score passback (AIF-194 L3). No Moodle needed.

Run by file path (the repo-root labtalk/ folder would shadow src/labtalk):

    python labtalk/lti/tests/test_lti_ags.py -v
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

    from labtalk.lms.pipe import DeliveryFailed, FileOutbox
    from labtalk.lti import ags
    from labtalk.lti.state import ToolState
except ImportError as e:  # packages from src/labtalk/lti/requirements.txt missing
    raise unittest.SkipTest(f"LTI requirements not installed: {e}")

ISS = "http://localhost:8000"
LINEITEM = ISS + "/mod/lti/services.php/2/lineitems/2/lineitem?type_id=1"


def response(code: int, body: dict | str, url: str = "") -> requests.Response:
    r = requests.Response()
    r.status_code = code
    r._content = (json.dumps(body) if isinstance(body, dict) else body).encode()
    r.url = url
    r.headers["Content-Type"] = "application/json"
    return r


class FakeSession(requests.Session):
    """Answers the token request, then the score POST with a scripted outcome."""

    def __init__(self, score_outcome):
        super().__init__()
        self.score_outcome = score_outcome
        self.calls: list[tuple[str, dict]] = []

    def post(self, url, data=None, headers=None, **kw):
        self.calls.append((url, {"data": data, "headers": headers or {}}))
        if url.endswith("/mod/lti/token.php"):
            return response(200, {"access_token": "SECRET-TOKEN", "token_type": "Bearer"}, url)
        if isinstance(self.score_outcome, Exception):
            raise self.score_outcome
        return response(self.score_outcome, {} if self.score_outcome < 400 else "refused SECRET", url)


def message(**kw):
    base = dict(iss=ISS, client_id="client-1", deployment_id="1", lineitem=LINEITEM,
                sub="5", item="lesson.student.records_fields_tables")
    base.update(kw)
    return ags.score_message(**base)


class ScoreMessageTests(unittest.TestCase):
    def test_completion_score_shape(self):
        m = message()
        self.assertEqual(m.operation, ags.OPERATION)
        self.assertEqual(m.payload["scoreGiven"], 1.0)
        self.assertEqual(m.payload["scoreMaximum"], 1.0)
        self.assertEqual((m.payload["activityProgress"], m.payload["gradingProgress"]),
                         ("Completed", "FullyGraded"))
        self.assertTrue(m.payload["timestamp"].endswith("Z"))

    def test_correlation_is_one_per_learner_activity_item(self):
        self.assertEqual(message().correlation_id, message().correlation_id)
        self.assertNotEqual(message().correlation_id, message(sub="6").correlation_id)
        self.assertNotEqual(message().correlation_id, message(lineitem=LINEITEM + "x").correlation_id)

    def test_bad_scores_refused(self):
        with self.assertRaises(ValueError):
            message(sub="")
        with self.assertRaises(ValueError):
            ags.score_message(iss=ISS, client_id="c", deployment_id="1", lineitem=LINEITEM,
                              sub="5", item="x", given=2, maximum=1)

    def test_can_score_needs_lineitem_and_scope(self):
        data = {ags.AGS_CLAIM: {"lineitem": LINEITEM, "scope": [ags.SCOPE_SCORE]}}
        self.assertTrue(ags.can_score(ags.endpoint(data)))
        self.assertFalse(ags.can_score(ags.endpoint({})))
        data[ags.AGS_CLAIM]["scope"] = ["https://purl.imsglobal.org/spec/lti-ags/scope/lineitem.readonly"]
        self.assertFalse(ags.can_score(ags.endpoint(data)))


class TransportTests(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.state = ToolState(Path(self._dir.name))
        self.state.save_platform({
            "issuer": ISS, "client_id": "client-1", "deployment_id": "1",
            "auth_login_url": ISS + "/mod/lti/auth.php", "auth_token_url": ISS + "/mod/lti/token.php",
            "key_set_url": ISS + "/mod/lti/certs.php"})

    def tearDown(self):
        self._dir.cleanup()

    def send(self, outcome, msg=None):
        session = FakeSession(outcome)
        t = ags.LtiAgsTransport(self.state, session_factory=lambda: session)
        return t.send(msg or message()), session

    def test_score_posted_to_lineitem_scores(self):
        receipt, session = self.send(200)
        url, req = session.calls[-1]
        self.assertEqual(url, ISS + "/mod/lti/services.php/2/lineitems/2/lineitem/scores?type_id=1")
        self.assertEqual(req["headers"]["Content-Type"], "application/vnd.ims.lis.v1.score+json")
        body = json.loads(req["data"])
        self.assertEqual((body["userId"], body["scoreGiven"]), ("5", 1.0))
        self.assertTrue(receipt["accepted"])
        self.assertNotIn("SECRET", json.dumps(receipt))

    def test_token_request_asks_only_for_score_scope(self):
        _, session = self.send(200)
        self.assertEqual(session.calls[0][1]["data"]["scope"], ags.SCOPE_SCORE)

    def test_4xx_is_permanent_5xx_and_network_retry(self):
        for outcome, retry in ((400, False), (403, False), (500, True), (429, True),
                               (requests.ConnectionError("refused"), True)):
            with self.subTest(outcome=outcome):
                with self.assertRaises(DeliveryFailed) as cm:
                    self.send(outcome)
                self.assertEqual(cm.exception.retryable, retry)
                self.assertNotIn("SECRET-TOKEN", str(cm.exception))

    def test_unregistered_platform_is_permanent(self):
        with self.assertRaises(DeliveryFailed) as cm:
            self.send(200, message(iss="http://elsewhere"))
        self.assertFalse(cm.exception.retryable)

    def test_outbox_round_trip(self):
        outbox = FileOutbox(self.state.outbox_dir)
        outbox.enqueue_once(message())
        session = FakeSession(200)
        rows = outbox.deliver(ags.LtiAgsTransport(self.state, session_factory=lambda: session))
        self.assertEqual(rows[0]["outcome"], "sent")
        self.assertFalse(outbox.enqueue_once(message())[1])


class CompletionTicketTests(unittest.TestCase):
    def test_ticket_kinds_do_not_cross(self):
        with tempfile.TemporaryDirectory() as d:
            st = ToolState(Path(d))
            t = st.save_pick({"sub": "5"}, kind="complete", ttl=st.COMPLETE_TTL)
            self.assertIsNone(st.take_pick(t))                  # not a deep-link pick
            t2 = st.save_pick({"sub": "5"}, kind="complete", ttl=st.COMPLETE_TTL)
            self.assertEqual(st.take_pick(t2, kind="complete"), {"sub": "5"})
            self.assertIsNone(st.take_pick(t2, kind="complete"))  # single use


if __name__ == "__main__":
    unittest.main()
