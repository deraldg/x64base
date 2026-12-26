"""Tests for the pricing lesson: python -m unittest discover -s labtalk/labs/what_should_we_charge -p "test_*.py"

The expected values come from arithmetic on the quantity sold, not from an earlier run.
"""
import unittest

import trailer_price as tp


class TrailerPrice(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.runs = {pc: tp.rebuild(*pc) for pc in ((4600, 3700), (3000, 3700), (3000, 2400), (3700, 3700), (9000, 3700))}

    def test_trailer_line_is_quantity_times_price_and_cost(self):
        for (price, cost), r in self.runs.items():
            t = r["trailer"]
            self.assertGreater(t["sold"], 0)
            self.assertAlmostEqual(t["sales"], t["sold"] * price, 2)
            self.assertAlmostEqual(t["cost"], t["sold"] * cost, 2)

    def test_price_moves_only_the_trailer_and_the_profit(self):
        first = self.runs[4600, 3700]
        for r in self.runs.values():
            self.assertEqual(r["boat"], first["boat"])
            self.assertEqual(r["trailer"]["sold"], first["trailer"]["sold"])
            left = [x["trailer"]["sales"] - x["trailer"]["cost"] for x in (r, first)]
            self.assertAlmostEqual(r["profit"] - first["profit"], left[0] - left[1], 2)

    def test_company_facts_are_put_back(self):
        before = tp.co.PRICES[tp.TRAILER], tp.co.BOUGHT[tp.TRAILER]
        tp.rebuild(1234, 999)
        self.assertEqual(before, (tp.co.PRICES[tp.TRAILER], tp.co.BOUGHT[tp.TRAILER]))


if __name__ == "__main__":
    unittest.main()
