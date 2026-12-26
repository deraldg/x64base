"""Tests for the late boats lesson: python -m unittest discover -s labtalk/labs/who_holds_up_the_boats -p "test_*.py"

The causes are checked against other records than the ones the program reads them from.
"""
import unittest

import late_boats as lb


class LateBoats(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with lb.year_database() as db:
            cls.late, cls.boats = lb.summary(db)
            cls.full = {erg: top for erg, _spots, _year, _month, top in lb.fullness(db)}
            cls.queue = {(erg, spots, less): lb.queue_for(db, erg, spots, 8, less)
                         for erg, spots, less in (("POR-WELD", 1, True), ("POR-WELD", 1, False), ("POR-WELD", None, False),
                                                  ("POR-FIT", None, False), ("POR-FIT", 3, False))}
            # a boat order is one with a boat on it; this never looks at the runs
            cls.counted = {r[0] for r in db.execute(
                "SELECT l.SALESORDER FROM ORDER_LINES l JOIN PARTS p ON p.PART = l.PART JOIN ORDERS o ON o.SALESORDER = l.SALESORDER "
                "JOIN MOVES m ON m.SALESORDER = l.SALESORDER WHERE p.FAMILY = 'BOATS' AND m.DAY > o.WANTED")}
            cls.blocked = {r[0] for r in db.execute("SELECT SALESORDER FROM ORDERS WHERE CREDIT = 'RELEASED'")}
            # orders with a boat that was started on the very day a hull for it came off the welding floor
            cls.hull_came = {r[0] for r in db.execute(
                "SELECT r.SALESORDER FROM RUNS r JOIN MOVES u ON u.RUN = r.RUN AND u.KIND = 'USED' AND u.PART LIKE '%-HULL' "
                "JOIN MOVES b ON b.PART = u.PART AND b.DAY = u.DAY AND b.KIND = 'BUILT' WHERE r.SALESORDER IS NOT NULL")}
            # and with a boat that was started on the day a delivery from a supplier came in
            cls.part_came = {r[0] for r in db.execute(
                "SELECT r.SALESORDER FROM RUNS r JOIN MOVES u ON u.RUN = r.RUN AND u.KIND = 'USED' "
                "JOIN MOVES b ON b.PART = u.PART AND b.PLANT = u.PLANT AND b.DAY = u.DAY AND b.KIND = 'BOUGHT' "
                "WHERE r.SALESORDER IS NOT NULL")}

    def orders(self, cause):
        return {o["order"] for o in self.late if o["cause"] == cause}

    def test_every_late_order_is_there_once_with_a_cause(self):
        self.assertEqual(sorted(o["order"] for o in self.late), sorted(self.counted))
        self.assertFalse(self.orders(lb.OTHER))
        self.assertTrue(all(o["late"] > 0 for o in self.late))

    def test_causes_agree_with_other_records(self):
        self.assertTrue(self.orders(lb.HULL))
        self.assertLessEqual(self.orders(lb.HULL), self.hull_came)
        self.assertLessEqual(self.orders(lb.PART), self.part_came)
        self.assertLessEqual(self.orders(lb.CREDIT), self.blocked)

    def test_what_the_lesson_says(self):
        self.assertEqual("POR-FIT", max(self.full, key=self.full.get))
        self.assertLess(max(self.full.values()), 100)
        self.assertLess(self.full["MED-WELD"], 80)
        self.assertEqual({lb.co.MEDFORD}, {o["plant"] for o in self.late if o["cause"] == lb.HULL})
        self.assertGreater(len(self.orders(lb.HULL)), len(self.late) / 2)
        # five of Portland's late orders waited for the same delivery of coating
        coat = [o for o in self.late if o["missing"] == ["RM-COATING"]]
        self.assertEqual((5, {lb.co.PORTLAND}), (len(coat), {o["plant"] for o in coat}))

    def test_more_hulls_end_the_waiting_and_facts_are_put_back(self):
        before = dict(lb.co.OPENING_STOCK)
        with lb.year_database(more_hulls=5) as db:
            late, boats = lb.summary(db)
        self.assertAlmostEqual(self.boats, boats, delta=3)      # a boat more or less may leave before the year ends
        self.assertLess(len(late), len(self.late))
        self.assertFalse([o for o in late if o["cause"] == lb.HULL])
        self.assertEqual(before, lb.co.OPENING_STOCK)

    def test_waiting_for_a_spot_by_hand(self):
        jobs = [(0, 8), (0, 8), (1, 8), (9, 4)]     # each fills a day of 8 hours, the last one half a day
        self.assertEqual([0, 1, 1, 0], lb.turns(jobs, 1, 8))
        self.assertEqual([0, 0, 0, 0], lb.turns(jobs, 2, 8))
        self.assertEqual([0, 0.5, 0, 0], lb.turns(jobs, 1, 16))

    def test_when_a_spot_is_needed(self):
        # one welder was enough for the skiffs and is not enough with the sleds; two are
        need, waited, longest = 2, 3, 4
        self.assertLess(self.queue["POR-WELD", 1, True][need], 100)
        self.assertLess(self.queue["POR-WELD", 1, True][longest], 1)
        self.assertGreater(self.queue["POR-WELD", 1, False][need], 100)
        self.assertLess(self.queue["POR-WELD", None, False][longest], 1)
        # final assembly has free hours over the year, and boats would still wait for a spot
        fit, more = self.queue["POR-FIT", None, False], self.queue["POR-FIT", 3, False]
        self.assertEqual(2, fit[1])
        self.assertLess(fit[need], 60)
        self.assertGreater(fit[waited], 30)
        self.assertLess(more[waited], fit[waited] / 3)


if __name__ == "__main__":
    unittest.main()
