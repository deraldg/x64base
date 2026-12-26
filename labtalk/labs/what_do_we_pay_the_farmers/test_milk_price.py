"""Tests for the milk price lesson: python -m unittest discover -s labtalk/labs/what_do_we_pay_the_farmers -p "test_*.py"

What the farms get is checked against their bills, which the program does not read, and the profit against the company's own statements.
"""
import contextlib
import io
import unittest

import milk_price as mp
import ltc_books
from company_kit.books import Books


class MilkPrice(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.years = {}
        for name, prices in {"now": (None, None), "43": (43, None), "50": (50, None), "50 and 6.10": (50, 6.10)}.items():
            with mp.year_database(*prices) as db:
                cls.years[name] = (mp.farms(db), mp.creamery(db))
                if name == "now":
                    cls.billed = db.execute("SELECT SUM(l.AMOUNT) FROM BILL_LINES l JOIN PURCH_LINES p ON p.PURCHASE = l.PURCHASE AND p.LINE = l.PURCH_LINE WHERE p.PART = ?", (mp.co.MILK,)).fetchone()[0]
                    # milk that came in the last days of December is billed in January
                    cls.not_billed = db.execute("SELECT SUM(m.VALUE) FROM MOVES m WHERE m.KIND = 'BOUGHT' AND m.PART = ? AND NOT EXISTS "
                                                "(SELECT 1 FROM BILL_LINES l WHERE l.PURCHASE = m.PURCHASE AND l.PURCH_LINE = m.PURCH_LINE)", (mp.co.MILK,)).fetchone()[0] or 0
                    books = Books(db.execute("PRAGMA database_list").fetchone()[2], ltc_books.LINES)
                    cls.books_profit = books.profit / 100 + db.execute("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '660000'").fetchone()[0]
                    books.conn.close()

    def test_the_farms_get_what_they_billed(self):
        self.assertAlmostEqual(self.billed + self.not_billed, sum(d for _n, _p, d in self.years["now"][0]), delta=1)

    def test_profit_is_the_one_in_the_books(self):
        self.assertAlmostEqual(self.books_profit, self.years["now"][1][2], 2)

    def test_what_the_lesson_says(self):
        self.assertEqual([("Marsh Hawk Dairy", 543249, 228165), ("Two Gates Farm", 362424, 152218), ("Quiet Heifer Dairy", 181156, 76086)],
                         [(n, round(p), round(d)) for n, p, d in self.years["now"][0]])
        self.assertEqual({"now": 12860, "43": 2209, "50": -72421, "50 and 6.10": 12882}, {name: round(c[2]) for name, (_f, c) in self.years.items()})

    def test_dearer_milk_is_paid_by_the_creamery_alone(self):
        """The same milk, the same sales: all that the farms gain, the creamery loses, but for milk that is still on the shelf in what it made."""
        (farms, (sales, pay, profit)), (more, (sales_50, pay_50, profit_50)) = self.years["now"], self.years["50"]
        self.assertEqual((sales, pay), (sales_50, pay_50))
        self.assertEqual([p for _n, p, _d in farms], [p for _n, p, _d in more])
        gained = sum(d for *_x, d in more) - sum(d for *_x, d in farms)
        self.assertAlmostEqual(gained, profit - profit_50, delta=gained * 0.03)

    def test_the_company_is_left_as_it_was(self):
        self.assertEqual((42.0, 5.70), (mp.co.BOUGHT[mp.co.MILK][mp.PLANNED_PRICE], mp.co.PRICES[mp.co.YOGURT]))

    def test_prices_that_make_no_sense(self):
        for words in (["--milk=-1"], ["--tub=0"], ["--farm-cost=nan"]):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                mp.main(words)


if __name__ == "__main__":
    unittest.main()
