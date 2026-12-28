"""The storyboard page on x64base.com and its lesson pages come from storyboard_chain_v1.json.

The first test is the reason for the file: a new lesson of the chain may not be forgotten. A lesson belongs to the
chain when it has a section "Through History".
"""
import json
import re
import unittest
from pathlib import Path

import yaml

ROOT = Path(__file__).resolve().parents[3]
LESSONS = ROOT / "labtalk/lessons/student"
DOC = json.loads((ROOT / "labtalk/registries/storyboard_chain_v1.json").read_text(encoding="ascii"))
REGISTRY = {row["id"]: row for row in yaml.safe_load((ROOT / "labtalk/registries/lessons.yaml").read_text(encoding="utf-8"))["lessons"]}


def page(stop):
    return ROOT / "labtalk" / REGISTRY[stop["lesson"]]["path"]


class StoryboardChain(unittest.TestCase):
    def test_every_lesson_of_the_chain_is_a_stop(self):
        have = {p.name for p in LESSONS.glob("*.md") if "\n## Through History\n" in p.read_text(encoding="utf-8")}
        self.assertEqual({page(s).name for s in DOC["stops"]}, have)

    def test_rows_are_complete_and_agree_with_the_lesson_registry(self):
        for stop in DOC["stops"]:
            with self.subTest(stop["lesson"]):
                self.assertEqual(stop["title"], REGISTRY[stop["lesson"]]["title"])
                for key in ("stage", "scene", "trap"):
                    self.assertTrue(stop[key].strip(), key)
                if "try" in stop:
                    self.assertTrue((ROOT / stop["try"]["file"]).is_file())

    def test_the_lines_shown_were_really_printed(self):
        for stop in DOC["stops"]:
            printed = iter(line.strip() for line in (ROOT / stop["shows"]["run"]).read_text(encoding="utf-8").splitlines())
            for line in stop["shows"]["lines"]:
                with self.subTest(stop["title"], line=line):
                    self.assertIn(line, printed)  # reading on from the line before keeps them in order

    def test_each_lesson_leads_to_the_next(self):
        for here, after in zip(DOC["stops"], DOC["stops"][1:]):
            section = re.search(r"\n## Through History\n(.*?)\n## ", page(here).read_text(encoding="utf-8"), re.S).group(1)
            with self.subTest(here["title"]):
                self.assertIn(f"]({page(after).name})", section)


if __name__ == "__main__":
    unittest.main()
