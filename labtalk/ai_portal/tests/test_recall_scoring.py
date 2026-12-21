# @dottalk.file v1
# subsystem: ai_portal
# layer: test
# owns: unit tests for free-text recall routing by meaningful terms, not filler words
# project: project.x64base.runtime
# lane: AIF-082
# owner: member.derald
# status: candidate
# entry: python -m unittest labtalk/ai_portal/tests/test_recall_scoring.py
# invoked_by: manual
"""Free-text recall must route by meaningful terms, not by filler words.

Regression for the scoring bug fixed 2026-11-30: the old matcher counted raw
token overlap, so "how do I verify that a DBF write landed" scored on "a", "or"
and "to" and resolved to use_bbs_or_chat. Runs against the live recall graph.
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

LABTALK_ROOT = Path(__file__).resolve().parents[2]
if str(LABTALK_ROOT) not in sys.path:
    sys.path.insert(0, str(LABTALK_ROOT))

from ai_portal import recall


class RecallScoringTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.triggers = recall.load(recall.repo_root())["triggers"]

    def resolve(self, query: str) -> list[str]:
        return [t["id"] for t in recall.best_triggers(query, self.triggers)]

    def test_filler_words_do_not_route(self) -> None:
        self.assertEqual(self.resolve("how do I verify that a DBF write landed"),
                         ["trigger.read_write_dbf"])

    def test_explicit_trigger_id_wins(self) -> None:
        self.assertEqual(self.resolve("review_lane"), ["trigger.review_lane"])
        self.assertEqual(self.resolve("trigger.onboard"), ["trigger.onboard"])

    def test_new_documentation_triggers(self) -> None:
        self.assertEqual(self.resolve("regenerate the developer manual"),
                         ["trigger.manualgen"])
        self.assertEqual(self.resolve("check selfdoc lineage"), ["trigger.selfdoc"])
        self.assertEqual(self.resolve("work on the pydottalk binding"),
                         ["trigger.python_companion"])

    def test_only_filler_matches_nothing(self) -> None:
        self.assertEqual(self.resolve("how do I"), [])


if __name__ == "__main__":
    unittest.main()
