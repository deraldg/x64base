"""LabTalk house schema (AIF-200) checks that need no engine.

Run by file path (repo-root labtalk/ shadows src/labtalk under -m unittest):
    python labtalk/house_schema/tests/test_house_schema.py
"""
import collections
import importlib.util
import json
import re
import sys
import unittest
from pathlib import Path

BUNDLE = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("house_bundle", BUNDLE / "scripts" / "house_bundle.py")
hb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hb)


class HouseSchema(unittest.TestCase):
    def setUp(self):
        self.ddl = {t: hb.ddl(t) for t in hb.TABLES}
        self.feed = {t: hb.read_feed(t) for t in hb.TABLES}

    def test_every_table_has_ddl_and_feed(self):
        self.assertEqual(sorted(p.stem.split(".")[0] for p in hb.SCHEMAS.glob("*.schema.json")), sorted(hb.TABLES))
        self.assertEqual(sorted(p.stem for p in hb.FEED.glob("*.psv")), sorted(hb.TABLES))

    def test_feed_columns_match_ddl(self):
        for t in hb.TABLES:
            head = (hb.FEED / f"{t}.psv").read_text(encoding="utf-8").splitlines()[0].split("|")
            self.assertEqual(head, [f["name"] for f in self.ddl[t]["fields"]], t)

    def test_values_fit_declared_widths(self):
        for t in hb.TABLES:
            for f in self.ddl[t]["fields"]:
                if f["type"] in "CN":
                    for r in self.feed[t]:
                        self.assertLessEqual(len(r[f["name"]]), f["length"], f"{t}.{f['name']}={r[f['name']]!r}")

    def test_feed_is_the_zip_plus_repair_rules(self):
        T, _ = hb.repair(hb.read_original())
        for t in hb.TABLES:
            self.assertEqual((hb.FEED / f"{t}.psv").read_text(encoding="utf-8"), hb.expected_feed_text(t, T), t)

    def test_additions_add_rows_and_never_replace_original_ones(self):
        # Rule 7: an addition is a new row. Its key must not already be in the repaired original.
        T, _ = hb.repair(hb.read_original())
        added = 0
        for t in hb.TABLES:
            pk = self.ddl[t]["x-house"]["primary_key"]
            orig = {tuple(str(r[k]) for k in pk) for r in hb.read_feed_text(hb.feed_text(t, T[t]))}
            head = [f["name"] for f in self.ddl[t]["fields"]]
            for ln in hb.additions_rows(t):
                r = dict(zip(head, ln.split("|")))
                self.assertNotIn(tuple(r[k] for k in pk), orig, f"{t}: {ln}")
                added += 1
        self.assertGreater(added, 0)

    def test_additions_header_must_match_the_feed(self):
        bad = hb.ADDITIONS / "TERMS.psv"
        keep = bad.read_text(encoding="utf-8")
        try:
            bad.write_text("TERM|BEGIN|END\nX1|2027-01-01|2027-02-01\n", encoding="utf-8")
            with self.assertRaises(SystemExit):
                hb.additions_rows("TERMS")
        finally:
            bad.write_text(keep, encoding="utf-8", newline="\n")

    def test_people_are_fictional_and_emails_reserved(self):
        for t in ("STUDENTS", "TEACHERS"):
            for r in self.feed[t]:
                self.assertRegex(r["EMAIL"], hb.EMAIL_OK, f"{t}: {r['EMAIL']}")
        for t in hb.TABLES:
            self.assertIn("fictional", self.ddl[t]["description"])
            self.assertNotRegex((hb.FEED / f"{t}.psv").read_text(encoding="utf-8"), r"\.edu\b|\.com\b|\.org\b")

    def test_primary_keys_unique(self):
        for t in hb.TABLES:
            pk = self.ddl[t]["x-house"]["primary_key"]
            keys = [tuple(r[k] for k in pk) for r in self.feed[t]]
            dup = [k for k, n in collections.Counter(keys).items() if n > 1]
            self.assertEqual(dup, [], t)

    def test_relations_have_no_orphans(self):
        n = 0
        for t in hb.TABLES:
            for rel in self.ddl[t].get("relations", []):
                on = rel["on"][0]
                parent = {r[on["parent"]] for r in self.feed[rel["parent_table"]]}
                orphans = [r[on["child"]] for r in self.feed[t] if r[on["child"]] not in parent]
                self.assertEqual(orphans, [], rel["name"])
                n += 1
        self.assertEqual(n, 15)

    def test_indexes_name_real_fields(self):
        for t in hb.TABLES:
            names = {f["name"] for f in self.ddl[t]["fields"]}
            for i in self.ddl[t]["indexes"]:
                self.assertTrue(set(i["order"]) <= names, t)

    def test_class_ids_spell_term_course_section(self):
        for r in self.feed["CLASSES"]:
            self.assertEqual(r["CLS_ID"], f"{r['TERM']}{r['CID']}-{int(r['SEC']):02d}")
        for r in self.feed["ROOMS"]:
            self.assertTrue(re.fullmatch(rf"{r['BLDG']}-1\d\d", r["ROOM"]), r["ROOM"])

    def test_class_rooms_are_in_their_original_building(self):
        by_term_cid = collections.defaultdict(set)
        for r in hb.read_original()["CLASSES"]:
            by_term_cid[(r["TERM"], r["CID"])].add(r["ROOM"].split("-")[0])
        added = {ln.split("|")[0] for ln in hb.additions_rows("CLASSES")}   # rule 7 rows have no original
        for r in self.feed["CLASSES"]:
            if r["CLS_ID"] in added:
                continue
            self.assertIn(r["ROOM"].split("-")[0], by_term_cid[(r["TERM"], r["CID"])], r["CLS_ID"])

    def test_bundle_text_is_ascii(self):
        for p in list(BUNDLE.rglob("*.json")) + list(BUNDLE.rglob("*.psv")) + list(BUNDLE.rglob("*.py")) \
                + list(BUNDLE.rglob("*.md")):
            p.read_bytes().decode("ascii")

    def test_load_checks_cover_every_key(self):
        ids = [c[0] for c in hb.checks()]
        self.assertEqual(sum(i.startswith("ROWS.") for i in ids), 12)
        self.assertEqual(sum(i.startswith("PK.") for i in ids), 12)
        self.assertEqual(sum(i.startswith("FK.") for i in ids), 15)
        self.assertEqual(sum(i.startswith("CONTROL.") for i in ids), 2)


if __name__ == "__main__":
    sys.exit(0 if unittest.main(exit=False, verbosity=1).result.wasSuccessful() else 1)
