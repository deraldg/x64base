from __future__ import annotations

import json
import sys
import tempfile
import unittest
import urllib.parse
from pathlib import Path

CCODE_ROOT = Path(__file__).resolve().parents[3]
SRC_ROOT = CCODE_ROOT / "src"
if str(SRC_ROOT) not in sys.path:
    sys.path.insert(0, str(SRC_ROOT))

from labtalk.lms import moodle_probe as mp  # noqa: E402

TOKEN = "abc123secrettoken"


class FakeMoodle:
    def __init__(self, replies: dict[str, object]) -> None:
        self.replies = replies
        self.calls: list[tuple[str, dict[str, list[str]]]] = []

    def __call__(self, url: str, body: bytes, timeout: float) -> tuple[int, bytes]:
        fields = urllib.parse.parse_qs(body.decode("ascii"))
        self.calls.append((url, fields))
        reply = self.replies[fields["wsfunction"][0]]
        return 200, json.dumps(reply).encode("utf-8")


SITE_INFO = {"sitename": "x64base LTI sandbox", "release": "5.3.2", "username": "lti_student1", "userid": 4}
REPLIES = {
    "core_webservice_get_site_info": SITE_INFO,
    "core_enrol_get_users_courses": [{"id": 2, "shortname": "LTI101", "fullname": "LTI 101"}],
    "mod_assign_get_assignments": {"courses": [{"shortname": "LTI101", "assignments": [{"id": 1, "name": "Lab 1", "duedate": 0}]}]},
    "gradereport_user_get_grade_items": {
        "usergrades": [{"gradeitems": [
            {"itemtype": "mod", "itemname": "Lab 1", "gradeformatted": "87.00", "grademax": 100},
            {"itemtype": "course", "itemname": None, "gradeformatted": "87.00", "grademax": 100},
        ]}]
    },
}


class SiteRuleTests(unittest.TestCase):
    def test_http_only_for_loopback(self) -> None:
        mp.check_site("http://localhost:8000")
        mp.check_site("http://127.0.0.1:8000")
        mp.check_site("https://moodle.example.edu")
        with self.assertRaises(mp.MoodleError):
            mp.check_site("http://moodle.example.edu")
        with self.assertRaises(mp.MoodleError):
            mp.check_site("ftp://localhost")

    def test_slug_and_default_token_path(self) -> None:
        self.assertEqual(mp.site_slug("http://localhost:8000/"), "localhost-8000")
        self.assertEqual(mp.site_slug("https://Moodle.Example.edu"), "moodle.example.edu-443")
        self.assertTrue(str(mp.default_token_file("http://localhost:8000")).endswith("localhost-8000.token"))

    def test_nested_params_use_moodle_brackets(self) -> None:
        self.assertEqual(
            mp.flatten({"courseids": [2, 5], "options": {"ids": [7]}}),
            [("courseids[0]", "2"), ("courseids[1]", "5"), ("options[ids][0]", "7")],
        )


class ClientTests(unittest.TestCase):
    def test_probe_reads_and_token_rides_in_body_not_url(self) -> None:
        fake = FakeMoodle(REPLIES)
        summary = mp.probe(mp.MoodleClient("http://localhost:8000", TOKEN, transport=fake))
        self.assertEqual(summary["user"], "lti_student1")
        self.assertEqual([c["shortname"] for c in summary["courses"]], ["LTI101"])
        self.assertEqual(summary["grades"], [{"courseid": 2, "item": "Lab 1", "grade": "87.00", "max": 100}])
        for url, fields in fake.calls:
            self.assertNotIn(TOKEN, url)
            self.assertEqual(fields["wstoken"], [TOKEN])
            self.assertEqual(fields["moodlewsrestformat"], ["json"])

    def test_write_function_is_refused_before_the_wire(self) -> None:
        fake = FakeMoodle({})
        client = mp.MoodleClient("http://localhost:8000", TOKEN, transport=fake)
        with self.assertRaises(mp.MoodleError):
            client.call("core_calendar_create_calendar_events")
        self.assertEqual(fake.calls, [])

    def test_moodle_exception_is_a_failure_without_the_token(self) -> None:
        reply = {"exception": "moodle_exception", "errorcode": "invalidtoken", "message": f"bad {TOKEN}"}
        client = mp.MoodleClient("http://localhost:8000", TOKEN, transport=FakeMoodle({"core_webservice_get_site_info": reply}))
        with self.assertRaises(mp.MoodleError) as ctx:
            client.call("core_webservice_get_site_info")
        self.assertIn("invalidtoken", str(ctx.exception))
        self.assertNotIn(TOKEN, str(ctx.exception))

    def test_main_never_prints_the_token(self) -> None:
        import contextlib
        import io

        with tempfile.TemporaryDirectory() as tmp:
            token_file = Path(tmp) / "t.token"
            token_file.write_text(TOKEN + "\n", encoding="utf-8")
            from unittest import mock

            buf = io.StringIO()
            with mock.patch.object(mp, "urllib_transport", FakeMoodle(REPLIES)), contextlib.redirect_stdout(buf):
                rc = mp.main(["--token-file", str(token_file), "--json"])
        self.assertEqual(rc, 0)
        self.assertNotIn(TOKEN, buf.getvalue())
        self.assertIn("LTI101", buf.getvalue())

    def test_missing_token_file_says_how_to_get_one(self) -> None:
        with self.assertRaises(mp.MoodleError) as ctx:
            mp.read_token(Path("/nonexistent/x.token"))
        self.assertIn("ws-token", str(ctx.exception))


if __name__ == "__main__":
    unittest.main()
