"""Ruling H-n: named house people as test members (`house_bundle.py accounts`, no engine needed).

Run by file path (repo-root labtalk/ shadows src/labtalk under -m unittest):
    python labtalk/house_schema/tests/test_accounts.py
"""
import importlib.util
import unittest
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("house_bundle", BUNDLE / "scripts" / "house_bundle.py")
hb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hb)


class Accounts(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.rows = hb.account_rows("mcc")

    def test_thirteen_named_people(self):
        roles = [r[1] for r in self.rows]
        self.assertEqual(len(self.rows), 13)
        self.assertEqual(roles.count("role.teacher"), 3)
        self.assertEqual(roles.count("role.student"), 10)

    def test_no_problems(self):
        self.assertEqual(hb.account_problems(self.rows, "mcc"), [])

    def test_keys_live_under_the_campus_namespace(self):
        for key, _role, org, _label in self.rows:
            self.assertRegex(key, r"^member\.labtalk\.mcc\.[ts]\d+$")
            self.assertTrue(org.startswith("org.labtalk.mcc.dept."), org)

    def test_people_teach_or_take_the_added_cs_classes(self):
        cs = {ln.split("|")[0] for ln in hb.additions_rows("CLASSES")}
        teach = {r["TID"] for r in hb.read_feed("TASSIGN") if r["CLS_ID"] in cs}
        take = {r["SID"] for r in hb.read_feed("ENROLL") if r["CLS_ID"] in cs}
        for key, _role, _org, _label in self.rows:
            kind, hid = key.rsplit(".", 1)[1][0], key.rsplit(".", 1)[1][1:]
            self.assertIn(hid, teach if kind == "t" else take, key)

    def test_problem_detector_has_teeth(self):
        key, role, org, label = self.rows[0]
        bad = hb.account_problems([(key, "role.student", "org.labtalk.mcc.dept.none", label),
                                   (key, role, org, label), ("m" * 65, role, org, label)], "mcc")
        self.assertTrue(any("takes role.teacher" in b for b in bad), bad)
        self.assertTrue(any("not in the S3 mirror" in b for b in bad), bad)
        self.assertTrue(any("duplicate member" in b for b in bad), bad)
        self.assertTrue(any("longer than 64" in b for b in bad), bad)

    def test_scripts_hold_no_credentials(self):
        import tempfile
        old = hb.OUT
        with tempfile.TemporaryDirectory() as d:
            hb.OUT = Path(d)
            try:
                class A:
                    instance = "mcc"
                self.assertEqual(hb.cmd_accounts(A()), 0)
                admit = (Path(d) / "scripts" / "accounts_admit_mcc.dts").read_text(encoding="utf-8")
                remove = (Path(d) / "scripts" / "accounts_remove_mcc.dts").read_text(encoding="utf-8")
            finally:
                hb.OUT = old
        self.assertEqual(admit.count("\nUSER ADD "), 13)
        self.assertEqual(admit.count("\nUSER ORG BIND "), 13)
        self.assertEqual(remove.count("\nUSER DELETE "), 13)
        for word in ("PASSWD", "TOKEN", "INVITE", "MAIL", "LOGIN member.labtalk"):
            self.assertNotIn("\nUSER " + word, admit)


if __name__ == "__main__":
    unittest.main()
