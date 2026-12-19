#!/usr/bin/env python3
"""Tests for labtalk/ai_portal/generate_ai_cookie.py (AI context cookie, AIF-057).

Pure tests run anywhere. The engine round trip runs only when a dottalkpp
binary is present (DOTTALKPP_EXE, or dottalkpp/bin/dottalkpp[.exe]).
Run: python -m unittest labtalk/ai_portal/tests/test_generate_ai_cookie.py
"""
from __future__ import annotations

import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "labtalk" / "ai_portal"))
import generate_ai_cookie as gc  # noqa: E402

COPILOT = "member.ai.copilot.microsoft"


def row(fid="F-X", text="A plain public fact.", **kw):
    r = {"FACT_ID": fid, "KIND": "fact", "TOPIC": "identity", "PRIORITY": "1", "SENSITIVITY": "public",
         "AUDIENCE": "all", "TIERS": "pocket,standard", "TEXT": text, "SOURCE": "AI_README.md",
         "AS_OF": "2026-12-18"}
    r.update(kw)
    return r


def engine_exe() -> Path | None:
    env = os.environ.get("DOTTALKPP_EXE")
    if env and Path(env).is_file():
        return Path(env)
    for name in ("dottalkpp.exe", "dottalkpp"):
        p = REPO / "dottalkpp" / "bin" / name
        if p.is_file():
            return p
    return None


class Sources(unittest.TestCase):
    def test_committed_facts_lint_clean(self):
        rows = gc.read_csv(gc.FACTS_CSV)
        self.assertEqual(gc.lint(rows, "facts.csv", owner=False), [])

    def test_committed_facts_are_public_only(self):
        self.assertTrue(all(r["SENSITIVITY"] == "public" for r in gc.read_csv(gc.FACTS_CSV)))

    def test_every_hosted_member_has_a_memory_howto(self):
        rows = gc.read_csv(gc.FACTS_CSV)
        for m in gc.MEMBERS:
            self.assertTrue(any(r["KIND"] == "howto" and r["AUDIENCE"] == m for r in rows), m)


class Refusals(unittest.TestCase):
    def assertRefused(self, text, why):
        self.assertEqual(gc.refusal(text), why)

    def test_email(self):
        self.assertRefused("write to someone@example.com", "an e-mail address")

    def test_secret_words(self):
        self.assertRefused("the password is in the vault", "a secret word")
        self.assertRefused("token=abc", "a secret word")

    def test_long_token(self):
        self.assertRefused("use " + "a1B2" * 9, "a long token")

    def test_url_ids_are_not_tokens(self):
        self.assertEqual(gc.refusal("https://support.microsoft.com/topic/b3231eae-9e60-4b3c-ac58-81fddbe56279"), "")

    def test_profile_path_and_phone(self):
        self.assertRefused(r"see C:\Users\someone\notes", "a user-profile path")
        self.assertRefused("call 541-555-0100", "a phone number")

    def test_dates_are_not_phones(self):
        self.assertEqual(gc.refusal("as of 2026-12-18, 1993 to 2025"), "")

    def test_non_ascii(self):
        self.assertRefused("curly \u201cquotes\u201d", "non-ASCII text")

    def test_public_file_refuses_owner_rows(self):
        errs = gc.lint([row(SENSITIVITY="owner")], "facts.csv", owner=False)
        self.assertTrue(any("public rows only" in e for e in errs))

    def test_owner_file_refuses_public_rows(self):
        errs = gc.lint([row()], "owner_facts.csv", owner=True)
        self.assertTrue(any("SENSITIVITY owner" in e for e in errs))

    def test_source_required(self):
        self.assertTrue(any("SOURCE" in e for e in gc.lint([row(SOURCE="")], "f", owner=False)))


