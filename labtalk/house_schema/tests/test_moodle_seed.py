"""AIF-200 S4: the Moodle sandbox seed CSVs from `house_bundle.py moodle` (no engine, no Moodle).

Run: python3 labtalk/house_schema/tests/test_moodle_seed.py
"""
import importlib.util
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("house_bundle", HERE.parent / "scripts" / "house_bundle.py")
hb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hb)


class MoodleSeed(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.m = hb.moodle_tables("mcc")
        cls.org = {r[0]: r for r in hb.sysorg_rows("mcc")}

    def test_counts_match_the_feed(self):
        self.assertEqual(len(self.m["courses"]), len(hb.read_feed("CLASSES")))
        head, users = self.m["users"]
        self.assertEqual(len(users), len(hb.read_feed("STUDENTS")) + len(hb.read_feed("TEACHERS")))
        n = sum(len(v) for v in self.m["enrol"].values())
        self.assertEqual(n, len(hb.read_feed("ENROLL")) + len(hb.read_feed("TASSIGN")))

    def test_categories_and_courses_reuse_the_sysorg_keys(self):
        cat_ids = [c[0] for c in self.m["categories"]]
        seen = set()
        for idn, _name, parent in self.m["categories"]:
            self.assertIn(idn, self.org)
            if parent:
                self.assertIn(parent, seen, "parent category must come first")
            seen.add(idn)
        for short, _full, idn, cat, start, end, _summary in self.m["courses"]:
            self.assertEqual(self.org[idn][1], "CLASS")
            self.assertEqual(self.org[idn][2], cat)
            self.assertIn(cat, cat_ids)
            self.assertTrue(short.startswith("MCC-"))
            self.assertLess(start, end)

    def test_users_enrol_only_in_known_courses(self):
        shorts = {c[0] for c in self.m["courses"]}
        head, users = self.m["users"]
        names = [u[0] for u in users]
        self.assertEqual(len(names), len(set(names)))
        self.assertNotIn("password", head, "passwords are added inside the container, never in the CSV")
        for u in users:
            row = dict(zip(head, u))
            self.assertTrue(row["email"].endswith(".example"), row["email"])
            self.assertTrue(row["username"].startswith("mcc_"))
            for i in range(1, (len(head) - 6) // 2 + 1):
                c, r = row[f"course{i}"], row[f"role{i}"]
                if c:
                    self.assertIn(c, shorts)
                    self.assertIn(r, ("student", "editingteacher"))

    def test_other_instance_stays_distinct(self):
        o = hb.moodle_tables("demo2")
        head, users = o["users"]
        mcc_head, mcc_users = self.m["users"]
        self.assertFalse({u[0] for u in users} & {u[0] for u in mcc_users})
        self.assertFalse({u[3] for u in users} & {u[3] for u in mcc_users}, "e-mails must differ")
        self.assertTrue(all("+demo2@" in u[3] for u in users))
        self.assertFalse({c[0] for c in o["courses"]} & {c[0] for c in self.m["courses"]})

    def test_lti101_is_not_generated(self):
        self.assertNotIn("LTI101", {c[0] for c in self.m["courses"]})


if __name__ == "__main__":
    unittest.main()
