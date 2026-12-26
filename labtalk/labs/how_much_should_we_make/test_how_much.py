"""Tests for the lesson on how much to make: python -m unittest discover -s labtalk/labs/how_much_should_we_make -p "test_*.py"

What ran short is checked against the bills, which the program does not read, and the profit against the company's own statements.
"""
import contextlib
import io
import unittest

import how_much as hm
import ltc_books
from company_kit.books import Books


class HowMuch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.answers = {}
        for weeks in (0.5, 1, 1.25, 3):
            with hm.year_database(weeks) as db:
                cls.answers[weeks] = hm.answers(db)
                if weeks == 1:
                    cls.kinds, cls.one = hm.by_kind(db), hm.one_yogurt(db)
                    # sales on the bills, back into tubs at the price on the order; what left in the last days of December is billed in January
                    cls.billed = dict(db.execute("SELECT e.PART, -SUM(e.AMOUNT) FROM ENTRY_LINES e WHERE e.ACCOUNT = '400000' GROUP BY 1"))
                    cls.not_billed = dict(db.execute("SELECT PART, -SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED' AND SALESORDER NOT IN (SELECT SALESORDER FROM INVOICES) GROUP BY 1"))
                    # short again, one order at a time: every order that left, and orders of yogurt that were due and could not leave at all
                    sent = dict(((o, p), q) for o, p, q in db.execute("SELECT SALESORDER, PART, -SUM(QTY) FROM MOVES WHERE KIND = 'SHIPPED' GROUP BY 1, 2"))
                    left = {o for o, _p in sent}
                    cls.one_by_one = sum(q - sent.get((o, p), 0) for o, p, q, wanted, held in db.execute(
                        "SELECT l.SALESORDER, l.PART, l.QTY, o.WANTED, o.CREDIT FROM ORDER_LINES l JOIN ORDERS o ON o.SALESORDER = l.SALESORDER")
                        if p in hm.co.YOGURTS and (o in left or (held != "BLOCKED" and wanted < "2026")))
                    cls.planned = dict(db.execute("SELECT PART, COST / COST_PER FROM STOCK"))
                    books = Books(db.execute("PRAGMA database_list").fetchone()[2], ltc_books.LINES)
                    cls.books_profit = books.profit / 100 + db.execute("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '660000'").fetchone()[0]
                    books.conn.close()

    def test_what_was_sent_is_what_was_billed(self):
        price = {name: pays for name, pays, *_x in self.one}
        for part, (name, _filled, _ordered, sent, *_y) in zip(hm.co.MAKES, self.kinds):
            if name in price:
                self.assertAlmostEqual(self.billed[part] / price[name], sent - self.not_billed.get(part, 0), delta=sent * 0.002)      # a price is rounded to a cent

    def test_short_counted_one_order_at_a_time(self):
        self.assertEqual(self.one_by_one, self.answers[1][1])

    def test_a_tub_costs_what_the_shelf_says(self):
        for part, (_name, _pays, parts, hours) in zip(hm.co.YOGURTS, self.one):
            whey = sum(q * hm.co.PRICES[w] for w, q in hm.co.ALSO_MAKES.get(part, {}).items())      # the whey carries its own part of the cost
            self.assertAlmostEqual(self.planned[part], parts + hours - whey, delta=0.011)

    def test_profit_is_the_one_in_the_books(self):
        self.assertAlmostEqual(self.books_profit, self.answers[1][3], 2)

    def test_what_the_lesson_says(self):
        self.assertEqual([(62, 86796, 168, -90981), (27, 14928, 5, 12860), (13, 1776, 79, 14588), (0, 3150, 17272, -20663)],
                         [tuple(round(x) for x in self.answers[w]) for w in (0.5, 1, 1.25, 3)])

    def test_the_company_is_left_as_it_was(self):
        self.assertEqual(1.0, hm.co.LEFTOVER[hm.co.CHEESE])

    def test_weeks_that_make_no_sense(self):
        for weeks in ("-1", "99", "nan"):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                hm.main([f"--weeks={weeks}"])


if __name__ == "__main__":
    unittest.main()
