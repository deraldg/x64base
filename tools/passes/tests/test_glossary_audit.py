"""Tests for tools/passes/glossary_audit.py (PASS.GLOSSARY.CHECK, AIF-193)."""
from __future__ import annotations

import importlib.util
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
spec = importlib.util.spec_from_file_location("glossary_audit", HERE.parent / "glossary_audit.py")
ga = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ga)

GLOSSARY = """# AI Glossary

## Homed section (coined 2026-08-10)

- **alpha** -- the first term.
- **beta** -- the second term, see `docs/real.md`.
- Home: `docs/real.md`.

## Loose terms

- **gamma** -- no pointer at all.
- **delta** -- owner 2026-12-01, cites `docs/gone.md`.
- **epsilon** -- reached through AIF-082.
"""

PRODUCT = """term_id,canonical_term,short_definition,student_note,user_note,developer_note,aliases,legacy_terms,related_topics,evidence_class,review_status,owner_lane,do_not_confuse_with
TERM.A,Alpha,first,,,,Al,,,,GREEN,MDO,
TERM.B,Beta,second,,,,Alpha,,,,GREEN,MDO,
TERM.A,Gamma,,,,,,,,,GREEN,MDO,
"""


class Tree:
    def __init__(self, glossary=GLOSSARY, product=PRODUCT):
        self.d = tempfile.TemporaryDirectory()
        self.root = Path(self.d.name)
        (self.root / "labtalk/ai_portal").mkdir(parents=True)
        (self.root / "labtalk/ai_portal/AI_GLOSSARY_V1.md").write_text(glossary, encoding="utf-8")
        (self.root / "docs/glossary").mkdir(parents=True)
        (self.root / "docs/glossary/glossary_master_v0.csv").write_text(product, encoding="utf-8")
        (self.root / "docs/real.md").write_text("x", encoding="utf-8")
        (self.root / "tools/fullstack_docs").mkdir(parents=True)
        shutil.copy(REPO / "tools/fullstack_docs/glossary_sync.py", self.root / "tools/fullstack_docs/")

    def __enter__(self):
        return self.root

    def __exit__(self, *a):
        self.d.cleanup()


def keys(res):
    return {f["key"]: f for f in res["findings"]}


class Glossary(unittest.TestCase):
    def test_section_home_and_credit_are_inherited(self):
        with Tree() as root:
            res = ga.audit(root, site=None)
            homeless = keys(res)["PASS.GLOSSARY:homeless"]["text"]
            uncredited = keys(res)["PASS.GLOSSARY:uncredited"]["text"]
            self.assertIn("gamma", homeless)
            for t in ("alpha", "beta", "delta", "epsilon"):
                self.assertNotIn(t, homeless)          # section Home:, a path, an AIF pointer
            self.assertEqual(res["homeless"], 1)
            self.assertNotIn("alpha", uncredited)      # the section heading carries the date
            self.assertNotIn("delta", uncredited)      # the entry says owner + date
            self.assertIn("gamma", uncredited)

    def test_dead_cited_path(self):
        with Tree() as root:
            k = keys(ga.audit(root, site=None))
            self.assertIn("PASS.GLOSSARY:dead-path:docs/gone.md", k)
            self.assertNotIn("PASS.GLOSSARY:dead-path:docs/real.md", k)

    def test_product_glossary_consistency(self):
        with Tree() as root:
            k = keys(ga.audit(root, site=None))
            self.assertIn("PASS.GLOSSARY:product:dup-id:TERM.A", k)
            self.assertIn("PASS.GLOSSARY:product:alias-is-canonical:alpha", k)
            self.assertIn("PASS.GLOSSARY:product:empty:TERM.A", k)   # Gamma has no definition

    def test_unparseable_bullet_is_a_fail(self):
        with Tree(glossary=GLOSSARY + "- **broken term with no close\n- **ok** -- fine, owner 2026-01-01, AIF-001.\n") as root:
            res = ga.audit(root, site=None)
            self.assertEqual(ga.worst(res["findings"]), "FAIL")
            self.assertIn("PASS.GLOSSARY:parse", keys(res))

    def test_site_drift_is_review_weekly_and_fail_in_the_push(self):
        with Tree() as root, tempfile.TemporaryDirectory() as s:
            site = Path(s)
            (site / ga.SITE_PAGE).parent.mkdir(parents=True)
            (site / ga.SITE_PAGE).write_text("stale page, no anchor\n", encoding="utf-8")
            weekly = keys(ga.audit(root, site=site))["PASS.GLOSSARY:site-drift"]
            push = keys(ga.audit(root, site=site, push=True))["PASS.GLOSSARY:site-drift"]
            self.assertEqual((weekly["severity"], push["severity"]), ("REVIEW", "FAIL"))

    def test_site_in_sync_after_emit(self):
        with Tree() as root, tempfile.TemporaryDirectory() as s:
            site = Path(s)
            out = site / ga.SITE_PAGE
            out.parent.mkdir(parents=True)
            import subprocess
            r = subprocess.run([sys.executable, str(root / "tools/fullstack_docs/glossary_sync.py"), "emit",
                                "--source-root", str(root), "--out", str(out)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            res = ga.audit(root, site=site, push=True)
            self.assertNotIn("PASS.GLOSSARY:site-drift", keys(res))
            self.assertIn("public index in sync", res["notes"])

    def test_no_site_is_a_note_not_a_finding(self):
        with Tree() as root:
            res = ga.audit(root, site=None)
            self.assertNotIn("PASS.GLOSSARY:site-drift", keys(res))
            self.assertIn("site tree not found", res["notes"][0])

    def test_new_coined_term_candidates(self):
        with Tree() as root:
            doc = root / "docs/new.md"
            doc.write_text("We use **widgetry** as the house term for it. And **alpha** is coined here too.\n")
            ga_changed = ga.changed_docs
            ga.changed_docs = lambda r, d: [doc]
            try:
                k = keys(ga.audit(root, site=None))
            finally:
                ga.changed_docs = ga_changed
            self.assertIn("PASS.GLOSSARY:new:widgetry", k)
            self.assertNotIn("PASS.GLOSSARY:new:alpha", k)       # already in the glossary

    def test_missing_glossary_fails(self):
        with tempfile.TemporaryDirectory() as d:
            res = ga.audit(Path(d), site=None)
            self.assertEqual(ga.worst(res["findings"]), "FAIL")

    def test_real_tree_reads_every_term(self):
        res = ga.audit(REPO, site=None)
        self.assertGreater(res["terms"], 0)
        self.assertNotIn("PASS.GLOSSARY:parse", keys(res))


if __name__ == "__main__":
    unittest.main()
