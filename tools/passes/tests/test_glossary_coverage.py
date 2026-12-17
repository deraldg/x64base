"""Tests for tools/passes/glossary_coverage.py (glossary coverage, AIF-193, owner 2026-12-13)."""
from __future__ import annotations

import importlib.util
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
spec = importlib.util.spec_from_file_location("glossary_coverage", HERE.parent / "glossary_coverage.py")
gc = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gc)

GLOSSARY = """# AI Glossary

## Terms

- **AIF (lane number)** -- AIF-193 and friends.
- **ruling letters** -- P-a..P-j, lane-local.
- **gold standard** -- owner 2026-12-09.
- **conch** -- the right to write.
- Reached from `trigger.onboard`.
"""

REGISTER = """KIND,TERM,DECISION,NOTE,DECIDED_BY,DATE
id,P-,alias:ruling letters,,t,2026-12-13
id,M-,alias:ruling letters,,t,2026-12-13
id,Q-,alias:queue ids,,t,2026-12-13
id,X-,alias:queue ids,,t,2026-12-13
id,SHA-,not-ours,,t,2026-12-13
phrase,yes,not-a-term,,t,2026-12-13
phrase,gold standard,term,,t,2026-12-13
phrase,intake row,term,,t,2026-12-13
abbrev,conch,term,,t,2026-12-13
abbrev,Tier 0,term,,t,2026-12-13
"""

DOC = """Uses AIF-001, OI-002, P-a, M-b, Q-01, X-02, SHA-1, member.derald.
"yes" and **gold standard** and **intake row** and **mystery phrase**.
"""

RECALL = "triggers:\n  - id: trigger.onboard\n  - id: trigger.where_is\n"


class Tree:
    def __enter__(self):
        self.d = tempfile.TemporaryDirectory()
        r = Path(self.d.name)
        (r / "labtalk/ai_portal").mkdir(parents=True)
        (r / "labtalk/registries").mkdir(parents=True)
        (r / "docs/ai-friendly").mkdir(parents=True)
        (r / gc.GLOSSARY).write_text(GLOSSARY, encoding="utf-8")
        (r / gc.REGISTER).write_text(REGISTER, encoding="utf-8")
        (r / gc.RECALL).write_text(RECALL, encoding="utf-8")
        for n in range(3):                        # MIN_DOCS documents use everything
            (r / f"docs/ai-friendly/d{n}.md").write_text(DOC, encoding="utf-8")
        (r / "labtalk/ai_portal/TIER0_STATE.md").write_text("OI-9 ZZZ-001 " * 5, encoding="utf-8")
        return r

    def __exit__(self, *a):
        self.d.cleanup()


class Coverage(unittest.TestCase):
    def test_identifier_families(self):
        with Tree() as r:
            c = gc.coverage(r)["id"]
            self.assertIn("AIF-", c["covered"])                  # named in a term head
            self.assertIn("ruling letters", c["covered"])        # alias target named
            self.assertIn("OI-", c["missing"])
            self.assertIn("member.", c["missing"])
            self.assertIn("queue ids (Q-, X-)", c["missing"])    # one gap for the convention
            self.assertNotIn("SHA-", c["need"])                   # not-ours is dropped
            self.assertNotIn("ZZZ-", c["docs"])                   # generated files are out of scope

    def test_triggers_read_from_the_recall_graph(self):
        with Tree() as r:
            c = gc.coverage(r)["trigger"]
            self.assertEqual(c["covered"], ["onboard"])           # named anywhere in the index
            self.assertEqual(c["missing"], ["where_is"])

    def test_phrases_decided_once(self):
        with Tree() as r:
            c = gc.coverage(r)["phrase"]
            self.assertIn("gold standard", c["covered"])
            self.assertIn("intake row", c["missing"])             # decided term, not yet written
            self.assertEqual(c["undecided"], ["mystery phrase"])
            self.assertNotIn("yes", c["need"])

    def test_abbreviations_are_curated_not_harvested(self):
        with Tree() as r:
            c = gc.coverage(r)["abbrev"]
            self.assertEqual(sorted(c["need"]), ["Tier 0", "conch"])
            self.assertEqual(c["missing"], ["Tier 0"])

    def test_findings_are_review_only(self):
        with Tree() as r:
            f = gc.findings(gc.coverage(r))
            self.assertTrue(f)
            self.assertEqual({x["severity"] for x in f}, {"REVIEW"})
            keys = {x["key"] for x in f}
            self.assertIn("PASS.GLOSSARY:coverage:phrase:undecided", keys)

    def test_register_is_well_formed(self):
        reg = gc.read_register(REPO)
        self.assertTrue(reg)
        for (kind, term), row in reg.items():
            self.assertIn(kind, gc.KINDS, term)
            d = row["DECISION"].strip()
            self.assertTrue(d in ("term", "not-ours", "not-a-term") or d.startswith("alias:"), (term, d))

    def test_real_tree(self):
        cov = gc.coverage(REPO)
        self.assertGreater(len(cov["id"]["need"]), 0)
        self.assertGreater(len(cov["trigger"]["need"]), 0)


class Noise(unittest.TestCase):
    """2026-12-17: untracked generated manuals on Grimwood fed 'cmd-loop' etc. in as phrases."""

    def test_untracked_files_are_not_harvested(self):
        import subprocess
        with Tree() as r:
            g = lambda *a: subprocess.run(["git", "-C", str(r), *a], check=True, capture_output=True)
            g("init", "-q")
            g("add", "docs", "labtalk")
            for n in range(3):         # untracked copies, like an old assembled-manual run folder
                (r / f"docs/ai-friendly/copy{n}.md").write_text('"cmd-loop" and "cmd-tuple"', encoding="utf-8")
            files = {p.name for p in gc.scope_files(r)}
            self.assertIn("d0.md", files)
            self.assertNotIn("copy0.md", files)
            self.assertNotIn("cmd-loop", gc.harvest(r)["phrase"])

    def test_long_lists_are_capped(self):
        text = gc.capped([f"t{i}" for i in range(gc.MAX_LIST + 5)])
        self.assertIn("... and 5 more", text)
        self.assertNotIn(f"t{gc.MAX_LIST}", text.split("...")[0])
        self.assertEqual(gc.capped(["a", "b"]), "a; b")


if __name__ == "__main__":
    unittest.main()
