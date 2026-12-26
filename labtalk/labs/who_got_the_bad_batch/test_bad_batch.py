"""Tests for the bad batch lesson: python -m unittest discover -s labtalk/labs/who_got_the_bad_batch -p "test_*.py"

The recall is checked against ltc_recall.py, the creamery's own count, which reads the rows one at a time and shares no query with the program.
"""
import contextlib
import io
import unittest

import bad_batch as bb
import ltc_recall

TUB, FAILED = "0000000749", "0000000260"


class BadBatch(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.open = bb.year_database()
        cls.db = cls.open.__enter__()
        cls.by_hand = ltc_recall.Year(cls.db)

    @classmethod
    def tearDownClass(cls):
        cls.open.__exit__(None, None, None)

    def tubs(self, batches, day="9999-12-31"):
        stores, whey = bb.to_call(self.db, batches, day)
        return len(stores), sum(q for *_x, q in stores), whey

    def test_every_recall_agrees_with_the_count_by_hand(self):
        ours = [r[0] for r in self.db.execute("SELECT BATCH FROM MOVES WHERE KIND = 'BUILT'")]
        self.assertGreater(len(ours), 400)
        for batch in ours[::7] + [TUB, FAILED]:
            _tub, milk, back, sent, *_x = self.by_hand.recall(batch)
            theirs, found = bb.sisters(self.db, batch)
            self.assertEqual(([m[0] for m in milk], [b[0] for b in back]), (theirs, found))
            stores, whey = bb.to_call(self.db, found)
            self.assertEqual(sum(r[-1] for r in sent), sum(q for *_n, q in stores) + whey)

    def test_no_tub_is_missing(self):
        ours = [r[0] for r in self.db.execute("SELECT BATCH FROM MOVES WHERE KIND = 'BUILT'")]
        for row in bb.follow(self.db, ours, "2025-10-07"):
            filled, sent, thrown, here = row[6:]
            self.assertEqual(filled, sent + thrown + here)

    def test_a_wrong_number_changes_the_answer(self):
        before = bb.sisters(self.db, TUB)
        self.db.execute("SAVEPOINT slip")
        self.db.execute("UPDATE MOVES SET BATCH = '0000000752' WHERE KIND = 'USED' AND PART = 'RM-MILK' AND RUN = "
                        "(SELECT RUN FROM MOVES WHERE KIND = 'BUILT' AND BATCH = '0000000748')")
        after = bb.sisters(self.db, TUB)
        self.db.execute("ROLLBACK TO slip")
        self.assertIn("0000000748", before[1])
        self.assertNotIn("0000000748", after[1])      # one wrong digit, and 1,382 tubs stay in the stores

    def test_what_the_lesson_says(self):
        one = bb.sisters(self.db, TUB)[1]
        self.assertEqual((4, (14, 5358, 2664)), (len(one), self.tubs(one)))
        for day, says in (("2025-10-05", (0, 0, 2664)), ("2025-10-07", (3, 1063, 2664)), ("2025-10-08", (8, 3328, 2664))):
            self.assertEqual(says, self.tubs(one, day))
        berries = bb.sisters(self.db, TUB, "RM-BERRIES")[1]
        self.assertEqual((7, (18, 27619, 0)), (len(berries), self.tubs(berries)))
        self.assertEqual([4, 6, 10], [len(bb.sisters(self.db, TUB, rounds=n)[1]) for n in (1, 2, 3)])
        self.assertEqual(self.db.execute("SELECT COUNT(*) FROM MOVES WHERE KIND = 'BUILT'").fetchone()[0], len(bb.sisters(self.db, TUB, rounds=999)[1]))
        many = bb.in_date(self.db, "2025-10-13")
        self.assertEqual((39, (20, 22984, 0)), (len(many), self.tubs(many, "2025-10-13")))

    def test_the_vat_that_failed(self):
        self.assertEqual([FAILED], [r[0] for r in bb.lab(self.db)])
        back = bb.sisters(self.db, FAILED)[1]
        self.assertEqual((4, (17, 6704, 0)), (len(back), self.tubs(back)))
        self.assertEqual((2, 726, 0), self.tubs(back, "2025-04-09"))      # before the lab's answer
        self.assertFalse(self.db.execute("SELECT 1 FROM MOVES WHERE BATCH = ? AND KIND = 'SHIPPED'", (FAILED,)).fetchall())

    def test_a_number_that_is_not_there(self):
        for words in (["--batch", "749"], ["--recall", "749"], ["--recall", "0000000744"]):      # the last one is milk, not ours
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(1, bb.main(words))


if __name__ == "__main__":
    unittest.main()
