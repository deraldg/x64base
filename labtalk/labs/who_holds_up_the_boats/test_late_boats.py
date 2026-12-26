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
            cls.queue = {(spots, extra): lb.welding_queue(db, spots, 8, extra) for spots in (1, 2) for extra in (0, 30)}
            # a boat order is one with a boat on it; this never looks at the runs
            cls.counted = {r[0] for r in db.execute(
                "SELECT p.VBELN FROM VBAP p JOIN PARTS x ON x.PART = p.MATNR JOIN VBAK k ON k.VBELN = p.VBELN "
                "JOIN LIPS i ON i.VGBEL = p.VBELN JOIN LIKP l ON l.VBELN = i.VBELN "
                "WHERE x.FAMILY = 'BOATS' AND l.WADAT_IST > k.VDATU")}
            cls.blocked = {r[0] for r in db.execute("SELECT VBELN FROM VBAK WHERE CMGST = 'D'")}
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
        self.assertEqual("POR-WELD", max(self.full, key=self.full.get))
        self.assertGreater(self.full["POR-WELD"], 100)
        self.assertLess(self.full["MED-WELD"], 80)
        self.assertEqual({lb.co.MEDFORD}, {o["plant"] for o in self.late if o["cause"] == lb.HULL})
        self.assertGreater(len(self.orders(lb.HULL)), len(self.late) - len(self.orders(lb.HULL)) - len(self.orders(lb.CREDIT)))

    def test_more_hulls_end_the_waiting_and_facts_are_put_back(self):
        before = dict(lb.co.OPENING_STOCK)
        with lb.year_database(more_hulls=5) as db:
            late, boats = lb.summary(db)
        self.assertEqual(self.boats, boats)
        self.assertLess(len(late), len(self.late))
        self.assertFalse([o for o in late if o["cause"] == lb.HULL])
        self.assertEqual(before, lb.co.OPENING_STOCK)

    def test_waiting_for_a_spot_by_hand(self):
        jobs = [(0, 8), (0, 8), (1, 8), (9, 4)]     # each fills a day of 8 hours, the last one half a day
        self.assertEqual([0, 1, 1, 0], lb.turns(jobs, 1, 8))
        self.assertEqual([0, 0, 0, 0], lb.turns(jobs, 2, 8))
        self.assertEqual([0, 0.5, 0, 0], lb.turns(jobs, 1, 16))

    def test_thirty_more_hulls_need_a_second_spot(self):
        self.assertLess(self.queue[1, 0][1], 100)
        self.assertGreater(self.queue[1, 30][1], 100)
        self.assertLess(self.queue[2, 30][2], 1)


if __name__ == "__main__":
    unittest.main()
