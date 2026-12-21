#!/usr/bin/env python3
"""Draft translations for PASS.MSG.SERVICE (2026-12-21).

Owner ruling P-h (2026-12-10): a draft translation ships marked draft and the
engine keeps showing English until the owner accepts it. Drafts therefore live
in docs/messaging/drafts/message_text_drafts.csv, which the engine never reads,
and message_inventory.py checks them against the compiled registry.
Run: python -m unittest tools/fullstack_docs/tests/test_message_drafts.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools" / "fullstack_docs"))
import message_inventory as mi  # noqa: E402

EN = "Found at {recno}."


def registry() -> dict:
    return {"enum": ["SeekFoundAtText", "RollbackDiscardedText", "Other"],
            "defs": {},
            "texts": {("SeekFoundAtText", "en-US"): {"text": EN, "conditional": False},
                      ("RollbackDiscardedText", "en-US"): {"text": "x", "conditional": False},
                      ("RollbackDiscardedText", "es"): {"text": "y", "conditional": False},
                      ("RollbackDiscardedText", "fr"): {"text": "y", "conditional": False},
                      ("RollbackDiscardedText", "it"): {"text": "y", "conditional": False},
                      ("Other", "en-US"): {"text": "z", "conditional": False}}}


def row(eid="SeekFoundAtText", loc="es", text="Encontrado en {recno}.", h=None,
        status="draft") -> dict:
    return {"ENUMNAME": eid, "LOCALE": loc, "STATUS": status,
            "EN_SHA256": h if h is not None else mi.sha(EN), "TEXT": text}


class DraftChecks(unittest.TestCase):
    def problems(self, rows):
        return [p["problem"] for p in mi.check_drafts(registry(), rows)["problems"]]

    def test_good_draft_counts_per_locale(self):
        r = mi.check_drafts(registry(), [row(), row(loc="fr", text="Trouvé en {recno}.")])
        self.assertEqual(r["problems"], [])
        self.assertEqual(r["per_locale"], {"es": 1, "fr": 1})

    def test_placeholder_mismatch(self):
        self.assertIn("placeholders differ from en-US",
                      self.problems([row(text="Encontrado en {rec}.")]))

    def test_stale_english(self):
        self.assertIn("en-US text changed since this draft was written",
                      self.problems([row(h="0" * 64)]))

    def test_unknown_id_locale_duplicate_status(self):
        p = self.problems([row(eid="Nope"), row(loc="xx"), row(loc="en-US"),
                           row(), row(), row(loc="it", status="accepted")])
        self.assertIn("unknown MessageId", p)
        self.assertEqual(p.count("locale is not a registry translation locale"), 2)
        self.assertIn("duplicate draft row", p)
        self.assertTrue(any(x.startswith("status 'accepted'") for x in p))

    def test_already_translated(self):
        self.assertIn("already translated in the registry; drop the draft row",
                      self.problems([row(eid="RollbackDiscardedText", h=mi.sha("x"),
                                         text="y")]))

    def test_unescape(self):
        self.assertEqual(mi._unescape_draft("a\\nb\\\\c"), "a\nb\\c")


class TreeDrafts(unittest.TestCase):
    def test_tree_draft_file_is_valid(self):
        reg = mi.read_registry(REPO)
        r = mi.check_drafts(reg, mi.read_drafts(REPO))
        self.assertEqual(r["problems"], [], r["problems"][:5])


if __name__ == "__main__":
    unittest.main()
