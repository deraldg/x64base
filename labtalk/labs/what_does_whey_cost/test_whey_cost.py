"""Tests for the whey lesson: python -m unittest discover -s labtalk/labs/what_does_whey_cost -p "test_*.py"

The split is checked against the page of the creamery's own books, and the year's profit against the company's own statements.
"""
import contextlib
import io
import unittest

import whey_cost as wc
import ltc_books
from company_kit.books import Books


def text(*words):
    with contextlib.redirect_stdout(io.StringIO()) as out:
        code = wc.main(list(words))
    return code, out.getvalue()


class WheyCost(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.years = {}
        for name, how in {"as it is": {}, "no cheese": {"cheese": False}, "free whey": {"free_whey": True}}.items():
            with wc.year_database(**how) as db:
                cls.years[name] = wc.year(db)
                if not how:
                    cls.whole = sum(c for _n, c in wc.vat_cost(db))
                    cls.hours = db.execute("SELECT SUM(s.MINUTES) * ? / 60 FROM BOM_STEPS s JOIN BOMS b ON b.BOM = s.BOM WHERE b.PART = ?", (wc.WHEELS, wc.co.CHEESE)).fetchone()[0]
                    cls.labor = wc.vat_cost(db)[-1][1]
                    file = db.execute("PRAGMA database_list").fetchone()[2]
                    books = Books(file, ltc_books.LINES)
                    cls.books_profit = books.profit / 100
                    cls.tax = db.execute("SELECT SUM(AMOUNT) FROM ENTRY_LINES WHERE ACCOUNT = '660000'").fetchone()[0]
                    cls.ways = ltc_books.whey_three_ways(books)[3]
                    books.conn.close()

    def test_the_hours_are_what_the_parts_leave(self):
        self.assertAlmostEqual(self.hours * wc.co.LABOR_RATE, self.labor, delta=1)      # planned costs are rounded to a cent for each wheel
        self.assertAlmostEqual(1884.24, self.whole, 2)

    def test_the_splits_are_those_of_the_books(self):
        for way, row in zip(("sales", "nothing", "weight"), self.ways):
            share = wc.whey_share(way, self.whole)
            self.assertIn(f"| ${share:,.0f} | ${(self.whole - share) / wc.WHEELS:,.2f} |", row)

    def test_the_vat_earns_the_same_however_it_is_split(self):
        last = {text("--split", way)[1].splitlines()[-1] for way in ("nothing", "sales", "worth", "weight", "300")}
        self.assertEqual(1, len(last))
        self.assertTrue(last.pop().endswith("1,771.20"))

    def test_the_year(self):
        now, without, free = (self.years[n] for n in ("as it is", "no cheese", "free whey"))
        self.assertAlmostEqual(self.books_profit + self.tax, now["profit before business tax"], 2)
        self.assertEqual((27, 0), (now["vats of cheese"], without["vats of cheese"]))
        self.assertEqual((12860, -20663, 11230), tuple(round(y["profit before business tax"]) for y in (now, without, free)))
        self.assertEqual((5, 17272), (now["tubs and cups too old to send"], without["tubs and cups too old to send"]))
        # what the vat's cost was made of is paid with cheese or without it
        for paid in ("pay for hours worked", "paid to the farms for milk"):
            self.assertLess(abs(1 - without[paid] / now[paid]), 0.01)
        # free whey costs exactly what the farm had paid
        lost = now["profit before business tax"] - free["profit before business tax"]
        self.assertAlmostEqual(now["pounds of whey sold"] * wc.co.PRICES[wc.co.WHEY], lost, 0)

    def test_the_company_is_left_as_it_was(self):
        self.assertEqual((0.01, 1.0), (wc.co.PRICES[wc.co.WHEY], wc.co.LEFTOVER[wc.co.CHEESE]))

    def test_words_and_sums_that_make_no_sense(self):
        for way in ("pigs", "9999", "-5", "nan"):
            self.assertEqual(1, text(f"--split={way}")[0])


if __name__ == "__main__":
    unittest.main()