class Render(unittest.TestCase):
    def render(self, rows, tier="pocket", owner=False):
        return gc.render(rows, COPILOT, tier, owner, with_queue=False)

    def test_stamp_and_tail(self):
        text, cid, dropped = self.render([row()])
        self.assertRegex(cid, r"^ck-copilot-p-[0-9a-f]{8}$")
        self.assertIn(cid, text.splitlines()[0])
        self.assertIn("for this chat only", text)
        self.assertIn(gc.BOOTSTRAP_URL, text)
        self.assertEqual(dropped, [])

    def test_id_changes_with_content_and_is_stable(self):
        a = self.render([row()])[1]
        self.assertEqual(a, self.render([row()])[1])
        self.assertNotEqual(a, self.render([row(text="Another fact.")])[1])

    def test_owner_rows_only_on_request(self):
        rows = [row(), row("O-A", "Owner-only line.", SENSITIVITY="owner")]
        self.assertNotIn("Owner-only line.", self.render(rows)[0])
        self.assertIn("Owner-only line.", self.render(rows, owner=True)[0])

    def test_howto_rows_never_rendered(self):
        rows = [row(), row("H-A", "Turn memory off.", KIND="howto", AUDIENCE=COPILOT, TIERS="")]
        self.assertNotIn("Turn memory off.", self.render(rows)[0])

    def test_audience_and_tier_filter(self):
        rows = [row(), row("F-G", "Only for Grok.", AUDIENCE="member.ai.grok.xai"),
                row("F-S", "Standard only.", TIERS="standard")]
        text = self.render(rows)[0]
        self.assertNotIn("Only for Grok.", text)
        self.assertNotIn("Standard only.", text)
        self.assertIn("Standard only.", self.render(rows, tier="standard")[0])

    def test_budget_drops_least_important_first(self):
        big = "x" * 240
        rows = [row()] + [row(f"F-B{i:02d}", big + f" {i}.", PRIORITY=str(5 + i)) for i in range(20)]
        text, _cid, dropped = self.render(rows)
        self.assertLessEqual(len(text), gc.TIER_BUDGET["pocket"])
        self.assertEqual(dropped[0], "F-B19")
        self.assertIn("A plain public fact.", text)

    def test_priority_one_over_budget_refused(self):
        rows = [row(f"F-P{i:02d}", "y" * 240 + f" {i}.") for i in range(20)]
        with self.assertRaises(OverflowError):
            self.render(rows)

    def test_committed_cookies_fit_every_member(self):
        rows = gc.norm(gc.read_csv(gc.FACTS_CSV))
        for m in gc.MEMBERS:
            for t in gc.TIER_BUDGET:
                text, _cid, dropped = gc.render(rows, m, t, False, with_queue=False)
                self.assertLessEqual(len(text), gc.TIER_BUDGET[t])
                self.assertEqual(dropped, [], f"{m} {t}")
                self.assertEqual(gc.refusal(text.replace("\n", " ")), "", f"{m} {t}")


@unittest.skipUnless(engine_exe(), "no dottalkpp binary")
class EngineRoundTrip(unittest.TestCase):
    def test_seed_render_check(self):
        with tempfile.TemporaryDirectory() as d:
            odir = Path(d) / "owner"
            exe = str(engine_exe())
            self.assertEqual(gc.seed(odir, exe), 0)
            self.assertEqual(gc.table_rows(odir, exe), gc.norm(gc.read_csv(gc.FACTS_CSV)))
            gc.write_all(odir, gc.table_rows(odir, exe), [COPILOT], ["pocket"], False)
            self.assertEqual(gc.check(odir, exe), 0)
            (odir / "owner_facts.csv").write_text(
                ",".join(gc.COLS) + "\nO-T,fact,rules,3,owner,all,pocket,Owner test row.,owner,2026-12-18\n",
                encoding="ascii")
            self.assertEqual(gc.check(odir, exe), 3)            # table no longer matches its sources
            self.assertEqual(gc.seed(odir, exe), 0)
            self.assertEqual(gc.check(odir, exe), 0)
            shutil.rmtree(odir)


if __name__ == "__main__":
    unittest.main()
