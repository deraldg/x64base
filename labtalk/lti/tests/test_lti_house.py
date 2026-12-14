"""Offline unit tests for the LTI -> house person map (AIF-200 S5). No Moodle needed.

Run by file path (the repo-root labtalk/ folder would shadow src/labtalk):

    python labtalk/lti/tests/test_lti_house.py -v
"""

from __future__ import annotations

import os
import sys
import tempfile
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parents[3] / "src"
sys.path.insert(0, str(SRC))

try:
    from labtalk.lti import house, nrps
    from labtalk.lti.app import summarize
except ImportError as e:  # packages from src/labtalk/lti/requirements.txt missing
    raise unittest.SkipTest(f"LTI requirements not installed: {e}")

CLAIM = "https://purl.imsglobal.org/spec/lti/claim/"
ISS = "http://localhost:8000"
FEED = house.FEED


def first(table: str, col: str) -> str:
    lines = (FEED / f"{table}.psv").read_text(encoding="utf-8").splitlines()
    return lines[1].split("|")[lines[0].split("|").index(col)]


SID, TID, CLS = first("STUDENTS", "SID"), first("TEACHERS", "TID"), first("CLASSES", "CLS_ID")
STUDENT = f"house.mcc.student.{SID}"
TEACHER = f"house.mcc.teacher.{TID}"
CLASS = f"org.labtalk.mcc.class.{CLS.lower()}"


def launch(person=None, section=None, sub="7", context="12"):
    lis = {}
    if person is not None:
        lis["person_sourcedid"] = person
    if section is not None:
        lis["course_section_sourcedid"] = section
    d = {"iss": ISS, "aud": "client1", "sub": sub,
         CLAIM + "roles": ["http://purl.imsglobal.org/vocab/lis/v2/membership#Learner"],
         CLAIM + "context": {"id": context, "title": "x"},
         CLAIM + "message_type": "LtiResourceLinkRequest"}
    if lis:
        d[house.LIS_CLAIM] = lis
    return d


class Resolve(unittest.TestCase):
    def test_house_keys_resolve(self):
        self.assertEqual(house.person(STUDENT)["role"], "student")
        self.assertEqual(house.person(TEACHER)["role"], "teacher")
        self.assertEqual(house.house_class(CLASS)["cls_id"], CLS)
        self.assertEqual(house.person(f"house.demo2.student.{SID}")["instance"], "demo2")

    def test_everything_else_is_dropped(self):
        for bad in ("", None, "12345", "s50000000", f"house.mcc.student.{SID}x",
                    "house.mcc.student.99999999999", f"house.MCC.student.{SID}",
                    f"house.mcc.dean.{SID}", f" {STUDENT}", "alice@example.edu"):
            self.assertIsNone(house.person(bad), bad)
        for bad in ("", "LTI101", "org.labtalk.mcc.class.nope-99", CLASS.upper(), "org.house"):
            self.assertIsNone(house.house_class(bad), bad)

    def test_summary_carries_only_house_keys(self):
        s = summarize(launch(STUDENT, CLASS))
        self.assertEqual((s["house_person"], s["house_role"], s["house_class"]), (STUDENT, "student", CLASS))
        s = summarize(launch("A1234567", "MATH-101-SEC1"))      # a real school's ids
        self.assertEqual((s["house_person"], s["house_role"], s["house_class"]), (None, None, None))
        self.assertNotIn("A1234567", repr(s))
        self.assertNotIn("MATH-101-SEC1", repr(s))
        s = summarize(launch())                                  # no LIS claim at all (LTI101)
        self.assertIsNone(s["house_person"])

    def test_roster_member_keeps_only_a_house_key(self):
        m = nrps.minimal({"user_id": "5", "roles": [], "status": "Active",
                          "lis_person_sourcedid": STUDENT, "name": "Quinn Taylor", "email": "q@x.example"})
        self.assertEqual(m["house_person"], STUDENT)
        self.assertNotIn("name", m)
        self.assertNotIn("email", m)
        m = nrps.minimal({"user_id": "6", "roles": [], "lis_person_sourcedid": "A1234567"})
        self.assertNotIn("house_person", m)
        self.assertNotIn("A1234567", repr(m))


class Map(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.hm = house.HouseMap(Path(self.tmp.name))

    def tearDown(self):
        self.tmp.cleanup()

    def test_record_new_seen_changed(self):
        self.assertEqual(self.hm.record(summarize(launch(STUDENT, CLASS))), {"person": "new", "class": "new"})
        self.assertEqual(self.hm.record(summarize(launch(STUDENT, CLASS))), {"person": "seen", "class": "seen"})
        self.assertEqual(self.hm.people()[f"{ISS} 7"]["launches"], 2)
        self.assertEqual(self.hm.record(summarize(launch(TEACHER))), {"person": "changed"})
        self.assertEqual(self.hm.person_for(ISS, "7"), TEACHER)

    def test_non_house_launch_writes_nothing(self):
        self.assertEqual(self.hm.record(summarize(launch("A1234567", "X"))), {})
        self.assertEqual(self.hm.record(summarize(launch())), {})
        self.assertFalse((Path(self.tmp.name) / house.HouseMap.PEOPLE).exists())
        self.assertFalse((Path(self.tmp.name) / house.HouseMap.CLASSES).exists())

    def test_files_are_private_and_forget_clears(self):
        self.hm.record(summarize(launch(STUDENT, CLASS)))
        p = Path(self.tmp.name) / house.HouseMap.PEOPLE
        if os.name != "nt":
            self.assertEqual(p.stat().st_mode & 0o777, 0o600)
        self.assertEqual(self.hm.forget(), 2)
        self.assertEqual(self.hm.people(), {})
        self.assertEqual(self.hm.classes(), {})


if __name__ == "__main__":
    unittest.main()
