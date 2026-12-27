"""The cards on x64base.com/products/labtalk come from sample_companies_v1.json.

The first test is the reason for the file: a new company with an app may not be
forgotten. It gets a card, or a line in `without_card` that says why not.
"""
import json
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
REGISTRY = ROOT / "labtalk/registries/sample_companies_v1.json"
PICTURES = ROOT / "labtalk/registries/sample_companies"
DOC = json.loads(REGISTRY.read_text(encoding="utf-8"))


class SampleCompanies(unittest.TestCase):
    def test_every_company_with_an_app_is_accounted_for(self):
        listed = {row["home"] for row in DOC["cards"] + DOC["without_card"]}
        have = {
            p.parent.relative_to(ROOT).as_posix()
            for p in (ROOT / "dottalkpp/data/systems").glob("*/app")
            if p.is_dir()
        }
        self.assertEqual(sorted(have - listed), [], "no card, and no reason in without_card")

    def test_rows_are_complete(self):
        ids = [c["id"] for c in DOC["cards"]]
        self.assertEqual(len(ids), len(set(ids)))
        for card in DOC["cards"]:
            for key in ("id", "name", "makes", "hook", "home", "href", "open"):
                self.assertTrue(card[key].strip(), f"{card['id']}: {key}")
            for link in [card, *card["links"]]:
                self.assertTrue(link["href"].startswith("/"), link["href"])
        for row in DOC["cards"] + DOC["without_card"]:
            self.assertTrue((ROOT / row["home"]).is_dir(), row["home"])
        for row in DOC["without_card"]:
            self.assertTrue(row["why"].strip())

    def test_every_card_has_its_picture_and_no_picture_is_left_over(self):
        want = {f"{c['id']}.svg" for c in DOC["cards"]}
        self.assertEqual({p.name for p in PICTURES.iterdir()}, want)
        for name in want:
            svg = ET.parse(PICTURES / name).getroot()
            self.assertEqual(svg.get("viewBox"), "0 0 320 180", name)


if __name__ == "__main__":
    unittest.main()
