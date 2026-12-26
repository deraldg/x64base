"""Tests for the module's checker: python -m unittest discover -s labtalk/labs/build_boats_run_a_company -p "test_*.py" """
import unittest

import check_module as cm


class CheckModule(unittest.TestCase):
    def test_the_page_tells_the_truth(self):
        ran, wrong = cm.check(None)
        self.assertEqual(wrong, [])
        self.assertGreaterEqual(ran, 15)

    def test_a_changed_line_and_a_changed_order_are_found(self):
        said = "a 1\nb 2  \nc 3\n"
        self.assertEqual(cm.missing(["a 1", "...", "c 3"], said), [])
        self.assertEqual(cm.missing(["b 2"], said), [])
        self.assertEqual(cm.missing(["b 9"], said), ["b 9"])
        self.assertEqual(cm.missing(["c 3", "a 1"], said), ["a 1"])

    def test_a_dead_link_is_found(self):
        folder = cm.PAGE.parent
        drawings = "../../../dottalkpp/data/systems/oregon_rain_forest/diagrams/index.html"
        self.assertEqual(cm.bad_links(f"[a](nowhere.md) [b]({cm.PAGE.name}) [c]({drawings}#sheet-4)", folder), ["nowhere.md"])
        self.assertEqual(cm.bad_links(f"[d]({drawings}#sheet-99)", folder), [f"{drawings}#sheet-99"])

    def test_output_without_a_command_stops(self):
        with self.assertRaises(SystemExit):
            cm.steps("```text\nhello\n```\n")


if __name__ == "__main__":
    unittest.main()
